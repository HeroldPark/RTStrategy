#!/usr/bin/env python3
"""게임의 그림과 소리를 코드로 만든다 (모두 이 저장소의 원본). 결과는 assets/에 저장해 커밋한다.

사용: python3 tools/gen_assets.py   (Pillow 필요)
"""
import math
import pathlib
import random
import struct
import wave

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent / "assets"
SS = 4  # 크게 그린 뒤 줄여서 계단 현상을 없앤다
TEAMS = [(88, 176, 250), (232, 86, 80)]
INK = (16, 20, 28, 255)


def shade(color, factor):
    return tuple(max(0, min(255, int(c * factor))) for c in color) + (255,)


def rotated(points, angle, cx, cy):
    c, s = math.cos(angle), math.sin(angle)
    return [((cx + x * c - y * s) * SS, (cy + x * s + y * c) * SS) for x, y in points]


def circle(d, angle, cx, cy, x, y, r, fill, outline=INK):
    (px, py), = rotated([(x, y)], angle, cx, cy)
    d.ellipse([px - r * SS, py - r * SS, px + r * SS, py + r * SS], fill=fill, outline=outline, width=SS)


def unit(kind, team, direction, frame):
    """위에서 본 유닛. 기본은 오른쪽(+x)을 향하고, frame 0=정지 1,2=걷기 3=공격."""
    size = 48
    img = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    a = direction * math.pi / 4
    cx = cy = size / 2
    step = {0: 0, 1: 4, 2: -4, 3: 1}[frame]
    r = 14 if kind == "soldier" else 11
    color = TEAMS[team]

    for side in (-1, 1):  # 발
        circle(d, a, cx, cy, step * side, side * r * 0.55, r * 0.3, shade(color, 0.45))

    reach = 8 if frame == 3 else 0
    if kind == "soldier" and team == 0:  # 강습 보병(아군): 각진 파워아머 + 소총 + 등 추진기
        pack = [(-r * 0.95, -r * 0.4), (-r * 0.55, -r * 0.4), (-r * 0.55, r * 0.4), (-r * 0.95, r * 0.4)]
        d.polygon(rotated(pack, a, cx, cy), fill=shade(color, 0.5), outline=INK, width=SS)
        for side in (-1, 1):
            circle(d, a, cx, cy, -r * 0.78, side * r * 0.22, r * 0.14, shade(color, 0.3))  # 제트팩 노즐

        body = [(-r * 0.6, -r * 0.7), (r * 0.25, -r * 0.7), (r * 0.4, -r * 0.45),
                (r * 0.4, r * 0.45), (r * 0.25, r * 0.7), (-r * 0.6, r * 0.7)]
        d.polygon(rotated(body, a, cx, cy), fill=shade(color, 0.85), outline=INK, width=SS)

        for side in (-1, 1):  # 어깨 패드
            pad = [(-r * 0.15, side * r * 0.55), (r * 0.25, side * r * 0.55),
                   (r * 0.25, side * r * 1.0), (-r * 0.15, side * r * 1.0)]
            d.polygon(rotated(pad, a, cx, cy), fill=shade(color, 1.1), outline=INK, width=SS)

        d.line(rotated([(-r * 0.3, 0), (r * 0.1, 0)], a, cx, cy), fill=shade(color, 1.4), width=2 * SS)  # 흉갑 장식

        d.line(rotated([(-r * 0.1, r * 0.55), (r + 2 + reach, r * 0.5)], a, cx, cy), fill=(60, 64, 72, 255), width=3 * SS)
        stock = [(-r * 0.35, r * 0.4), (-r * 0.05, r * 0.4), (-r * 0.05, r * 0.65), (-r * 0.35, r * 0.65)]
        d.polygon(rotated(stock, a, cx, cy), fill=(40, 42, 48, 255), outline=INK, width=SS)
        muzzle = [(r + reach, r * 0.38), (r + 6 + reach, r * 0.5), (r + reach, r * 0.62)]
        d.polygon(rotated(muzzle, a, cx, cy), fill=(250, 210, 90, 255), outline=INK)
    elif kind == "soldier":  # 돌격 전사(적군): 각진 실루엣 + 어깨 장식 + 에너지 블레이드
        body = [(r * 0.55, 0), (r * 0.1, -r * 0.65), (-r * 0.55, -r * 0.35),
                (-r * 0.7, 0), (-r * 0.55, r * 0.35), (r * 0.1, r * 0.65)]
        d.polygon(rotated(body, a, cx, cy), fill=shade(color, 0.85), outline=(150, 120, 40, 255), width=SS)
        d.line(rotated([(r * 0.1, -r * 0.65), (-r * 0.55, -r * 0.35)], a, cx, cy), fill=(200, 170, 90, 255), width=2 * SS)
        d.line(rotated([(r * 0.1, r * 0.65), (-r * 0.55, r * 0.35)], a, cx, cy), fill=(200, 170, 90, 255), width=2 * SS)

        for side in (-1, 1):  # 어깨 위로 솟은 뾰족한 장식
            spike = [(-r * 0.1, side * r * 0.5), (r * 0.15, side * r * 0.95), (r * 0.35, side * r * 0.55)]
            d.polygon(rotated(spike, a, cx, cy), fill=(200, 170, 90, 255), outline=INK, width=SS)

        tipx = r * 0.9 + reach  # 사이오닉 블레이드: 옅은 글로우 + 가는 발광 날
        glow = [(r * 0.3, -r * 0.22), (tipx, -r * 0.07), (tipx + 3, 0), (tipx, r * 0.07), (r * 0.3, r * 0.22)]
        d.polygon(rotated(glow, a, cx, cy), fill=(120, 230, 255, 90))
        blade = [(r * 0.35, -r * 0.08), (tipx, -r * 0.025), (tipx + 4, 0), (tipx, r * 0.025), (r * 0.35, r * 0.08)]
        d.polygon(rotated(blade, a, cx, cy), fill=(215, 250, 255, 255))
    else:  # worker: 몸통 + 곡괭이
        body = [(-r * 0.6, -r * 0.95), (r * 0.35, -r * 0.8), (r * 0.35, r * 0.8), (-r * 0.6, r * 0.95)]
        d.polygon(rotated(body, a, cx, cy), fill=shade(color, 0.85), outline=INK, width=SS)
        d.line(rotated([(-2, r * 0.8), (r + 3 + reach, r * 0.8)], a, cx, cy), fill=(160, 118, 70, 255), width=2 * SS)
        head = [(r + 1 + reach, r * 0.8 - 6), (r + 5 + reach, r * 0.8), (r + 1 + reach, r * 0.8 + 6)]
        d.line(rotated(head, a, cx, cy), fill=(205, 210, 220, 255), width=2 * SS)

    head_r = r * 0.4 if kind == "soldier" else r * 0.52  # 솔저는 머리를 작게 해 아머 실루엣이 드러나게 한다
    circle(d, a, cx, cy, 0, 0, head_r, shade(color, 1.15))  # 머리
    visor = [(r * 0.2, -r * 0.28), (r * 0.46, 0), (r * 0.2, r * 0.28)]
    d.line(rotated(visor, a, cx, cy), fill=INK, width=2 * SS)
    return img.resize((size, size), Image.LANCZOS)


def units_sheet():
    sheet = Image.new("RGBA", (48 * 8, 48 * 16), (0, 0, 0, 0))
    row = 0
    for team in range(2):
        for kind in ("worker", "soldier"):
            for frame in range(4):
                for direction in range(8):
                    sheet.paste(unit(kind, team, direction, frame), (direction * 48, row * 48))
                row += 1
    sheet.save(ROOT / "sprites" / "units.png")


def building(kind, team):
    size = 128
    img = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    color = TEAMS[team]

    def box(x0, y0, x1, y1, fill, radius=6):
        d.rounded_rectangle([x0 * SS, y0 * SS, x1 * SS, y1 * SS], radius * SS, fill=fill, outline=INK, width=2 * SS)

    box(4, 4, 124, 124, (92, 98, 112, 255), 12)  # 기단
    if kind == "base":
        box(16, 16, 112, 112, shade(color, 0.7), 10)
        for x, y in ((8, 8), (96, 8), (8, 96), (96, 96)):
            box(x, y, x + 24, y + 24, shade(color, 1.0))
        d.ellipse([38 * SS, 38 * SS, 90 * SS, 90 * SS], fill=shade(color, 1.2), outline=INK, width=2 * SS)
        d.polygon([(64 * SS, 44 * SS), (80 * SS, 76 * SS), (48 * SS, 76 * SS)], fill=(245, 247, 250, 255))
    elif kind == "barracks":
        box(14, 22, 114, 106, shade(color, 0.65))
        for y in range(30, 100, 14):
            d.line([20 * SS, y * SS, 108 * SS, y * SS], fill=shade(color, 0.9), width=5 * SS)
        d.line([40 * SS, 40 * SS, 88 * SS, 88 * SS], fill=(235, 238, 244, 255), width=7 * SS)
        d.line([88 * SS, 40 * SS, 40 * SS, 88 * SS], fill=(235, 238, 244, 255), width=7 * SS)
    else:  # depot: 상자 네 개
        for x, y in ((14, 14), (68, 14), (14, 68), (68, 68)):
            box(x, y, x + 46, y + 46, shade(color, 0.8))
            d.line([(x + 6) * SS, (y + 6) * SS, (x + 40) * SS, (y + 40) * SS], fill=shade(color, 1.2), width=5 * SS)
    return img.resize((size, size), Image.LANCZOS)


def buildings_sheet():
    sheet = Image.new("RGBA", (128 * 3, 128 * 2), (0, 0, 0, 0))
    for team in range(2):
        for i, kind in enumerate(("base", "barracks", "depot")):
            sheet.paste(building(kind, team), (i * 128, team * 128))
    sheet.save(ROOT / "sprites" / "buildings.png")


def mine():
    size = 80
    img = Image.new("RGBA", (size * SS, size * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rng = random.Random(5)
    d.ellipse([4 * SS, 20 * SS, 76 * SS, 76 * SS], fill=(58, 66, 82, 255))
    for x, y, h in ((20, 52, 30), (56, 50, 36), (40, 40, 34), (30, 66, 22), (54, 68, 24)):
        w = h * 0.34
        base = shade((96, 205, 222), rng.uniform(0.85, 1.15))
        d.polygon([((x - w) * SS, y * SS), (x * SS, (y - h) * SS), ((x + w) * SS, y * SS), (x * SS, (y + 7) * SS)],
                  fill=base, outline=INK, width=SS)
        d.line([x * SS, (y - h) * SS, x * SS, (y + 7) * SS], fill=(220, 250, 255, 255), width=SS)
    img.resize((size, size), Image.LANCZOS).save(ROOT / "sprites" / "mine.png")


def tiles():
    sheet = Image.new("RGBA", (40 * 6, 40))
    rng = random.Random(11)
    for v in range(4):  # 땅 4종
        tile = Image.new("RGBA", (40, 40), (38, 46, 44, 255))
        d = ImageDraw.Draw(tile)
        for _ in range(26):
            x, y = rng.randrange(40), rng.randrange(40)
            g = rng.randrange(-8, 10)
            d.rectangle([x, y, x + rng.randrange(1, 4), y + rng.randrange(1, 3)], fill=(38 + g, 46 + g, 44 + g, 255))
        sheet.paste(tile, (v * 40, 0))
    for v in range(2):  # 벽 2종
        tile = Image.new("RGBA", (40, 40), (78, 72, 66, 255))
        d = ImageDraw.Draw(tile)
        for _ in range(7):
            x, y, r = rng.randrange(4, 36), rng.randrange(4, 36), rng.randrange(5, 11)
            g = rng.randrange(-14, 24)
            d.ellipse([x - r, y - r, x + r, y + r], fill=(108 + g, 100 + g, 90 + g, 255), outline=(48, 44, 40, 255))
        sheet.paste(tile, ((4 + v) * 40, 0))
    sheet.save(ROOT / "sprites" / "tiles.png")


RATE = 22050


def sound(name, parts, volume=0.5):
    """parts: (시작 주파수, 끝 주파수, 초, 잡음 비율) 목록."""
    rng = random.Random(name)
    samples = []
    for f0, f1, seconds, noise in parts:
        n = int(RATE * seconds)
        phase = 0.0
        for i in range(n):
            t = i / n
            phase += 2 * math.pi * (f0 + (f1 - f0) * t) / RATE
            envelope = min(1.0, i / (RATE * 0.005)) * (1.0 - t) ** 1.5
            value = math.sin(phase) * (1 - noise) + rng.uniform(-1, 1) * noise
            samples.append(int(32767 * volume * envelope * value))
    with wave.open(str(ROOT / "sounds" / f"{name}.wav"), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(struct.pack(f"<{len(samples)}h", *samples))


def sounds():
    sound("click", [(900, 700, 0.05, 0.0)], 0.3)
    sound("command", [(520, 520, 0.06, 0.0), (780, 780, 0.08, 0.0)], 0.35)
    sound("error", [(220, 180, 0.18, 0.1)], 0.4)
    sound("attack", [(300, 90, 0.09, 0.7)], 0.3)
    sound("ready", [(660, 660, 0.09, 0.0), (990, 990, 0.14, 0.0)], 0.4)
    sound("built", [(440, 440, 0.1, 0.0), (554, 554, 0.1, 0.0), (660, 660, 0.18, 0.0)], 0.4)
    sound("alarm", [(740, 740, 0.14, 0.0), (550, 550, 0.14, 0.0), (740, 740, 0.14, 0.0)], 0.45)
    sound("victory", [(523, 523, 0.15, 0), (659, 659, 0.15, 0), (784, 784, 0.15, 0), (1047, 1047, 0.5, 0)], 0.45)
    sound("defeat", [(392, 370, 0.25, 0), (311, 294, 0.25, 0), (233, 196, 0.6, 0)], 0.45)


def charset():
    """HUD 폰트에 구울 글자: ASCII + KS X 1001 한글 2350자 + 자주 쓰는 기호."""
    chars = [chr(c) for c in range(32, 127)]
    for high in range(0xB0, 0xC9):
        for low in range(0xA1, 0xFF):
            chars.append(bytes((high, low)).decode("euc-kr"))
    chars += list("·…—–‘’“”×→←↑↓")
    (ROOT / "fonts" / "charset.txt").write_text("".join(chars), encoding="utf-8")


if __name__ == "__main__":
    for folder in ("sprites", "sounds", "fonts"):
        (ROOT / folder).mkdir(parents=True, exist_ok=True)
    units_sheet()
    buildings_sheet()
    mine()
    tiles()
    sounds()
    charset()
    print("assets generated")
