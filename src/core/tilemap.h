// ============================================================================
//  tilemap.h - 타일 맵 (지형 + 고도 + 건물 점유), 통행 판정, 시야선, 원-타일 충돌
//
//  width/height가 0이면 "맵 없음": 어디든 통행 가능하고 평평하며 경계도 없다 (단위 테스트용).
//
//  [고도] 타일마다 0~MAX_TILE_LEVEL의 고도 단계를 갖는다. 실제 월드 높이는 타일 꼭짓점
//  높이를 이중선형 보간한 연속면이라(HeightAt) 경사가 부드럽다. 인접 타일의 고도차가
//  MAX_WALKABLE_STEP을 넘으면 절벽이라 그 경계로는 지나갈 수 없다(StepBlocked).
// ============================================================================
#pragma once

#include "core/config.h"
#include "core/math_util.h"
#include "raylib.h"

#include <cstdint>
#include <string>
#include <vector>

namespace rts
{

struct TileCoord
{
    int x = 0;
    int y = 0;
};

struct TileMap
{
    int                       width  = 0;
    int                       height = 0;
    Vector2                   origin{ 0.0f, 0.0f }; // 타일 (0,0)의 왼쪽 위 지상 좌표
    std::vector<std::uint8_t> walls;                // 1 = 지형 벽
    std::vector<std::uint8_t> occupied;             // 1 = 건물/광산이 차지
    std::vector<std::uint8_t> levels;               // 고도 단계 (0 = 기준 지면)
    std::uint32_t             version = 0;          // 통행 정보가 바뀔 때마다 +1 (경로 재확인용)

    bool Enabled() const { return width > 0 && height > 0; }
    bool InBounds(int x, int y) const { return x >= 0 && y >= 0 && x < width && y < height; }
    bool IsWall(int x, int y) const { return InBounds(x, y) && walls[y * width + x] != 0; }
    // 맵 밖은 통행 불가
    bool Passable(int x, int y) const
    {
        if (!Enabled()) return true;
        return InBounds(x, y) && walls[y * width + x] == 0 && occupied[y * width + x] == 0;
    }
    void SetOccupied(int x, int y, int size, bool value);

    // 타일의 고도 단계. 맵 밖/맵 없음은 0. levels가 비어 있으면(옛 맵) 평지로 본다.
    int LevelAt(int x, int y) const
    {
        if (!Enabled() || levels.empty() || !InBounds(x, y)) return 0;
        return levels[y * width + x];
    }
    // 두 인접 타일 사이가 절벽이라 지나갈 수 없는지
    bool StepBlocked(int ax, int ay, int bx, int by) const
    {
        const int d = LevelAt(ax, ay) - LevelAt(bx, by);
        return (d < 0 ? -d : d) > MAX_WALKABLE_STEP;
    }
    // 네 이웃 중 하나라도 절벽으로 끊겨 있는 타일인지.
    // 이런 타일은 높이를 이웃과 섞지 않고 제 고도로 평평하게 둔다(아래 HeightAt 참고).
    bool BordersCliff(int x, int y) const
    {
        return StepBlocked(x, y, x - 1, y) || StepBlocked(x, y, x + 1, y) ||
               StepBlocked(x, y, x, y - 1) || StepBlocked(x, y, x, y + 1);
    }
    // 타일 꼭짓점 (cx, cy)의 높이: 그 점에 닿는 타일들의 고도 평균 (경사를 부드럽게)
    float CornerHeight(int cx, int cy) const;
    // 지상 좌표에서의 지면 높이 (꼭짓점 높이의 이중선형 보간)
    float HeightAt(Vector2 ground) const;
    // 지상 좌표를 그 지점의 지면에 올려놓은 월드 좌표
    Vector3 OnGround(Vector2 ground) const { return XYZ(ground, HeightAt(ground)); }

    TileCoord TileAt(Vector2 world) const;
    Vector2   CenterOf(TileCoord t) const;
    Vector2   Min() const { return origin; }
    Vector2   Max() const { return Vector2{ origin.x + width * TILE_SIZE, origin.y + height * TILE_SIZE }; }
};

// 빈 맵을 만든다 (원점 중심)
TileMap MakeTileMap(int width, int height);

// 반지름 radius의 원이 통행 불가 타일과 겹치지 않는지
bool CircleClear(const TileMap& map, Vector2 center, float radius);

// 반지름 radius의 원이 a에서 b까지 직선으로 갈 수 있는지 (선분이 지나는 타일과의 거리로 판정)
bool LineClear(const TileMap& map, Vector2 a, Vector2 b, float radius);

// position이 막혀 있으면 가장 가까운 통행 가능 타일의 중심
Vector2 NearestPassable(const TileMap& map, Vector2 position, float radius);

// 원을 통행 불가 타일 밖으로 밀어낸 위치. previous는 타일 안에 파묻혔을 때 되돌아갈 곳.
Vector2 PushOutOfWalls(const TileMap& map, Vector2 position, Vector2 previous, float radius);

// --- 맵 파일 ---
//  '.' 땅(고도 0), '#' 벽, '$' 광산(2x2의 왼쪽 위), '1'/'2' 팀 본진(3x3의 왼쪽 위),
//  'a'~'j' 고도 0~9인 땅 ('.'은 'a'와 같다). 벽/광산/본진 타일은 고도 0으로 고정된다.
struct MapData
{
    TileMap                map;
    std::vector<TileCoord> mines;
    TileCoord              starts[2];
};

// 실패하면 false와 error. 줄 길이가 모두 같아야 하고 '1', '2'가 하나씩 있어야 한다.
bool ParseMap(const std::string& text, MapData& out, std::string& error);

} // namespace rts
