#include "io/AudioModifiers.h"
#include "io/W3dContainer.h"
#include "io/JsonW3d.h"
#include "audio/W3dAudio.h"
#include "objects/Sound.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <set>
#include <cstdio>
#include <cstring>

namespace {

const float EqRangeDb = 30.0f;
const float DbToLog = 0.11512925465f;
const float LogToDb = 8.685889638f;

float MakeupDb(const AudioModifier& effect) {
    return effect.makeup ? -(std::max)(effect.threshold, effect.noiseFloor) * (1.0f - 1.0f / effect.ratio) : 0.0f;
}

void SetPoint(W3dFalloff& curve, float position, float db) {
    curve.points.push_back(W3dFalloffPoint(position, 0.5f + db / (2.0f * EqRangeDb)));
}

void Put16(unsigned char* p, unsigned value) {
    p[0] = (unsigned char)value;
    p[1] = (unsigned char)(value >> 8);
}

void Put32(unsigned char* p, unsigned value) {
    Put16(p, value);
    Put16(p + 2, value >> 16);
}

void WriteSample(unsigned char* p, float value) {
    const float clamped = (std::max)(-32768.0f, (std::min)(32767.0f, value));
    Put16(p, (unsigned)(int)(clamped + (clamped < 0 ? -0.5f : 0.5f)));
}

void Compress(const short* pcm, int channels, int rate, int first, int count,
              const AudioModifier& effect, unsigned char* out) {
    const float attack = expf(-1.0f / (rate * effect.attack));
    const float release = expf(-1.0f / (rate * effect.release));
    const float average = expf(-1.0f / (rate * 0.01f));
    const float threshold = expf((std::max)(effect.threshold, effect.noiseFloor) * DbToLog);
    const float makeup = expf(MakeupDb(effect) * DbToLog);
    const float slope = (1.0f / effect.ratio - 1.0f) * LogToDb;
    float levelSquared = 0.0f, reduction = 0.0f;
    for (int frame = 0; frame < first + count; ++frame, pcm += channels) {
        const float left = pcm[0] / 32768.0f, right = pcm[channels - 1] / 32768.0f;
        // Share the detector and gain between channels to keep the stereo image stable.
        const float peak = (std::max)(fabsf(left), fabsf(right));
        levelSquared = average * levelSquared + (1.0f - average) * (left * left + right * right) * 0.5f;
        const float level = effect.peak ? peak : sqrtf(levelSquared);
        const float target = level > threshold ? slope * logf(level / threshold) : 0.0f;
        const float smoothing = target < reduction ? attack : release;
        reduction = target + smoothing * (reduction - target);
        if (frame < first) continue;
        const float gain = expf(reduction * DbToLog) * makeup;
        for (int channel = 0; channel < channels; ++channel, out += 2)
            WriteSample(out, pcm[channel] * gain);
    }
}

typedef std::complex<float> Signal;

struct DecodedSound {
    w3dEngine::W3dSound* value;
    explicit DecodedSound(const std::string& file) : value(W3dSoundDecode(file)) {}
    ~DecodedSound() { w3dEngine::W3dSoundFree(value); }
};

// Radix-2 transform. The same real FIR processes left and right packed in a complex block.
void Transform(std::vector<Signal>& data, const std::vector<Signal>& roots, bool inverse) {
    const size_t size = data.size();
    for (size_t i = 1, j = 0; i < size; ++i) {
        size_t bit = size / 2;
        for (; j & bit; bit /= 2) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(data[i], data[j]);
    }
    for (size_t span = 2; span <= size; span *= 2) {
        for (size_t start = 0; start < size; start += span) {
            for (size_t i = 0; i < span / 2; ++i) {
                const Signal root = roots[i * (size / span)];
                const Signal a = data[start + i];
                const Signal b = data[start + i + span / 2] * (inverse ? std::conj(root) : root);
                data[start + i] = a + b;
                data[start + i + span / 2] = a - b;
            }
        }
    }
    if (inverse) for (size_t i = 0; i < size; ++i) data[i] /= (float)size;
}

void Equalize(const short* pcm, int frames, int channels, int rate, int first, int count,
              const W3dFalloff& curve, unsigned char* out) {
    const float pi = 3.14159265359f;
    const int size = rate <= 24000 ? 4096 : rate <= 96000 ? 8192 : 16384;
    const int radius = size / 4;
    std::vector<Signal> roots(size / 2), response(size), filter(size), block(size);
    for (int i = 0; i < size / 2; ++i) {
        const float angle = -2.0f * pi * i / size;
        roots[i] = Signal(cosf(angle), sinf(angle));
    }
    for (int i = 0; i <= size / 2; ++i) {
        const float hz = (float)rate * i / size;
        const float db = (2.0f * curve.Eval(AudioFrequencyPosition(hz)) - 1.0f) * EqRangeDb;
        response[i] = response[(size - i) % size] = expf(db * DbToLog);
    }
    Transform(response, roots, true);
    // Window a symmetric impulse response, then use overlap-save convolution.
    // Center the impulse on each original frame so the baked track keeps its timing.
    for (int i = -radius; i <= radius; ++i) {
        const float window = 0.5f + 0.5f * cosf(pi * i / radius);
        filter[i + radius] = response[(size + i) % size].real() * window;
    }
    Transform(filter, roots, false);
    for (int written = 0; written < count;) {
        const int start = first + written - radius;
        for (int i = 0; i < size; ++i) {
            const int frame = start + i;
            const short* sample = frame >= 0 && frame < frames ? pcm + (size_t)frame * channels : NULL;
            block[i] = sample ? Signal(sample[0], channels == 2 ? sample[1] : 0) : Signal();
        }
        Transform(block, roots, false);
        for (int i = 0; i < size; ++i) block[i] *= filter[i];
        Transform(block, roots, true);
        const int ready = (std::min)(count - written, size - 2 * radius);
        for (int i = 0; i < ready; ++i, out += 2 * channels) {
            WriteSample(out, block[i + 2 * radius].real());
            if (channels == 2) WriteSample(out + 2, block[i + 2 * radius].imag());
        }
        written += ready;
    }
}

} // namespace

AudioModifier::AudioModifier()
    : type(AudioCompressor), threshold(-14), noiseFloor(-40), ratio(2), attack(0.20f),
      release(1.0f), enabled(true), makeup(true), peak(false) {
    AudioSetEqPreset(equalizer, AudioEqFlat);
}

bool AudioModifier::operator==(const AudioModifier& other) const {
    if (type != other.type || enabled != other.enabled) return false;
    if (type == AudioCompressor)
        return threshold == other.threshold && noiseFloor == other.noiseFloor && ratio == other.ratio &&
               attack == other.attack && release == other.release && makeup == other.makeup && peak == other.peak;
    if (equalizer.points.size() != other.equalizer.points.size()) return false;
    for (size_t i = 0; i < equalizer.points.size(); ++i) {
        const W3dFalloffPoint& a = equalizer.points[i];
        const W3dFalloffPoint& b = other.equalizer.points[i];
        if (a.x != b.x || a.y != b.y || a.segment != b.segment || a.handleMode != b.handleMode) return false;
        for (int k = 0; k < 2; ++k)
            if (a.handles[k].manual != b.handles[k].manual || a.handles[k].dx != b.handles[k].dx ||
                a.handles[k].dy != b.handles[k].dy) return false;
    }
    return true;
}

const char* AudioModifierName(AudioModifierType type) {
    return type == AudioCompressor ? "Compressor" : "Filter Curve EQ";
}

const char* AudioEqPresetName(int preset) {
    static const char* const names[] = {
        "Flat", "Bass Boost", "Bass Cut", "100 Hz Rumble Cut", "Treble Boost", "Treble Cut", "Telephone"
    };
    return names[preset];
}

float AudioFrequencyPosition(float hz) {
    return logf((std::max)(20.0f, (std::min)(20000.0f, hz)) / 20.0f) / logf(1000.0f);
}

float AudioCompressorOutputDb(const AudioModifier& effect, float inputDb) {
    const float knee = (std::max)(effect.threshold, effect.noiseFloor);
    const float reduction = (std::max)(0.0f, inputDb - knee) * (1.0f - 1.0f / effect.ratio);
    return inputDb - reduction + MakeupDb(effect);
}

void AudioSetEqPreset(W3dFalloff& curve, int preset) {
    curve.type = FoCustom;
    curve.bezier = true;
    curve.defaultSegment = CurveSegmentLinear;
    curve.points.clear();
    const float bass = preset == AudioEqBassBoost ? 6.0f : preset == AudioEqBassCut ? -12.0f : 0.0f;
    const float treble = preset == AudioEqTrebleBoost ? 6.0f : preset == AudioEqTrebleCut ? -12.0f : 0.0f;
    if (preset == AudioEqRumble || preset == AudioEqVoice) {
        SetPoint(curve, 0, -30);
        SetPoint(curve, AudioFrequencyPosition(preset == AudioEqRumble ? 45.0f : 180.0f), -24);
        SetPoint(curve, AudioFrequencyPosition(preset == AudioEqRumble ? 100.0f : 420.0f), 0);
    } else {
        SetPoint(curve, 0, bass);
        if (bass != 0) {
            SetPoint(curve, AudioFrequencyPosition(90), bass);
            SetPoint(curve, AudioFrequencyPosition(270), 0);
        }
    }
    if (preset == AudioEqVoice) {
        SetPoint(curve, AudioFrequencyPosition(3000), 0);
        SetPoint(curve, AudioFrequencyPosition(4800), -24);
        SetPoint(curve, 1, -30);
    } else {
        if (treble != 0) {
            SetPoint(curve, AudioFrequencyPosition(2200), 0);
            SetPoint(curve, AudioFrequencyPosition(6500), treble);
        }
        SetPoint(curve, 1, treble);
    }
}

static bool RenderStack(w3dEngine::W3dSound* sound, const AudioModifierStack& stack,
                         std::vector<unsigned char>& wav) {
    if (stack.empty()) return false;
    int frames = 0, channels = 0, rate = 0, loopStart = 0, loopEnd = 0;
    const short* pcm = w3dEngine::W3dSoundPCM(sound, &frames, &channels, &rate, &loopStart, &loopEnd);
    if (!pcm || frames < 1 || rate < 1 || channels < 1 || channels > 2) return false;
    const bool keepLoop = loopEnd > loopStart;
    const unsigned header = keepLoop ? 112 : 44;
    if ((unsigned)frames > (0x7fffffffu - header) / (2 * channels)) return false;
    const unsigned dataBytes = (unsigned)frames * channels * 2;
    wav.assign(header + dataBytes, 0);
    unsigned char* w = &wav[0];
    memcpy(w, "RIFF", 4);
    Put32(w + 4, header + dataBytes - 8);
    memcpy(w + 8, "WAVEfmt ", 8);
    Put32(w + 16, 16);
    Put16(w + 20, 1);
    Put16(w + 22, channels);
    Put32(w + 24, rate);
    Put32(w + 28, rate * channels * 2u);
    Put16(w + 32, channels * 2);
    Put16(w + 34, 16);
    if (keepLoop) {
        memcpy(w + 36, "smpl", 4);
        Put32(w + 40, 60);
        Put32(w + 52, 1000000000u / (unsigned)rate);
        Put32(w + 56, 60);
        Put32(w + 72, 1);
        Put32(w + 88, loopStart);
        Put32(w + 92, loopEnd - 1);
    }
    memcpy(w + header - 8, "data", 4);
    Put32(w + header - 4, dataBytes);
    std::vector<short> intermediate;
    size_t lastEnabled = stack.size();
    while (lastEnabled && !stack[lastEnabled - 1].enabled) --lastEnabled;
    if (!lastEnabled) {
        for (unsigned i = 0; i < dataBytes / 2; ++i) Put16(w + header + 2*i, (unsigned)pcm[i]);
    }
    for (size_t i = 0; i < lastEnabled; ++i) {
        if (!stack[i].enabled) continue;
        const bool final = i + 1 == lastEnabled;
        std::vector<short> next;
        if (!final) next.resize((size_t)frames * channels);
        unsigned char* out = final ? w + header : reinterpret_cast<unsigned char*>(&next[0]);
        const AudioModifier& effect = stack[i];
        if (effect.type == AudioCompressor) Compress(pcm, channels, rate, 0, frames, effect, out);
        else Equalize(pcm, frames, channels, rate, 0, frames, effect.equalizer, out);
        if (!final) {
            // The DSP emits little-endian WAV samples. Convert to host PCM for the next stage.
            for (size_t n = 0; n < next.size(); ++n) next[n] = (short)(out[2*n] | (out[2*n+1] << 8));
            intermediate.swap(next);
            pcm = &intermediate[0];
        }
    }
    return true;
}

std::string AudioModifierApply(const std::string& source, const AudioModifierStack& stack, const char*& error) {
    std::vector<unsigned char> wav;
    error = "The sound couldn't be decoded";
    {
        const DecodedSound sound(source);
        if (!RenderStack(sound.value, stack, wav)) return std::string();
    }
    error = "Could not write the file";
    if (!W3dContainerEnsure()) return std::string();
    const size_t slash = source.find_last_of("/\\");
    std::string leaf = source.substr(slash == std::string::npos ? 0 : slash + 1);
    const size_t dot = leaf.find_last_of('.');
    if (dot != std::string::npos && dot > 0) leaf.resize(dot);
    const std::string stem = "sounds/" + W3dSlugEntry(leaf) + (stack.size() > 1 ? "-processed" : stack[0].type == AudioCompressor ? "-compressed" : "-eq");
    std::string entry = stem + ".wav";
    for (int n = 2; W3dContainerExists(entry); ++n) {
        char suffix[24];
        snprintf(suffix, sizeof(suffix), "-%d.wav", n);
        entry = stem + suffix;
    }
    if (!W3dContainerWriteEntry(entry, &wav[0], wav.size())) return std::string();
    W3dSoundInvalidate(entry);
    error = NULL;
    return entry;
}

namespace {
typedef std::map<std::string, AudioModifierStack> StackMap;
StackMap stacks;
unsigned revision = 1;
std::set<AudioSourceReference*>& UndoReferences() {
    static std::set<AudioSourceReference*> refs;
    return refs;
}

void ProcessDecoded(const std::string& source, w3dEngine::W3dSound*& sound) {
    const AudioModifierStack& stack = AudioModifiersFor(source);
    size_t i = 0;
    while (i < stack.size() && !stack[i].enabled) ++i;
    if (i == stack.size()) return;
    std::vector<unsigned char> wav;
    if (!RenderStack(sound, stack, wav)) return;
    w3dEngine::W3dSound* processed = w3dEngine::W3dSoundLoadMemory(&wav[0], wav.size());
    if (processed) {
        w3dEngine::W3dSoundFree(sound);
        sound = processed;
    }
}

struct RegisterAudioProcessing {
    RegisterAudioProcessing() { W3dSoundProcessDecoded = ProcessDecoded; }
} registerAudioProcessing;

float ReadParameter(JVal* item, const char* name, float fallback, float low, float high) {
    return (std::max)(low, (std::min)(high, JF(item, name, fallback)));
}
}

const AudioModifierStack& AudioModifiersFor(const std::string& source) {
    static const AudioModifierStack empty;
    StackMap::const_iterator it = stacks.find(source);
    return it == stacks.end() ? empty : it->second;
}

namespace {
int previewVoice = 0;
std::string previewSource;
float previewEnd = 0;

bool StartPreviewVoice(const std::string& source, w3dEngine::W3dSound* sound, float start, float end) {
    if (!sound || start >= end) return false;
    const double clock = w3dEngine::W3dAudioClock();
    previewVoice = w3dEngine::W3dSoundPlayEnv(sound, 1, false, 1, 0, clock, NULL, 0, start);
    if (previewVoice <= 0) return false;
    previewSource = source;
    previewEnd = end;
    if (end < w3dEngine::W3dSoundDuration(sound))
        w3dEngine::W3dSoundStopFadeAt(previewVoice, 0.005f, clock + end - start);
    return true;
}
}

bool AudioPreviewPlaying(const std::string& source) {
    return previewVoice > 0 && previewSource == source && w3dEngine::W3dSoundPos(previewVoice) >= 0;
}

void AudioPreviewStop() {
    if (previewVoice > 0) w3dEngine::W3dSoundStop(previewVoice);
    previewVoice = 0;
    previewSource.clear();
}

bool AudioPreviewPlay(const std::string& source, float start, float seconds, float trimEnd) {
    AudioPreviewStop();
    w3dEngine::W3dSound* sound = W3dSoundLoad(source);
    const float end = w3dEngine::W3dSoundDuration(sound) - trimEnd;
    return StartPreviewVoice(source, sound, start, seconds > 0 ? (std::min)(end, start + seconds) : end);
}

void AudioRefreshSound(const std::string& source) {
    const float pos = source == previewSource ? w3dEngine::W3dSoundPos(previewVoice) : -1;
    W3dSoundInvalidate(source);
    if (pos >= 0) StartPreviewVoice(source, W3dSoundLoad(source), pos, previewEnd);
}

void AudioSetModifiers(const std::string& source, const AudioModifierStack& stack, bool invalidateAudio) {
    ++revision;
    if (stack.empty()) stacks.erase(source);
    else stacks[source] = stack;
    if (invalidateAudio) AudioRefreshSound(source);
}

void AudioRenameModifiers(const std::string& from, const std::string& to) {
    if (from == to) return;
    std::set<AudioSourceReference*>& refs = UndoReferences();
    for (std::set<AudioSourceReference*>::iterator i = refs.begin(); i != refs.end(); ++i)
        if ((*i)->path == from) (*i)->path = to;
    if (!stacks.count(from)) return;
    AudioSetModifiers(to, stacks.find(from)->second);
    AudioSetModifiers(from, AudioModifierStack());
}

AudioSourceReference::AudioSourceReference() { UndoReferences().insert(this); }
AudioSourceReference::~AudioSourceReference() { UndoReferences().erase(this); }

void AudioClearModifiers() {
    AudioPreviewStop();
    W3dSoundClearCache();
    stacks.clear();
    ++revision;
}
unsigned AudioModifiersRevision() { return revision; }

void AudioModifierSources(std::vector<std::string>& paths) {
    for (StackMap::const_iterator it = stacks.begin(); it != stacks.end(); ++it) paths.push_back(it->first);
}

void AudioWriteStack(std::string& json, const AudioModifierStack& stack) {
    json += '[';
    for (size_t i = 0; i < stack.size(); ++i) {
        if (i) json += ',';
        const AudioModifier& m = stack[i];
        json += m.enabled ? "{" : "{\"enabled\":false,";
        if (m.type == AudioCompressor) {
            json += "\"type\":\"compressor\",\"threshold\":" + JsonNumText(m.threshold)
                 + ",\"noiseFloor\":" + JsonNumText(m.noiseFloor) + ",\"ratio\":" + JsonNumText(m.ratio)
                 + ",\"attack\":" + JsonNumText(m.attack) + ",\"release\":" + JsonNumText(m.release);
            json += m.makeup ? ",\"makeup\":true" : ",\"makeup\":false";
            json += m.peak ? ",\"peak\":true}" : ",\"peak\":false}";
        } else {
            json += "\"type\":\"equalizer\",\"points\":[";
            for (size_t j = 0; j < m.equalizer.points.size(); ++j) {
                if (j) json += ',';
                const W3dFalloffPoint& p = m.equalizer.points[j];
                json += "[" + JsonNumText(p.x) + "," + JsonNumText(p.y) + "," +
                        JsonNumText((float)p.segment) + "," + JsonNumText((float)p.handleMode);
                for (int k = 0; k < 2; ++k) {
                    const W3dCurveHandle& h = p.handles[k];
                    json += h.manual ? ",1," : ",0,";
                    json += JsonNumText(h.dx) + "," + JsonNumText(h.dy);
                }
                json += ']';
            }
            json += "]}";
        }
    }
    json += ']';
}

void AudioReadStack(const std::string& source, JVal* list) {
    if (!list || source.empty()) return;
    AudioModifierStack stack;
    for (size_t i = 0; i < list->list.size(); ++i) {
        JVal* item = list->list[i];
        const std::string type = JS(item, "type", "");
        AudioModifier m;
        m.enabled = JB(item, "enabled", true);
        if (type == "compressor") {
            m.threshold = ReadParameter(item, "threshold", m.threshold, -60, 0);
            m.noiseFloor = ReadParameter(item, "noiseFloor", m.noiseFloor, -90, -6);
            m.ratio = ReadParameter(item, "ratio", m.ratio, 1, 20);
            m.attack = ReadParameter(item, "attack", m.attack, 0.001f, 1);
            m.release = ReadParameter(item, "release", m.release, 0.01f, 5);
            m.makeup = JB(item, "makeup", true);
            m.peak = JB(item, "peak", false);
        } else if (type == "equalizer") {
            m.type = AudioFilterCurve;
            JVal* points = JChild(item, "points", 5);
            std::vector<W3dFalloffPoint> curve;
            for (size_t j = 0; points && j < points->list.size(); ++j) {
                JVal* row = points->list[j];
                if (!row || row->type != 5 || JRowLen(row) < 2) continue;
                W3dFalloffPoint p(JRowNum(row, 0, 0), JRowNum(row, 1, 0.5f));
                if (!(p.x >= 0 && p.x <= 1 && p.y >= 0 && p.y <= 1) ||
                    (!curve.empty() && p.x < curve.back().x)) continue;
                p.segment = (int)JRowNum(row, 2, -1);
                p.handleMode = (int)JRowNum(row, 3, CurveHandleAuto);
                for (int k = 0; k < 2; ++k) {
                    W3dCurveHandle& h = p.handles[k];
                    h.manual = JRowNum(row, 4 + 3*k, 0) != 0;
                    h.dx = JRowNum(row, 5 + 3*k, 0);
                    h.dy = JRowNum(row, 6 + 3*k, 0);
                }
                curve.push_back(p);
            }
            if (curve.size() >= 2) m.equalizer.points.swap(curve);
        } else continue;
        stack.push_back(m);
    }
    AudioSetModifiers(source, stack);
}
