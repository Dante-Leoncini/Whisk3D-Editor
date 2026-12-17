"""Prueba el movimiento de strips con teclado, mouse y dedo sin abrir ventanas."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import tempfile
import zipfile

from prueba_modificadores_clip import run_editor


def create_project(binary, folder):
    subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "color=red:s=160x90",
                    "-frames:v", "1", "-threads", "1", folder / "clip.png"], check=True)
    run_editor(binary, folder, f"""window 1280 900
scale 2
layoutdefault
divisionof 5 0.65
mouse down 74 607
mouse up 74 607
menupick Video Editing
releasefile {folder}/clip.png 5 -245 -75
savew3d {folder}/base.w3d
""")
    with zipfile.ZipFile(folder / "base.w3d") as archive:
        files = {name: archive.read(name) for name in archive.namelist()}
    ui = json.loads(files["scenes/ui.w3dui"])
    clip, = ui["children"]
    clip["name"] = "clip"
    clip["strip"].update(start=0, end=38, channel=4)
    # Las imagenes no admiten solapamiento. El canal 5 debe saltarse al subir.
    ui["children"].append(dict(clip, name="guide", strip=dict(clip["strip"], start=11, end=49, channel=5)))
    files["scenes/ui.w3dui"] = json.dumps(ui)
    with zipfile.ZipFile(folder / "clips.w3d", "w") as archive:
        for name, data in files.items():
            archive.writestr(name, data)


def test_playhead(binary, folder):
    with zipfile.ZipFile(folder / "clips.w3d") as archive:
        files = {name: archive.read(name) for name in archive.namelist()}
    project = json.loads(files["project.json"])
    ui = json.loads(files["scenes/ui.w3dui"])
    clip, guide = ui["children"]
    clip["strip"]["animationOffset"] = 10
    ui["children"].append({k: v for k, v in dict(clip, name="unstripped").items() if k != "strip"})

    def track(name, frames):
        keys = [[frame, 0, 2, 5, 0, 0, 0, 0] for frame in frames]
        return dict(object=name, scene=ui["name"], curves=[dict(p=0, c=0, k=keys)])

    tracks = [track("clip", [5, 18, 28]), track("guide", [22, 42]), track("unstripped", [20])]
    project["animations"] = dict(active=0, scenes=[dict(name="Scene", start=1, end=50, fps=24, objects=tracks)])
    files["project.json"] = json.dumps(project)
    files["scenes/ui.w3dui"] = json.dumps(ui)
    fixture = folder / "clip-keys.w3d"
    with zipfile.ZipFile(fixture, "w") as archive:
        for name, data in files.items():
            archive.writestr(name, data)

    run_editor(binary, folder, f"""window 1280 900
scale 2
openw3d {fixture}
frame 19
keyreal timeline Up
tl expectframe 15
keyreal timeline Up
tl expectframe 15
keyreal timeline Left
tl expectframe 14
keyreal timeline Right
tl expectframe 15
keyreal timeline Down
tl expectframe 22
keyreal timeline Down
tl expectframe 28
keyreal timeline Down
tl expectframe 42
keyreal timeline Down
tl expectframe 42
keyreal timeline Up
tl expectframe 28
tl view 0 65
frame 31
mouse down 304 642
tl expectframe 10
key Left_Ctrl down
tl expectframe 11
mouse move 494 642
tl expectframe 28
key Left_Ctrl up
tl expectframe 27
key Left_Ctrl down
mouse move 565 642
tl expectframe 33
mouse move 606 642
tl expectframe 38
mouse up 606 642
key Left_Ctrl up
tl expectframe 38
key Left_Ctrl down
mouse down 619 690
mouse move 492 690
tl expectframe 28
key Left_Ctrl up
tl expectframe 27
mouse up 492 690
tl dope
tl view 0 65
frame 31
mouse down 274 642
tl expectframe 19
key Left_Ctrl down
tl expectframe 20
mouse up 274 642
key Left_Ctrl up
tl expectframe 20
""")


def test_audio_scrubbing(binary, folder):
    with zipfile.ZipFile(folder / "clips.w3d") as archive:
        files = {name: archive.read(name) for name in archive.namelist()}
    project = json.loads(files["project.json"])
    project["session"].pop("audioScrubbing", None)
    files["project.json"] = json.dumps(project)
    with zipfile.ZipFile(folder / "legacy.w3d", "w") as archive:
        for name, data in files.items():
            archive.writestr(name, data)

    toggle = """mouse down 74 607
mouse up 74 607
menupick Audio scrubbing
key Escape"""
    run_editor(binary, folder, f"""window 1280 900
scale 2
openw3d {folder}/legacy.w3d
changes n 0
{toggle}
changes n 1
savew3d {folder}/scrub-on.w3d
""")
    run_editor(binary, folder, f"""window 1280 900
scale 2
openw3d {folder}/scrub-on.w3d
changes n 0
savew3d {folder}/scrub-reopened.w3d
{toggle}
savew3d {folder}/scrub-off.w3d
openw3d {folder}/scrub-on.w3d
openw3d {folder}/legacy.w3d
savew3d {folder}/scrub-legacy.w3d
openw3d {folder}/scrub-on.w3d
openw3d {folder}/scrub-off.w3d
savew3d {folder}/scrub-off-reopened.w3d
""")
    for name, enabled in (
        ("scrub-on", True), ("scrub-reopened", True), ("scrub-off", False),
        ("scrub-legacy", False), ("scrub-off-reopened", False),
    ):
        with zipfile.ZipFile(folder / f"{name}.w3d") as archive:
            session = json.loads(archive.read("project.json"))["session"]
            assert session["audioScrubbing"] is enabled, (name, session)


def test(binary, folder):
    create_project(binary, folder)
    start = f"""openw3d {folder}/clips.w3d
selobj clip
mouse move 280 803"""
    run_editor(binary, folder, f"""window 1280 900
scale 2
{start}
key g
key y
key Up
savew3d {folder}/skip.w3d
key Up
key Up
key Return
savew3d {folder}/arrows.w3d
{start}
key g
key y
mouse move 420 670
key Return
savew3d {folder}/axis.w3d
{start}
finger down 280 803
wait 200
finger move 420 803
finger up 420 803
finger down 204 878
finger up 204 878
savew3d {folder}/on.w3d
finger down 204 878
finger up 204 878
savew3d {folder}/off.w3d
finger down 420 803
finger move 420 614
finger up 420 614
finger down 28 878
finger up 28 878
savew3d {folder}/touch.w3d
undo
savew3d {folder}/undo.w3d
{start}
finger down 314 692
finger move 215 804
finger up 215 804
savew3d {folder}/pan.w3d
""")

    def check(name, channel, start_frame, snap=False):
        with zipfile.ZipFile(folder / f"{name}.w3d") as archive:
            layout = json.loads(archive.read("project.json"))["layout"]
            items = json.loads(archive.read("scenes/ui.w3dui"))["children"]
        strip = next(item["strip"] for item in items if item["name"] == "clip")
        assert (strip["channel"], strip["start"], strip["end"]) == (channel, start_frame, start_frame + 38), (name, strip)
        assert ("stripSnap: 1" in layout) == snap, (name, layout)
        return layout

    check("on", 4, 11, True)
    check("off", 4, 10)
    check("touch", 7, 10)
    check("undo", 4, 0)
    check("skip", 6, 0)
    check("arrows", 8, 0)
    check("axis", 6, 0)
    layout = check("pan", 4, 0)
    assert float(re.search(r"frameLeft: (\S+)", layout).group(1)) > 0, layout
    test_playhead(binary, folder)
    test_audio_scrubbing(binary, folder)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-strips-") as temp:
        test(args.binary.resolve(), Path(temp))
