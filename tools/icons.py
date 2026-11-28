"""Dessine les icones de l'appli (Pillow) : python3 tools/icons.py

- DriverSD-Neo-Custom.ico : icone de l'exe (Neo stylise sur une tuile sombre).
- tray-dark.ico / tray-light.ico : zone de notification, barre des taches sombre / claire.
- tray-dark-update.ico / tray-light-update.ico : les memes avec le point rouge d'une mise a jour.
- res/act-*.png : icones par defaut des actions (96 x 96), dessinees sur la touche quand
  l'utilisateur n'en a pas choisi. Memes traces que les pictogrammes de la page de reglage.
"""
import pathlib

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
SS = 8                      # sur-echantillonnage : geometrie entiere a la taille finale, coins lisses

TILE = (30, 30, 31, 255)    # #1E1E1F, le Neo
KEY = (237, 237, 234, 255)  # #EDEDEA
ACCENT = (59, 107, 224, 255)
WHITE = (255, 255, 255, 255)
INK = (27, 27, 26, 255)

# Neo stylise : 4 x 2 touches et l'Infobar. (touche, ecart, hauteur de barre, ecart avant la barre)
TRAY = {16: (3, 1, 2, 2), 20: (4, 1, 2, 2), 24: (5, 1, 3, 2), 32: (6, 2, 3, 3), 48: (9, 3, 4, 5), 256: (48, 16, 20, 28)}
APP = {16: (2, 1, 1, 1), 24: (4, 1, 2, 2), 32: (5, 1, 2, 2), 48: (7, 2, 3, 3), 256: (40, 10, 16, 20)}


def glyph(d, x0, y0, k, g, bh, bg, s, key, bar):
    r = 0 if k < 6 else k * s // 5
    for row in range(2):
        for col in range(4):
            x, y = x0 + col * (k + g), y0 + row * (k + g)
            d.rounded_rectangle([x * s, y * s, (x + k) * s - 1, (y + k) * s - 1], radius=r, fill=key)
    bw = 2 * k + g
    bx, by = x0 + k + g, y0 + 2 * k + g + bg
    d.rounded_rectangle([bx * s, by * s, (bx + bw) * s - 1, (by + bh) * s - 1], radius=0 if bh < 4 else bh * s // 3, fill=bar)


def size_wh(k, g, bh, bg):
    return 4 * k + 3 * g, 2 * k + g + bg + bh


RED = (229, 72, 77, 255)   # #E5484D : pastille de mise a jour


def draw_tray(size, color, dot=False):
    k, g, bh, bg = TRAY[size]
    w, h = size_wh(k, g, bh, bg)
    im = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    glyph(ImageDraw.Draw(im), (size - w) // 2, (size - h) // 2, k, g, bh, bg, SS, color, color)
    if dot:   # point rouge en haut a droite, detoure d'un anneau transparent
        r = size * SS * 0.2
        cx, cy = size * SS - r, r
        ring = r + max(1, size // 16) * SS
        mask = Image.new("L", im.size, 0)
        ImageDraw.Draw(mask).ellipse([cx - ring, cy - ring, cx + ring, cy + ring], fill=255)
        im.paste((0, 0, 0, 0), (0, 0), mask)
        ImageDraw.Draw(im).ellipse([cx - r, cy - r, cx + r, cy + r], fill=RED)
    return im.resize((size, size), Image.Resampling.BOX)


def draw_app(size):
    k, g, bh, bg = APP[size]
    w, h = size_wh(k, g, bh, bg)
    im = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, size * SS - 1, size * SS - 1], radius=size * SS * 22 // 100, fill=TILE)
    glyph(d, (size - w) // 2, (size - h) // 2, k, g, bh, bg, SS, KEY, ACCENT)
    return im.resize((size, size), Image.Resampling.BOX)


def save_ico(path, frames):
    big = frames[-1]
    big.save(path, format="ICO", sizes=[f.size for f in frames], append_images=frames[:-1])


# ---- icones d'action : traces en unites de 20 (comme les SVG de la page), mis a l'echelle 96 ----
F, O, W = 3.8, 10, 6        # facteur, decalage, epaisseur du trait a 96 px


def P(*pts):
    return [((x * F + O) * 4, (y * F + O) * 4) for x, y in pts]


def stroke(d, pts, closed=False):
    if closed:
        pts = pts + pts[:1]
    d.line(pts, fill=KEY, width=W * 4, joint="curve")
    for x, y in (pts[0], pts[-1]):
        d.ellipse([x - W * 2, y - W * 2, x + W * 2, y + W * 2], fill=KEY)


def circle(d, cx, cy, r, fill=False):
    cx, cy, r = (cx * F + O) * 4, (cy * F + O) * 4, r * F * 4
    if fill:
        d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=KEY)
    else:
        d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=KEY, width=W * 4)


def arc(d, cx, cy, r, a0, a1):
    cx, cy, r = (cx * F + O) * 4, (cy * F + O) * 4, r * F * 4
    d.arc([cx - r, cy - r, cx + r, cy + r], a0, a1, fill=KEY, width=W * 4)


def act_open(d):
    stroke(d, P((8, 4), (4, 4), (4, 16), (16, 16), (16, 12)))
    stroke(d, P((11, 4), (16, 4), (16, 9)))
    stroke(d, P((16, 4), (9, 11)))


def act_hotkey(d):
    x0, y0, x1, y1 = [(v * F + O) * 4 for v in (2.5, 5, 17.5, 15)]
    d.rounded_rectangle([x0, y0, x1, y1], radius=2 * F * 4, outline=KEY, width=W * 4)
    stroke(d, P((6, 12), (14, 12)))
    for x in (6, 10, 14):
        circle(d, x, 8.5, 0.9, fill=True)


def act_scene(d):
    circle(d, 10, 10, 7)
    circle(d, 10, 10, 3)


def act_record(d):
    circle(d, 10, 10, 7)
    circle(d, 10, 10, 3.2, fill=True)


def act_stream(d):
    circle(d, 10, 10, 1.8, fill=True)
    for r in (4.5, 7.5):
        arc(d, 10, 10, r, -40, 40)
        arc(d, 10, 10, r, 140, 220)


def act_mute(d):
    stroke(d, P((3, 7.5), (6, 7.5), (10, 4), (10, 16), (6, 12.5), (3, 12.5)), closed=True)
    arc(d, 10, 10, 3.5, -45, 45)
    arc(d, 10, 10, 6.5, -45, 45)


def act_folder(d):
    stroke(d, P((3, 5), (8, 5), (10, 7), (17, 7), (17, 15), (3, 15)), closed=True)


ACTIONS = {"open": act_open, "hotkey": act_hotkey, "scene": act_scene, "record": act_record,
           "stream": act_stream, "mute": act_mute, "folder": act_folder}


def main():
    save_ico(ROOT / "DriverSD-Neo-Custom.ico", [draw_app(s) for s in (16, 24, 32, 48, 256)])
    save_ico(ROOT / "tray-dark.ico", [draw_tray(s, WHITE) for s in (16, 20, 24, 32, 48, 256)])
    save_ico(ROOT / "tray-light.ico", [draw_tray(s, INK) for s in (16, 20, 24, 32, 48, 256)])
    save_ico(ROOT / "tray-dark-update.ico", [draw_tray(s, WHITE, True) for s in (16, 20, 24, 32, 48, 256)])
    save_ico(ROOT / "tray-light-update.ico", [draw_tray(s, INK, True) for s in (16, 20, 24, 32, 48, 256)])
    res = ROOT / "res"
    res.mkdir(exist_ok=True)
    for name, fn in ACTIONS.items():
        im = Image.new("RGBA", (96 * 4, 96 * 4), (0, 0, 0, 0))
        fn(ImageDraw.Draw(im))
        im.resize((96, 96), Image.Resampling.LANCZOS).save(res / f"act-{name}.png", optimize=True)
    print("icones ecrites")


if __name__ == "__main__":
    main()
