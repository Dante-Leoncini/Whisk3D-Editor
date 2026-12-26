"""Regresión de los botones de HUD del issue 22. Requiere Pillow y el editor de escritorio."""
import argparse
import json
from pathlib import Path
import tempfile
import zipfile

from PIL import Image
from prueba_modificadores_clip import run_editor


def fixture(folder):
    atlas = Image.new("RGB", (64, 16), (247, 0, 231))
    atlas.paste((0, 240, 60), (0, 0, 16, 16))
    atlas.paste((20, 195, 255), (16, 0, 32, 16))
    atlas.save(folder / "atlas.png")
    button = dict(type="button", text="", pad=0, icon="atlas.png", sizeMode=1,
                  textColor=[1, 1, 1, 1], backgroundColor=[0, 0, 0, 1],
                  borderColor=[0, 0, 0, 1], uvU1=0.5)

    def cell(name, x, width, height, layout, fit, **overrides):
        return dict(name=name, type="container", pos=[x, 0, 0], width=width, height=height,
                    sizeMode=1, layoutChildren=layout, layoutFit=fit, layoutAlign=1,
                    children=[dict(button, name=name + "Button", **overrides)])

    (folder / "button.lua").write_text("function update(dt) end\n")
    ui = dict(version=1, name="HUD",
              window=dict(sameAsRender=False, width=320, height=240, globalScale=1,
                          equalScaleEditor=False, color=[0, 0, 0, 1]),
              children=[dict(button, name="Loose", pos=[-0.3, 0, 0]),
                        cell("Row", 0, 60, 40, 1, 1, filtered=True, scripts=[dict(path="button.lua")]),
                        cell("Narrow", 0.3, 16, 32, 2, 0)])
    (folder / "hud.w3dui").write_text(json.dumps(ui))
    (folder / "hud.w3d").write_text('''Whisk3D {
    version: 20251127
    Scene {
        Camera {
            name: "Camera"
        }
        UI {
            file: "hud.w3dui"
        }
    }
}
''')


def sprite_bounds(image):
    # The two exact ink colors locate the interior even with antialiasing on its edges.
    inks = {(0, 240, 60), (20, 195, 255)}
    mask = Image.new("1", image.size)
    mask.putdata([p in inks for p in image.getdata()])
    left, top, right, bottom = mask.getbbox()
    y = (bottom + top) // 2
    painted = [x for x in range(left, right) if mask.getpixel((x, y))]
    groups = [[painted[0]]]
    for x in painted[1:]:
        if x - groups[-1][-1] > 4:
            groups.append([])
        groups[-1].append(x)
    assert len(groups) == 3
    sizes = []
    for i, group in enumerate(groups):
        x0, x1 = group[0], group[-1] + 1
        _, y0, _, y1 = mask.crop((x0, top, x1, bottom)).getbbox()
        y0 += top
        y1 += top
        sizes.append((x1 - x0, y1 - y0))
        first_ink = (20, 195, 255) if i == 1 else (0, 240, 60)
        assert image.getpixel((x0 + (x1 - x0) // 4, y)) == first_ink
        # Even partial MSAA coverage on an edge must not pick up the magenta neighbor.
        for r, g, b in image.crop((x0 - 1, y0 - 1, x1 + 1, y1 + 1)).getdata():
            assert not (r > 25 and g < r / 3 and b > r / 2), (i, r, g, b)
    return sizes


def test(binary, folder):
    fixture(folder)
    saved = folder / "saved.w3d"
    for source, resolution in [(folder / "hud.w3d", "1200 900"), (saved, "980 680")]:
        shot = folder / "hud.png"
        # Flip the row's sprite through the actual Lua API, then reopen the saved crop.
        mirror = 'luarun "RowButton" setUVRect(self(), 0.5, 0, 0, 1)' if source != saved else ""
        run_editor(binary, folder, f"""window {resolution}
openw3d {source}
layoutdefault
loadtex
game on
simplay 2
{mirror}
uishot {shot}
game off
""" + (f"savew3d {saved}\n" if source != saved else ""))
        with Image.open(shot) as image:
            loose, row, narrow = sprite_bounds(image.convert("RGB"))
        assert abs(loose[0] - loose[1] * 2) <= 3
        for dim in range(2):
            assert abs(loose[dim] - row[dim]) <= 2, (loose, row)
            assert abs(loose[dim] - 2 * narrow[dim]) <= 3, (loose, narrow)
    with zipfile.ZipFile(saved) as archive:
        ui = json.loads(archive.read("scenes/hud.w3dui"))
        loose, row, _ = ui["children"]
        assert loose["filtered"] is False
        icon = row["children"][0]
        assert icon["filtered"] and [icon[k] for k in ("uvU0", "uvV0", "uvU1", "uvV1")] == [0.5, 0, 0, 1]


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    with tempfile.TemporaryDirectory(prefix="whisk-hud-") as temp:
        test(parser.parse_args().binary.resolve(), Path(temp))
