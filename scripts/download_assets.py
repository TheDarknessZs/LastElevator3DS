#!/usr/bin/env python3
"""Descarga los archivos originales de The Last Elevator desde la pagina de su creador.

Uso:  python scripts/download_assets.py game_files

Los archivos (imagenes y sonidos) son de tesaguridesu. Este script los baja de su pagina
publica, igual que lo haria tu navegador, para que puedas armar el port en tu propia PC.
"""
import json
import os
import sys
import urllib.request

BASE = "https://tesaguridesu.com/games/fiftieth-floor/"


def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (LastElevator3DS asset downloader)"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return r.read()


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "game_files"
    os.makedirs(out, exist_ok=True)
    manifest = fetch(BASE + "manifest.json")
    with open(os.path.join(out, "manifest.json"), "wb") as f:
        f.write(manifest)
    assets = json.loads(manifest)["assets"]
    print(f"{len(assets)} archivos para descargar")
    for i, a in enumerate(assets, 1):
        dest = os.path.join(out, a["path"])
        if os.path.exists(dest) and os.path.getsize(dest) > 0:
            continue
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as f:
            f.write(fetch(BASE + a["path"]))
        print(f"[{i}/{len(assets)}] {a['path']}")
    print("Listo. Ahora corre: python scripts/prepare_assets.py", out)


if __name__ == "__main__":
    main()
