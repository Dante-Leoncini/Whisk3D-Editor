"""Ejecutar con python3 prueba_biblioteca_directorio.py /ruta/a/whisk3d."""
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import zipfile
import zlib


def image(path, color):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    header = struct.pack(">2I5B", 4, 8, 8, 2, 0, 0, 0)
    pixels = (b"\0" + bytes(color) * 4) * 8
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                     + chunk(b"IDAT", zlib.compress(pixels)) + chunk(b"IEND", b""))


def run(editor, work, commands):
    script = work / "test.w3s"
    script.write_text(commands.strip() + "\n")
    env = dict(os.environ, LANG="C", XDG_DATA_HOME=str(work / "data"), XDG_CONFIG_HOME=str(work / "config"))
    subprocess.run([editor, "--script", script], cwd=work, env=env, check=True)


def check_saved(path, relative):
    with zipfile.ZipFile(path) as archive:
        document = archive.read("project.json")
        assert json.loads(document)["libs"] == [
            {"name": "texturas.v1", "type": "directory", "file": "ext:" + relative}]
        assert 'view: "lib:texturas.v1"' in json.loads(document)["layout"]
        assert str(path.parents[2]).encode() not in document
        assert b"lib:texturas.v1/azul.png" in document
        assert not any(name.endswith(".png") for name in archive.namelist())


def main(editor):
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        source = work / "original/texturas.v1"
        (source / "Pared").mkdir(parents=True)
        image(source / "azul.png", (0, 0, 255))
        image(source / "Pared/roja.png", (255, 0, 0))
        image(work / "nueva.png", (60, 190, 120))
        (source / "ignorar.txt").write_text("texto")
        run(editor, work, f"""
window 1280 720
layoutdefault
scenedefault
selobj Cube
matnew
outview library
libfolder pick {source}
libfolder ready
liblink {source} fails
outrow roja.png
outnorow ignorar.txt
outrelease azul.png 3d 0 0
texrefof material Material lib:texturas.v1/azul.png
outgrid 1
outmini azul.png si cell blue
filemove nueva.png original/texturas.v1/azul.png
wait 2050
libfolder poll
outmini azul.png si cell green
filemove original/texturas.v1/Pared/roja.png original/texturas.v1/otra.png
libfolder refresh
outrow otra.png
filemove original/texturas.v1/otra.png original/texturas.v1/Pared/final.png
wait 2050
libfolder poll
outnorow otra.png
libpath lib:texturas.v1/Pared/final.png lee 1 exists 1
savew3d {work}/original/escena/prueba.w3d
savew3d {work}/original/backup/copias/prueba.w3d
libunlink texturas.v1
libs n 0
undo
libs n 1
""")
        check_saved(work / "original/escena/prueba.w3d", "../texturas.v1")
        check_saved(work / "original/backup/copias/prueba.w3d", "../../texturas.v1")
        location = work / "trasladado"
        (work / "original").rename(location)
        scene = location / "escena/prueba.w3d"
        run(editor, work, f"openw3d {scene}\noutview es lib:texturas.v1\nlibpath lib:texturas.v1/Pared/final.png lee 1 exists 1")
        (location / "texturas.v1").rename(location / "apartado")
        run(editor, work, f"""
window 1280 720
layoutdefault
openw3d {scene}
outview lib:texturas.v1
libfolder missing
outrows n 0
libpath lib:texturas.v1/Pared/final.png lee 0 exists 0
savew3d {scene}
filemove trasladado/apartado trasladado/texturas.v1
wait 2050
libfolder poll
libfolder ready
outrow azul.png
outgrid 1
outmini azul.png si cell green
texrefof material Material lib:texturas.v1/azul.png
""")
        check_saved(scene, "../texturas.v1")


if __name__ == "__main__":
    main(str(Path(sys.argv[1]).resolve()))
