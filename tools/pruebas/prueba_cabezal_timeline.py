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


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("binary", type=Path)
    binary = parser.parse_args().binary.resolve()
    with tempfile.TemporaryDirectory(prefix="w3d-cabezal-") as temp:
        context(binary, Path(temp))
        for mode in ("dope", "curves", "video"):
            for zoom in (14, 60):
                playhead(binary, Path(temp), mode, zoom)
