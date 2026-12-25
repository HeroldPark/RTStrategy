// ============================================================================
//  tilemap.cpp - 타일 맵
// ============================================================================
#include "core/tilemap.h"

#include "core/math_util.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace rts
{

void TileMap::SetOccupied(int x, int y, int size, bool value)
{
    for (int ty = y; ty < y + size; ++ty)
        for (int tx = x; tx < x + size; ++tx)
            if (InBounds(tx, ty)) occupied[ty * width + tx] = value ? 1 : 0;
    ++version;
}

TileCoord TileMap::TileAt(Vector2 world) const
{
    return TileCoord{ static_cast<int>(std::floor((world.x - origin.x) / TILE_SIZE)),
                      static_cast<int>(std::floor((world.y - origin.y) / TILE_SIZE)) };
}

Vector2 TileMap::CenterOf(TileCoord t) const
{
    return Vector2{ origin.x + (t.x + 0.5f) * TILE_SIZE, origin.y + (t.y + 0.5f) * TILE_SIZE };
}

// 꼭짓점에 닿는 네 타일의 고도 평균. 맵 밖은 가장자리 타일을 연장해 테두리가 꺼지지 않게 한다.
float TileMap::CornerHeight(int cx, int cy) const
{
    if (!Enabled() || levels.empty()) return 0.0f;

    int sum = 0;
    for (int dy = -1; dy <= 0; ++dy)
    {
        for (int dx = -1; dx <= 0; ++dx)
        {
            const int tx = std::min(std::max(cx + dx, 0), width - 1);
            const int ty = std::min(std::max(cy + dy, 0), height - 1);
            sum += levels[ty * width + tx];
        }
    }
    return sum * 0.25f * TILE_HEIGHT_STEP;
}

float TileMap::HeightAt(Vector2 ground) const
{
    if (!Enabled() || levels.empty()) return 0.0f;

    const float fx = (ground.x - origin.x) / TILE_SIZE;
    const float fy = (ground.y - origin.y) / TILE_SIZE;
    const int   cx = static_cast<int>(std::floor(fx));
    const int   cy = static_cast<int>(std::floor(fy));

    // 절벽에 접한 타일은 이웃과 높이를 섞지 않고 제 고도로 평평하게 둔다.
    // 그래야 고원 윗면이 평평해지고 경계가 진짜 수직 단차가 된다 — 높이가 두 값이어야
    // 하는 곳이라 연속 함수로는 표현할 수 없고, 여기서 끊어 주는 것이 맞다.
    // (걸어 올라갈 수 있는 경사로는 절벽이 아니므로 아래 보간을 그대로 탄다.)
    if (BordersCliff(cx, cy)) return LevelAt(cx, cy) * TILE_HEIGHT_STEP;

    const float tx = fx - cx;
    const float ty = fy - cy;

    const float h00 = CornerHeight(cx, cy),     h10 = CornerHeight(cx + 1, cy);
    const float h01 = CornerHeight(cx, cy + 1), h11 = CornerHeight(cx + 1, cy + 1);
    return (h00 * (1.0f - tx) + h10 * tx) * (1.0f - ty) + (h01 * (1.0f - tx) + h11 * tx) * ty;
}

TileMap MakeTileMap(int width, int height)
{
    TileMap map;
    map.width  = width;
    map.height = height;
    map.origin = Vector2{ -width * TILE_SIZE * 0.5f, -height * TILE_SIZE * 0.5f };
    map.walls.assign(static_cast<std::size_t>(width * height), 0);
    map.occupied.assign(static_cast<std::size_t>(width * height), 0);
    map.levels.assign(static_cast<std::size_t>(width * height), 0);
    return map;
}

bool CircleClear(const TileMap& map, Vector2 center, float radius)
{
    if (!map.Enabled()) return true;

    const TileCoord lo = map.TileAt(Vector2{ center.x - radius, center.y - radius });
    const TileCoord hi = map.TileAt(Vector2{ center.x + radius, center.y + radius });
    for (int y = lo.y; y <= hi.y; ++y)
    {
        for (int x = lo.x; x <= hi.x; ++x)
        {
            if (map.Passable(x, y)) continue;
            const float left = map.origin.x + x * TILE_SIZE;
            const float top  = map.origin.y + y * TILE_SIZE;
            const Vector2 nearest{ ClampF(center.x, left, left + TILE_SIZE),
                                   ClampF(center.y, top, top + TILE_SIZE) };
            if (LengthSq(Vec2Sub(center, nearest)) < radius * radius) return false;
        }
    }
    return true;
}

namespace
{

float PointSegmentDistSq(Vector2 p, Vector2 a, Vector2 b)
{
    const Vector2 ab = Vec2Sub(b, a);
    const float   len = LengthSq(ab);
    const float   t = len > 0.0f ? ClampF(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / len, 0.0f, 1.0f) : 0.0f;
    return LengthSq(Vec2Sub(p, LerpVec2(a, b, t)));
}

// 선분 a-b와 사각형 [lo, hi] 사이 거리의 제곱
float SegmentBoxDistSq(Vector2 a, Vector2 b, Vector2 lo, Vector2 hi)
{
    // 겹치는지: 선분의 매개변수 구간을 두 축으로 잘라 본다
    float t0 = 0.0f, t1 = 1.0f;
    const float from[2] = { a.x, a.y }, delta[2] = { b.x - a.x, b.y - a.y };
    const float low[2] = { lo.x, lo.y }, high[2] = { hi.x, hi.y };
    bool overlap = true;
    for (int i = 0; i < 2 && overlap; ++i)
    {
        if (delta[i] == 0.0f)
        {
            overlap = from[i] >= low[i] && from[i] <= high[i];
            continue;
        }
        float u = (low[i] - from[i]) / delta[i], v = (high[i] - from[i]) / delta[i];
        if (u > v) std::swap(u, v);
        t0 = std::max(t0, u);
        t1 = std::min(t1, v);
        overlap = t0 <= t1;
    }
    if (overlap) return 0.0f;

    // 겹치지 않으면 최단 거리는 선분 끝점이나 사각형 꼭짓점에서 생긴다
    auto pointBox = [&](Vector2 p) {
        return LengthSq(Vec2Sub(p, Vector2{ ClampF(p.x, lo.x, hi.x), ClampF(p.y, lo.y, hi.y) }));
    };
    float best = std::min(pointBox(a), pointBox(b));
    for (const Vector2 corner : { lo, hi, Vector2{ lo.x, hi.y }, Vector2{ hi.x, lo.y } })
    {
        best = std::min(best, PointSegmentDistSq(corner, a, b));
    }
    return best;
}

// 선분을 따라가며 지나는 타일들 사이에 절벽이 있는지 확인한다.
// 반 타일 간격으로 표본을 뽑으므로 대각선으로 모서리를 스치는 경우까지 잡아낸다.
bool SlopeWalkable(const TileMap& map, Vector2 a, Vector2 b)
{
    if (!map.Enabled() || map.levels.empty()) return true;

    const float dist  = std::sqrt(LengthSq(Vec2Sub(b, a)));
    const int   steps = static_cast<int>(dist / (TILE_SIZE * 0.5f)) + 1;
    TileCoord   prev  = map.TileAt(a);
    for (int i = 1; i <= steps; ++i)
    {
        const TileCoord t = map.TileAt(LerpVec2(a, b, static_cast<float>(i) / static_cast<float>(steps)));
        if ((t.x != prev.x || t.y != prev.y) && map.StepBlocked(prev.x, prev.y, t.x, t.y)) return false;
        prev = t;
    }
    return true;
}

} // namespace

// 반지름 radius인 원이 a에서 b까지 갈 수 있는지. 선분이 지나는 타일 열만 검사한다.
bool LineClear(const TileMap& map, Vector2 a, Vector2 b, float radius)
{
    if (!map.Enabled()) return true;

    const float minX = std::min(a.x, b.x) - radius, maxX = std::max(a.x, b.x) + radius;
    const int   x0 = map.TileAt(Vector2{ minX, a.y }).x, x1 = map.TileAt(Vector2{ maxX, a.y }).x;
    const float dx = b.x - a.x;

    for (int x = x0; x <= x1; ++x)
    {
        const float left = map.origin.x + x * TILE_SIZE;
        // 이 열에 닿을 수 있는 선분 부분의 y 범위
        float u = 0.0f, v = 1.0f;
        if (dx != 0.0f)
        {
            u = (left - radius - a.x) / dx;
            v = (left + TILE_SIZE + radius - a.x) / dx;
            if (u > v) std::swap(u, v);
            u = std::max(u, 0.0f);
            v = std::min(v, 1.0f);
            if (u > v) continue;
        }
        const float ya = a.y + (b.y - a.y) * u, yb = a.y + (b.y - a.y) * v;
        const int   y0 = map.TileAt(Vector2{ left, std::min(ya, yb) - radius }).y;
        const int   y1 = map.TileAt(Vector2{ left, std::max(ya, yb) + radius }).y;

        for (int y = y0; y <= y1; ++y)
        {
            if (map.Passable(x, y)) continue;
            const float   top = map.origin.y + y * TILE_SIZE;
            const Vector2 lo{ left, top }, hi{ left + TILE_SIZE, top + TILE_SIZE };
            if (SegmentBoxDistSq(a, b, lo, hi) < radius * radius) return false;
        }
    }
    return SlopeWalkable(map, a, b); // 벽이 없어도 절벽이 가로막으면 직선으로 갈 수 없다
}

Vector2 NearestPassable(const TileMap& map, Vector2 position, float radius)
{
    if (!map.Enabled() || CircleClear(map, position, radius)) return position;

    const TileCoord at = map.TileAt(position);
    const TileCoord c{ at.x < 0 ? 0 : (at.x >= map.width ? map.width - 1 : at.x),
                       at.y < 0 ? 0 : (at.y >= map.height ? map.height - 1 : at.y) };

    Vector2 best       = position;
    float   bestDistSq = -1.0f;
    const int maxRing  = map.width > map.height ? map.width : map.height;
    int       lastRing = maxRing;

    for (int ring = 0; ring <= lastRing; ++ring)
    {
        for (int dy = -ring; dy <= ring; ++dy)
        {
            for (int dx = -ring; dx <= ring; ++dx)
            {
                if (std::abs(dx) != ring && std::abs(dy) != ring) continue;
                if (!map.Passable(c.x + dx, c.y + dy)) continue;

                const Vector2 center = map.CenterOf(TileCoord{ c.x + dx, c.y + dy });
                const float   d      = LengthSq(Vec2Sub(center, position));
                if (bestDistSq < 0.0f || d < bestDistSq)
                {
                    best       = center;
                    bestDistSq = d;
                    // 사각 고리라서 바로 다음 고리에 더 가까운 칸이 있을 수 있다
                    if (lastRing > ring + 1) lastRing = ring + 1;
                }
            }
        }
    }
    return best;
}

Vector2 PushOutOfWalls(const TileMap& map, Vector2 position, Vector2 previous, float radius)
{
    if (!map.Enabled()) return position;

    const TileCoord own = map.TileAt(position);
    if (!map.Passable(own.x, own.y))
    {
        // 중심이 막힌 타일 안: 직전 위치로 되돌린다. 직전 위치도 막혔으면(건물이 덮음) 빠져나간다.
        const TileCoord prev = map.TileAt(previous);
        return map.Passable(prev.x, prev.y) ? previous : NearestPassable(map, position, radius);
    }

    for (int y = own.y - 1; y <= own.y + 1; ++y)
    {
        for (int x = own.x - 1; x <= own.x + 1; ++x)
        {
            if (map.Passable(x, y)) continue;
            const float left = map.origin.x + x * TILE_SIZE;
            const float top  = map.origin.y + y * TILE_SIZE;
            const Vector2 nearest{ ClampF(position.x, left, left + TILE_SIZE),
                                   ClampF(position.y, top, top + TILE_SIZE) };
            const Vector2 diff   = Vec2Sub(position, nearest);
            const float   distSq = LengthSq(diff);
            if (distSq >= radius * radius || distSq <= 0.000001f) continue;

            const float dist = std::sqrt(distSq);
            position.x += diff.x / dist * (radius - dist);
            position.y += diff.y / dist * (radius - dist);
        }
    }
    return position;
}

bool ParseMap(const std::string& text, MapData& out, std::string& error)
{
    std::vector<std::string> rows;
    std::istringstream       stream(text);
    for (std::string line; std::getline(stream, line);)
    {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (!line.empty()) rows.push_back(line);
    }
    if (rows.empty()) { error = "empty map"; return false; }

    const int width  = static_cast<int>(rows[0].size());
    const int height = static_cast<int>(rows.size());
    out     = MapData{};
    out.map = MakeTileMap(width, height);

    int starts[2] = { 0, 0 };
    for (int y = 0; y < height; ++y)
    {
        if (static_cast<int>(rows[y].size()) != width)
        {
            error = "line " + std::to_string(y + 1) + " has a different length";
            return false;
        }
        for (int x = 0; x < width; ++x)
        {
            const char c = rows[y][x];
            if (c == '#') out.map.walls[y * width + x] = 1;
            else if (c == '$') out.mines.push_back(TileCoord{ x, y });
            else if (c == '1' || c == '2')
            {
                out.starts[c - '1'] = TileCoord{ x, y };
                ++starts[c - '1'];
            }
            // 'a'~'j' = 고도 0~9인 평지. '.'은 'a'(고도 0)와 같다.
            else if (c >= 'a' && c <= 'a' + MAX_TILE_LEVEL)
            {
                out.map.levels[y * width + x] = static_cast<std::uint8_t>(c - 'a');
            }
            else if (c != '.')
            {
                error = std::string("unknown tile '") + c + "' on line " + std::to_string(y + 1);
                return false;
            }
        }
    }
    if (starts[0] != 1 || starts[1] != 1) { error = "map needs exactly one '1' and one '2'"; return false; }
    return true;
}

} // namespace rts
