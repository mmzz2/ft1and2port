"""공개판 앱 아이콘 (원작 아이콘을 쓰지 않음, docs/PUBLIC_DIST_PLAN.md 6절): 남색 바탕에 "FT1"/"FT2"와 "Port".

    python tools/make_pub_icon.py     # platform/android/app/src/ft1pub/res, ft2pub/res

글꼴은 Noto Sans KR Bold (work/third_party/fonts, OFL. python scripts/setup.py --noto). 적응형 아이콘(전경 108dp, 원형 마스크 안 약 66dp)과
이전 기기용 정사각 아이콘을 만든다.
"""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parent.parent
FONT = REPO / "work" / "third_party" / "fonts" / "Noto_Sans_KR" / "static" / "NotoSansKR-Bold.ttf"
BG = (28, 44, 92)
FG = (255, 255, 255)
SUB = (250, 200, 80)
DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}

ADAPTIVE = """<?xml version="1.0" encoding="utf-8"?>
<!-- 공개판 아이콘 (tools/make_pub_icon.py): 남색 바탕에 글자. 원작 아이콘은 쓰지 않는다 -->
<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">
    <background android:drawable="@color/ic_launcher_background" />
    <foreground android:drawable="@mipmap/ic_launcher_foreground" />
</adaptive-icon>
"""
COLORS = """<?xml version="1.0" encoding="utf-8"?>
<resources>
    <color name="ic_launcher_background">#1C2C5C</color>
</resources>
"""


def glyphs(size: int, label: str, scale: float, transparent: bool) -> Image.Image:
    """size × size 그림. 글자는 가운데 scale(한 변 비율) 안에"""
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0) if transparent else BG + (255,))
    d = ImageDraw.Draw(im)
    big = ImageFont.truetype(str(FONT), int(size * scale * 0.42))
    small = ImageFont.truetype(str(FONT), int(size * scale * 0.2))
    bw = d.textlength(label, font=big)
    sw = d.textlength("Port", font=small)
    top = size / 2 - size * scale * 0.34
    d.text(((size - bw) / 2, top), label, font=big, fill=FG)
    d.text(((size - sw) / 2, top + size * scale * 0.48), "Port", font=small, fill=SUB)
    return im


def main() -> None:
    for game, label in (("ft1", "FT1"), ("ft2", "FT2")):
        res = REPO / "platform" / "android" / "app" / "src" / f"{game}pub" / "res"
        for name, k in DENSITIES.items():
            out = res / f"mipmap-{name}"
            out.mkdir(parents=True, exist_ok=True)
            legacy = glyphs(round(48 * k * 4), label, 0.9, False).resize((round(48 * k),) * 2, Image.LANCZOS)
            legacy.save(out / "ic_launcher.png")
            fg = glyphs(round(108 * k * 4), label, 0.6, True).resize((round(108 * k),) * 2, Image.LANCZOS)
            fg.save(out / "ic_launcher_foreground.png")
        (res / "mipmap-anydpi-v26").mkdir(exist_ok=True)
        (res / "mipmap-anydpi-v26" / "ic_launcher.xml").write_text(ADAPTIVE, encoding="utf-8")
        (res / "values").mkdir(exist_ok=True)
        (res / "values" / "ic_launcher_background.xml").write_text(COLORS, encoding="utf-8")


if __name__ == "__main__":
    main()
