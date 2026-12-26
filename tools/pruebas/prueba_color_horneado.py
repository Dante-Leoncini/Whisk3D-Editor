"""Round trip corner and vertex baking, including two objects sharing one material."""
import argparse
import copy
import json
import os
from pathlib import Path
import struct
import tempfile
import zipfile
from unittest.mock import patch

from PIL import Image, ImageChops
from prueba_hornear_mapas import maps, pixels, surface
from prueba_modificadores_clip import run_editor


def project(path):
    with zipfile.ZipFile(path) as archive:
        return json.loads(archive.read("project.json"))


def rewrite(source, target, change):
    with zipfile.ZipFile(source) as src, zipfile.ZipFile(target, "w") as dst:
        for entry in src.infolist():
            data = src.read(entry)
            if entry.filename == "project.json":
                scene = json.loads(data)
                change(scene)
                data = json.dumps(scene)
            dst.writestr(entry, data)


def children(scene):
    return next(o["children"] for o in scene["scene"]["objects"] if o["type"] == "collection")


def layer(path, name):
    with zipfile.ZipFile(path) as archive:
        data = archive.read("meshes/panel.w3db")
    start = data.index(name.encode(), data.index(b"COLY")) + len(name)
    domain, = struct.unpack_from("<I", data, start)
    pixels = [tuple(data[i:i+4]) for i in range(start+4, start+28, 4)]
    return domain, pixels


def test(exe, root):
    setup = "window 1150 950\nscale 1\nlayoutdefault\n"
    surface(root / "source.glb")
    run_editor(exe, root, setup + f"importgltf {root}/source.glb\nsavew3d {root}/base.w3d\n")

    def prepare(scene):
        children(scene)[:] = [o for o in children(scene) if o["name"] != "Cube"]
        for m in scene["materials"]:
            if m["name"] in ("Rojo", "Verde"):
                m["flags"]["light"] = False

    rewrite(root/"base.w3d", root/"source.w3d", prepare)
    panel = "selobj Panel\npropstab 2\npropcard parts 0\npropcard material 0\n"
    bake = "propclick Bake\n" + "wait 20\ntick\n"*18
    script = setup + f"openw3d {root}/source.w3d\n" + panel + "propcard baked 0\npropcard bake 1\ntick\n"
    script += "propvertexclick Bake Lighting / Color\ntick\n"
    for name, item in [("corners","New face corner color"), ("vertices","New vertex color")]:
        script += f"propclick Bake Lighting / Color\nfail gridmenu sub none\nmenupick {item}\ntick\n" + bake + f"savew3d {root}/{name}.w3d\n"
    script += f"undo\nsavew3d {root}/undo.w3d\nredo\nsavew3d {root}/redo.w3d\n"
    script += maps([("Metallic", "metal")]) + bake + f"savew3d {root}/mixed.w3d\n"
    run_editor(exe, root, script)
    left = "Baked color"
    right = "Baked color.001"
    for fname, binding in [("corners",left),("vertices",right),("undo",left),("redo",right)]:
        scene = project(root/(fname+".w3d"))
        mesh = next(o for o in children(scene) if o["name"]=="Panel")
        assert mesh["bakedColorLayer"]==binding
        mats = [m for m in scene["materials"] if m["name"] in ("Rojo","Verde")]
        assert len(mats)==2 and all(m["bakedShader"]["flags"]["namedVertexColor"] for m in mats)
        with zipfile.ZipFile(root/(fname+".w3d")) as archive:
            assert not any(n.startswith("textures/") for n in archive.namelist())
    d0, corners = layer(root/"vertices.w3d", left)
    d1, vertices = layer(root/"vertices.w3d", right)
    assert d0==0 and d1==1
    assert corners[:3]==[(128,0,0,255)]*3 and corners[3:]==[(0,191,0,255)]*3, corners
    assert vertices[1]==vertices[3]==(64,96,0,255), vertices
    assert vertices[0]==corners[0] and vertices[-1]==corners[-1]

    with zipfile.ZipFile(root/"mixed.w3d") as archive:
        metal = set(pixels(archive, "metal").getdata())
        assert {(51,51,51,255), (204,204,204,255)} <= metal
        baked = [m["bakedShader"] for m in project(root/"mixed.w3d")["materials"]
                 if m["name"] in ("Rojo", "Verde")]
        assert len(baked) == 2
        assert all(m["flags"]["namedVertexColor"] and
                   any(slot["map"] == "metallic" and slot["texture"] == "textures/metal.png"
                       for slot in m["maps"]) for m in baked)
    assert layer(root/"mixed.w3d", right) == (d1, vertices)

    # All six channels can coexist. Keep the shadow and roughness maps in
    # textures in the first bake, then switch only those two to corner layers.
    def choose_layer(channel, kind):
        return (f"propvertexclick Bake Lighting / {channel}\ntick\n"
                f"propclick Bake Lighting / {channel}\nmenupick New {kind} color\ntick\n")

    def with_emission(scene):
        red = next(m for m in scene["materials"] if m["name"] == "Rojo")
        red["emission"] = [0.25, 0.5, 0, 1]
        red["emissionStrength"] = 1
    rewrite(root/"source.w3d", root/"emissive.w3d", with_emission)
    script = setup + f"openw3d {root}/emissive.w3d\n" + panel + "propcard baked 0\npropcard bake 1\ntick\n"
    script += choose_layer("Color", "vertex") + "propclick Separate shadows\ntick\n"
    script += maps([("Shadows", "shadow"), ("Roughness", "roughness")])
    for channel, kind in [("Metallic", "face corner"), ("Normal", "vertex"), ("Emission", "face corner")]:
        script += choose_layer(channel, kind)
    script += bake + f"savew3d {root}/channels.w3d\n"
    run_editor(exe, root, script)
    bindings = {"metallic": "Metallic", "normal": "Normal", "emission": "Emission"}
    def mesh_targets(name):
        mesh = next(o for o in children(project(root/name)) if o["name"] == "Panel")
        return mesh.get("bakeLayerTargets", {})

    assert mesh_targets("channels.w3d") == bindings
    d, metal = layer(root/"channels.w3d", "Metallic")
    assert d == 0 and metal == [(51,51,51,255)]*3 + [(204,204,204,255)]*3, metal
    assert layer(root/"channels.w3d", "Normal") == (1, [(128,128,255,255)]*6)
    assert layer(root/"channels.w3d", "Emission") == (0, [(64,128,0,255)]*3 + [(0,0,0,255)]*3)
    with zipfile.ZipFile(root/"channels.w3d") as archive:
        assert (102,102,102,255) in pixels(archive, "roughness").getdata()
        assert "textures/shadow.png" in archive.namelist()

    script = setup + f"openw3d {root}/channels.w3d\n" + panel + "propcard baked 0\npropcard bake 1\ntick\n"
    script += choose_layer("Shadows", "face corner") + choose_layer("Roughness", "vertex")
    # Reusing the same layer must reject the whole job before writing to it.
    script += "propclick Bake Lighting / Roughness\nmenupick Metallic\ntick\n" + bake
    script += f"savew3d {root}/collision.w3d\n"
    script += "propclick Bake Lighting / Roughness\nmenupick Roughness\ntick\n" + bake
    script += (f"savew3d {root}/layers.w3d\nundo\nsavew3d {root}/before.w3d\n"
               f"redo\nsavew3d {root}/after.w3d\n")
    run_editor(exe, root, script)
    assert mesh_targets("collision.w3d") == mesh_targets("before.w3d") == bindings
    assert layer(root/"collision.w3d", "Metallic") == (0, metal)
    for name in ("layers.w3d", "after.w3d"):
        assert mesh_targets(name) == dict(bindings, shadows="Shadows", roughness="Roughness")
        assert layer(root/name, "Roughness") == (1, [(102,102,102,255)]*6)
        domain, shadow = layer(root/name, "Shadows")
        assert domain == 0 and any(c != (255,255,255,255) for c in shadow), shadow
        assert layer(root/name, "Metallic") == (0, metal)
    assert layer(root/"before.w3d", "Roughness") == (1, [(255,255,255,255)]*6)

    def share(scene):
        obj = next(o for o in children(scene) if o["name"]=="Panel")
        second = copy.deepcopy(obj)
        second.update(name="Panel2", pos=[1.1,0,0])
        children(scene).append(second)

    rewrite(root/"vertices.w3d", root/"shared.w3d", share)
    script = setup + f"openw3d {root}/shared.w3d\n" + panel + "propcard bake 0\npropcard baked 1\ntick\n"
    script += "propclick Baked material / Color\nmenupick Baked color\ntick\n"
    script += f"savew3d {root}/both.w3d\nselobj Panel2\ntick\npropclick Baked material / Color\nmenupick None\ntick\nsavew3d {root}/none.w3d\n"
    run_editor(exe, root, script)
    both, none = (project(root/(name+".w3d")) for name in ("both","none"))
    assert both["materials"]==none["materials"]
    for scene, binding in [(both,right),(none,None)]:
        meshes = {o["name"]:o for o in children(scene) if o["type"]=="mesh"}
        assert meshes["Panel"]["bakedColorLayer"]==left
        assert meshes["Panel2"].get("bakedColorLayer")==binding
        assert meshes["Panel"]["mesh"]==meshes["Panel2"]["mesh"]
    script = setup
    for name in ("both","none"):
        script += f"openw3d {root}/{name}.w3d\nlayoutdefault\nview3d shading 2\nview3d overlays 0\nview3d gizmo 0\nvporbit 1 0.4 0 4 0 0\n"
        script += f"scenepx photo {root}/{name}.ppm\nrtgpu 0\nrtdenoiser 0\nrtrender 160 120 2\nrtsave {root}/{name}.png\n"
    # This comparison exercises the CPU tracer even on machines without Vulkan.
    with patch.dict(os.environ, VK_ICD_FILENAMES=os.devnull):
        run_editor(exe,root,script)
    for suffix in ("png","ppm"):
        images=[Image.open(root/(name+"."+suffix)).convert("RGB") for name in ("both","none")]
        diff=ImageChops.difference(*images)
        assert sum(max(pixel)>60 for pixel in diff.getdata())>50, (suffix,diff.getbbox())


if __name__ == "__main__":
    p=argparse.ArgumentParser()
    p.add_argument("binary",type=Path)
    args=p.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-color-") as tmp:
        test(args.binary.resolve(),Path(tmp))
