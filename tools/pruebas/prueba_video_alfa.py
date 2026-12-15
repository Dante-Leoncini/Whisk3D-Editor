"""Check transparent video export through the editor and FFmpeg's decoders.

Run with a desktop Whisk3D binary and FFmpeg with prores_ks and libvpx-vp9.
"""

import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile


SCRIPT = """\
window 1280 1000
scenedefault
propstab 0
propcard file 0
propcard render 1
drawframe
propclick Format
menuitem MOV (ProRes 4444)
menuitem WebM (VP9)
menupick MOV (ProRes 4444)
renders format 4
renders finalAlpha 1
propvalue 1 With alpha (RGBA)
vpcamera on
selobj Cubo
matnew
matalpha 0.58 1
deselectall
renderrange 1 3
rendersize 321 241
renderfinal 1 1 0
w3dpath {project}
renderimage . composicion
renderanimation
renderformat webm
renderanimation
renderformat mp4
renderanimation
renderformat mkv
renderanimation
"""


def verify_format(directory, extension, codec, size, decoder=()):
    path = directory / f"composicion.{extension}"
    info = subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-count_frames",
        "-show_entries", "stream=width,height,codec_name,nb_read_frames", "-of", "json", path,
    ])
    stream, = json.loads(info)["streams"]
    assert (stream["width"], stream["height"]) == size, stream
    assert stream["codec_name"] == codec and stream["nb_read_frames"] == "3", stream
    pixels = subprocess.check_output([
        "ffmpeg", "-v", "error", *decoder, "-i", path,
        "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgba", "pipe:1",
    ])
    assert len(pixels) == size[0] * size[1] * 4, path
    return pixels[3::4]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("whisk3d", type=Path)
    parser.add_argument("--backend", default="Vulkan")
    args = parser.parse_args()

    environment = os.environ.copy()
    environment.setdefault("W3D_WINDOW_HIDDEN", "1")
    environment.setdefault("SDL_AUDIODRIVER", "dummy")
    with tempfile.TemporaryDirectory(prefix="whisk-video-alpha-") as temporary:
        directory = Path(temporary)
        script = directory / "render.w3s"
        script.write_text(SCRIPT.format(project=directory / "fixture.w3d"), encoding="utf-8")
        subprocess.run([
            args.whisk3d.resolve(), "--backend", args.backend, "--script", script,
        ], cwd=directory, env=environment, check=True)

        mov = verify_format(directory, "mov", "prores", (321, 241))
        webm = verify_format(directory, "webm", "vp9", (321, 241), ("-c:v", "libvpx-vp9"))
        for alpha in (mov, webm):
            assert alpha.count(0) > 1000
            assert sum(140 <= value <= 156 for value in alpha) > 1000
        for extension in ("mp4", "mkv"):
            # Legacy video keeps even-size padding and an opaque frame.
            path = directory / f"composicion.{extension}"
            codec = subprocess.check_output([
                "ffprobe", "-v", "error", "-select_streams", "v:0",
                "-show_entries", "stream=codec_name", "-of", "default=nw=1:nk=1", path,
            ]).decode().strip()
            assert codec in ("h264", "mpeg4"), codec
            alpha = verify_format(directory, extension, codec, (322, 242))
            assert alpha.count(255) == len(alpha)
    print("MOV and WebM preserve alpha. MP4 and MKV remain opaque.")


if __name__ == "__main__":
    main()
