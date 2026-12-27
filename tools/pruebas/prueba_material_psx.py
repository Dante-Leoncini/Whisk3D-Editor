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
propclick Lighting
menupick Per pixel
tick
propbutton Lighting | Per pixel
propclick Lighting
menupick Unlit
tick
undo
tick
propbutton Lighting | Per pixel
propclick Project color
tick
propclick Projection
menupick Equirectangular
tick
propbutton Projection | Equirectangular
savew3d {folder}/projection.w3d
propclick Project color
tick
fail propclick Projection
propclick Lighting
menupick Per vertex
tick
fail propclick Snap
fail propclick Filtering
propclick Material / Normal
key Escape
propstab 0
tick
propclick PSX snap
text 3
key Return
propvalue 3 PSX snap
undo
propvalue 0.25 PSX snap
redo
propvalue 3 PSX snap
propclick Dithering
propvalue 0 Dithering
propclick Adaptive texture correction
propvalue 0 Adaptive texture correction
undo
propvalue 1 Adaptive texture correction
redo
propvalue 0 Adaptive texture correction
propclick Affine textures
tick
propvalue 0 Affine textures
fail propclick Adaptive texture correction
undo
tick
propvalue 0 Adaptive texture correction
redo
tick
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

    with zipfile.ZipFile(folder / "projection.w3d") as archive:
        projected = json.loads(archive.read("project.json"))["materials"][-1]
    assert projected["flags"]["reflection"] and projected["reflectionMode"] == 2
    assert projected["flags"]["light"] and projected["perPixelLight"]

    assert base["render"]["psxSnap"] == 3
    assert base["render"]["psxDithering"] is False
    assert base["render"]["psxTextureCorrection"] is False
    assert base["render"]["psxAffineTextures"] is False
    base["render"]["psxAffineTextures"] = True
    base["render"]["psxDithering"] = True
    base["render"]["psxTextureCorrection"] = True
    base["render"]["psxSnap"] = 1

    mask = folder / "mask.png"
    subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "color=black:size=2x2",
                    "-frames:v", "1", "-threads", "1", str(mask)], check=True)
    # A directional gradient makes a wrong projection axis or identical modes visible.
    size = 64
    gradient = b"P6\n64 64\n255\n" + bytes(c for y in range(size) for x in range(size)
                                           for c in (4*x,4*y,255 if (x//8+y//8)%2 else 0))
    png = subprocess.check_output(["ffmpeg", "-loglevel", "error", "-i", "-", "-f", "image2pipe",
                                   "-c:v", "png", "-threads", "1", "-"], input=gradient)
    script = "window 320 240\nscale 1\n"
    variants = ("unlit", "nodither", "coarse", "trans", "cutout", "lit", "spec", "uv", "sphere", "panorama", "affine")
    for name in variants:
        scene = deepcopy(base)
        mat = scene["materials"][-1]
        if name == "nodither":
            scene["render"]["psxDithering"] = False
        if name == "coarse":
            scene["render"]["psxSnap"] = 12
        if name == "trans":
            mat["diffuse"][3] = 0.5
        if name == "cutout":
            mat["maps"] = [dict(map="alpha", withTexture=True, texture="textures/mask.png")]
        if name in ("lit", "spec"):
            mat["flags"]["light"] = True
            mat["specular"] = ([1] if name == "spec" else [0]) * 3 + [1]
        projection = name in ("uv", "sphere", "panorama", "affine")
        if projection:
            mat["flags"].update(reflection=name != "uv", texture=True)
            mat["texture"] = "textures/chart.png"
            mat["reflectionMode"] = 1 if name == "sphere" else 2
            scene["render"].update(psxDithering=False, psxAffineTextures=name == "affine", psxTextureCorrection=False)
        with zipfile.ZipFile(folder / f"{name}.w3d", "w") as archive:
            for key, data in entries.items():
                archive.writestr(key, json.dumps(scene) if key == "project.json" else data)
            if projection:
                archive.writestr("textures/chart.png", png)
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
    flat = {sample("nodither", x, y) for x in range(158, 162) for y in range(118, 122)}
    assert flat == {(132, 66, 33)}, flat
    background = sample("unlit", 40, 40)
    assert sample("cutout", 160, 120) == background
    for a, b, c in zip(sample("unlit", 160, 120), background, sample("trans", 160, 120)):
        assert abs((a + b) / 2 - c) <= 1
    def center_region(name):
        return b"".join(images[name][3*(320*y+112):3*(320*y+208)] for y in range(72,168))
    assert len({center_region(n) for n in ("uv", "sphere", "panorama", "affine")}) == 4
    assert images["coarse"] != images["unlit"]
    assert len({images["unlit"], images["lit"], images["spec"]}) == 3


def test_point_on_plane(binary, folder):
    # The four corners miss the point light. Only per-pixel lighting can brighten the interior.
    run_editor(binary, folder, """window 1200 900
scale 1
layoutdefault
add plane
objname Plano
objscale 6 1 6
matnew
addlight
objpos 0 1 0
vpview rendered
vporbit 0 0 0 20 -90 0
view3d overlays 0
selname Plano
propstab 2
tick
propclick Shader
menupick PSX
tick
propclick Lighting
menupick Per vertex
tick
fail scenepx 1.5 0 1.5 lighterthan 4.5 0 4.5 120
propclick Lighting
menupick Per pixel
tick
scenepx 1.5 0 1.5 lighterthan 4.5 0 4.5 120
propclick Lighting
menupick Unlit
tick
scenepx 1.5 0 1.5 sameas 4.5 0 4.5 8
""")


def test_lighting(binary, folder):
    fixture = Path(__file__).with_name("prueba_shadowmask.w3d")
    with zipfile.ZipFile(fixture) as archive:
        entries = {name: archive.read(name) for name in archive.namelist()}
    base = json.loads(entries["project.json"])
    base["render"].update(psxDithering=False, psxSnap=0, shadowIntensity=1)
    base["layout"] = "Layout {\n Viewport3D\n}"
    for mat in base["materials"]:
        mat["shaderModel"] = "psx"

    def project(name, scene, textures=None):
        with zipfile.ZipFile(folder / name, "w") as archive:
            for path, data in dict(entries, **(textures or {})).items():
                archive.writestr(path, json.dumps(scene) if path == "project.json" else data)

    project("bake.w3d", base)
    point = deepcopy(base)
    lamp = next(child for o in point["scene"]["objects"] for child in o.get("children", []) if child["type"] == "light")
    lamp.update(directional=False, pos=[4, 3, 0], rot=[0, 0, 0])
    project("point.w3d", point)
    pixel_point = deepcopy(point)
    for mat in pixel_point["materials"]:
        mat["perPixelLight"] = True
    project("point-pixel.w3d", pixel_point)
    view = """vpview rendered
view3d bar 0
view3d gizmo 0
view3d overlays 0
vporbit 0 0 0 12 -40 0
deselectall
"""
    def shot(name):
        return f"drawframe\nbuffershot {folder}/{name}.png\n"

    script = f"window 420 320\nopenw3d {folder}/point.w3d\n" + view
    script += "scenepx 1 0 0.2 darkerthan 1 0 2 25\n" + shot("pointOn")
    script += "visible 0 Tabla\n" + shot("pointOff") + "visible 1 Tabla\n" + shot("pointAgain")
    # Move through the same shadow in world space and measure its edge at close range.
    script += "vporbit 1 0 0.5 4 -40 0\nshadows res 256\n" + shot("pointLow")
    script += "shadows res 4096\n" + shot("pointHigh")
    script += "scenepx 1 0 0.2 darkerthan 1 0 2 25\nvporbit 1 0 0.5 4 -40 55\n"
    script += "scenepx 1 0 0.2 darkerthan 1 0 2 25\n"
    # A GPU receiver must track occluder edits without requiring a camera change.
    script += f"openw3d {folder}/point-pixel.w3d\n" + view
    script += "scenepx 1 0 0.2 darkerthan 1 0 2 25\n" + shot("pixelOn")
    script += "visible 0 Tabla\n" + shot("pixelOff") + "visible 1 Tabla\n" + shot("pixelAgain")
    script += "selname Movil\nobjpos 0.4 1 0.6\ndeselectall\n" + shot("pixelMoved")
    script += "selname Movil\nobjpos -2 1 0\ndeselectall\n" + shot("pixelRestored")
    script += "vporbit 1 0 0.5 4 -40 55\nscenepx 1 0 0.2 darkerthan 1 0 2 25\n"
    script += f"openw3d {folder}/bake.w3d\n" + view
    script += "rtgpu 0\nrtdenoiser 0\nbackground color 0 0 0\nselname Piso\nbakelightnamed LuzPSX 128 128 4 0\n"
    script += "visible 0 Luz\ndeselectall\n" + shot("bakedOn")
    script += f"savew3d {folder}/baked.w3d\nmatlayer Material baked 0 off\n" + shot("bakedOff")
    script += f"openw3d {folder}/baked.w3d\nloadtex\n" + view + shot("bakedAgain")

    # The lightmap filters across texel centers. Its gradient must survive the PSX material.
    ramp = b"P6\n16 2\n255\n" + bytes(k * 17 for k in range(16) for _ in range(3)) * 2
    texture = subprocess.check_output(["ffmpeg", "-loglevel", "error", "-i", "-", "-f", "image2pipe",
                                       "-c:v", "png", "-threads", "1", "-"], input=ramp)
    flat = deepcopy(base)
    floor = next(m for m in flat["materials"] if m["name"] == "Material")
    floor["diffuse"] = [1, 1, 1, 1]
    floor["flags"].update(light=False, repeat=False)
    floor["layers"] = [dict(texture="textures/ramp.png", mix=1, on=True, baked=True)]
    project("ramp.w3d", flat, {"textures/ramp.png": texture})
    script += f"openw3d {folder}/ramp.w3d\nloadtex\n" + view
    script += "visible 0 Tabla\nvisible 0 Movil\n" + shot("ramp")
    # Track one shadowed floor texel as the far edge moves across it.
    script += f"openw3d {folder}/bake.w3d\n" + view + "shadows on\nshadows border 3\nshadows color 0 0 0\n"
    for distance, value in [(20,8), (14,33), (13,107), (11,156)]:
        script += f"shadows dist {distance}\nscenepx 1.2 0 0.2 es {value} {value} {value} 16\n"
    script += f"window 1000 800\nopenw3d {folder}/point-pixel.w3d\n" + view
    script += "vporbit 1 0 0.5 2 -65 17\nshadows res 1024\n" + shot("pointDetail")
    run_editor(binary, folder, script)
    def pixels(name):
        return frame(folder, name + ".png")
    on, off, again = (pixels(name) for name in ("pointOn", "pointOff", "pointAgain"))
    assert on == again and on != off
    initial = pixels("pixelOn")
    assert pixels("pixelAgain") == initial != pixels("pixelOff")
    assert pixels("pixelRestored") == initial != pixels("pixelMoved")
    # Locate the straight edge of the board's shadow in a close-up. Magnified
    # cube texels leave long steps on either side of the fitted line.
    detail = pixels("pointDetail")
    xs = range(165, 815)
    ys = [next(y for y in range(320, 710) if detail[3*(1000*y+x)] > 55) for x in xs]
    xm, ym = sum(xs)/len(xs), sum(ys)/len(ys)
    slope = sum((x-xm)*(y-ym) for x,y in zip(xs,ys)) / sum((x-xm)**2 for x in xs)
    deviations = sorted(abs(y-ym-slope*(x-xm)) for x,y in zip(xs,ys))
    assert 0.25 < slope < 0.35 and deviations[int(0.95*len(ys))] < 1.4, (slope,deviations[int(0.95*len(ys))])
    # This column crosses the edge on the floor, from the occluded point to the lit one.
    def transition_pixels(name):
        rgb = pixels(name)
        return sum(26 < rgb[3 * (420*y + 210)] < 125 for y in range(142, 291))
    assert transition_pixels("pointHigh") < transition_pixels("pointLow")
    baked, dark, reopened = (pixels(name) for name in ("bakedOn", "bakedOff", "bakedAgain"))
    center = 3 * (160 * 420 + 210)
    assert baked[center] > dark[center] + 80
    assert abs(baked[center] - reopened[center]) <= 1
    image = pixels("ramp")
    row = image[3 * 420 * 180:3 * 420 * 181:3]
    assert len(set(row)) > 80, len(set(row))


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-psx-") as folder:
        test(args.binary.resolve(), Path(folder))
        test_point_on_plane(args.binary.resolve(), Path(folder))
        test_lighting(args.binary.resolve(), Path(folder))
