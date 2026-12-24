// ============================================================================
//  tilemap.h - 타일 맵 (지형 + 건물 점유), 통행 판정, 시야선, 원-타일 충돌
//
//  width/height가 0이면 "맵 없음": 어디든 통행 가능하고 경계도 없다 (단위 테스트용).
// ============================================================================
#pragma once

#include "core/config.h"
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
    Vector2                   origin{ 0.0f, 0.0f }; // 타일 (0,0)의 왼쪽 위 월드 좌표
    std::vector<std::uint8_t> walls;                // 1 = 지형 벽
    std::vector<std::uint8_t> occupied;             // 1 = 건물/광산이 차지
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
//  '.' 땅, '#' 벽, '$' 광산(2x2의 왼쪽 위), '1'/'2' 팀 본진(3x3의 왼쪽 위)
struct MapData
{
    TileMap                map;
    std::vector<TileCoord> mines;
    TileCoord              starts[2];
};

// 실패하면 false와 error. 줄 길이가 모두 같아야 하고 '1', '2'가 하나씩 있어야 한다.
bool ParseMap(const std::string& text, MapData& out, std::string& error);

} // namespace rts
