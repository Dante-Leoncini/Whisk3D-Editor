#ifndef W3D_AUDIO_MODIFIERS_H
#define W3D_AUDIO_MODIFIERS_H

#include "edit/W3dFalloff.h"
#include <string>
#include <vector>

enum AudioModifierType { AudioCompressor, AudioFilterCurve };
enum AudioEqPreset { AudioEqFlat, AudioEqBassBoost, AudioEqBassCut, AudioEqRumble,
                     AudioEqTrebleBoost, AudioEqTrebleCut, AudioEqVoice, AudioEqPresetCount };

struct AudioModifier {
    AudioModifierType type;
    float threshold, noiseFloor, ratio, attack, release;
    bool enabled, makeup, peak;
    W3dFalloff equalizer;

    AudioModifier();
    bool operator==(const AudioModifier& other) const;
};

const char* AudioModifierName(AudioModifierType type);
const char* AudioEqPresetName(int preset);
void AudioSetEqPreset(W3dFalloff& curve, int preset);
float AudioFrequencyPosition(float hz);
float AudioCompressorOutputDb(const AudioModifier& effect, float inputDb);

typedef std::vector<AudioModifier> AudioModifierStack;
struct JVal;
const AudioModifierStack& AudioModifiersFor(const std::string& source);
void AudioSetModifiers(const std::string& source, const AudioModifierStack& stack, bool invalidateAudio = true);
void AudioRenameModifiers(const std::string& from, const std::string& to);
// Undo records can outlive a Save As that embeds a sound, or a library rename.
struct AudioSourceReference {
    std::string path;
    AudioSourceReference();
    ~AudioSourceReference();
private:
    AudioSourceReference(const AudioSourceReference&);
    AudioSourceReference& operator=(const AudioSourceReference&);
};
bool AudioPreviewPlay(const std::string& source, float start = 0, float seconds = 0, float trimEnd = 0);
bool AudioPreviewPlaying(const std::string& source);
void AudioPreviewStop();
void AudioRefreshSound(const std::string& source);
void AudioClearModifiers();
unsigned AudioModifiersRevision();
void AudioModifierSources(std::vector<std::string>& paths);
void AudioWriteStack(std::string& json, const AudioModifierStack& stack);
void AudioReadStack(const std::string& source, JVal* list);

std::string AudioModifierApply(const std::string& source, const AudioModifierStack& stack, const char*& error);

#endif
