"""Regresión de pulsación larga en el gizmo 2D y límites del cabezal. Sin ventana."""
import argparse
import json
from pathlib import Path
import tempfile
import zipfile

from prueba_modificadores_clip import frame, run_editor


def project(path, layout, ui=None):
    scene = dict(objects=[])
    if ui:
        scene["objects"].append(dict(type="ui", file="scenes/test.w3dui"))
    data = dict(version=4, fps=24, scene=scene, layout="Layout {\n" + layout + "\n}",
                animations=dict(active=0, scenes=[dict(name="Test", start=1, end=32, fps=24)]))
    with zipfile.ZipFile(path, "w") as archive:
        archive.writestr("mimetype", "application/vnd.whisk3d.project+zip")
        archive.writestr("project.json", json.dumps(data))
        if ui:
            archive.writestr("scenes/test.w3dui", json.dumps(ui))


def context(binary, folder):
    box = dict(type="rect", name="Box", pos=[-0.15, 0, 0], width=160, height=100,
               sizePx=True, sizeMode=1, rotation=90, visible=True)
    ui = dict(version=1, name="Test", children=[box],
              window=dict(sameAsRender=False, width=640, height=480, globalScale=1))
    project(folder/"box.w3d", " Editor2D {\n  pivot: 0\n }", ui)
    # Toques cortos alternan mover, rotar y escalar. Mantener el dedo no debe transformar.
    hold = """drawframe
finger down 416 406
wait 580
tick
finger up 416 406
menuitem Transform
menuitem Duplicate Objects
key Escape
"""
    tap = "finger down 416 406\nfinger up 416 406\n"
    run_editor(binary, folder, "window 1024 768\nscale 2\nopenw3d box.w3d\nselobj Box\n" +
               tap.join([hold]*3) + "savew3d after.w3d\n")
    with zipfile.ZipFile(folder/"after.w3d") as archive:
        saved = json.loads(archive.read("scenes/test.w3dui"))["children"][0]
    for key in ("pos", "rotation", "width", "height"):
        assert saved[key] == box[key], (key, saved[key])


def keypad2d(binary, folder):
    asset = Path(__file__).resolve().parents[2] / "res/Whisk3D.png"
    (folder/"clip.png").write_bytes(asset.read_bytes())
    box = dict(type="image", name="Box", pos=[-0.2, 0, 0], width=0.3, height=0.3,
               texture="ext:clip.png", mode=0, visible=True,
               strip=dict(start=1, end=10, channel=1, outlinerOrder=False))
    clips = [box, dict(box, name="Other", pos=[0.2, 0, 0], strip=dict(box["strip"], channel=2)),
             dict(box, name="Hidden", visible=False, strip=dict(box["strip"], channel=3)),
             dict(box, name="Outside", pos=[10, 10, 0], strip=dict(box["strip"], channel=4)),
             dict(box, name="Future", strip=dict(box["strip"], start=20, end=30))]
    ui = dict(version=1, name="Test", children=clips,
              window=dict(sameAsRender=False, width=640, height=480, globalScale=1))
    project(folder/"keypad.w3d", " Editor2D {\n  pivot: 0\n }", ui)
    run_editor(binary, folder, "window 1024 768\nscale 2\nopenw3d keypad.w3d\n"
               "frame 1\ntrpanel off\ndrawframe\neditor2dkeypad 2\n")


def playhead(binary, folder, mode, zoom):
    project(folder/"time.w3d", f""" Timeline {{
  mode: {mode}
  zoomFrame: {zoom}
  frameLeft: -2
 }}""")
    panel = 192 if mode == "video" else 0
    start = panel + 7*zoom  # cuadro 5 con el borde izquierdo en -2
    center = start + (zoom//2 if zoom == 60 else 0)
    script = f"""window 1024 480
scale 2
openw3d time.w3d
frame 5
drawframe
uishot initial.png
mouse down {center} 56
mouse move 1 56
mouse up 1 56
drawframe
uishot first.png
"""
    expected = dict(initial=5, first=1, custom=3)
    if zoom == 60:
        # Arrastrar desde el final del cuadro conserva el punto de agarre.
        script += f"""frame 5
drawframe
mouse move {start+zoom} 210
mouse down {start+zoom} 210
mouse move {start+2*zoom} 210
mouse up {start+2*zoom} 210
mouse move 850 120
drawframe
uishot moved.png
"""
        expected["moved"] = 6
    script += f"""timeline range 3 32
frame 5
drawframe
finger down {center} 56
finger move 25 57
finger up 25 57
drawframe
uishot custom.png
"""
    run_editor(binary, folder, script)
    for name, current in expected.items():
        rgb = frame(folder, name+".png")
        row = rgb[210*1024*3:211*1024*3]
        green = [x for x in range(panel+4, 1020) if row[3*x+1] > max(row[3*x], row[3*x+2])+24]
        lines = [x for x in green if x-1 not in green]
        edges = [panel+(current+2)*zoom-1]
        if zoom == 60:
            edges.append(edges[0]+zoom)
        assert lines == edges, (mode, zoom, name, lines, edges)


def scrub_viewport3d(binary, folder):
    project(folder/"scrub.w3d", """ ViewportColumn {
  Viewport3D
  Timeline {
   mode: dope
   zoomFrame: 20
   frameLeft: -2
  }
  Split: 0.6
 }""")
    run_editor(binary, folder, """window 1024 600
scale 2
openw3d scrub.w3d
add cube
frame 1
keychan 0 0
frame 10
objmove 4 0 0
keychan 0 0
drawframe
buffershot pose10.png
frame 1
drawframe
buffershot pose1.png
mouse down 414 419
mouse move 594 419
objat Cube 4 0 0 0.001
buffershot forward.png
mouse move 414 419
objat Cube 0 0 0 0.001
buffershot backward.png
mouse up 414 419
""")
    # El borde cambia de color cuando el foco pasa a la línea de tiempo.
    def scene(name):
        rgb = frame(folder, name+".png")
        return b"".join(rgb[(y*1024+8)*3:(y*1024+1016)*3] for y in range(80, 300))

    first, last = scene("pose1"), scene("pose10")
    assert first != last, "El cubo debe cambiar de posición entre las dos referencias"
    assert scene("forward") == last, "El viewport debe mostrar el cuadro 10 durante el arrastre"
    assert scene("backward") == first, "El viewport debe volver al cuadro 1 durante el arrastre"


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    binary = parser.parse_args().binary.resolve()
    with tempfile.TemporaryDirectory(prefix="w3d-cabezal-") as temp:
        scrub_viewport3d(binary, Path(temp))
        context(binary, Path(temp))
        keypad2d(binary, Path(temp))
        for mode in ("dope", "curves", "video"):
            for zoom in (14, 60):
                playhead(binary, Path(temp), mode, zoom)
