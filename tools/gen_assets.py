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
    r = {"soldier": 14, "marine": 14, "fighter": 16, "drone": 13, "carrier": 20}.get(kind, 11)
    color = TEAMS[team]

    if kind == "marine":  # 해병: 두꺼운 장갑 + 등에 멘 대공 발사관 두 통
        body = [(-r * 0.5, -r * 0.78), (r * 0.42, -r * 0.6), (r * 0.42, r * 0.6), (-r * 0.5, r * 0.78)]
        d.polygon(rotated(body, a, cx, cy), fill=shade(color, 0.9), outline=INK, width=SS)
        for side in (-1, 1):  # 어깨 장갑
            pad = [(-r * 0.15, side * r * 0.62), (r * 0.32, side * r * 0.62),
                   (r * 0.32, side * r * 1.02), (-r * 0.15, side * r * 1.02)]
            d.polygon(rotated(pad, a, cx, cy), fill=shade(color, 1.2), outline=INK, width=SS)

        # 등에 멘 발사관 두 통 (몸통 위로 올라와 보이도록 몸통 뒤에 그린다)
        for side in (-1, 1):
            tube = [(-r * 1.15, side * r * 0.08), (-r * 0.15, side * r * 0.08),
                    (-r * 0.15, side * r * 0.42), (-r * 1.15, side * r * 0.42)]
            d.polygon(rotated(tube, a, cx, cy), fill=(88, 94, 108, 255), outline=INK, width=SS)
            circle(d, a, cx, cy, -r * 1.02, side * r * 0.25, r * 0.15, (250, 196, 110, 255))

        circle(d, a, cx, cy, r * 0.05, 0, r * 0.44, shade(color, 1.18))  # 머리
        d.line(rotated([(r * 0.25, -r * 0.26), (r * 0.49, 0), (r * 0.25, r * 0.26)], a, cx, cy), fill=INK,
               width=2 * SS)
        return img.resize((size, size), Image.LANCZOS)

    if kind == "drone":  # 드론: 작은 사발 몸체 + 네 팔 끝의 로터
        for sx in (-1, 1):
            for sz in (-1, 1):
                circle(d, a, cx, cy, sx * r * 0.62, sz * r * 0.62, r * 0.4, shade(color, 0.55),
                       outline=(150, 156, 170, 255))
                d.line(rotated([(0, 0), (sx * r * 0.62, sz * r * 0.62)], a, cx, cy), fill=(90, 96, 110, 255),
                       width=2 * SS)
        circle(d, a, cx, cy, 0, 0, r * 0.46, shade(color, 1.1))
        circle(d, a, cx, cy, r * 0.3, 0, r * 0.16, (255, 196, 120, 255))  # 앞쪽 센서
        return img.resize((size, size), Image.LANCZOS)

    if kind == "carrier":  # 드론 항공모함: 타원형 선체 + 타원 비행 갑판 + 함교 + 엔진
        def oval(sx, sy, ax, ay, steps=28):
            return [(sx + math.cos(k * 2 * math.pi / steps) * ax, sy + math.sin(k * 2 * math.pi / steps) * ay)
                    for k in range(steps)]

        for side in (-1, 1):  # 엔진 불꽃 (선체 뒤에 깔린다)
            d.polygon(rotated([(-r * 1.05, side * r * 0.46), (-r * 1.45 - (4 if frame == 3 else 0), side * r * 0.3),
                               (-r * 1.05, side * r * 0.14)], a, cx, cy), fill=(255, 190, 110, 255))
        d.polygon(rotated(oval(0, 0, r * 1.15, r * 0.66), a, cx, cy), fill=shade(color, 0.8), outline=INK, width=SS)
        d.polygon(rotated(oval(r * 0.04, 0, r * 0.82, r * 0.44), a, cx, cy), fill=(212, 208, 196, 255),
                  outline=(150, 150, 142, 255))
        for k in range(-2, 3):  # 갑판 중심선
            d.line(rotated([(k * r * 0.3, -r * 0.09), (k * r * 0.3, r * 0.09)], a, cx, cy),
                   fill=(130, 132, 128, 255), width=2 * SS)
        d.polygon(rotated(oval(-r * 0.42, r * 0.34, r * 0.3, r * 0.2, 16), a, cx, cy), fill=shade(color, 1.15),
                  outline=INK, width=SS)
        circle(d, a, cx, cy, -r * 0.42, r * 0.34, r * 0.11, (150, 230, 240, 255), outline=None)
        return img.resize((size, size), Image.LANCZOS)

    if kind == "fighter":  # 요격기: 뒤로 젖힌 삼각 날개 + 조종석 + 엔진 불꽃 (다리/머리가 없다)
        wing = [(-r * 0.9, -r * 1.25), (r * 0.1, -r * 0.18), (r * 0.1, r * 0.18), (-r * 0.9, r * 1.25),
                (-r * 1.15, 0)]
        d.polygon(rotated(wing, a, cx, cy), fill=shade(color, 0.8), outline=INK, width=SS)
        body = [(r * 1.25, 0), (r * 0.25, -r * 0.34), (-r * 1.1, -r * 0.26),
                (-r * 1.1, r * 0.26), (r * 0.25, r * 0.34)]
        d.polygon(rotated(body, a, cx, cy), fill=shade(color, 1.05), outline=INK, width=SS)
        for side in (-1, 1):  # 날개 끝 미사일
            d.line(rotated([(-r * 0.75, side * r * 0.95), (r * 0.15, side * r * 0.95)], a, cx, cy),
                   fill=(205, 210, 220, 255), width=2 * SS)
        circle(d, a, cx, cy, r * 0.35, 0, r * 0.26, (150, 230, 240, 255))  # 조종석
        flame = r * (1.5 if frame == 3 else 1.25)
        d.polygon(rotated([(-r * 1.1, -r * 0.18), (-flame, 0), (-r * 1.1, r * 0.18)], a, cx, cy),
                  fill=(255, 190, 110, 255))
        return img.resize((size, size), Image.LANCZOS)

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


# render.cpp의 SpriteKindIndex와 순서가 같아야 한다
UNIT_SPRITES = ("worker", "soldier", "marine", "fighter", "drone", "carrier")


def units_sheet():
    rows = 2 * len(UNIT_SPRITES) * 4
    sheet = Image.new("RGBA", (48 * 8, 48 * rows), (0, 0, 0, 0))
    row = 0
    for team in range(2):
        for kind in UNIT_SPRITES:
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
    elif kind == "airfield":  # 공항: 활주 갑판 + 중심선 + 관제탑
        box(10, 26, 118, 102, shade(color, 0.7), 10)
        for x in range(22, 112, 22):
            d.line([x * SS, 64 * SS, (x + 12) * SS, 64 * SS], fill=(236, 232, 220, 255), width=5 * SS)
        box(16, 78, 48, 110, shade(color, 1.1))
        d.ellipse([24 * SS, 86 * SS, 40 * SS, 102 * SS], fill=(150, 230, 240, 255), outline=INK, width=2 * SS)
        d.polygon([(104 * SS, 40 * SS), (84 * SS, 52 * SS), (104 * SS, 52 * SS), (84 * SS, 64 * SS)],
                  fill=(245, 247, 250, 255))
    else:  # depot: 상자 네 개
        for x, y in ((14, 14), (68, 14), (14, 68), (68, 68)):
            box(x, y, x + 46, y + 46, shade(color, 0.8))
            d.line([(x + 6) * SS, (y + 6) * SS, (x + 40) * SS, (y + 40) * SS], fill=shade(color, 1.2), width=5 * SS)
    return img.resize((size, size), Image.LANCZOS)


# render.cpp의 StructureSprite 열 순서와 같아야 한다
BUILDING_SPRITES = ("base", "barracks", "airfield", "depot")


def buildings_sheet():
    sheet = Image.new("RGBA", (128 * len(BUILDING_SPRITES), 128 * 2), (0, 0, 0, 0))
    for team in range(2):
        for i, kind in enumerate(BUILDING_SPRITES):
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


# 바닥 재질 타일: (이름, 변형 수). render.cpp의 kMaterialColumn/kMaterialVariants와 순서가 같아야 한다.
# 해상도를 올리면 무늬가 또렷해져서 변형이 적을수록 "같은 그림이 반복된다"가 바로 눈에 띈다.
# 그래서 해상도와 함께 변형 수도 늘렸다.
GROUND_TILES = [("grass", 4), ("dirt", 3), ("sand", 3), ("mud", 3), ("gravel", 3), ("stone", 3), ("rock", 3)]

# 타일 한 칸의 픽셀 수. 월드에서 타일 한 변은 TILE_SIZE(40)이므로 이 값 / 40 = 월드 단위당 텍셀
# 밀도다. render.cpp의 kTilePixels와 반드시 같아야 한다 (UV 인셋 계산에 쓰인다).
TILE_PX = 128

# 재질마다 바탕 밝기만 조금 다르게 둔다. 큰 색은 넣지 않는다 (렌더러의 정점 색이 입힌다).
# 로더가 ImageColorBrightness(+46)로 한 번 밝히므로 여기서는 그만큼 낮은 값을 쓴다.
TILE_BASE = {"grass": 168, "dirt": 170, "sand": 176, "mud": 160, "gravel": 166, "stone": 172, "rock": 108}

# 중립에서 아주 조금만 벗어난 색 치우침 (R쪽 +, B쪽 -). 정점 색과 싸우지 않을 만큼만 넣어
# 텍셀 단위 색 변화를 만든다 — 완전한 회색조면 같은 재질 면이 통째로 한 색으로 보인다.
TILE_WARMTH = {"grass": 5, "dirt": 9, "sand": 10, "mud": 7, "gravel": 4, "stone": 3, "rock": 4}


def gray(v):
    v = max(0, min(255, int(v)))
    return (v, v, v, 255)


def noise_layer(size, cells, rng, amp):
    """cells x cells 난수를 size로 부드럽게 확대한 -amp~+amp 얼룩. 저주파 변화를 만든다."""
    small = Image.new("L", (cells, cells))
    small.putdata([rng.randrange(256) for _ in range(cells * cells)])
    big = small.resize((size, size), Image.BICUBIC)
    px = big.load()
    return [[(px[x, y] - 128) * amp / 128.0 for x in range(size)] for y in range(size)]


def ground_tile(kind, rng):
    """바닥 재질 한 칸(TILE_PX). 명암 요철이 주이고 색 치우침은 아주 약하게만 넣는다.
    재질의 색 자체는 render.cpp가 정점 색으로 곱한다."""
    n = TILE_PX
    s = n / 40.0  # 예전 40px 기준으로 잡아 둔 크기/개수를 그대로 쓰기 위한 배율
    g = TILE_BASE[kind]
    tile = Image.new("RGBA", (n, n), gray(g))
    d = ImageDraw.Draw(tile)

    def ri(a, b):
        return rng.randint(int(a * s), int(b * s))

    def rp():
        return rng.randrange(n), rng.randrange(n)

    # 큰 무늬(얼룩·돌판)는 타일에서 차지하는 비율을 예전과 같게 두고 개수도 그대로 둔다.
    # 올라간 해상도는 "한 알갱이를 몇 픽셀로 그리느냐"에만 쓴다 -> 무늬가 뭉개지지 않고 선명해진다.
    # 1px짜리 잔 알갱이만 넓이에 비례(s*s)해 늘린다.
    if kind == "grass":  # 잔디: 짧은 세로 획이 촘촘하게
        for _ in range(int(190 * s * s)):
            x, y = rp()
            d.line([x, y, x + rng.randint(-1, 1) * int(s), y - ri(1, 3)], fill=gray(g + rng.randint(-26, 20)))
    elif kind == "dirt":  # 흙: 부드러운 얼룩 + 잔 알갱이 + 마른 금
        for _ in range(26):
            x, y, r = *rp(), ri(3, 8)
            d.ellipse([x - r, y - r, x + r, y + r], fill=gray(g + rng.randint(-15, 13)))
        for _ in range(int(110 * s * s)):
            d.point(rp(), fill=gray(g + rng.randint(-26, 22)))
        for _ in range(10):
            x, y = rp()
            d.line([x, y, x + ri(-6, 6), y + ri(-6, 6)], fill=gray(g - rng.randint(10, 20)))
    elif kind == "sand":  # 모래: 고운 입자 + 옅은 물결
        step = max(2, int(4 * s))
        for y in range(0, n + 1, step):
            pts = [(x, y + ri(-1, 1) + int(math.sin(x / (9.0 * s)) * 1.5 * s)) for x in range(0, n + 1, step)]
            d.line(pts, fill=gray(g + rng.randint(-9, 9)))
        for _ in range(int(300 * s * s)):
            d.point(rp(), fill=gray(g + rng.randint(-13, 13)))
    elif kind == "mud":  # 진흙: 매끈한 바탕에 고인 자국과 갈라짐
        for _ in range(8):
            x, y, r = *rp(), ri(4, 10)
            d.ellipse([x - r, y - r, x + r, y + r], fill=gray(g - rng.randint(5, 17)))
        for _ in range(9):
            x, y = rp()
            pts = [(x, y)]
            for _ in range(4):
                x, y = x + ri(-7, 7), y + ri(-7, 7)
                pts.append((x, y))
            d.line(pts, fill=gray(g - rng.randint(20, 32)), width=max(1, int(s * 0.5)))
    elif kind == "gravel":  # 자갈: 작은 돌이 빽빽하게 (두 크기로 섞어 단조롭지 않게)
        for big, count in ((True, 40), (False, 170)):
            for _ in range(count):
                x, y = rp()
                r = ri(2.0, 3.6) if big else ri(0.8, 1.8)
                d.ellipse([x - r, y - r, x + r, y + r], fill=gray(g + rng.randint(-28, 28)), outline=gray(g - 36))
    elif kind == "stone":  # 돌: 큰 판과 갈라진 틈
        for _ in range(6):
            x, y = rp()
            pts = [(x + ri(-13, 13), y + ri(-13, 13)) for _ in range(5)]
            d.polygon(pts, fill=gray(g + rng.randint(-13, 11)), outline=gray(g - 26))
        for _ in range(8):
            d.line([*rp(), *rp()], fill=gray(g - 28))
    else:  # rock: 벽과 절벽 수직 면에 쓰는 덩어리진 바위
        for _ in range(7):
            x, y, r = rng.randrange(int(4 * s), n - int(4 * s)), rng.randrange(int(4 * s), n - int(4 * s)), ri(5, 11)
            d.ellipse([x - r, y - r, x + r, y + r], fill=gray(g + rng.randint(-14, 24)), outline=gray(48))

    # 중간 주파수 얼룩 + 아주 약한 색 치우침. 타일보다 큰 저주파 얼룩은 일부러 넣지 않는다 —
    # 타일마다 같은 큰 무늬가 생겨 땅 전체에 격자가 보이게 되기 때문이다. 타일 사이의 변화는
    # 저주파 무늬가 아니라 위의 변형 수(GROUND_TILES)로 만든다.
    medium = noise_layer(n, 20, rng, 5.0)
    warm = noise_layer(n, 24, rng, TILE_WARMTH[kind])
    px = tile.load()
    for y in range(n):
        for x in range(n):
            v = px[x, y][0] + medium[y][x]
            w = warm[y][x]
            px[x, y] = (max(0, min(255, int(v + w))), max(0, min(255, int(v))), max(0, min(255, int(v - w))), 255)
    return tile


def tiles():
    columns = sum(count for _, count in GROUND_TILES)
    sheet = Image.new("RGBA", (TILE_PX * columns, TILE_PX))
    rng = random.Random(11)
    x = 0
    for kind, count in GROUND_TILES:
        for _ in range(count):
            sheet.paste(ground_tile(kind, rng), (x * TILE_PX, 0))
            x += 1
    # 알파를 쓰지 않는 그림이라 RGB로 저장한다 (노이즈가 많아 파일이 커지기 쉽다)
    sheet.convert("RGB").save(ROOT / "sprites" / "tiles.png", optimize=True)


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
