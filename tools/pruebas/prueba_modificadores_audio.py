"""Exercise audio modifiers through the editor and verify the WAVs in the saved project."""

import argparse
import io
import json
import math
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

from PIL import Image
import zipfile


RATE = 48000


def write_tones(path):
    with wave.open(str(path), "wb") as audio:
        audio.setparams((2, 2, RATE, 0, "NONE", ""))
        pcm = bytearray()
        for i in range(3 * RATE):
            time = i / RATE
            amp = 900 if time < 1 else 15000
            pcm.extend(struct.pack("<hh", round(amp * math.sin(math.tau * 75 * time)),
                                   round(amp * math.sin(math.tau * 1000 * time))))
        audio.writeframes(pcm)


def scene_sounds(data):
    if isinstance(data, dict):
        if data.get("type") == "sound":
            yield data
        for value in data.values():
            yield from scene_sounds(value)
    elif isinstance(data, list):
        for value in data:
            yield from scene_sounds(value)


def processed(folder, project, entry):
    with zipfile.ZipFile(folder / project) as archive:
        sound, = scene_sounds(json.loads(archive.read("project.json"))["scene"])
        assert (sound["start"], sound["clipStart"], sound["clipEnd"]) == (0.4, 0.1, 0.15), sound
        if entry is None:
            assert Path(sound["file"]).name == "tones.wav", sound
            return None
        assert sound["file"] == entry, sound
        with wave.open(io.BytesIO(archive.read(entry))) as audio:
            assert (audio.getnchannels(), audio.getsampwidth(), audio.getframerate(),
                    audio.getnframes()) == (2, 2, RATE, RATE * 3)
            return list(struct.iter_unpack("<hh", audio.readframes(audio.getnframes())))


def rms(pcm, channel, start, end):
    samples = pcm[int(start * RATE):int(end * RATE)]
    return math.sqrt(sum(pair[channel] ** 2 for pair in samples) / len(samples))


def run_editor(binary, folder, script):
    env = dict(os.environ, LC_ALL="C", SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy",
               W3D_WINDOW_HIDDEN="1", XDG_CONFIG_HOME=str(folder), XDG_DATA_HOME=str(folder))
    for variable in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(variable, None)
    subprocess.run([binary, "--script", script], cwd=folder, env=env, check=True, timeout=60)


def test(binary, folder):
    source = folder / "tones.wav"
    write_tones(source)
    original = source.read_bytes()
    script = folder / "audio.w3s"
    script.write_text(f"""window 1400 950
layoutdefault
sound new {source}
sound set start 0.4
sound set clipStart 0.1
sound set clipEnd 0.15
propstab 4
drawframe
propclick Add Modifier
menupick Compressor
propclick Preview
propbutton Preview | Stop
propclick Preview
propbutton Preview | Preview
propclick Apply as New Sound
savew3d compressed.w3d
undo
savew3d original.w3d
redo
savew3d redone.w3d
undo
undo
drawframe
propclick Add Modifier
menupick Filter Curve EQ
propclick Presets
menupick Bass Boost
propclick Edit Curve
drawframe
key Escape
savew3d source_stack.w3d
propclick Apply as New Sound
savew3d boost.w3d
frame 1
renderrange 1 90
renderaudio wav
renderaudiobutton {folder} baked_mix.png
undo
drawframe
propclick Presets
menupick Bass Cut
propclick Apply as New Sound
savew3d cut.w3d
openw3d cut.w3d
savew3d reopened.w3d
outview sounds
outrender
outclick sounds/tones-eq-2.wav
recactive sounds sounds/tones-eq-2.wav
propstab 4
drawframe
propclick Add Modifier
menupick Filter Curve EQ
propclick Presets
menupick Flat
propclick Edit Curve
drawframe
key Right
key Return
key Up
key Up
key Up
key Up
key Return
mouse down 300 330
mouse up 300 330
propclick Apply as New Sound
savew3d library.w3d
outclick sounds/tones-eq-2-eq.wav
recactive sounds sounds/tones-eq-2-eq.wav
propstab 4
drawframe
propclick Add Modifier
menupick Compressor
propclick Add Modifier
menupick Filter Curve EQ
propclick Presets
menupick Bass Cut
savew3d stack.w3d
openw3d stack.w3d
outview sounds
outrender
outclick sounds/tones-eq-2-eq.wav
propstab 4
drawframe
listrow 1 Audio Modifiers
proprightclick Audio Modifiers
menuitem Edit
menuitem Apply Modifier
menuitem Remove Modifier
menupick Move Up
savew3d reordered.w3d
undo
savew3d restored.w3d
redo
drawframe
listrow 1 Audio Modifiers
proprightclick Audio Modifiers
menupick Duplicate Modifier
savew3d duplicated.w3d
proprightclick Audio Modifiers
menupick Copy Modifier
proprightclick Audio Modifiers
menupick Remove Modifier
proprightclick Audio Modifiers
menupick Paste Modifiers
savew3d pasted.w3d
propclick Apply as New Sound
savew3d baked.w3d
outview sounds
outrender
outclick sounds/tones-eq-2-eq.wav
propstab 4
drawframe
listrow 1 Audio Modifiers
proprightclick Audio Modifiers
menupick Apply Modifier
savew3d applied_one.w3d
openw3d source_stack.w3d
frame 1
renderrange 1 90
renderaudio wav
renderaudiobutton {folder} stack_mix.png
propstab 4
drawframe
propclick Enabled
savew3d bypassed.w3d
propclick Enabled
propclick Add Modifier
menupick Compressor
renderrange 1 90
renderaudiobutton {folder} eq_first.png
# The selected second row moves up and back down using the two buttons on the right.
propclick Audio Modifiers | Move Up
renderaudiobutton {folder} compressor_first.png
propclick Audio Modifiers | Move Down
renderaudiobutton {folder} eq_first_again.png
""", encoding="utf-8")
    run_editor(binary, folder, script)

    compressed = processed(folder, "compressed.w3d", "sounds/tones-compressed.wav")
    processed(folder, "original.w3d", None)
    assert processed(folder, "redone.w3d", "sounds/tones-compressed.wav") == compressed
    assert rms(compressed, 0, 2, 3) / rms(compressed, 0, 0.25, 0.75) < 15
    boosted = processed(folder, "boost.w3d", "sounds/tones-eq.wav")
    cut = processed(folder, "cut.w3d", "sounds/tones-eq-2.wav")
    assert processed(folder, "reopened.w3d", "sounds/tones-eq-2.wav") == cut
    # The presets must affect the 75 Hz tone and preserve the 1 kHz reference in the other channel.
    assert rms(boosted, 0, 2, 2.8) / rms(cut, 0, 2, 2.8) > 7
    for pcm in (boosted, cut):
        assert abs(rms(pcm, 1, 2, 2.8) / (15000 / math.sqrt(2)) - 1) < 0.01
    assert processed(folder, "library.w3d", "sounds/tones-eq-2.wav") == cut
    with zipfile.ZipFile(folder / "library.w3d") as archive:
        with wave.open(io.BytesIO(archive.read("sounds/tones-eq-2-eq.wav"))) as audio:
            custom = list(struct.iter_unpack("<hh", audio.readframes(audio.getnframes())))
            assert rms(custom, 0, 2, 2.8) > 2 * rms(cut, 0, 2, 2.8)
    def saved_stack(name):
        with zipfile.ZipFile(folder / (name + ".w3d")) as archive:
            data = json.loads(archive.read("project.json"))
            return next(row["stack"] for row in data["audioModifiers"]
                        if row["file"] == "sounds/tones-eq-2-eq.wav")

    original_stack = saved_stack("stack")
    compressor, eq = original_stack
    assert (compressor["type"], eq["type"]) == ("compressor", "equalizer")
    assert saved_stack("reordered") == [eq, compressor]
    assert saved_stack("restored") == original_stack
    assert saved_stack("duplicated") == saved_stack("pasted") == [eq, compressor, compressor]
    with zipfile.ZipFile(folder / "baked.w3d") as archive:
        assert "sounds/tones-eq-2-eq-processed.wav" in archive.namelist()
    with zipfile.ZipFile(folder / "applied_one.w3d") as archive:
        data = json.loads(archive.read("project.json"))
        remaining = next(row["stack"] for row in data["audioModifiers"]
                         if row["file"] == "sounds/tones-eq-2-eq-compressed.wav")
        assert remaining == [eq, compressor]
    with wave.open(str(folder / "stack_mix.wav")) as live, wave.open(str(folder / "baked_mix.wav")) as baked:
        assert live.getparams()[:4] == baked.getparams()[:4]
        mix = live.readframes(live.getnframes())
        assert any(mix) and mix == baked.readframes(baked.getnframes())
    with zipfile.ZipFile(folder / "bypassed.w3d") as archive:
        data = json.loads(archive.read("project.json"))
        file = next(scene_sounds(data["scene"]))["file"]
        bypassed = next(row["stack"] for row in data["audioModifiers"] if row["file"] == file)
        assert len(bypassed) == 1 and bypassed[0]["enabled"] is False
    def mix_samples(name):
        with wave.open(str(folder / (name + ".wav"))) as audio:
            data = audio.readframes(audio.getnframes())
            return [sample for sample, in struct.iter_unpack("<h", data)]
    first = mix_samples("eq_first")
    reversed_order = mix_samples("compressor_first")
    restored = mix_samples("eq_first_again")
    assert len(first) == len(reversed_order) == len(restored)
    assert max(abs(a - b) for a, b in zip(first, reversed_order)) > 100
    # The mixer can round the final mix one PCM unit differently across runs.
    assert max(abs(a - b) for a, b in zip(first, restored)) <= 1
    assert source.read_bytes() == original


def test_preview(binary, folder):
    source = folder / "bass.wav"
    rate = 44100
    with wave.open(str(source), "wb") as out:
        out.setparams((1, 2, rate, 0, "NONE", ""))
        out.writeframes(b"".join(struct.pack("<h", round(22000 * math.sin(math.tau * 75 * i / rate)))
                                 for i in range(4 * rate)))
    original = source.read_bytes()
    script = folder / "preview.w3s"
    script.write_text("""window 1200 1000
scale 1
layoutdefault
sound new bass.wav
savew3d ab.w3d
openw3d ab.w3d
outview sounds
outrender
outclick sounds/bass.wav
propstab 3
drawframe
uishot raw.png
recbutton action
audiorecord 0.4 raw.wav
propstab 4
drawframe
propclick Add Modifier
menupick Filter Curve EQ
propclick Presets
menupick Bass Cut
propclick Preview
audiorecord 0.4 mod.wav
propstab 3
drawframe
uishot cut.png
recbutton action
audiorecord 0.4 library_cut.wav
recbutton action
propstab 4
drawframe
propclick Enabled
audiorecord 0.4 resumed.wav
propstab 3
drawframe
uishot bypass.png
savew3d kept.w3d
""")
    run_editor(binary, folder, script)
    def level(file):
        with wave.open(str(folder / file), "rb") as audio:
            samples = list(struct.iter_unpack("<hh", audio.readframes(audio.getnframes())))
        return math.sqrt(sum(left * left for left, _ in samples) / len(samples))
    raw = level("raw.wav")
    assert raw > 5000
    for name in ("library_cut.wav", "mod.wav"):
        assert abs(20 * math.log10(level(name) / raw) + 12) < 0.5
    assert abs(level("resumed.wav") / raw - 1) < 0.02
    def height(name):
        with Image.open(folder / name) as image:
            # Middle column of the resource card's waveform at the layout above.
            return sum(min(image.getpixel((1000, y))[:3]) > 185 for y in range(464, 498))
    assert 2 <= height("cut.png") < height("raw.png") * 0.4
    assert height("bypass.png") == height("raw.png")
    with zipfile.ZipFile(folder / "kept.w3d") as project:
        assert [p for p in project.namelist() if p.endswith(".wav")] == ["sounds/bass.wav"]
        assert project.read("sounds/bass.wav") == original
    assert source.read_bytes() == original


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-audio-") as temp:
        test(args.binary.resolve(), Path(temp))
    with tempfile.TemporaryDirectory(prefix="whisk-audition-") as temp:
        test_preview(args.binary.resolve(), Path(temp))
