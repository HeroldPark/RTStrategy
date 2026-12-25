#!/usr/bin/env python3
"""기본 맵의 지형(장애물 + 고도)을 생성한다 — assets/maps/default.txt의 원본은 이 스크립트다.

사용: python3 tools/gen_map.py   (결과는 결정적: 같은 시드 -> 같은 맵)

  - 프랙탈 값 노이즈로 높이장을 만들고 고도 단계로 양자화한다.
  - 180도 회전 대칭을 강제해 양 진영 조건을 똑같이 맞춘다 (파랑 좌하 / 빨강 우상).
  - 본진·광산 둘레는 고도를 눌러 절벽에 갇히지 않게 하고, 거리에 따라 서서히 올려
    인공적인 테두리가 생기지 않게 한다.
  - 장애물(#)도 노이즈 + 셀룰러 오토마타로 만든다. 손으로 찍으면 직사각형이 되어
    벽돌처럼 보이기 때문이다. 광산($)과 시작점(1,2) 배치만 기존 맵에서 그대로 가져온다.

맵을 바꾸려면 이 파일의 상수를 고치고 다시 실행한다. default.txt를 직접 편집하지 말 것.
"""
import math
import pathlib
import sys

SEED = 20261225
# --- 장애물(바위 지대) ---
# 손으로 찍으면 직사각형이 되어 벽돌처럼 보인다. 노이즈로 씨를 뿌린 뒤 셀룰러 오토마타로
# 다듬어 덩어리가 자연스럽게 뭉치고 가장자리가 울퉁불퉁해지게 한다.
WALL_SEED = 777001
WALL_SCALE = 11.0     # 바위 지대 하나의 크기 (타일)
WALL_FILL = 0.18      # 노이즈 상위 몇 %를 바위 씨앗으로 삼을지 (0.18 = 벽 약 11%)
WALL_SMOOTH = 4       # 오토마타 반복 횟수 (많을수록 둥글게 뭉친다)
WALL_CLEAR = 7.0      # 본진·광산 둘레 이만큼은 바위를 두지 않는다

LEVELS = 4          # 최대 고도 단계 (0 = 들, 3 = 산꼭대기)
SCALE = 16.0        # 큰 지형 하나의 크기 (타일) — 클수록 완만하다
OCTAVES = 4
FLAT_RADIUS = 5.0   # 본진·광산 둘레 이만큼은 완전한 평지
APRON = 2.5         # 그 바깥으로 한 단계 올라가는 데 걸리는 거리
# 중간 높이를 좁은 띠로 압축한다. 들과 고원은 넓게 남고 그 사이 전이대만 가팔라져서,
# 1타일 안에 2단계가 바뀌는 곳 = 절벽이 산허리에 자연스럽게 생긴다.
CONTRAST = 7.0
FIELD_BIAS = 0.9    # 1보다 작으면 고지대가 늘어난다 (0.9 = 산 약 33%)


def h2(ix, iy):
    """정수 격자점의 의사난수 (0~1). 해시라 어디서 호출해도 같은 값."""
    n = ix * 374761393 + iy * 668265263 + SEED * 1442695040888963407
    n = (n ^ (n >> 13)) * 1274126177
    n ^= n >> 16
    return (n & 0xFFFFFF) / float(0xFFFFFF)


def smooth(t):
    return t * t * (3.0 - 2.0 * t)


def value_noise(x, y):
    ix, iy = math.floor(x), math.floor(y)
    fx, fy = smooth(x - ix), smooth(y - iy)
    a, b = h2(ix, iy), h2(ix + 1, iy)
    c, d = h2(ix, iy + 1), h2(ix + 1, iy + 1)
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy


def fbm(x, y):
    total, amp, norm, freq = 0.0, 1.0, 0.0, 1.0
    for _ in range(OCTAVES):
        total += value_noise(x * freq, y * freq) * amp
        norm += amp
        amp *= 0.5
        freq *= 2.0
    return total / norm


def wall_noise(x, y):
    """바위 지대용 별도 노이즈 (지형과 시드가 달라야 고도를 그대로 따라가지 않는다)."""
    global SEED
    keep, SEED = SEED, WALL_SEED
    try:
        return fbm(x / WALL_SCALE, y / WALL_SCALE)
    finally:
        SEED = keep


def make_walls(W, H, anchors):
    """노이즈로 씨를 뿌리고 셀룰러 오토마타로 다듬어 유기적인 바위 지대를 만든다."""
    field = [[(wall_noise(x, y) + wall_noise(W - 1 - x, H - 1 - y)) * 0.5  # 180° 대칭
              for x in range(W)] for y in range(H)]
    flat = sorted(v for row in field for v in row)
    cut = flat[int(len(flat) * (1.0 - WALL_FILL))]

    rock = [[1 if field[y][x] >= cut else 0 for x in range(W)] for y in range(H)]

    # 오토마타: 둘레가 바위로 둘러싸이면 바위가 되고, 아니면 사라진다.
    # 삐죽한 돌기와 외톨이 타일이 녹아 없어지고 덩어리 가장자리가 둥글게 다듬어진다.
    for _ in range(WALL_SMOOTH):
        nxt = [[0] * W for _ in range(H)]
        for y in range(H):
            for x in range(W):
                n = sum(rock[y + dy][x + dx]
                        for dy in (-1, 0, 1) for dx in (-1, 0, 1)
                        if (dx or dy) and 0 <= x + dx < W and 0 <= y + dy < H)
                nxt[y][x] = 1 if n >= 5 else (rock[y][x] if n == 4 else 0)
        rock = nxt

    # 본진·광산 둘레는 비운다 (바위에 갇히면 게임이 안 된다)
    for y in range(H):
        for x in range(W):
            if rock[y][x] and any(math.hypot(x - ax, y - ay) < WALL_CLEAR for ax, ay in anchors):
                rock[y][x] = 0
    return rock


def main(path):
    MAP = pathlib.Path(path)
    grid = [list(line) for line in MAP.read_text().splitlines()]
    H, W = len(grid), len(grid[0])

    # 벽과 고도는 전부 이 스크립트가 만든다. 광산('$')과 시작점('1','2') 배치만 남긴다.
    for y in range(H):
        for x in range(W):
            if grid[y][x] not in '$12':
                grid[y][x] = '.'

    # 평지로 눌러야 할 지점: 본진과 광산.
    # 이 위치들 자체는 좌우가 정확히 대칭이 아니므로, 각 지점의 180° 짝도 함께 넣어
    # "누르는 작용" 자체를 대칭으로 만든다. 안 그러면 평탄화가 대칭을 깬다.
    poi = [(x, y) for y in range(H) for x in range(W) if grid[y][x] in '12$']
    anchors = poi + [(W - 1 - x, H - 1 - y) for x, y in poi]

    # 유기적인 바위 지대를 먼저 놓는다 (고도는 그 바깥에만 쓰인다)
    rock = make_walls(W, H, anchors)
    for y in range(H):
        for x in range(W):
            if rock[y][x] and grid[y][x] == '.':
                grid[y][x] = '#'

    raw = [[0.0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            # 자기 자신과 180° 반대편 표본을 평균내 정확한 회전 대칭을 만든다
            n = fbm(x / SCALE, y / SCALE)
            m = fbm((W - 1 - x) / SCALE, (H - 1 - y) / SCALE)
            raw[y][x] = (n + m) * 0.5

    lo = min(min(r) for r in raw)
    hi = max(max(r) for r in raw)
    span = max(hi - lo, 1e-6)

    levels = [[0] * W for _ in range(H)]
    for y in range(H):
        for x in range(W):
            t = (raw[y][x] - lo) / span
            t = t ** FIELD_BIAS                                  # 낮은 쪽을 넓게 = 들이 주가 된다
            t = min(1.0, max(0.0, (t - 0.5) * CONTRAST + 0.5))   # 전이대를 좁혀 산허리를 가파르게
            lvl = int(round(t * LEVELS))

            # 본진·광산 둘레는 눌러 둔다 (절벽에 갇히면 게임이 안 된다)
            if anchors:
                d = min(math.hypot(x - ax, y - ay) for ax, ay in anchors)
                allowed = max(0.0, (d - FLAT_RADIUS) / APRON)
                lvl = min(lvl, int(allowed))
            levels[y][x] = max(0, min(LEVELS, lvl))

    for y in range(H):
        for x in range(W):
            if grid[y][x] == '.' and levels[y][x] > 0:
                grid[y][x] = chr(ord('a') + levels[y][x])

    MAP.write_text("\n".join("".join(r) for r in grid) + "\n")
    print(f"{MAP}: {W}x{H} 지형 생성 (seed={SEED}, scale={SCALE}, levels={LEVELS})")


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "assets/maps/default.txt")
