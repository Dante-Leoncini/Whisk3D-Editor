#!/usr/bin/env python3
"""Prueba el contrato público por stdio. Uso: python3 prueba_mcp.py /ruta/a/whisk3d"""
import base64
import json
import os
from pathlib import Path
import select
import struct
import subprocess
import sys
import tempfile


def run(binary, tmp):
    env = dict(os.environ, SDL_VIDEODRIVER="offscreen", SDL_AUDIODRIVER="dummy",
               XDG_DATA_HOME=str(tmp / "data"), XDG_CONFIG_HOME=str(tmp / "config"))
    process = subprocess.Popen([binary, "--mcp"], cwd=tmp, env=env,
                               stdin=subprocess.PIPE, stdout=subprocess.PIPE)
    request_id = 0

    def rpc(method, params, notify=False):
        nonlocal request_id
        request_id += 1
        request = dict(jsonrpc="2.0", method=method, params=params)
        if not notify:
            request["id"] = request_id
        process.stdin.write(json.dumps(request).encode() + b"\n")
        process.stdin.flush()
        if not notify:
            assert select.select([process.stdout], [], [], 20)[0], method
            response = json.loads(process.stdout.readline())
            assert response["id"] == request_id, response.keys()
            return response["result"]

    def call(name, *, expect_error=False, **arguments):
        result = rpc("tools/call", dict(name=name, arguments=arguments))
        assert result["isError"] == expect_error, result["content"][-1]
        blocks = result["content"]
        if name == "captura" and not expect_error:
            png = base64.b64decode(blocks[0]["data"], validate=True)
            assert blocks[0]["type"] == "image" and png.startswith(b"\x89PNG\r\n\x1a\n")
            return struct.unpack(">II", png[16:24])
        assert len(blocks) == 1 and blocks[0]["type"] == "text"
        return blocks[0]["text"]

    try:
        rpc("initialize", dict(protocolVersion="2025-06-18", capabilities={},
                               clientInfo=dict(name="prueba", version="1")))
        rpc("notifications/initialized", {}, notify=True)
        tools = {t["name"]: t["inputSchema"] for t in rpc("tools/list", {})["tools"]}
        assert {"estado", "escena", "huesos", "captura", "comando"} <= tools.keys()
        assert tools["comando"]["required"] == ["comandos"]
        call("agregar_objeto", tipo="cube")
        call("comando", comandos="objname Prueba_MCP")
        call("seleccionar", nombre="Prueba_MCP")
        assert "activo=Prueba_MCP" in call("estado")
        call("agregar_objeto", type="empty")
        call("comando", commands="objname Hijo_MCP\nparent Hijo_MCP Prueba_MCP")
        call("seleccionar", nombre="Prueba_MCP", agregar=True)
        assert "seleccionados=2" in call("estado")
        moved = call("transformar", nombre="Prueba_MCP", posicion=[1, 2, 3])
        assert "pos 1 2 3" in moved and "Hijo_MCP" not in moved
        call("deshacer")
        assert "pos 1 2 3" not in call("escena", buscar="Prueba_MCP", detalle=True)
        call("deshacer", rehacer=True)
        assert "pos 1 2 3" in call("escena", buscar="Prueba_MCP", detalle=True)
        assert "siguiente=1" in call("escena", buscar="_MCP", limite=1)
        assert "padre=Prueba_MCP" in call("escena", buscar="_MCP", limite=1, desde=1)
        assert call("escena", buscar="_MCP", desde=2) == "total=2"
        assert "pos " not in call("escena")
        call("huesos", armadura="Prueba_MCP", expect_error=True)
        call("comando", comandos="addarmature\nobjname Rig_MCP\nmodemenu pose")
        assert "modo=pose" in call("estado")
        assert "cabeza=" in call("huesos", armadura="Rig_MCP", buscar="root", detalle=True)
        assert "siguiente=1" in call("huesos", limite=1)
        call("comando", comandos="modemenu object")
        lines = "frame 2\nframe 3"
        assert call("comando", comandos=lines, salida="resumen") == "OK 2"
        assert "frame 2" in call("comando", comandos=lines, salida="completa")
        assert "[frame] 3" in call("comando", comandos=lines)
        log = call("comando", comandos="frame 123\n" * 400)
        assert len(log.encode()) < 4200 and "[salida recortada]" in log
        error = call("comando", comandos="frame 1\ncomando_ausente\nframe 3",
                     salida="resumen", expect_error=True)
        assert "comando 2" in error and "comando_ausente" in error
        assert "frame=1 " in call("estado")
        call("comando", expect_error=True)
        call("guardar_proyecto", expect_error=True)
        project = tmp / "prueba con espacios.w3d"
        call("guardar_proyecto", ruta=str(project))
        assert project.is_file()
        call("abrir_proyecto", ruta=str(project))
        assert str(project) in call("estado")
        model = tmp / "tri.obj"
        model.write_text("o Tri\nv 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n")
        call("importar_modelo", ruta=str(model))
        screen = call("captura", zona="ventana", ancho_max=240)
        view = call("captura", zona="vista3d", ancho_max=240)
        assert screen[0] == view[0] == 240 and screen[1] != view[1]
        assert screen == call("captura", zone="window", width_max=240)
        call("captura", zona="menu", expect_error=True)
        call("comando", comandos="evmouse down 200 180 right\nevmouse up 200 180 right")
        assert "menu=" in call("estado")
        menu = call("captura", zona="menu")
        assert 0 < menu[0] < 480
        call("comando", comandos="keyreal 3d Esc")
        call("comando", comandos=f"fbsaveas {tmp} prueba .w3d")
        assert "popup=" in call("estado")
        dialog = call("captura", zona="dialogo", ancho_max=180)
        assert 0 < dialog[0] <= 180
    finally:
        process.stdin.close()
        try:
            process.wait(timeout=8)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        run(Path(sys.argv[1]).resolve(), Path(folder))
    print("OK MCP stdio")
