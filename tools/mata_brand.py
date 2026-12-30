"""MataGram branding, applied on the CI machine before the build.

Usage: python mata_brand.py <path to the tdesktop checkout>
"""
import colorsys
import pathlib
import re
import sys

ROOT = pathlib.Path(sys.argv[1])
ART = ROOT / "Telegram" / "Resources" / "art"
PALETTE = ROOT / "Telegram" / "lib_ui" / "ui" / "colors.palette"
LOGO = ART / "mata_logo.jpg"
GREEN_HUE = 135 / 360


def to_green(match):
    value = match.group(1)
    r, g, b = (int(value[i:i + 2], 16) / 255 for i in (0, 2, 4))
    h, l, s = colorsys.rgb_to_hls(r, g, b)
    if not (185 / 360 <= h <= 225 / 360 and s > 0.3):
        return match.group(0)
    r, g, b = colorsys.hls_to_rgb(GREEN_HUE, l * 0.85, s * 0.7)
    rgb = "".join("%02x" % round(c * 255) for c in (r, g, b))
    return "#" + rgb + value[6:]


def recolor():
    lines = PALETTE.read_text(encoding="utf-8").split("\n")
    result = []
    for line in lines:
        # Sender name and avatar colors must stay different from each other.
        if not line.startswith("historyPeer"):
            code, sep, comment = line.partition("//")
            code = re.sub(r"#([0-9a-fA-F]{8}|[0-9a-fA-F]{6})\b", to_green, code)
            line = code + sep + comment
        result.append(line)
    PALETTE.write_text("\n".join(result), encoding="utf-8", newline="\n")


def icons():
    if not LOGO.exists():
        print("mata_logo.jpg not found, keeping the original icons")
        return
    from PIL import Image
    logo = Image.open(LOGO).convert("RGBA")

    def resized(size):
        return logo.resize((size, size), Image.LANCZOS)

    for size in (16, 32, 48, 64, 128, 256, 512):
        resized(size).save(ART / f"icon{size}.png")
        resized(size * 2).save(ART / f"icon{size}@2x.png")
    resized(1024).save(ART / "icon_round512@2x.png")
    resized(256).save(ART / "logo_256.png")
    resized(256).save(ART / "logo_256_no_margin.png")
    resized(256).save(
        ART / "icon256.ico",
        sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])


recolor()
icons()
