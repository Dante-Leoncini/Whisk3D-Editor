"""Regresión de exportación VRM. Uso: python3 prueba_vrm_seleccion.py /ruta/al/editor."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def avatar(path, legacy=False):
    fixture = Path(__file__).with_name("prueba_gltf_piel_sin_clip.gltf")
    doc = json.loads(fixture.read_text())
    nodes = doc["nodes"]
    skin = doc["skins"][0]
    del skin["inverseBindMatrices"]  # Son opcionales en glTF.
    human = {}
    for index, name in [(2, "hips"), (3, "spine"), (4, "head")]:
        nodes[index]["name"] = name
        human[name] = {"node": index}
    nodes[1]["children"] = [2]
    nodes[3]["children"] = [4]

    def joint(name, parent):
        idx = len(nodes)
        nodes[parent].setdefault("children", []).append(idx)
        nodes.append({"name": name, "translation": [0, 0.1, 0]})
        skin["joints"].append(idx)
        return idx

    for side in ("left", "right"):
        for chain, parent in [(("UpperLeg", "LowerLeg", "Foot"), 2), (("UpperArm", "LowerArm", "Hand"), 3)]:
            for part in chain:
                name = side + part
                parent = joint(name, parent)
                human[name] = {"node": parent}
    for kind, axis in [("rotation", None), ("aim", "PositiveZ"), ("roll", "X")]:
        target = joint(kind, 3)
        body = {"sourceNode" if legacy else "source": 4, "weight": 0.5}
        if axis:
            body[kind + "Axis"] = axis
        nodes[target]["extensions"] = {"VRMC_node_constraint": {"specVersion": "1.0", "constraint": {kind: body}}}
    doc["extensionsUsed"] = ["VRMC_vrm", "VRMC_node_constraint"]
    doc["extensions"] = {"VRMC_vrm": {"specVersion": "1.0", "humanoid": {"humanBones": human},
        "meta": {"name": "Test", "authors": ["Whisk3D"], "licenseUrl": "https://vrm.dev/licenses/1.0/"}}}
    path.write_text(json.dumps(doc))


def contents(path):
    data = path.read_bytes()
    length, = struct.unpack_from("<I", data, 12)
    return json.loads(data[20:20 + length])


def main(editor):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        avatar(work / "avatar.gltf")
        avatar(work / "legacy.gltf", legacy=True)
        for version in (0, 1):
            (work / f"existing{version}.vrm").write_bytes(b"original")
        commands = [
            "fail exportvrm 0 all empty0.vrm", "fail exportvrm 1 all empty1.vrm",
            "importgltf avatar.gltf", "selobj Cube",
            "fail exportvrm 0 selected existing0.vrm", "fail exportvrm 1 selected existing1.vrm",
            "exportglbsel cube.glb", "selobj malla", "exportvrm 1 selected mesh.vrm",
            "selobj armadura", "exportvrm 1 selected rig.vrm", "savew3d scene.w3d",
            "openw3d scene.w3d", "exportvrm 1 all reopened.vrm",
        ]
        for name, lines in [("selection", commands), ("legacy", ["importgltf legacy.gltf", "exportvrm 1 all migrated.vrm"])]:
            script = work / (name + ".w3s")
            script.write_text("\n".join(lines) + "\n")
            env = dict(os.environ, XDG_DATA_HOME=str(work / "data"), XDG_CONFIG_HOME=str(work / "config"), LANG="C")
            subprocess.run([editor, "--script", str(script)], cwd=work, env=env, check=True)
        for version in (0, 1):
            assert not (work / f"empty{version}.vrm").exists()
            assert (work / f"existing{version}.vrm").read_bytes() == b"original"
        assert "skins" not in contents(work / "cube.glb")
        for name in ("mesh", "rig", "reopened", "migrated"):
            result = contents(work / (name + ".vrm"))
            assert "VRMC_vrm" in result["extensions"]
            assert "VRMC_node_constraint" in result["extensionsUsed"]
            assert len(result["meshes"]) == 1
            targets = {}
            for node in result["nodes"]:
                ext = node.get("extensions", {}).get("VRMC_node_constraint")
                if ext:
                    kind, body = next(iter(ext["constraint"].items()))
                    assert kind == node["name"] and "sourceNode" not in body
                    assert result["nodes"][body["source"]]["name"] == "head"
                    assert body["weight"] == 0.5
                    targets[kind] = body.get(kind + "Axis")
            assert targets == {"aim": "PositiveZ", "roll": "X", "rotation": None}


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
