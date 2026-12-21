"""Prueba el material PSX en el editor y compara sus píxeles. Requiere FFmpeg."""

import argparse
from collections import Counter
from copy import deepcopy
import json
from pathlib import Path
import subprocess
import tempfile
import zipfile

from prueba_modificadores_clip import frame, run_editor


def test(binary, folder):
    run_editor(binary, folder, f"""window 900 900
scale 1
layoutdefault
add cube
matnew
propstab 2
tick
propclick Shader
menupick PSX
tick
propvalue 1 Snap
fail propclick Filtering
fail propclick Normal
propclick Snap
text 3
key Return
propvalue 3 Snap
undo
propvalue 1 Snap
redo
propvalue 3 Snap
matcolor 0.50196 0.25098 0.12549
matset flag 0 0
savew3d {folder}/base.w3d
""")
    with zipfile.ZipFile(folder / "base.w3d") as archive:
        entries = {name: archive.read(name) for name in archive.namelist()}
    base = json.loads(entries["project.json"])
    base["scene"]["objects"] = [base["scene"]["objects"][-1]]
    base["layout"] = "Layout {\n Viewport3D\n}"
    assert base["materials"][-1]["shaderModel"] == "psx"

    assert base["materials"][-1]["psxSnap"] == 3
    base["materials"][-1]["psxSnap"] = 1

    mask = folder / "mask.png"
    subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "color=black:size=2x2",
                    "-frames:v", "1", "-threads", "1", str(mask)], check=True)
    script = "window 320 240\nscale 1\n"
    variants = ("unlit", "coarse", "trans", "cutout", "lit", "spec")
    for name in variants:
        scene = deepcopy(base)
        mat = scene["materials"][-1]
        if name == "coarse":
            mat["psxSnap"] = 12
        if name == "trans":
            mat["diffuse"][3] = 0.5
        if name == "cutout":
            mat["maps"] = [dict(map="alpha", withTexture=True, texture="textures/mask.png")]
        if name in ("lit", "spec"):
            mat["flags"]["light"] = True
            mat["specular"] = ([1] if name == "spec" else [0]) * 3 + [1]
        with zipfile.ZipFile(folder / f"{name}.w3d", "w") as archive:
            for key, data in entries.items():
                archive.writestr(key, json.dumps(scene) if key == "project.json" else data)
            if name == "cutout":
                archive.write(mask, "textures/mask.png")
        script += f"""openw3d {folder}/{name}.w3d
textures
vpview material
view3d bar 0
view3d overlays 0
drawframe
buffershot {folder}/{name}.png
"""
    run_editor(binary, folder, script)
    images = {name: frame(folder, name + ".png") for name in variants}

    def sample(name, x, y):
        offset = 3 * (320 * y + x)
        return tuple(images[name][offset:offset + 3])

    block = Counter(sample("unlit", x, y) for x in range(158, 162) for y in range(118, 122))
    assert block == {(123, 57, 24): 8, (132, 66, 33): 8}, block
    background = sample("unlit", 40, 40)
    assert sample("cutout", 160, 120) == background
    for a, b, c in zip(sample("unlit", 160, 120), background, sample("trans", 160, 120)):
        assert abs((a + b) / 2 - c) <= 1
    assert images["coarse"] != images["unlit"]
    assert len({images["unlit"], images["lit"], images["spec"]}) == 3


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-psx-") as folder:
        test(args.binary.resolve(), Path(folder))
