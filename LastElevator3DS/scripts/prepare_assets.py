#!/usr/bin/env python3
"""Convierte los archivos originales de The Last Elevator al formato de la 3DS.

Uso:  python scripts/prepare_assets.py game_files [carpeta_del_proyecto]

Necesita:  pip install pillow numpy

Genera:
  gfx/*.png y gfx/*.t3s      imagenes reducidas (tex3ds las convierte al compilar)
  romfs/audio/*.bin          sonidos en PCM 16 bits, mono, 24 kHz
  resources/icon.png, banner.png, banner.wav   para el instalador .cia
"""
import os
import shutil
import sys
import wave

import numpy as np
from PIL import Image, ImageChops, ImageDraw

W, H = 400, 225

# ------------------------------------------------------------------ utilidades
BAYER = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=np.float32) + .5) / 16.0


def q4(im):
    """Reduce a 4 bits por canal con tramado, para ahorrar memoria en la 3DS."""
    a = np.array(im).astype(np.float32)
    h, w, _ = a.shape
    th = np.tile(BAYER, (h // 4 + 1, w // 4 + 1))[:h, :w]
    out = np.empty_like(a)
    for c in range(3):
        out[:, :, c] = np.clip(np.floor(a[:, :, c] / 17.0 + th), 0, 15) * 17
    out[:, :, 3] = np.clip(np.round(a[:, :, 3] / 17.0), 0, 15) * 17
    out[:, :, :3][out[:, :, 3] == 0] = 0
    return Image.fromarray(out.astype(np.uint8), "RGBA")


def write_t3s(path, names, fmt):
    with open(path, "w") as f:
        f.write(f"--atlas -f {fmt} -z auto\n" + "\n".join(names) + "\n")


def load_rgba(path, size):
    return Image.open(path).convert("RGBA").resize(size, Image.LANCZOS)


# ------------------------------------------------------------------ pasillos y puertas
def make_halls(art, gfx):
    halls = [("office", "office-v2.png"), ("ward", "ward-v2.png"), ("service", "service-v2.png"),
             ("apartment", "apartment-v7.png"), ("archive", "archive-v7.png"), ("hotel", "hotel-v7.png"),
             ("plant", "plant-v7.png"), ("exitlobby", "exit-lobby-v5.png")]
    for name, src in halls:
        im = load_rgba(os.path.join(art, src), (W, H))
        im.putalpha(255)
        im.save(os.path.join(gfx, name + ".png"))
    write_t3s(os.path.join(gfx, "halls1.t3s"), [n + ".png" for n, _ in halls[:4]], "rgba")
    write_t3s(os.path.join(gfx, "halls2.t3s"), [n + ".png" for n, _ in halls[4:]], "rgba")


def make_layers(art, gfx):
    S = 4
    portal = [[.211, -.01], [.668, -.01], [.646, 1.01], [.235, 1.01]]
    leaves = [[[.2, -.01], [.439, -.01], [.448, 1.01], [.24, 1.01]], [[.439, -.01], [.681, -.01], [.659, 1.01], [.448, 1.01]]]
    windows = [[[.235, -.01], [.374, -.01], [.382, .603], [.277, .606]], [[.498, -.01], [.638, -.01], [.619, .604], [.502, .605]]]

    def mask(fill, cut=()):
        m = Image.new("L", (W * S, H * S), 0)
        d = ImageDraw.Draw(m)
        for p in fill:
            d.polygon([(x * W * S, y * H * S) for x, y in p], fill=255)
        for p in cut:
            d.polygon([(x * W * S, y * H * S) for x, y in p], fill=0)
        return m.resize((W, H), Image.LANCZOS)

    cabin = load_rgba(os.path.join(art, "cabin-v2.png"), (W, H))
    for i, n in enumerate(["leaf_l", "leaf_r"]):
        im = cabin.copy()
        im.putalpha(mask([leaves[i]], [windows[i]]))
        im.save(os.path.join(gfx, n + ".png"))
    office = load_rgba(os.path.join(art, "office-v2.png"), (W, H))
    office.putalpha(ImageChops.invert(mask([portal])))
    office.save(os.path.join(gfx, "frame.png"))
    write_t3s(os.path.join(gfx, "layers.t3s"), ["leaf_l.png", "leaf_r.png", "frame.png"], "rgba")


def make_logos(art, gfx):
    names = [("logo-en", "logo_en"), ("logo-ja", "logo_ja"), ("logo-ko", "logo_ko"),
             ("logo-zh-Hans", "logo_zhs"), ("logo-zh-Hant", "logo_zht")]
    for src, dst in names:
        load_rgba(os.path.join(art, src + ".png"), (300, 80)).save(os.path.join(gfx, dst + ".png"))
    write_t3s(os.path.join(gfx, "logos.t3s"), [d + ".png" for _, d in names], "rgba")


# ------------------------------------------------------------------ personajes
def make_humans(strides, gfx):
    widths = []
    for n in range(10):
        sheet = Image.open(os.path.join(strides, f"human-{n}.webp")).convert("RGBA")
        cw, ch = sheet.width // 10, sheet.height // 4
        tw = round(cw * .75)
        widths.append(tw)
        names = []
        for i in range(40):
            cx, cy = i % 10, i // 10
            cell = sheet.crop((cx * cw, cy * ch, (cx + 1) * cw, (cy + 1) * ch)).resize((tw, 168), Image.LANCZOS)
            nm = f"hum{n}_{i:02d}.png"
            cell.save(os.path.join(gfx, nm))
            names.append(nm)
        write_t3s(os.path.join(gfx, f"hum{n}a.t3s"), names[:20], "rgba4444")
        write_t3s(os.path.join(gfx, f"hum{n}b.t3s"), names[20:], "rgba4444")
    print("anchos de las personas (deben coincidir con source/humans.h):", widths)


MON_TYPES = [("hasshaku", 16), ("zombie", 12), ("red-woman", 12), ("anomaly", 12), ("sack-head", 12),
             ("split-face", 12), ("mirror-face", 16), ("many-eyes", 12), ("long-arms", 12),
             ("back-bent", 12), ("moth-host", 12), ("crawler", 12), ("runner-0", 12)]


def make_monsters(strides, gfx):
    widths = []
    for t, (name, cols) in enumerate(MON_TYPES):
        sheet = Image.open(os.path.join(strides, name + ".webp")).convert("RGBA")
        cw, ch = sheet.width // cols, sheet.height // 13
        tw, th = round(cw * .5), 136
        widths.append(tw)
        for r in range(13):
            names = []
            for c in range(cols):
                cell = sheet.crop((c * cw, r * ch, (c + 1) * cw, (r + 1) * ch)).resize((tw, th), Image.LANCZOS)
                nm = f"m{t}_r{r:02d}_{c:02d}.png"
                q4(cell).save(os.path.join(gfx, nm), optimize=True)
                names.append(nm)
            write_t3s(os.path.join(gfx, f"m{t}_r{r:02d}.t3s"), names, "rgba4444")
    print("anchos de los monstruos (deben coincidir con source/monsters.h):", widths)


def make_mimics(strides, gfx):
    sets = ["mimic-spiral-0", "mimic-spiral-1", "mimic-brain-0", "mimic-brain-1", "mimic-neck-0",
            "mimic-neck-1", "mimic-mouth-0", "mimic-mouth-1", "mimic-veil-8"]
    for s, name in enumerate(sets):
        sheet = Image.open(os.path.join(strides, name + ".webp")).convert("RGBA")
        cw, ch = sheet.width // 12, sheet.height // 12
        for r in range(12):
            names = []
            for c in range(12):
                cell = sheet.crop((c * cw, r * ch, (c + 1) * cw, (r + 1) * ch)).resize((cw // 2, ch // 2), Image.LANCZOS)
                nm = f"x{s}_r{r:02d}_{c:02d}.png"
                q4(cell).save(os.path.join(gfx, nm), optimize=True)
                names.append(nm)
            write_t3s(os.path.join(gfx, f"x{s}_r{r:02d}.t3s"), names, "rgba4444")


def make_specials(strides, gfx):
    for s, name in enumerate(["boilerman", "three-faces"]):
        sheet = Image.open(os.path.join(strides, name + ".webp")).convert("RGBA")
        for r in range(12):
            names = []
            for c in range(12):
                if r < 8:      # figura corriendo, 320x360
                    cell = sheet.crop((c * 320, r * 360, (c + 1) * 320, (r + 1) * 360)).resize((160, 180), Image.LANCZOS)
                else:          # ataque a pantalla completa, 320x180
                    y0 = 8 * 360 + (r - 8) * 180
                    cell = sheet.crop((c * 320, y0, (c + 1) * 320, y0 + 180)).resize((240, 135), Image.LANCZOS)
                nm = f"s{s}_r{r:02d}_{c:02d}.png"
                q4(cell).save(os.path.join(gfx, nm), optimize=True)
                names.append(nm)
            write_t3s(os.path.join(gfx, f"s{s}_r{r:02d}.t3s"), names, "rgba4444")


# ------------------------------------------------------------------ sonido e icono
def make_audio(game, romfs_audio):
    os.makedirs(romfs_audio, exist_ok=True)
    src = os.path.join(game, "audio")
    for fn in sorted(os.listdir(src)):
        if not fn.endswith(".wav"):
            continue
        w = wave.open(os.path.join(src, fn))
        ch, n = w.getnchannels(), w.getnframes()
        d = np.frombuffer(w.readframes(n), dtype="<i2").astype(np.int32)
        if ch == 2:
            d = d.reshape(-1, 2).mean(axis=1)
        d = np.clip(d, -32768, 32767).astype("<i2")
        with open(os.path.join(romfs_audio, fn[:-4] + ".bin"), "wb") as f:
            f.write(d.tobytes())


def make_resources(gfx, game, res):
    os.makedirs(res, exist_ok=True)
    base = Image.new("RGBA", (W, H), (0, 0, 0, 255))
    for n in ("archive", "leaf_l", "leaf_r", "frame"):
        base.alpha_composite(Image.open(os.path.join(gfx, n + ".png")).convert("RGBA"), (0, 0))
    base.crop((75, 0, 300, 225)).resize((48, 48), Image.LANCZOS).save(os.path.join(res, "icon.png"))
    ban = base.resize((256, 144), Image.LANCZOS).crop((0, 8, 256, 136)).convert("RGBA")
    ban.alpha_composite(Image.open(os.path.join(gfx, "logo_en.png")).convert("RGBA").resize((210, 56), Image.LANCZOS), (23, 36))
    ban.save(os.path.join(res, "banner.png"))
    shutil.copy(os.path.join(game, "audio", "arrive.wav"), os.path.join(res, "banner.wav"))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    game = sys.argv[1]
    proj = sys.argv[2] if len(sys.argv) > 2 else "."
    art = os.path.join(game, "art")
    strides = os.path.join(art, "strides")
    gfx = os.path.join(proj, "gfx")
    os.makedirs(gfx, exist_ok=True)
    steps = [("pasillos", lambda: make_halls(art, gfx)), ("puertas", lambda: make_layers(art, gfx)),
             ("logos", lambda: make_logos(art, gfx)), ("personas", lambda: make_humans(strides, gfx)),
             ("monstruos", lambda: make_monsters(strides, gfx)), ("imitadores", lambda: make_mimics(strides, gfx)),
             ("gigante y tres caras", lambda: make_specials(strides, gfx)),
             ("sonido", lambda: make_audio(game, os.path.join(proj, "romfs", "audio"))),
             ("icono y banner", lambda: make_resources(gfx, game, os.path.join(proj, "resources")))]
    for name, fn in steps:
        print("->", name)
        fn()
    print("Listo. Ahora compila con make (en MSYS2 de devkitPro).")


if __name__ == "__main__":
    main()
