"""Check the actual paint overlay on the first frame after each camera move."""
import argparse
from pathlib import Path
import tempfile

from PIL import Image, ImageChops
from prueba_modificadores_clip import run_editor


def test(binary, folder):
    script = ("window 800 600\nscale 1\nlayoutdefault\nselobj Cube\nmode vertex\n"
              "vporbit 0 0 0 6 -25 35\n")
    for mode, xray in [(0, 0), (1, 0), (0, 1), (1, 1)]:
        suffix = f"{mode}-{xray}"
        script += (f"xray {xray}\nbrushset pervertex {mode}\nbrushset marks 2\ntick\n"
                   f"vpstate orbit 12 4\ntick\nbuffershot {folder}/moving-{suffix}.png\n"
                   f"wait 160\ntick\nbuffershot {folder}/still-{suffix}.png\n"
                   f"brushset marks 0\ntick\nbuffershot {folder}/off-{suffix}.png\n")
    run_editor(binary, folder, script)
    for moving in folder.glob("moving-*.png"):
        def viewport(path):
            with Image.open(path) as image:
                return image.convert("RGB").crop((50, 65, 505, 430))

        still = viewport(moving.with_name(moving.name.replace("moving", "still")))
        off = viewport(moving.with_name(moving.name.replace("moving", "off")))
        marks = ImageChops.difference(still, off)
        motion = ImageChops.difference(viewport(moving), still)
        points = [i for i, rgb in enumerate(marks.getdata()) if max(rgb) > 80]
        assert len(points) > 30, (moving.name, "no visible paint marks in reference")
        changed = list(motion.getdata())
        assert all(max(changed[i]) <= 5 for i in points), (moving.name, "paint marks differ during orbit")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="whisk-paint-orbit-") as folder:
        test(args.binary.resolve(), Path(folder))
