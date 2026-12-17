"""Headless clip compositor regression test. Requires FFmpeg and a desktop Whisk3D."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile


def run_editor(binary, folder, script):
    path = folder / "test.w3s"
    path.write_text(script, encoding="utf-8")
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy",
               W3D_WINDOW_HIDDEN="1", XDG_CONFIG_HOME=str(folder), XDG_DATA_HOME=str(folder))
    for variable in ("DISPLAY", "WAYLAND_DISPLAY"):
        env.pop(variable, None)
    subprocess.run([binary, "--script", path], cwd=folder, check=True, env=env, timeout=60)


def frame(folder, name):
    return subprocess.check_output(["ffmpeg", "-loglevel", "error", "-i", folder / name,
                                    "-f", "rawvideo", "-pix_fmt", "rgb24", "-"])


def test(binary, folder):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc2=size=160x90",
                    "-frames:v", "1", "-threads", "1", folder / "grid.png"], check=True)
    run_editor(binary, folder, f"""window 1280 900
layoutdefault
divisionof 5 0.65
mouse down 74 607
mouse up 74 607
menupick Video Editing
releasefile {folder}/grid.png 5 -245 -75
savew3d {folder}/base.w3d
""")
    with zipfile.ZipFile(folder / "base.w3d") as archive:
        entries = {name: archive.read(name) for name in archive.namelist()}
    scene = json.loads(entries["project.json"])
    ui = json.loads(entries["scenes/ui.w3dui"])
    base, = ui["children"]
    base.update(name="base", mode=0)
    base["strip"].update(start=1, end=10, channel=1, outlinerOrder=False)
    shader = Path(__file__).resolve().parents[2] / "examples/shaders/glitch.glsl"
    adjustment = dict(base, name="adjust", texture="", strip=dict(
        base["strip"], start=2, end=6, channel=2, adjustment=True),
        videoModifiers=[dict(type=14, id=1, amount=1, shader=shader.read_text(encoding="utf-8"))])
    overlay = dict(base, name="overlay", width=0.5,
                   strip=dict(base["strip"], start=4, end=5, channel=3),
                   videoModifiers=[dict(type=14, id=3, shader=(
                       "vec4 Fragment() { return vec4(0.2, 0.4, 0.6, 1.0); }"))])
    custom = dict(base, name="custom", strip=dict(base["strip"], start=6, end=7, channel=3),
                  videoModifiers=[dict(type=14, id=2, shader=(
                      "@input float gain 0.5\n@fragment\nvec4 Fragment() {"
                      "vec4 p = w3d_Texture(w3d_uv); return vec4(p.rgb * gain, p.a); }"))])
    ui["children"] = [base, adjustment, overlay, custom]
    keys = [[2, 0, 2, 5, 0, 0, 0, 0], [4, 100, 2, 5, 0, 0, 0, 0]]
    track = dict(object="adjust", scene=ui["name"], curves=[dict(p=41, c=8192+16, k=keys)])
    scene["animations"] = dict(active=0, scenes=[dict(name="Scene", start=1, end=10, fps=30, objects=[track])])
    entries["project.json"] = json.dumps(scene)
    entries["scenes/ui.w3dui"] = json.dumps(ui)
    with zipfile.ZipFile(folder / "test.w3d", "w") as archive:
        for name, data in entries.items():
            archive.writestr(name, data)

    script = f"""window 1280 900
openw3d {folder}/test.w3d
selobj adjust
propstab 4
rendersize 160 90
renderfinal 1 0 0
renderformat png
"""
    for i in range(1, 8):
        script += f"frame {i}\nrenderimage {folder} clip\n"
        if i == 4:
            script += (f"savew3d {folder}/saved.w3d\nrenderimage {folder} saved\n"
                       f"openw3d {folder}/saved.w3d\nframe 4\nrenderimage {folder} reopened\n")
    run_editor(binary, folder, script)
    original, zero, middle, top, full, half, end = [
        frame(folder, f"clip_{i:04}.png") for i in range(1, 8)]
    assert original == zero == end
    assert top == frame(folder, "saved_0004.png") == frame(folder, "reopened_0004.png")
    assert len({original, middle, full}) == 3
    assert max(abs(2 * v - src) for v, src in zip(half, original)) <= 1
    # The upper clip remains intact. Outside its bounds the adjustment is visible.
    assert top[:120] != original[:120]
    assert top[120:360] == bytes((51, 102, 153)) * 80
    with zipfile.ZipFile(folder / "saved.w3d") as archive:
        layer = json.loads(archive.read("scenes/ui.w3dui"))["children"][1]
        assert layer["videoModifiers"][0]["shader"] == shader.read_text(encoding="utf-8")

    script = f"openw3d {folder}/test.w3d\n"
    cached_frames = (1, 2, 3, 4, 5, 6)
    for i in cached_frames:
        script += f"frame {i}\nstripcache draw\n"
    # Revisit an animated frame without invalidating the rest of the cache.
    script += "frame 3\nstripcache draw\n"
    for i in cached_frames:
        script += f"stripcache has {i}\n"
    script += f"stripcache key adjust {8192 + 16} 4 50\n"
    for i in cached_frames:
        check = "missing" if 3 <= i <= 5 else "has"
        script += f"stripcache {check} {i}\n"
    script += "stripcache draw\nstripcache has 3\nstripcache has 2\n"
    run_editor(binary, folder, script)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-clip-") as temp:
        test(args.binary.resolve(), Path(temp))
