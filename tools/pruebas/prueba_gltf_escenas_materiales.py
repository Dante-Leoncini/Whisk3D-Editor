"""Conservar escenas, selección de UV e intensidades al pasar por GLB y W3D."""
import argparse
import base64
import io
import json
from pathlib import Path
import tempfile

from PIL import Image
from prueba_hornear_mapas import surface
from prueba_modificadores_clip import run_editor


def read_glb(file):
    data = file.read_bytes()
    end = 20 + int.from_bytes(data[12:16], "little")
    return json.loads(data[20:end]), data[end+8:]


def uri(mime, data):
    return f"data:{mime};base64," + base64.b64encode(data).decode("ascii")


def test(binary, folder):
    surface(folder / "panel.glb")
    scene, geometry = read_glb(folder / "panel.glb")
    scene["buffers"][0]["uri"] = uri("application/octet-stream", geometry)
    scene["scenes"] = [dict(name="Patio", nodes=[1, 2]), dict(name="Taller", nodes=[0, 2]), dict(name="Vacia")]
    scene["scene"] = 1
    scene["nodes"].extend([dict(name="Exterior", mesh=0), dict(name="Comun", translation=[0, 1, 0])])
    scene["images"] = []
    scene["textures"] = []
    for index, (name, rgb) in enumerate([("normal", (220,128,230)), ("occlusion", (57,128,255))]):
        png = io.BytesIO()
        Image.new("RGB", (2, 2), rgb).save(png, "PNG")
        scene["images"].append(dict(name=name, uri=uri("image/png", png.getvalue())))
        scene["textures"].append(dict(source=index))
    for material in scene["materials"]:
        material["normalTexture"] = dict(index=0, scale=2.5, texCoord=1)
        material["occlusionTexture"] = dict(index=1, strength=0.4, texCoord=1)
    (folder / "entrada.gltf").write_text(json.dumps(scene))
    run_editor(binary, folder, f"""selectall
delete
importgltf {folder}/entrada.gltf
exportglb {folder}/salida.glb
undo
exportgltf {folder}/original.gltf
redo
savew3d {folder}/escenas.w3d
openw3d {folder}/escenas.w3d
exportgltf {folder}/salida.gltf
""")
    original = json.loads((folder / "original.gltf").read_bytes())
    assert len(original["scenes"]) == 1 and not original.get("nodes")
    for out in [read_glb(folder / "salida.glb")[0], json.loads((folder / "salida.gltf").read_bytes())]:
        assert out["scenes"][out["scene"]]["name"] == "Taller"
        members = {s["name"]: {out["nodes"][i]["name"] for i in s.get("nodes", [])} for s in out["scenes"]}
        assert members == {"Taller": {"Panel", "Comun"}, "Patio": {"Exterior", "Comun"}, "Vacia": set()}
        assert out["materials"]
        for material in out["materials"]:
            normal, ao = material["normalTexture"], material["occlusionTexture"]
            assert normal["texCoord"] == ao["texCoord"] == 1 and normal["index"] != ao["index"]
            assert normal["scale"] == 2.5 and abs(ao["strength"] - 0.4) < 1e-6


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-gltf-scenes-") as folder:
        test(args.binary.resolve(), Path(folder))
