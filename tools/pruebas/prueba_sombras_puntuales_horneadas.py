"""Baked static point lights and live moving casters on the same receiver."""
import argparse
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import zipfile

from PIL import Image, ImageChops, ImageFilter, ImageStat


def fixture(output, static, visible, bake_caster=False, strength=1.0):
    with zipfile.ZipFile(Path(__file__).with_name("prueba_shadowmask.w3d")) as src, zipfile.ZipFile(output, "w") as dst:
        for entry in src.infolist():
            data = src.read(entry)
            if entry.filename == "project.json":
                scene = json.loads(data)
                def setup(obj):
                    if obj.get("name") == "Luz":
                        obj.update(directional=False, static=static, visible=visible, shadowStrength=strength)
                    if obj.get("name") == "Movil":
                        obj["static"] = bake_caster
                    if obj.get("name") in ("Movil", "Tabla"):
                        obj["receivesShadow"] = False
                    for child in obj.get("children", []):
                        setup(child)
                for obj in scene["scene"]["objects"]:
                    setup(obj)
                data = json.dumps(scene, ensure_ascii=False).encode()
            dst.writestr(entry, data)


def test(binary, root, backend):
    script = []
    for name, static, visible in [("fixed", True, True), ("dynamic", False, True), ("off", True, False)]:
        fixture(root/(name+".w3d"), static, visible)
        script += [f"openw3d {root}/{name}.w3d", "selname Piso", "bakelightnamed Test 64 64 8 0 0",
                   f"savew3d {root}/{name}-baked.w3d"]
    script += [f"openw3d {root}/fixed-baked.w3d", "layoutdefault", "deselectall", "view3d shading 2",
               "view3d gizmo 0", "view3d overlays 0", "vporbit 0 0 0 12 -55 0", "shadows on"]
    for pos in (0, 3):
        script += ["selname Luz", f"objpos {pos} 4 0"]
        for name, fixed, moving in [("static",1,0), ("moving",0,1), ("off",0,0)]:
            script += ["selname Tabla", f"objshadow projects {fixed}", "selname Movil",
                       f"objshadow projects {moving}", "deselectall", "tick",
                       f"scenepx photo {root}/{pos}-{name}.ppm"]
    script_path = root/"run.w3s"
    script_path.write_text("\n".join(script)+"\n")
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", W3D_WINDOW_HIDDEN="1",
               SDL_VIDEODRIVER="x11" if backend=="vulkan" else "offscreen",
               XDG_CONFIG_HOME=str(root), XDG_DATA_HOME=str(root))
    subprocess.run([binary,"--backend",backend,"--script",script_path], cwd=root, env=env, timeout=120, check=True)

    def lightmap(name):
        with zipfile.ZipFile(root/(name+"-baked.w3d")) as saved:
            return Image.open(io.BytesIO(saved.read("textures/test.png"))).convert("RGBA")
    with zipfile.ZipFile(root/"fixed-baked.w3d") as saved:
        materials = json.loads(saved.read("project.json"))["materials"]
        layer = next(layer for m in materials for layer in m.get("bakedShader", {}).get("layers", [])
                     if layer.get("texture") == "textures/test.png")
        assert layer.get("localDirectLights") == 1 and not layer.get("sunMask")
    low, high = lightmap("fixed").getchannel("A").getextrema()
    assert low < high
    assert lightmap("dynamic").tobytes() == lightmap("off").tobytes()
    assert lightmap("fixed").tobytes() != lightmap("off").tobytes()

    masks = []
    for pos in (0, 3):
        def capture(name):
            return Image.open(root/f"{pos}-{name}.ppm").convert("RGB")
        baseline = capture("off")
        assert ImageChops.difference(baseline,capture("static")).getbbox() is None
        mask = ImageChops.subtract(baseline,capture("moving")).convert("L")
        assert mask.getextrema()[1] > 25
        masks.append(mask)
    assert ImageChops.difference(*masks).getextrema()[1] > 25

    # Compare one caster in the lightmap and in the live atlas at the same position.
    # Disable indirect illumination: changing a caster to static also lets it bounce light.
    view = ["window 800 640", "scale 1", "layoutdefault", "view3d shading 2", "view3d gizmo 0",
            "view3d overlays 0", "vporbit 0 0 0 12 -55 0", "deselectall", "shadows on", "tick"]
    def run(commands):
        script_path.write_text("\n".join(commands)+"\n")
        subprocess.run([binary, "--backend", backend, "--script", script_path], cwd=root,
                       env=env, timeout=120, check=True)

    def scene_pixels(name):
        with Image.open(root/(name+".ppm")) as image:
            # Exclude the editor toolbar and its transient save notification.
            return image.crop((24, 45, image.width-24, image.height-24)).convert("RGB")

    for name, stored in [("live", False), ("stored", True)]:
        fixture(root/"source.w3d", True, True, bake_caster=stored, strength=0.45)
        run(["window 1150 950", "scale 1", "layoutdefault", f"openw3d {root}/source.w3d", "selname Piso",
             "propstab 2", "propcard material 0", "propcard parts 0", "propcard baked 0", "propcard bake 1",
             "tick", "propclick Indirect light", "tick", "bakelightnamed Mixed 256 256 32 0 0"] + view +
            [f"scenepx photo {root}/preview.ppm", f"savew3d {root}/saved.w3d"])
        run([f"openw3d {root}/saved.w3d"] + view + [f"scenepx photo {root}/{name}.ppm",
             "selname Movil", "objshadow projects 0", "deselectall", "tick", f"scenepx photo {root}/{name}-off.ppm"])
        assert not ImageChops.difference(scene_pixels("preview"), scene_pixels(name)).getbbox()

    live, stored = scene_pixels("live"), scene_pixels("stored")
    reference = scene_pixels("live-off")
    # In the interior of the moving shadow both methods must remove the same light.
    mask = ImageChops.subtract(reference, live).convert("L").point(lambda x: 255 if x > 20 else 0)
    mask = mask.filter(ImageFilter.MinFilter(9))
    assert mask.getbbox() and max(ImageStat.Stat(ImageChops.difference(live, stored), mask).mean) < 5


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    parser.add_argument("--backend", choices=["es2","vulkan"], default="es2")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-mixed-") as folder:
        test(args.binary.resolve(),Path(folder),args.backend)
