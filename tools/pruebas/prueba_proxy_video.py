"""Prueba sin ventana de los proxies de clips internos y externos."""

import argparse
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zipfile
import zlib

from prueba_modificadores_clip import frame, run_editor


def check(data):
    assert data[:8] == b"W3DPRX01"
    width, height, frames, preset = struct.unpack_from("<4I", data, 8)
    assert (width, height, frames, preset) == (427, 240, 8, 240)
    size = width * height * 4
    assert len(data) == 64 + frames * (size + 8)
    index = data[64 + frames * size:]
    assert zlib.crc32(index) == struct.unpack_from("<I", data, 52)[0]
    for i, (us, crc) in enumerate(struct.iter_unpack("<II", index)):
        assert abs(us - i * 1e6 / 24) < 1
        assert zlib.crc32(data[64+i*size:64+(i+1)*size]) == crc


def test(binary, folder):
    movie = folder / "external.mp4"
    subprocess.run(["ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc2=s=640x360:r=24",
                    "-frames:v", "8", "-c:v", "libx264", "-threads", "1", movie], check=True)
    project = dict(version=4, fps=24, scene=dict(objects=[dict(type="ui", file="scenes/edit.w3dui")]),
                   animations=dict(active=0, scenes=[dict(name="Montaje vertical", start=1, end=16, fps=24)]),
                   layout="""Layout {
  ViewportColumn {
    Editor2D
    ViewportTabs {
      Timeline {
        mode: video
      }
      Properties
      Outliner
      Active: 0
    }
    Split: 0.52
  }
}""")
    clips = [dict(type="video", name=f"clip{i}", video=name, width=1, height=1, sizeMode=0,
                  strip=dict(start=1+i*8, end=9+i*8, channel=1, outlinerOrder=False, muted=True))
             for i, name in enumerate(("ext:external.mp4", "videos/internal.mp4"))]
    with zipfile.ZipFile(folder/"test.w3d", "w") as archive:
        archive.writestr("mimetype", "application/vnd.whisk3d.project+zip")
        archive.writestr("project.json", json.dumps(project))
        archive.writestr("scenes/edit.w3dui", json.dumps(dict(version=1, name="Edit", children=clips)))
        archive.write(movie, "videos/internal.mp4")

    def render(project_name, prefix):
        run_editor(binary, folder, f"""window 1200 800
openw3d {project_name}
rendersize 640 360
renderfinal 1 0 0
renderformat png
frame 3
renderimage {folder} {prefix}
frame 11
renderimage {folder} {prefix}
""")
        return [frame(folder, f"{prefix}_{i:04}.png") for i in (3, 11)]

    originals = render("test.w3d", "before")
    assert all(len(set(data)) > 16 for data in originals)
    menu = """window 1200 800
scale 1
openw3d test.w3d
drawframe
mouse down 37 449
mouse up 37 449"""
    run_editor(binary, folder, f"""{menu}
menuitem Proxies
menupick Generate proxies
key Down
key Down
key Down
key Return
notif clear
notif has Generating video proxies
mouse down 37 449
mouse up 37 449
menuitem Cancel proxy generation
wait 3000
drawframe
drawframe
notif no Generating video proxies
menuitem Generate proxies
menuitem Rebuild proxies
key Escape
savew3d one.w3d
openw3d one.w3d
frame 3
stripcache draw
frame 11
stripcache draw
savew3d two.w3d
stripcache has 3
stripcache has 11
""")
    proxy = folder/"proxies/external.mp4.240p.w3proxy"
    original = proxy.read_bytes()
    check(original)
    for name in ("one.w3d", "two.w3d"):
        with zipfile.ZipFile(folder/name) as archive:
            assert archive.testzip() is None
            entry = archive.getinfo("extra/proxies/videos/internal.mp4.240p.w3proxy")
            assert entry.compress_type == zipfile.ZIP_STORED
            check(archive.read(entry))
            assert archive.read("videos/internal.mp4") == movie.read_bytes()
    assert render("two.w3d", "after") == originals
    run_editor(binary, folder, f"""{menu}
menupick Generate proxies
key Down
key Down
key Down
key Down
key Return
wait 2400
drawframe
""")
    small = folder/"proxies/external.mp4.144p.w3proxy"
    assert struct.unpack_from("<4I", small.read_bytes(), 8) == (256, 144, 8, 144)
    assert proxy.read_bytes() == original
    proxy.write_bytes(original[:64])
    run_editor(binary, folder, f"""{menu}
menupick Rebuild proxies
wait 2200
drawframe
""")
    assert proxy.read_bytes() == original

    # Test both edges with a single drag past the entire neighbouring video.
    project["layout"] = """Layout {
  ViewportRow {
    ViewportColumn {
      Viewport3D
      Timeline {
        mode: video
        zoomFrame: 14
        frameLeft: -2
      }
      Split: 0.65
    }
    Properties
    Split: 0.72
  }
}"""
    for i, clip in enumerate(clips):
        clip["strip"].update(start=i*20, end=i*20+20, channel=4, source=i*40)
    with zipfile.ZipFile(folder/"trim.w3d", "w") as archive:
        archive.writestr("mimetype", "application/vnd.whisk3d.project+zip")
        archive.writestr("project.json", json.dumps(project))
        archive.writestr("scenes/edit.w3dui", json.dumps(dict(version=1, name="Edit", children=clips)))
        archive.write(movie, "videos/internal.mp4")
    for i, (start, end) in enumerate([(494, 904), (506, 152)]):
        run_editor(binary, folder, f"""window 1280 900
scale 2
openw3d trim.w3d
selobj clip{i}
drawframe
mouse down {start} 740
mouse move {end} 740
mouse up {end} 740
savew3d after.w3d
""")
        with zipfile.ZipFile(folder/"after.w3d") as archive:
            result = json.loads(archive.read("scenes/edit.w3dui"))["children"][i]["strip"]
        assert (result["start"], result["end"], result["source"]) == (0, 40, i*20), result


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-proxy-") as temp:
        test(args.binary.resolve(), Path(temp))
