"""Regresión con las dos exportaciones de Krastor de Blockbench. Usa copias temporales."""
import argparse
import base64
from collections import Counter
import json
from pathlib import Path
import shutil
import struct
import tempfile
import zipfile

from prueba_modificadores_clip import run_editor


def unpack(path):
    data = path.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20+size]), data[28+size:]


def checks(owner, model):
    commands = []
    for anim in model["animations"]:
        modes = Counter(anim["samplers"][c["sampler"]].get("interpolation", "LINEAR")
                        for c in anim["channels"])
        commands.append(f'clipchannels {owner} {anim["name"]} {3*modes["LINEAR"]} {3*modes["STEP"]}')
    return "\n".join(commands) + "\n"


def project_contents(path):
    with zipfile.ZipFile(path) as archive:
        return (json.loads(archive.read("project.json")),
                {n: archive.read(n) for n in archive.namelist() if n != "project.json"})


def check_import_history(binary, work, command, library=False):
    before, undone, restored, undone_again, restored_again = [
        work / (name + ".w3d") for name in ("before", "undone", "restored", "undone2", "restored2")
    ]
    run_editor(binary, work, f"""window 1100 780
layoutdefault
add cube
{"outview prefabs" if library else ""}
savew3d {before}
{command}
mod ctrl
key z
mod
savew3d {undone}
fail import {work}/missing.glb
mod ctrl
key y
mod
loadtex
savew3d {restored}
undo
savew3d {undone_again}
redo
loadtex
savew3d {restored_again}
""")
    original = project_contents(before)
    assert project_contents(undone) == original
    assert project_contents(undone_again) == original
    imported = project_contents(restored)
    assert imported != original
    assert project_contents(restored_again) == imported


def test(binary, groups, bones, work):
    source = work / "source"
    source.mkdir()
    shutil.copyfile(groups, source / "groups.glb")
    shutil.copyfile(bones, source / "rig.glb")
    model, blob = unpack(source / "groups.glb")
    rig, _ = unpack(source / "rig.glb")
    images = []
    for image in model["images"]:
        view = model["bufferViews"][image["bufferView"]]
        start = view.get("byteOffset", 0)
        images.append(blob[start:start+view["byteLength"]])

    check_import_history(binary, work, f"import {source}/groups.glb")
    check_import_history(binary, work, f"releasefile {source}/rig.glb 1")
    check_import_history(binary, work, f"releasefile {source}/groups.glb 9", library=True)

    scene = work / "scene.w3d"
    run_editor(binary, work, f"""layoutdefault
releasefile {source}/groups.glb 1
loadtex
selname Krastor
savew3d {scene}
openw3d {scene}
selname Krastor
""")
    with zipfile.ZipFile(scene) as z:
        project = json.loads(z.read("project.json"))
        clips = {a["name"]: a for a in project["animations"]["scenes"]}
        for anim in model["animations"]:
            clip = clips[anim["name"]]
            assert clip["fps"] == 60
            expected = Counter(anim["samplers"][c["sampler"]].get("interpolation", "LINEAR")
                               for c in anim["channels"])
            actual = Counter(curve["k"][0][2] for obj in clip["objects"] for curve in obj["curves"])
            assert actual == {mode: count*3 for mode, count in [(0,expected["STEP"]), (1,expected["LINEAR"])] if count}
        assert set(images) == {z.read(n) for n in z.namelist() if n.startswith("textures/")}

    library = work / "prefab.w3d"
    run_editor(binary, work, f"""layoutdefault
outview prefabs
releasefile {source}/groups.glb 9
rootopen groups prefab
{checks("groups", model)}rootopen Scene
prefabinstantiate groups 0 0 0 name groups
savew3d {library}
openw3d {library}
rootopen groups prefab
{checks("groups", model)}rootopen Scene
prefabhier groups . Attack-double loop 0
hiertick 0.03333333 1
prefabworld groups Krastor y greater 0.24
prefabworld groups Krastor y less 0.26
""")
    skeleton = work / "armature.w3d"
    run_editor(binary, work, f"""importgltf {source}/rig.glb
loadtex
{checks("Krastor", rig)}savew3d {skeleton}
openw3d {skeleton}
{checks("Krastor", rig)}""")

    # The same GLB as a text glTF with an external image, a data URI and a packed PBR map.
    model["buffers"][0]["uri"] = "group.bin"
    (source / "group.bin").write_bytes(blob)
    (source / "color.png").write_bytes(images[0])
    for i, image in enumerate(model["images"]):
        del image["bufferView"]
        image["uri"] = "color.png" if i == 0 else "data:image/png;base64," + base64.b64encode(images[i]).decode()
    model["materials"][0]["pbrMetallicRoughness"]["metallicRoughnessTexture"] = {"index": 0}
    gltf = source / "external.gltf"
    gltf.write_text(json.dumps(model))
    original = {p.name:p.read_bytes() for p in source.iterdir()}
    assert set(original) == {"groups.glb", "rig.glb", "group.bin", "color.png", "external.gltf"}
    packed = work / "packed.w3d"
    run_editor(binary, work, f"importgltf {gltf}\nloadtex\nsavew3d {packed}\n")
    assert original == {p.name:p.read_bytes() for p in source.iterdir()}
    source.rename(work / "originals-offline")
    with zipfile.ZipFile(packed) as z:
        material = next(m for m in json.loads(z.read("project.json"))["materials"] if m.get("maps"))
        for slot in material["maps"]:
            if "texture" in slot:
                assert slot["texture"].startswith("textures/") and slot["texture"] in z.namelist()
        assert set(images) <= {z.read(n) for n in z.namelist() if n.startswith("textures/")}
    run_editor(binary, work, f"openw3d {packed}\nloadtex\nselname Krastor\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    for argument in ("binary", "sin_armature", "con_armature"):
        parser.add_argument(argument, type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-krastor-") as temp:
        test(args.binary.resolve(), args.sin_armature, args.con_armature, Path(temp))
