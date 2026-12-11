"""Generates the Audio Kolektyw Controller logo (branding/virgil.svg) and its
raster variants. The file names stay virgil.* so the build files need no change.

Concept: an "AK" monogram drawn as neon tubes, inside a ring of glowing LED
lights that runs like a level meter from cyan through violet to magenta.
The glow is layered strokes and radial gradients (no SVG filters), so every
renderer, cairosvg included, draws it the same way.
Run: python3 branding/make_logo.py   (needs cairosvg and Pillow)
"""
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
CX, CY = 256, 256


def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def hexc(c):
    return "#%02x%02x%02x" % c


CYAN, VIOLET, MAGENTA = (0, 229, 255), (140, 82, 255), (255, 46, 190)


def ring_color(t):
    return lerp(CYAN, VIOLET, t * 2) if t < 0.5 else lerp(VIOLET, MAGENTA, (t - 0.5) * 2)


def leds(lit=0.78):
    # 28 lights on a 270-degree arc, open at the bottom like a meter; the
    # first `lit` share glow, the rest are dark glass.
    out, defs = [], []
    n, r = 28, 196
    for i in range(n):
        t = i / (n - 1)
        a = math.radians(135 + 270 * t)
        x, y = CX + r * math.cos(a), CY + r * math.sin(a)
        c = hexc(ring_color(t))
        if t <= lit:
            defs.append(f'<radialGradient id="h{i}"><stop offset="0" stop-color="{c}" stop-opacity="0.75"/>'
                        f'<stop offset="0.35" stop-color="{c}" stop-opacity="0.28"/>'
                        f'<stop offset="1" stop-color="{c}" stop-opacity="0"/></radialGradient>')
            out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="26" fill="url(#h{i})"/>')
            out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="8.5" fill="{c}"/>')
            out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="4.2" fill="#ffffff" fill-opacity="0.9"/>')
        else:
            out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="8.5" fill="#1b1e33" stroke="#2c3050" stroke-width="2"/>')
    return "\n".join(defs), "\n".join(out)


# "AK" as neon tube strokes.
A_PATH = "M150,338 L206,170 L262,338 M170,282 L242,282"
K_PATH = "M290,170 L290,338 M370,170 L296,256 L374,338"


def neon(path, color):
    layers = [(46, 0.07), (32, 0.12), (22, 0.22), (15, 0.45)]
    out = [f'<path d="{path}" fill="none" stroke="{color}" stroke-opacity="{o}" stroke-width="{w}" '
           f'stroke-linecap="round" stroke-linejoin="round"/>' for w, o in layers]
    out.append(f'<path d="{path}" fill="none" stroke="#ffffff" stroke-width="7" '
               f'stroke-linecap="round" stroke-linejoin="round"/>')
    return "\n".join(out)


def svg(background=True):
    led_defs, led_marks = leds()
    bg = ""
    if background:
        bg = ('<rect width="512" height="512" rx="112" fill="url(#bg)"/>'
              '<circle cx="256" cy="256" r="230" fill="url(#aura)"/>')
    return f'''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 512 512" width="512" height="512">
<defs>
  <radialGradient id="bg" cx="50%" cy="42%" r="75%">
    <stop offset="0" stop-color="#1a1638"/><stop offset="0.6" stop-color="#0d0c1f"/><stop offset="1" stop-color="#05050c"/>
  </radialGradient>
  <radialGradient id="aura" cx="50%" cy="50%" r="50%">
    <stop offset="0" stop-color="#8c52ff" stop-opacity="0.22"/><stop offset="1" stop-color="#8c52ff" stop-opacity="0"/>
  </radialGradient>
  {led_defs}
</defs>
{bg}
{led_marks}
{neon(A_PATH, "#00e5ff")}
{neon(K_PATH, "#ff2ebe")}
</svg>
'''


if __name__ == "__main__":
    import io
    import cairosvg
    from PIL import Image
    with open(os.path.join(HERE, "virgil.svg"), "w") as f:
        f.write(svg())
    with open(os.path.join(HERE, "virgil-mark.svg"), "w") as f:
        f.write(svg(background=False))
    cairosvg.svg2png(bytestring=svg().encode(), write_to=os.path.join(HERE, "virgil-512.png"),
                     output_width=512, output_height=512)
    # Platform icons: Windows .ico, macOS .icns, Linux hicolor PNG.
    imgs = {}
    for n in [16, 24, 32, 48, 64, 128, 256, 512, 1024]:
        png = cairosvg.svg2png(bytestring=svg().encode(), output_width=n, output_height=n)
        imgs[n] = Image.open(io.BytesIO(png)).convert("RGBA")
    imgs[256].save(os.path.join(HERE, "virgil.ico"),
                   sizes=[(n, n) for n in (16, 24, 32, 48, 64, 128, 256)])
    imgs[1024].save(os.path.join(HERE, "virgil.icns"))
    imgs[256].save(os.path.join(HERE, "virgil-256.png"))
    print("wrote branding/virgil.svg, virgil-mark.svg, virgil-{256,512}.png, virgil.ico, virgil.icns")
