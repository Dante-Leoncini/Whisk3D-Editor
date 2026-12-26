"""Prueba Abrir con en un emulador Android 11+ dedicado, con el APK instalado y adb en PATH."""

import argparse
from pathlib import Path
import re
import subprocess
import time
import uuid


def test(serial):
    def adb(*args):
        return subprocess.check_output(["adb", "-s", serial, *args], text=True)

    def candidates(uri, mime=None):
        args = ["shell", "cmd", "package", "query-activities", "--components",
                "-a", "android.intent.action.VIEW", "-c", "android.intent.category.DEFAULT", "-d", uri]
        if mime:
            args += ["-t", mime]
        return "com.whisk3d/.Whisk3DActivity" in adb(*args)

    assert candidates("content://provider/document/42", "application/vnd.whisk3d.project+zip")
    assert candidates("content://provider/document/42", "application/zip")
    assert candidates("content://provider/document/42", "application/octet-stream")
    assert candidates("content://provider/escena.uno.w3d", "text/plain")
    assert candidates("file:///sdcard/Download/escena.uno.w3d")
    assert not candidates("content://provider/document/report.pdf", "application/pdf")

    def wait_for(probe, description):
        deadline = time.monotonic() + 45
        while time.monotonic() < deadline:
            result = probe()
            if result:
                return result
            time.sleep(0.5)
        raise AssertionError(description)

    # MediaStore entrega un identificador numerico, como el explorador de Descargas.
    collection = "content://media/external/downloads"
    token = uuid.uuid4().hex[:10]
    fixture = Path(__file__).with_name("prueba_shadowmask.w3d")
    names = [f"whisk-{token}.{i}.w3d" for i in range(2)]
    adb("shell", "am", "force-stop", "com.whisk3d")
    try:
        first_pid = None
        for name in names:
            path = f"/sdcard/Download/{name}"
            adb("push", str(fixture), path)
            adb("shell", "am", "broadcast", "-a", "android.intent.action.MEDIA_SCANNER_SCAN_FILE",
                "-d", "file://" + path)

            def lookup():
                listing = adb("shell", "content", "query", "--uri", collection, "--projection", "_id:_display_name")
                return re.search(r"_id=(\d+), _display_name=" + re.escape(name), listing)

            document = collection + "/" + wait_for(lookup, name).group(1)
            adb("shell", "am", "start", "-W", "--grant-read-uri-permission", "-p", "com.whisk3d",
                "-a", "android.intent.action.VIEW", "-d", document, "-t", "application/octet-stream")

            def opened():
                log = adb("logcat", "-d", "-s", "Whisk3D:I")
                return any("[W3D] abierto " in line and name + " (" in line for line in log.splitlines())

            wait_for(opened, "El editor no cargó " + name)
            pid = adb("shell", "pidof", "com.whisk3d").strip()
            assert pid and (first_pid is None or first_pid == pid)
            first_pid = pid
    finally:
        for name in names:
            adb("shell", "rm", "-f", "/sdcard/Download/" + name)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("serial", help="por ejemplo emulator-5554")
    test(parser.parse_args().serial)
