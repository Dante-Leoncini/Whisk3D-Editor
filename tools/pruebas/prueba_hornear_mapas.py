"""Hornear desde la tarjeta, guardar y leer los mapas, con UV distintas y vertex color."""
import argparse
import io
import json
from pathlib import Path
import struct
import tempfile
import zipfile

from PIL import Image
from prueba_modificadores_clip import run_editor


def surface(path):
    data = bytearray()
    views, accessors, primitives = [], [], []

    def attr(values, dimensions):
        start = len(data)
        data.extend(struct.pack("<" + "f" * len(values), *values))
        views.append(dict(buffer=0, byteOffset=start, byteLength=len(data)-start))
        accessors.append(dict(bufferView=len(views)-1, componentType=5126,
                              count=len(values)//dimensions, type="VEC" + str(dimensions)))
        return len(accessors)-1

    for part in range(2):
        x = part * 0.5
        uv = [x, 0, x+0.5, 0, x, 1]
        flipped = [1-u if i % 2 == 0 else u for i, u in enumerate(uv)]
        attrs = dict(POSITION=attr([x,0,0, x+0.5,0,0, x,1,0], 3),
                     NORMAL=attr([0,0,1]*3, 3), TEXCOORD_0=attr(uv, 2),
                     TEXCOORD_1=attr(flipped, 2), COLOR_0=attr([0.5,0.75,1,1]*3, 4))
        primitives.append(dict(attributes=attrs, material=part))
    scene = dict(asset=dict(version="2.0"), scene=0, scenes=[dict(nodes=[0])],
                 nodes=[dict(name="Panel", mesh=0)], meshes=[dict(name="Panel", primitives=primitives)],
                 materials=[dict(name=name, extras=dict(w3d_vertexColor=True, w3d_roughness=0.4, w3d_metallic=metal), pbrMetallicRoughness=dict(baseColorFactor=color,
                                metallicFactor=metal, roughnessFactor=0.4))
                            for name, color, metal in [("Rojo",[1,0,0,1],0.2),("Verde",[0,1,0,1],0.8)]],
                 buffers=[dict(byteLength=len(data))], bufferViews=views, accessors=accessors)
    encoded = json.dumps(scene).encode()
    encoded += b' ' * (-len(encoded) % 4)
    path.write_bytes(struct.pack("<4sII", b'glTF', 2, 28+len(encoded)+len(data))
                     + struct.pack("<I4s", len(encoded), b'JSON') + encoded
                     + struct.pack("<I4s", len(data), b'BIN\x00') + data)


def panel_setup():
    return """propstab 2
propcard material 0
propcard parts 0
propcard bake 1
propcard baked 0
tick
propclick Indirect light
tick
propvalue 32 Samples
fail propclick Bounces
fail propclick Separate shadows
"""


def maps(channels):
    steps = ""
    for label, image in channels:
        steps += f"newtex {image} 32 32 blank alpha\n"
        steps += f"propclick Bake Lighting / {label}\ngridmenu thumbs more\nmenupick {image}.png\ntick\n"
        if label == "Color" and any(name == "Shadows" for name, _ in channels):
            steps += "propclick Separate shadows\ntick\n"
    return steps


def pixels(archive, name):
    return Image.open(io.BytesIO(archive.read("textures/" + name + ".png"))).convert("RGBA")


def test(binary, folder):
    fixture = Path(__file__).with_name("prueba_shadowmask.w3d").resolve()
    surface(folder / "panel.glb")
    wait = "wait 20\ntick\n" * 16
    setup = "window 1150 950\nscale 1\nlayoutdefault\n"
    run_editor(binary, folder, setup + f"openw3d {fixture}\nselname Piso\n" + panel_setup()
               + maps([("Color","finalcolor")]) + "propclick Bake\n" + wait
               + f"savew3d {folder}/baked.w3d\nundo\nsavew3d {folder}/undo.w3d\n"
               + f"redo\nsavew3d {folder}/redo.w3d\n")
    with zipfile.ZipFile(fixture) as z:
        original_names = {m["name"] for m in json.loads(z.read("project.json"))["materials"]}
    for name in ("baked", "redo", "undo"):
        with zipfile.ZipFile(folder / (name + ".w3d")) as z:
            project = json.loads(z.read("project.json"))
            assert {m["name"] for m in project["materials"]} == original_names
            materials = [m["bakedShader"] for m in project["materials"] if m.get("bakedShader", {}).get("texture") == "textures/finalcolor.png"]
            if name == "undo":
                assert not materials
                continue
            assert materials and all(not m["flags"]["light"] for m in materials)
            low, high = pixels(z, "finalcolor").getextrema()[0]
            assert low < 20 and high > 120, (low, high)

    run_editor(binary, folder, setup + f"openw3d {folder}/baked.w3d\nselobj Piso\npropstab 2\n"
               + "propcard parts 0\npropcard bake 0\npropcard material 0\npropcard baked 1\ntick\n"
               + "visible 0 Luz\nview3d shading 2\nview3d overlays 0\nview3d gizmo 0\nvporbit 0 0 0 12 -40 0\n"
               + f"scenepx photo {folder}/on.ppm\npropclick Use baked material\ntick\nscenepx photo {folder}/off.ppm\n"
               + f"savew3d {folder}/off.w3d\nundo\ntick\nsavew3d {folder}/restored.w3d\n"
               + f"openw3d {folder}/off.w3d\nselobj Piso\npropstab 2\npropcard material 0\npropcard baked 1\ntick\n"
               + f"propclick Use baked material\ntick\nsavew3d {folder}/enabled.w3d\n")
    for name, enabled in [("off", False), ("restored", True), ("enabled", True)]:
        with zipfile.ZipFile(folder / (name + ".w3d")) as z:
            mats = json.loads(z.read("project.json"))["materials"]
            baked, = [m for m in mats if "bakedShader" in m]
            assert baked.get("bakedEnabled", True) == enabled
            assert baked["flags"]["light"] and not baked["bakedShader"]["flags"]["light"]
    with Image.open(folder / "on.ppm") as on, Image.open(folder / "off.ppm") as off:
        assert sum(abs(a[0]-b[0]) > 30 for a,b in zip(on.getdata(), off.getdata())) > 100

    # El horneado conserva el material fuente al guardar. Al mover el obstáculo
    # y repetirlo en la misma textura, la sombra debe cambiar de lugar.
    run_editor(binary, folder, setup + f"openw3d {folder}/baked.w3d\nselobj Tabla\nobjmove -4 0 0\n"
               + "selobj Piso\npropstab 2\npropcard material 0\npropcard parts 0\npropcard bake 1\n"
               + "tick\npropclick Indirect light\ntick\npropclick Bake\n" + wait
               + f"savew3d {folder}/moved.w3d\n")
    with zipfile.ZipFile(folder / "baked.w3d") as original, zipfile.ZipFile(folder / "moved.w3d") as moved:
        before = json.loads(original.read("project.json"))["materials"]
        after = json.loads(moved.read("project.json"))["materials"]
        assert len(before) == len(after)
        assert [m["name"] for m in before] == [m["name"] for m in after]
        changes = [b[0] - a[0] for a, b in zip(pixels(original, "finalcolor").getdata(),
                                               pixels(moved, "finalcolor").getdata())]
        assert min(changes) < -60 and max(changes) > 60, (min(changes), max(changes))

    # Sin luz directa, la geometría estática cercana debe oscurecer el mapa de oclusión.
    with zipfile.ZipFile(fixture) as z:
        entries = {name: z.read(name) for name in z.namelist()}
    project = json.loads(entries["project.json"])
    for obj in project["scene"]["objects"]:
        if obj["name"] == "Tabla":
            obj["pos"][1] = 0.6
    entries["project.json"] = json.dumps(project)
    with zipfile.ZipFile(folder / "occluder.w3d", "w") as z:
        for name, data in entries.items():
            z.writestr(name, data)
    run_editor(binary, folder, setup + f"openw3d {folder}/occluder.w3d\nselname Piso\n"
               + panel_setup() + maps([("Ambient Occlusion", "occluded")]) + "propclick Bake\n"
               + wait + f"savew3d {folder}/ao.w3d\nopenw3d {folder}/ao.w3d\nsavew3d {folder}/ao-reopen.w3d\n")
    with zipfile.ZipFile(folder / "ao-reopen.w3d") as z:
        slots = [slot for m in json.loads(z.read("project.json"))["materials"]
                 for slot in m.get("bakedShader", {}).get("maps", [])]
        assert any(slot["map"]=="occlusion" and slot["texture"]=="textures/occluded.png" for slot in slots)
        values = [r for r,g,b,a in pixels(z, "occluded").getdata() if a==255 and r==g==b]
        assert min(values) < 210 and max(values) == 255

    # Elegir PSX en la tarjeta, desactivar la vista previa y repetir el horneado.
    # Los nombres, la asignación y la configuración manual deben sobrevivir.
    run_editor(binary, folder, setup + f"openw3d {folder}/off.w3d\nselobj Piso\npropstab 2\n"
               + "propcard parts 0\npropcard material 0\npropcard baked 1\ntick\n"
               + "propclick Baked material / Shader\nmenupick PSX\ntick\npropclick Baked material / Filtering\ntick\n"
               + f"savew3d {folder}/custom.w3d\npropcard baked 0\npropcard bake 1\ntick\n"
               + "propclick Bake\n" + wait + f"savew3d {folder}/again.w3d\n")
    def definitions(name):
        with zipfile.ZipFile(folder / (name+".w3d")) as z:
            return json.loads(z.read("project.json"))["materials"]
    assert definitions("again") == definitions("custom")
    custom, = [m for m in definitions("again") if "bakedShader" in m]
    assert not custom.get("bakedEnabled", True) and custom["bakedShader"].get("shaderModel") == "psx"
    assert custom.get("shaderModel") != "psx" and custom.get("texture") is None

    run_editor(binary, folder, setup + f"openw3d {folder}/again.w3d\nselobj Piso\npropstab 2\n"
               + "propcard parts 0\npropcard material 0\npropcard baked 1\ntick\n"
               + "propclick Baked material / Shader\nmenupick None\ntick\n"
               + f"savew3d {folder}/empty.w3d\npropcard baked 0\npropcard bake 1\ntick\n"
               + "propclick Bake Lighting / Color\nmenupick finalcolor.png\ntick\npropclick Bake\n"
               + wait + f"savew3d {folder}/automatic.w3d\n")
    assert not any("bakedShader" in m for m in definitions("empty"))
    automatic, = [m for m in definitions("automatic") if "bakedShader" in m]
    assert automatic["bakedShader"].get("shaderModel") == automatic.get("shaderModel")
    assert automatic.get("bakedEnabled", True)

    outputs = [("Color","albedo"),("Shadows","light"),("Metallic","metal"),
               ("Roughness","rough"),("Normal","normal"),("Emission","emission"),
               ("Ambient Occlusion","occlusion")]
    run_editor(binary, folder, setup + f"importgltf {folder}/panel.glb\nselobj Panel\n"
               + panel_setup() + maps(outputs)
               + "propuvclick Bake Lighting / Color\nmenupick UV2\ntick\npropclick Bake\n"
               + wait + f"savew3d {folder}/split.w3d\n")
    with zipfile.ZipFile(folder / "split.w3d") as z:
        project = json.loads(z.read("project.json"))
        mats = [m["bakedShader"] for m in project["materials"] if m.get("bakedShader", {}).get("texture") == "textures/albedo.png"]
        assert len(mats) == 2
        for m in mats:
            assert m["flags"]["light"] and not m["flags"]["vertexColor"]
            assert any(slot["map"] == "base" and slot["uv"] == 1 for slot in m["maps"])
            assert any(layer.get("baked") and layer.get("shadowmask") and layer.get("uv",0) == 0 for layer in m["layers"])
        for m in mats:
            assert any(slot["map"]=="occlusion" and slot["texture"]=="textures/occlusion.png" for slot in m["maps"])
        assert (255,255,255,255) in pixels(z,"occlusion").getdata()
        colors = set(pixels(z,"albedo").getdata())
        assert (128,0,0,255) in colors or (127,0,0,255) in colors, colors
        assert any(r==0 and 190<=g<=192 and b==0 for r,g,b,a in colors), colors
        metal = set(pixels(z,"metal").getdata())
        assert (51,51,51,255) in metal and (204,204,204,255) in metal, metal
        assert (102,102,102,255) in pixels(z,"rough").getdata()
        assert (128,128,255,255) in pixels(z,"normal").getdata()
        assert (0,0,0,255) in pixels(z,"emission").getdata()

    # Con cualquiera de los tres shaders, las texturas y sus UV se editan en
    # el material horneado. Cambiar la textura de sombra conserva su codificación.
    for model in ("Fast", "Special (PBR)", "PSX"):
        script = setup + f"openw3d {folder}/split.w3d\nselobj Panel\npropstab 2\n"
        script += "propcard parts 0\npropcard material 0\npropcard bake 0\npropcard baked 1\ntick\n"
        script += f"propclick Baked material / Shader\nmenupick {model}\ntick\n"
        for label in ("Roughness Map", "Metallic Map", "Normal", "Alpha", "Emission", "Transmission Map", "IOR Map", "Shadows", "Ambient Occlusion"):
            script += f"propclick Baked material / {label}\nmenupick rough.png\ntick\n"
            script += f"propuvclick Baked material / {label}\nmenupick UV2\ntick\n"
        run_editor(binary, folder, script + f"savew3d {folder}/map-edit.w3d\n")
        edited, = [m for m in definitions("map-edit") if any(slot.get("map")=="ior" for slot in m.get("bakedShader",{}).get("maps",[]))]
        original, = [m for m in definitions("split") if m["name"] == edited["name"]]
        assert {k:v for k,v in edited.items() if k!="bakedShader"} == {k:v for k,v in original.items() if k!="bakedShader"}
        shader = edited["bakedShader"]
        for key in ("roughness","metallic","alpha","emission","transmission","ior","occlusion"):
            assert any(slot["map"]==key and slot["texture"]=="textures/rough.png" and slot["uv"]==1
                       and slot["withTexture"] for slot in shader["maps"]), (model,key)
        assert any(layer.get("shadowmask") and layer["texture"]=="textures/rough.png" and layer["uv"]==1 for layer in shader["layers"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-bake-") as folder:
        test(args.binary.resolve(), Path(folder))
