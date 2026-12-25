// ============================================================================
//  render.cpp - 렌더링 (최대 60fps)
//
//  월드는 3D(BeginMode3D)로, HUD/메뉴/미니맵은 화면 공간 2D로 그린다.
//  시뮬레이션 좌표는 z-up(x,y = 지상 평면 / z = 높이)이고 raylib 3D API는 y-up이므로,
//  raylib에 좌표를 넘기는 모든 자리에서 ToRay()를 거친다 (core/math_util.h).
// ============================================================================
#include "render/render.h"

#include "core/visibility.h"
#include "rlgl.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace rts
{

namespace
{
// ---------------------------------------------------------------------------
// 리소스 (프레젠테이션 계층이라 시뮬레이션 상태와 무관)
// ---------------------------------------------------------------------------
constexpr int kHudFontBaseSize = 32; // 아틀라스 래스터화 크기: 표시 크기보다 크게 만들어 축소해 그린다

Font      g_font{};
bool      g_fontLoaded = false;
Texture2D g_units{}, g_buildings{}, g_mine{}, g_tiles{};

Font HudFont() { return g_fontLoaded ? g_font : GetFontDefault(); }
float HudSpacing(float size) { return g_fontLoaded ? 0.0f : size / 10.0f; }

void Text(const char* text, float x, float y, float size, Color color)
{
    DrawTextEx(HudFont(), text, Vector2{ x, y }, size, HudSpacing(size), color);
}

float TextWidth(const char* text, float size)
{
    return MeasureTextEx(HudFont(), text, size, HudSpacing(size)).x;
}

Texture2D LoadSprite(const char* name)
{
    const char* path = TextFormat("%sassets/sprites/%s", GetApplicationDirectory(), name);
    Texture2D texture = LoadTexture(path);
    if (IsTextureValid(texture)) SetTextureFilter(texture, TEXTURE_FILTER_BILINEAR);
    return texture;
}

Color TeamColor(int team)
{
    if (team == TEAM_PLAYER) return SKYBLUE;
    if (team == TEAM_ENEMY) return Color{ 232, 86, 80, 255 };
    return Color{ 120, 200, 210, 255 };
}

const char* DisplayName(UnitKind kind, Language lang)
{
    static const char* names[] = { "일꾼", "병사", "본진", "병영", "보급고", "광산" };
    return Tr(lang, names[static_cast<int>(kind)]);
}

void Sprite(Texture2D sheet, Rectangle source, Rectangle dest, Color tint = WHITE)
{
    DrawTexturePro(sheet, source, dest, Vector2{ 0.0f, 0.0f }, 0.0f, tint);
}

// units.png: 가로 8방향, 세로 (팀 2) x (일꾼, 병사) x (정지, 걷기1, 걷기2, 공격).
// 월드는 3D 모델로 그리므로 이 스프라이트는 선택 패널의 초상에만 쓴다.
void UnitSprite(const Unit& u, int facing, int frame, Vector2 center, float scale, Color tint = WHITE)
{
    const int row = (u.team == TEAM_ENEMY ? 8 : 0) + (u.kind == UnitKind::Soldier ? 4 : 0) + frame;
    const float size = 48.0f * scale;
    Sprite(g_units, Rectangle{ facing * 48.0f, row * 48.0f, 48.0f, 48.0f },
           Rectangle{ center.x - size * 0.5f, center.y - size * 0.5f, size, size }, tint);
}

void StructureSprite(const Unit& u, Rectangle dest, Color tint)
{
    if (u.kind == UnitKind::Mine)
    {
        Sprite(g_mine, Rectangle{ 0.0f, 0.0f, 80.0f, 80.0f }, dest, tint);
        return;
    }
    const int column = static_cast<int>(u.kind) - static_cast<int>(UnitKind::Base);
    Sprite(g_buildings, Rectangle{ column * 128.0f, (u.team == TEAM_ENEMY ? 128.0f : 0.0f), 128.0f, 128.0f },
           dest, tint);
}

// ---------------------------------------------------------------------------
// 색과 조명 (셰이더를 쓰지 않고 정점 색에 밝기를 구워 넣는다)
// ---------------------------------------------------------------------------
// 빛이 오는 방향 (시뮬 좌표, 정규화됨). 북서쪽 위에서 비친다.
constexpr Vector3 kSunSim{ -0.38f, -0.55f, 0.74f };

unsigned char Mul8(unsigned char value, float factor)
{
    const float v = value * factor;
    return static_cast<unsigned char>(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v));
}

Color Shade(Color c, float factor)
{
    return Color{ Mul8(c.r, factor), Mul8(c.g, factor), Mul8(c.b, factor), c.a };
}

Color MixColor(Color a, Color b, float t)
{
    const float s = ClampF(t, 0.0f, 1.0f);
    return Color{ static_cast<unsigned char>(a.r + (b.r - a.r) * s),
                  static_cast<unsigned char>(a.g + (b.g - a.g) * s),
                  static_cast<unsigned char>(a.b + (b.b - a.b) * s),
                  static_cast<unsigned char>(a.a + (b.a - a.a) * s) };
}

// 시뮬 좌표 법선을 받아 밝기 배수를 돌려준다 (0.62 ~ 1.0). 유닛/건물의 면 음영용.
float FaceLight(Vector3 simNormal)
{
    const float d = simNormal.x * kSunSim.x + simNormal.y * kSunSim.y + simNormal.z * kSunSim.z;
    return 0.62f + 0.38f * std::fmax(0.0f, d);
}

// 지형용 음영. 경사가 한눈에 읽혀야 하므로 대비를 훨씬 세게 준다 (0.42 ~ 1.0).
float TerrainLight(Vector3 simNormal)
{
    const float d = simNormal.x * kSunSim.x + simNormal.y * kSunSim.y + simNormal.z * kSunSim.z;
    return 0.42f + 0.58f * std::fmax(0.0f, d);
}

int ClampI(int value, int lo, int hi) { return value < lo ? lo : (value > hi ? hi : value); }

// ---------------------------------------------------------------------------
// 메시 빌더 (지형과 유닛 모델을 같은 방식으로 만든다)
//  위치는 전부 raylib 좌표(y-up). 색에 밝기를 구워 넣으므로 기본 셰이더로 충분하다.
// ---------------------------------------------------------------------------
struct MeshBuilder
{
    std::vector<float>         positions; // 정점당 3
    std::vector<float>         texcoords; // 정점당 2
    std::vector<float>         normals;   // 정점당 3
    std::vector<unsigned char> colors;    // 정점당 4

    void Reserve(std::size_t vertices)
    {
        positions.reserve(vertices * 3);
        texcoords.reserve(vertices * 2);
        normals.reserve(vertices * 3);
        colors.reserve(vertices * 4);
    }

    void Vertex(Vector3 p, Vector2 uv, Vector3 n, Color c)
    {
        positions.insert(positions.end(), { p.x, p.y, p.z });
        texcoords.insert(texcoords.end(), { uv.x, uv.y });
        normals.insert(normals.end(), { n.x, n.y, n.z });
        colors.insert(colors.end(), { c.r, c.g, c.b, c.a });
    }

    // a-b-c-d 순서의 사각형 하나 = 삼각형 (a,b,c) + (a,c,d).
    // uv는 a=(좌,상), b=(좌,하), c=(우,하), d=(우,상)에 대응한다.
    void Quad(Vector3 a, Vector3 b, Vector3 c, Vector3 d, Rectangle uv, Vector3 n, Color ca, Color cb, Color cc,
              Color cd)
    {
        const Vector2 uvA{ uv.x, uv.y };
        const Vector2 uvB{ uv.x, uv.y + uv.height };
        const Vector2 uvC{ uv.x + uv.width, uv.y + uv.height };
        const Vector2 uvD{ uv.x + uv.width, uv.y };
        Vertex(a, uvA, n, ca);
        Vertex(b, uvB, n, cb);
        Vertex(c, uvC, n, cc);
        Vertex(a, uvA, n, ca);
        Vertex(c, uvC, n, cc);
        Vertex(d, uvD, n, cd);
    }

    // GPU에 올린 Mesh. 배열은 raylib이 해제하므로 MemAlloc으로 잡는다.
    Mesh Upload() const
    {
        Mesh mesh{};
        mesh.vertexCount   = static_cast<int>(positions.size() / 3);
        mesh.triangleCount = mesh.vertexCount / 3;
        if (mesh.vertexCount == 0) return mesh;

        mesh.vertices  = static_cast<float*>(MemAlloc(static_cast<unsigned int>(positions.size() * sizeof(float))));
        mesh.texcoords = static_cast<float*>(MemAlloc(static_cast<unsigned int>(texcoords.size() * sizeof(float))));
        mesh.normals   = static_cast<float*>(MemAlloc(static_cast<unsigned int>(normals.size() * sizeof(float))));
        mesh.colors    = static_cast<unsigned char*>(MemAlloc(static_cast<unsigned int>(colors.size())));
        std::memcpy(mesh.vertices, positions.data(), positions.size() * sizeof(float));
        std::memcpy(mesh.texcoords, texcoords.data(), texcoords.size() * sizeof(float));
        std::memcpy(mesh.normals, normals.data(), normals.size() * sizeof(float));
        std::memcpy(mesh.colors, colors.data(), colors.size());

        UploadMesh(&mesh, false);
        return mesh;
    }
};

// 축에 나란한 상자 하나 (면마다 밝기를 달리해 조명 없이도 입체로 보이게 한다).
// center/size는 raylib 좌표: x = 앞뒤(+X가 유닛의 정면), y = 위, z = 좌우.
void AddBox(MeshBuilder& b, Vector3 center, Vector3 size, Color color)
{
    const float x0 = center.x - size.x * 0.5f, x1 = center.x + size.x * 0.5f;
    const float y0 = center.y - size.y * 0.5f, y1 = center.y + size.y * 0.5f;
    const float z0 = center.z - size.z * 0.5f, z1 = center.z + size.z * 0.5f;
    const Rectangle uv{ 0.0f, 0.0f, 1.0f, 1.0f };

    auto face = [&](Vector3 p1, Vector3 p2, Vector3 p3, Vector3 p4, Vector3 simNormal) {
        const Color c = Shade(color, FaceLight(simNormal));
        b.Quad(p1, p2, p3, p4, uv, ToRay(simNormal), c, c, c, c);
    };
    face({ x0, y1, z0 }, { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { 0.0f, 0.0f, 1.0f });  // 윗면
    face({ x0, y0, z1 }, { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { 0.0f, 0.0f, -1.0f }); // 아랫면
    face({ x1, y1, z0 }, { x1, y1, z1 }, { x1, y0, z1 }, { x1, y0, z0 }, { 1.0f, 0.0f, 0.0f });  // 정면
    face({ x0, y1, z1 }, { x0, y1, z0 }, { x0, y0, z0 }, { x0, y0, z1 }, { -1.0f, 0.0f, 0.0f }); // 뒷면
    face({ x1, y1, z1 }, { x0, y1, z1 }, { x0, y0, z1 }, { x1, y0, z1 }, { 0.0f, 1.0f, 0.0f });  // 오른쪽
    face({ x0, y1, z0 }, { x1, y1, z0 }, { x1, y0, z0 }, { x0, y0, z0 }, { 0.0f, -1.0f, 0.0f }); // 왼쪽
}

// ---------------------------------------------------------------------------
// 지형 메시
//  타일마다 네 꼭짓점 높이(CornerHeight)로 사각형 하나 = 삼각형 둘. 꼭짓점을 공유하므로
//  경사가 끊기지 않는다. 벽 타일은 위로 솟은 덩어리(윗면 + 드러난 옆면)로 바꿔 그린다.
//  매 프레임 다시 만들지 않고 TileMap의 내용이 바뀔 때만 다시 올린다.
// ---------------------------------------------------------------------------
constexpr float kWallRise = TILE_HEIGHT_STEP * 1.7f; // 벽 타일이 지면에서 솟는 높이
constexpr float kFogLift  = 0.9f;                    // 안개 덮개를 지형에서 띄우는 높이
constexpr float kLineLift = 2.5f;                    // 지면에 붙는 선/고리를 띄우는 높이

// raylib의 기본 절단면은 0.01 ~ 1000이라 맵(수천 단위)과 최대 줌 거리(CAMERA_MAX_DIST)를
// 전혀 담지 못한다. 설정하지 않으면 월드가 통째로 잘려 아무것도 안 보인다.
constexpr double kClipNear = 10.0;
constexpr double kClipFar  = 16000.0;

struct TerrainCache
{
    Model         model{};
    bool          loaded  = false;
    int           width   = 0;
    int           height  = 0;
    Vector2       origin{ 0.0f, 0.0f };
    std::uint32_t version = 0;
    std::uint64_t hash    = 0; // walls + levels 내용 (version은 건물 점유로도 바뀌므로 내용으로 확인한다)
};

TerrainCache g_terrain;

// tiles.png = 40px 타일 6칸 (땅 4종 + 바위 2종). 양옆 반 텍셀을 잘라 이웃 칸이 번지지 않게 한다.
Rectangle TileUv(int column)
{
    constexpr float kColumn = 1.0f / 6.0f;
    constexpr float kInsetU = 0.5f / 240.0f;
    constexpr float kInsetV = 0.5f / 40.0f;
    return Rectangle{ column * kColumn + kInsetU, kInsetV, kColumn - kInsetU * 2.0f, 1.0f - kInsetV * 2.0f };
}

// 고도에 따른 바탕 밝기 (텍스처에 곱해지는 값이라 흰색에 가깝게 잡는다)
Color GroundTint(float height, float light)
{
    // 실제 맵은 대개 0~3단계만 쓰므로 그 구간에서 색이 다 변하게 한다
    const float t = ClampF(height / (4.0f * TILE_HEIGHT_STEP), 0.0f, 1.0f);
    const Color low{ 168, 184, 190, 255 };  // 낮은 곳: 푸르스름하게 가라앉는다
    const Color high{ 255, 246, 212, 255 }; // 높은 곳: 햇빛을 받아 밝다
    return Shade(MixColor(low, high, t), light);
}

std::uint64_t TerrainHash(const TileMap& map)
{
    std::uint64_t h = 1469598103934665603ULL; // FNV-1a
    auto feed = [&h](std::uint8_t byte) {
        h ^= byte;
        h *= 1099511628211ULL;
    };
    for (std::uint8_t v : map.walls) feed(v);
    for (std::uint8_t v : map.levels) feed(v);
    feed(static_cast<std::uint8_t>(map.levels.empty() ? 1 : 0));
    return h;
}

void BuildTerrainModel(const TileMap& map)
{
    MeshBuilder b;
    b.Reserve(static_cast<std::size_t>(map.width) * map.height * 12);

    for (int y = 0; y < map.height; ++y)
    {
        for (int x = 0; x < map.width; ++x)
        {
            const float c00 = map.CornerHeight(x, y);
            const float c10 = map.CornerHeight(x + 1, y);
            const float c01 = map.CornerHeight(x, y + 1);
            const float c11 = map.CornerHeight(x + 1, y + 1);
            const float x0 = map.origin.x + x * TILE_SIZE, x1 = x0 + TILE_SIZE;
            const float z0 = map.origin.y + y * TILE_SIZE, z1 = z0 + TILE_SIZE;

            // 기울기에서 법선을 직접 구한다 (시뮬 좌표 z-up이라 부호를 통제할 수 있다)
            const float dzdx = ((c10 + c11) - (c00 + c01)) * 0.5f / TILE_SIZE;
            const float dzdy = ((c01 + c11) - (c00 + c10)) * 0.5f / TILE_SIZE;
            const float inv  = 1.0f / std::sqrt(dzdx * dzdx + dzdy * dzdy + 1.0f);
            const Vector3 n{ -dzdx * inv, -dzdy * inv, inv };

            const float hi     = std::fmax(std::fmax(c00, c10), std::fmax(c01, c11));
            const float lo     = std::fmin(std::fmin(c00, c10), std::fmin(c01, c11));
            const bool  wall   = map.IsWall(x, y);
            const bool  steep  = (hi - lo) > TILE_HEIGHT_STEP * 0.7f;
            const unsigned variation = static_cast<unsigned>(x * 7 + y * 13 + x * y);
            const int column = (wall || steep) ? 4 + static_cast<int>(variation % 2)
                                               : static_cast<int>(variation % 4);
            const Rectangle uv = TileUv(column);

            if (!wall)
            {
                const float light = TerrainLight(n);
                b.Quad(Vector3{ x0, c00, z0 }, Vector3{ x0, c01, z1 }, Vector3{ x1, c11, z1 },
                       Vector3{ x1, c10, z0 }, uv, ToRay(n), GroundTint(c00, light), GroundTint(c01, light),
                       GroundTint(c11, light), GroundTint(c10, light));
                continue;
            }

            // 벽: 평평한 윗면 + 이웃이 벽이 아닌 쪽의 옆면
            const float top = hi + kWallRise;
            const Color cap = Shade(Color{ 240, 232, 214, 255 }, TerrainLight(Vector3{ 0.0f, 0.0f, 1.0f }));
            b.Quad(Vector3{ x0, top, z0 }, Vector3{ x0, top, z1 }, Vector3{ x1, top, z1 }, Vector3{ x1, top, z0 },
                   uv, Vector3{ 0.0f, 1.0f, 0.0f }, cap, cap, cap, cap);

            auto side = [&](Vector3 simNormal, Vector3 p1, Vector3 p2, Vector3 p3, Vector3 p4) {
                const Color c = Shade(Color{ 228, 218, 200, 255 }, TerrainLight(simNormal));
                b.Quad(p1, p2, p3, p4, uv, ToRay(simNormal), c, c, c, c);
            };
            if (!map.IsWall(x, y - 1))
                side({ 0.0f, -1.0f, 0.0f }, { x0, top, z0 }, { x0, c00, z0 }, { x1, c10, z0 }, { x1, top, z0 });
            if (!map.IsWall(x, y + 1))
                side({ 0.0f, 1.0f, 0.0f }, { x1, top, z1 }, { x1, c11, z1 }, { x0, c01, z1 }, { x0, top, z1 });
            if (!map.IsWall(x - 1, y))
                side({ -1.0f, 0.0f, 0.0f }, { x0, top, z1 }, { x0, c01, z1 }, { x0, c00, z0 }, { x0, top, z0 });
            if (!map.IsWall(x + 1, y))
                side({ 1.0f, 0.0f, 0.0f }, { x1, top, z0 }, { x1, c10, z0 }, { x1, c11, z1 }, { x1, top, z1 });
        }
    }

    if (g_terrain.loaded) UnloadModel(g_terrain.model);
    g_terrain.model  = LoadModelFromMesh(b.Upload());
    g_terrain.loaded = true;
    // 기존 타일 그림을 그대로 입힌다 (UnloadModel은 재질의 텍스처를 해제하지 않으므로 공유해도 된다)
    if (IsTextureValid(g_tiles)) g_terrain.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = g_tiles;
}

void EnsureTerrain(const TileMap& map)
{
    if (!map.Enabled()) return;

    const bool sameShape = g_terrain.loaded && g_terrain.width == map.width && g_terrain.height == map.height &&
                           g_terrain.origin.x == map.origin.x && g_terrain.origin.y == map.origin.y;
    if (sameShape && g_terrain.version == map.version) return;

    // version은 건물 점유만 바뀌어도 올라가므로, 실제 지형(벽/고도)이 바뀌었을 때만 다시 만든다
    const std::uint64_t hash = TerrainHash(map);
    g_terrain.version = map.version;
    if (sameShape && g_terrain.hash == hash) return;

    g_terrain.width  = map.width;
    g_terrain.height = map.height;
    g_terrain.origin = map.origin;
    g_terrain.hash   = hash;
    BuildTerrainModel(map);
}

void UnloadTerrain()
{
    if (g_terrain.loaded) UnloadModel(g_terrain.model);
    g_terrain = TerrainCache{};
}

// ---------------------------------------------------------------------------
// 유닛 모델 (이 프로젝트 고유의 디자인)
//  "운반기": 궤도 위에 집게를 단 작업 기계.  "강습 보병": 각진 장갑과 단순한 총열.
//  종류 x 팀마다 한 번만 만들어 두고 DrawModelEx로 그린다 -> 한 기당 드로우콜 한 번.
//  모델의 정면은 로컬 +X, 발바닥은 y = 0이다.
// ---------------------------------------------------------------------------
Model g_unitModel[2][2]{}; // [0] 운반기 / [1] 강습 보병, [팀] 0 = 파랑, 1 = 빨강
bool  g_unitModelsLoaded = false;

int ModelKindIndex(UnitKind kind) { return kind == UnitKind::Worker ? 0 : 1; }
int ModelTeamIndex(int team) { return team == TEAM_ENEMY ? 1 : 0; }

void BuildWorkerModel(MeshBuilder& b, Color team)
{
    const float r = StatsOf(UnitKind::Worker).radius;
    const Color hull  = Shade(team, 0.95f);
    const Color cabin = Shade(team, 1.22f);
    const Color metal{ 74, 80, 92, 255 };
    const Color metalDark{ 48, 52, 62, 255 };
    const Color lamp{ 250, 206, 110, 255 };

    AddBox(b, { 0.0f, r * 0.22f, -r * 0.62f }, { r * 1.9f, r * 0.44f, r * 0.42f }, metalDark); // 궤도
    AddBox(b, { 0.0f, r * 0.22f, r * 0.62f }, { r * 1.9f, r * 0.44f, r * 0.42f }, metalDark);
    AddBox(b, { 0.0f, r * 0.62f, 0.0f }, { r * 1.55f, r * 0.5f, r * 1.35f }, hull);            // 섀시
    AddBox(b, { -r * 0.18f, r * 1.05f, 0.0f }, { r * 0.85f, r * 0.5f, r * 0.9f }, cabin);      // 조종실
    AddBox(b, { r * 0.95f, r * 0.52f, 0.0f }, { r * 0.6f, r * 0.26f, r * 1.0f }, metal);       // 앞 집게
    AddBox(b, { r * 1.18f, r * 0.52f, -r * 0.4f }, { r * 0.3f, r * 0.2f, r * 0.2f }, metal);
    AddBox(b, { r * 1.18f, r * 0.52f, r * 0.4f }, { r * 0.3f, r * 0.2f, r * 0.2f }, metal);
    AddBox(b, { -r * 0.55f, r * 1.42f, 0.0f }, { r * 0.26f, r * 0.26f, r * 0.26f }, lamp);     // 작업등
}

void BuildSoldierModel(MeshBuilder& b, Color team)
{
    const float r = StatsOf(UnitKind::Soldier).radius;
    const Color armor    = Shade(team, 0.95f);
    const Color armorLit = Shade(team, 1.22f);
    const Color metal{ 74, 80, 92, 255 };
    const Color metalDark{ 46, 50, 60, 255 };
    const Color visor{ 150, 230, 240, 255 };

    AddBox(b, { 0.0f, r * 0.36f, -r * 0.3f }, { r * 0.42f, r * 0.72f, r * 0.34f }, metalDark); // 다리
    AddBox(b, { 0.0f, r * 0.36f, r * 0.3f }, { r * 0.42f, r * 0.72f, r * 0.34f }, metalDark);
    AddBox(b, { 0.0f, r * 1.05f, 0.0f }, { r * 0.64f, r * 0.72f, r * 0.95f }, armor);          // 몸통
    AddBox(b, { 0.0f, r * 1.34f, -r * 0.56f }, { r * 0.52f, r * 0.32f, r * 0.3f }, armorLit);  // 어깨 장갑
    AddBox(b, { 0.0f, r * 1.34f, r * 0.56f }, { r * 0.52f, r * 0.32f, r * 0.3f }, armorLit);
    AddBox(b, { -r * 0.44f, r * 1.1f, 0.0f }, { r * 0.3f, r * 0.62f, r * 0.62f }, metal);      // 보급 배낭
    AddBox(b, { r * 0.04f, r * 1.6f, 0.0f }, { r * 0.44f, r * 0.38f, r * 0.46f }, metalDark);  // 헬멧
    AddBox(b, { r * 0.26f, r * 1.6f, 0.0f }, { r * 0.12f, r * 0.16f, r * 0.36f }, visor);      // 바이저
    AddBox(b, { r * 0.55f, r * 1.04f, -r * 0.42f }, { r * 1.1f, r * 0.2f, r * 0.2f }, metal);  // 총열
    AddBox(b, { r * 0.05f, r * 0.92f, -r * 0.42f }, { r * 0.3f, r * 0.34f, r * 0.24f }, metalDark);
}

void LoadUnitModels()
{
    for (int t = 0; t < 2; ++t)
    {
        const Color team = TeamColor(t == 0 ? TEAM_PLAYER : TEAM_ENEMY);
        MeshBuilder worker, soldier;
        worker.Reserve(256);
        soldier.Reserve(320);
        BuildWorkerModel(worker, team);
        BuildSoldierModel(soldier, team);
        g_unitModel[0][t] = LoadModelFromMesh(worker.Upload());
        g_unitModel[1][t] = LoadModelFromMesh(soldier.Upload());
    }
    g_unitModelsLoaded = true;
}

void UnloadUnitModels()
{
    if (!g_unitModelsLoaded) return;
    for (int k = 0; k < 2; ++k)
        for (int t = 0; t < 2; ++t) UnloadModel(g_unitModel[k][t]);
    g_unitModelsLoaded = false;
}

// ---------------------------------------------------------------------------
// 3D 보조 (지면에 붙는 선, 화면 투영)
// ---------------------------------------------------------------------------
float HeightAt(const TileMap& map, Vector2 ground) { return map.Enabled() ? map.HeightAt(ground) : 0.0f; }

// 지면 높이를 따라가는 선 (경사에서도 땅에 붙어 보이도록 타일 간격으로 쪼갠다)
void DrawGroundLine(const TileMap& map, Vector2 a, Vector2 b, float lift, Color color)
{
    const float distance = std::sqrt(LengthSq(Vec2Sub(b, a)));
    const int   steps    = ClampI(static_cast<int>(distance / TILE_SIZE) + 1, 1, 64);
    Vector3     previous = ToRay(XYZ(a, HeightAt(map, a) + lift));
    for (int i = 1; i <= steps; ++i)
    {
        const Vector2 g = LerpVec2(a, b, static_cast<float>(i) / steps);
        const Vector3 p = ToRay(XYZ(g, HeightAt(map, g) + lift));
        DrawLine3D(previous, p, color);
        previous = p;
    }
}

// 지면에 붙는 고리 (선택 표시, 명령 마커)
void DrawGroundRing(const TileMap& map, Vector2 center, float radius, Color color, int segments = 20)
{
    Vector3 previous{};
    for (int i = 0; i <= segments; ++i)
    {
        const float   angle = i * (2.0f * PI) / segments;
        const Vector2 g{ center.x + std::cos(angle) * radius, center.y + std::sin(angle) * radius };
        const Vector3 p = ToRay(XYZ(g, HeightAt(map, g) + kLineLift));
        if (i > 0) DrawLine3D(previous, p, color);
        previous = p;
    }
}

// 지면에 붙는 사각형 테두리 (건물 발자국, 배치 고스트)
void DrawGroundRect(const TileMap& map, Rectangle r, float lift, Color color)
{
    const Vector2 a{ r.x, r.y }, b{ r.x + r.width, r.y }, c{ r.x + r.width, r.y + r.height }, d{ r.x, r.y + r.height };
    DrawGroundLine(map, a, b, lift, color);
    DrawGroundLine(map, b, c, lift, color);
    DrawGroundLine(map, c, d, lift, color);
    DrawGroundLine(map, d, a, lift, color);
}

// 지상 평면의 사각형 위에 올라선 상자 (건물용). height는 지면에서의 높이.
// raylib의 DrawCube는 모든 면을 같은 색으로 칠해 위에서 내려다보면 평평한 사각형으로만 보이므로
// 면마다 밝기를 달리해 직접 그린다. 꼭짓점은 바깥에서 봤을 때 반시계 방향으로 넘긴다(앞면 판정).
void DrawBlock(Vector2 center, float sizeX, float sizeY, float baseZ, float height, Color color)
{
    const float x0 = center.x - sizeX * 0.5f, x1 = center.x + sizeX * 0.5f;
    const float y0 = center.y - sizeY * 0.5f, y1 = center.y + sizeY * 0.5f;
    const float z0 = baseZ, z1 = baseZ + height;

    auto face = [&](Vector3 a, Vector3 b, Vector3 c, Vector3 d, Vector3 n, float extra) {
        const Color lit = Shade(color, FaceLight(n) * extra);
        DrawTriangle3D(ToRay(a), ToRay(b), ToRay(c), lit);
        DrawTriangle3D(ToRay(a), ToRay(c), ToRay(d), lit);
    };
    face({ x0, y0, z1 }, { x0, y1, z1 }, { x1, y1, z1 }, { x1, y0, z1 }, { 0.0f, 0.0f, 1.0f }, 1.08f); // 윗면
    face({ x0, y0, z1 }, { x1, y0, z1 }, { x1, y0, z0 }, { x0, y0, z0 }, { 0.0f, -1.0f, 0.0f }, 0.92f);
    face({ x1, y1, z1 }, { x0, y1, z1 }, { x0, y1, z0 }, { x1, y1, z0 }, { 0.0f, 1.0f, 0.0f }, 0.92f);
    face({ x0, y1, z1 }, { x0, y0, z1 }, { x0, y0, z0 }, { x0, y1, z0 }, { -1.0f, 0.0f, 0.0f }, 0.92f);
    face({ x1, y0, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { x1, y0, z0 }, { 1.0f, 0.0f, 0.0f }, 0.92f);

    DrawCubeWires(ToRay(Vector3{ center.x, center.y, baseZ + height * 0.5f }), sizeX, height, sizeY,
                  Shade(color, 0.45f));
}

// 네 면 피라미드 (광물 결정). 면마다 밝기를 달리해 결정면처럼 보이게 한다.
void DrawSpike(Vector2 at, float baseZ, float radius, float height, Color color)
{
    const Vector3 top = ToRay(Vector3{ at.x, at.y, baseZ + height });
    for (int i = 0; i < 4; ++i)
    {
        const float a0 = (i + 0.5f) * (PI * 0.5f), a1 = (i + 1.5f) * (PI * 0.5f);
        const Vector2 p0{ at.x + std::cos(a0) * radius, at.y + std::sin(a0) * radius };
        const Vector2 p1{ at.x + std::cos(a1) * radius, at.y + std::sin(a1) * radius };
        const float   am = (a0 + a1) * 0.5f;
        const Vector3 n{ std::cos(am) * 0.8f, std::sin(am) * 0.8f, 0.6f };
        DrawTriangle3D(ToRay(Vector3{ p1.x, p1.y, baseZ - 2.0f }), ToRay(Vector3{ p0.x, p0.y, baseZ - 2.0f }), top,
                       Shade(color, FaceLight(n)));
    }
}

bool ProjectToScreen(const Camera3D& cam, Vector3 rayPos, Vector2& out)
{
    const Vector3 forward{ cam.target.x - cam.position.x, cam.target.y - cam.position.y,
                           cam.target.z - cam.position.z };
    const Vector3 rel{ rayPos.x - cam.position.x, rayPos.y - cam.position.y, rayPos.z - cam.position.z };
    if (forward.x * rel.x + forward.y * rel.y + forward.z * rel.z <= 0.0f) return false; // 카메라 뒤
    out = GetWorldToScreen(rayPos, cam);
    return true;
}

// 그 지점에서 월드 1단위가 몇 픽셀인지 (체력바를 거리와 무관하게 읽히는 크기로 그리려고 쓴다)
float PixelsPerUnit(const Camera3D& cam, Vector3 rayPos)
{
    const float dx = rayPos.x - cam.position.x, dy = rayPos.y - cam.position.y, dz = rayPos.z - cam.position.z;
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (distance < 1.0f) return 1.0f;
    return GetScreenHeight() / (2.0f * distance * std::tan(cam.fovy * 0.5f * DEG2RAD));
}

// 항상 카메라를 향해야 하는 막대(체력, 공사/생산 진행)는 3D 패스에서 모아 두었다가
// EndMode3D 뒤에 화면 공간으로 그린다. 용량을 재사용해 매 프레임 할당하지 않는다.
struct ScreenBar
{
    Vector2 at{ 0.0f, 0.0f };
    float   width  = 0.0f;
    float   height = 0.0f;
    float   ratio  = 0.0f;
    Color   color  = GREEN;
};

std::vector<ScreenBar> g_bars;
std::vector<char>      g_selected; // 슬롯별 선택 여부

void QueueBar(const Camera3D& cam, Vector3 simTop, float worldWidth, float ratio, Color color)
{
    const Vector3 rayPos = ToRay(simTop);
    Vector2       at{};
    if (!ProjectToScreen(cam, rayPos, at)) return;
    if (at.x < -120.0f || at.y < -120.0f || at.x > GetScreenWidth() + 120.0f || at.y > GetScreenHeight() + 120.0f)
        return;

    const float width  = ClampF(worldWidth * PixelsPerUnit(cam, rayPos), 14.0f, 110.0f);
    const float height = ClampF(width * 0.12f, 3.0f, 6.0f);
    g_bars.push_back(ScreenBar{ Vector2{ at.x - width * 0.5f, at.y - height }, width, height,
                                ClampF(ratio, 0.0f, 1.0f), color });
}

void QueueHealthBar(const Camera3D& cam, Vector3 simTop, float worldWidth, int hp, int maxHp)
{
    const float ratio = maxHp > 0 ? static_cast<float>(hp) / maxHp : 0.0f;
    QueueBar(cam, simTop, worldWidth, ratio, ratio > 0.5f ? GREEN : (ratio > 0.25f ? GOLD : RED));
}

void DrawQueuedBars()
{
    for (const ScreenBar& bar : g_bars)
    {
        DrawRectangleV(bar.at, Vector2{ bar.width, bar.height }, Fade(BLACK, 0.7f));
        DrawRectangleV(bar.at, Vector2{ bar.width * bar.ratio, bar.height }, bar.color);
    }
    g_bars.clear();
}

// ---------------------------------------------------------------------------
// 월드
// ---------------------------------------------------------------------------
struct TileRange { int x0, y0, x1, y1; };

// 카메라가 내려다보는 범위를 넉넉히 감싸는 타일 구간 (안개 덮개를 그릴 범위)
TileRange VisibleTiles(const TileMap& map, const RtsCamera& camera)
{
    const float     reach = camera.distance * 1.6f + TILE_SIZE * 4.0f;
    const TileCoord lo    = map.TileAt(Vector2{ camera.focus.x - reach, camera.focus.y - reach });
    const TileCoord hi    = map.TileAt(Vector2{ camera.focus.x + reach, camera.focus.y + reach });
    return TileRange{ std::max(lo.x, 0), std::max(lo.y, 0), std::min(hi.x, map.width - 1),
                      std::min(hi.y, map.height - 1) };
}

void DrawTerrain(const TileMap& map)
{
    if (!map.Enabled() || !g_terrain.loaded)
    {
        // 맵 없음(샌드박스/테스트 상황): 평평한 바닥과 배경 격자만
        DrawPlane(Vector3{ 0.0f, 0.0f, 0.0f }, Vector2{ WORLD_GRID_SIZE * 40.0f, WORLD_GRID_SIZE * 40.0f },
                  Color{ 34, 40, 50, 255 });
        DrawGrid(40, WORLD_GRID_SIZE);
        return;
    }
    // 정점 색에 밝기를 구워 넣었으므로 앞뒷면 구분이 필요 없다 (옆면 와인딩 사고 방지)
    rlDisableBackfaceCulling();
    DrawModel(g_terrain.model, Vector3{ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
    rlEnableBackfaceCulling();
}

// 안 가 본 곳은 거의 검게, 지금 보이지 않는 곳은 어둡게. 지형 위를 덮는 반투명 판.
void DrawFog(const World& world, TileRange range, int viewTeam)
{
    if (!world.fog || viewTeam == TEAM_NEUTRAL) return;
    const TileMap&                   map      = world.map;
    const std::vector<std::uint8_t>& visible  = world.visible[viewTeam - 1];
    const std::vector<std::uint8_t>& explored = world.explored[viewTeam - 1];
    if (visible.empty()) return;

    rlDisableBackfaceCulling();
    rlDisableDepthMask(); // 깊이를 쓰지 않아 뒤이어 그릴 선/유닛이 가려지지 않는다
    for (int y = range.y0; y <= range.y1; ++y)
    {
        for (int x = range.x0; x <= range.x1; ++x)
        {
            const std::size_t i = static_cast<std::size_t>(y * map.width + x);
            if (visible[i]) continue;

            const Color color{ 6, 8, 14, static_cast<unsigned char>(explored[i] ? 125 : 238) };
            const float x0 = map.origin.x + x * TILE_SIZE, x1 = x0 + TILE_SIZE;
            const float z0 = map.origin.y + y * TILE_SIZE, z1 = z0 + TILE_SIZE;
            float c00 = map.CornerHeight(x, y), c10 = map.CornerHeight(x + 1, y);
            float c01 = map.CornerHeight(x, y + 1), c11 = map.CornerHeight(x + 1, y + 1);
            if (map.IsWall(x, y))
            {
                // 벽은 솟아 있으므로 그 윗면 높이에 평평하게 덮는다
                const float top = std::fmax(std::fmax(c00, c10), std::fmax(c01, c11)) + kWallRise;
                c00 = c10 = c01 = c11 = top;
            }
            const Vector3 v00{ x0, c00 + kFogLift, z0 };
            const Vector3 v10{ x1, c10 + kFogLift, z0 };
            const Vector3 v01{ x0, c01 + kFogLift, z1 };
            const Vector3 v11{ x1, c11 + kFogLift, z1 };
            DrawTriangle3D(v00, v01, v11, color);
            DrawTriangle3D(v00, v11, v10, color);
        }
    }
    rlEnableDepthMask();
    rlEnableBackfaceCulling();
}

// 적 건물과 광산은 한 번 본 뒤에는 계속 보여 준다
bool StructureShown(const World& world, int viewTeam, const Unit& u)
{
    if (viewTeam == TEAM_NEUTRAL || !world.fog || u.team == viewTeam) return true;
    const int size = StatsOf(u.kind).tiles;
    for (int y = u.tileY; y < u.tileY + size; ++y)
        for (int x = u.tileX; x < u.tileX + size; ++x)
            if (IsExploredAt(world, viewTeam, world.map.CenterOf(TileCoord{ x, y }))) return true;
    return false;
}

// 광산: 땅에서 솟은 광물 결정 다발
void DrawMineBody(Vector2 center, float baseZ, float size, Color tint)
{
    static const float kSpikes[5][4] = { { -0.22f, 0.10f, 0.30f, 1.00f },
                                         { 0.18f, -0.18f, 0.26f, 0.82f },
                                         { 0.00f, -0.02f, 0.34f, 1.25f },
                                         { -0.14f, -0.30f, 0.20f, 0.62f },
                                         { 0.26f, 0.24f, 0.22f, 0.70f } };
    for (const float* s : kSpikes)
    {
        const Vector2 at{ center.x + s[0] * size, center.y + s[1] * size };
        DrawSpike(at, baseZ, s[2] * size * 0.5f, s[3] * size * 0.5f, tint);
    }
}

void DrawStructure(const World& world, const Unit& u, bool selected, bool seen, const Camera3D& cam)
{
    const TileMap&   map   = world.map;
    const Rectangle  r     = FootprintOf(u);
    const KindStats& stats = StatsOf(u.kind);
    const Vector2    center{ u.position.x, u.position.y };
    const float      baseZ = u.position.z;
    const float      size  = r.width;
    const bool       flash = u.hitTick != 0 && world.tick - u.hitTick < 3;

    // 공사 중이면 낮게, 기억만 하고 있는 적 건물이면 어둡게
    const float grow  = u.complete ? 1.0f : 0.3f + 0.7f * ClampF(static_cast<float>(u.progress) / stats.buildTicks,
                                                                 0.0f, 1.0f);
    const float light = (seen ? 1.0f : 0.45f) * (u.complete ? 1.0f : 0.8f);
    auto body = [&](Color c) {
        const Color lit = Shade(c, light);
        return flash ? MixColor(lit, Color{ 255, 190, 190, 255 }, 0.6f) : lit;
    };
    const Color team = TeamColor(u.team);

    switch (u.kind)
    {
    case UnitKind::Mine:
        DrawMineBody(center, baseZ, size, body(Color{ 96, 205, 222, 255 }));
        break;

    case UnitKind::Base:
        // 본진: 넓은 받침 + 단을 올린 상부 + 네 귀퉁이 기둥
        DrawBlock(center, size * 0.86f, size * 0.86f, baseZ, 40.0f * grow, body(Shade(team, 0.8f)));
        DrawBlock(center, size * 0.52f, size * 0.52f, baseZ + 40.0f * grow, 30.0f * grow, body(Shade(team, 1.05f)));
        for (int i = 0; i < 4; ++i)
        {
            const float ox = (i & 1) ? 0.37f : -0.37f;
            const float oy = (i & 2) ? 0.37f : -0.37f;
            DrawBlock(Vector2{ center.x + ox * size, center.y + oy * size }, size * 0.18f, size * 0.18f, baseZ,
                      56.0f * grow, body(Color{ 96, 104, 120, 255 }));
        }
        break;

    case UnitKind::Barracks:
        // 병영: 낮은 몸체 + 좁은 지붕 + 정면(시뮬 -y쪽) 출입구
        DrawBlock(center, size * 0.84f, size * 0.84f, baseZ, 36.0f * grow, body(Shade(team, 0.85f)));
        DrawBlock(center, size * 0.6f, size * 0.52f, baseZ + 36.0f * grow, 14.0f * grow, body(Shade(team, 1.15f)));
        DrawBlock(Vector2{ center.x, center.y - size * 0.4f }, size * 0.34f, size * 0.1f, baseZ, 22.0f * grow,
                  body(Color{ 42, 46, 56, 255 }));
        break;

    case UnitKind::Depot:
        // 보급고: 납작한 받침 + 원통 탱크
        DrawBlock(center, size * 0.8f, size * 0.8f, baseZ, 18.0f * grow, body(Shade(team, 0.8f)));
        DrawCylinderEx(ToRay(Vector3{ center.x, center.y, baseZ + 18.0f * grow }),
                       ToRay(Vector3{ center.x, center.y, baseZ + (18.0f + 22.0f) * grow }), size * 0.3f,
                       size * 0.26f, 10, body(Shade(team, 1.1f)));
        break;

    default:
        DrawBlock(center, size * 0.8f, size * 0.8f, baseZ, 30.0f * grow, body(team));
        break;
    }

    // 공사 중이면 완성 크기를 윤곽선으로 보여 준다
    if (!u.complete)
    {
        const Vector3 at = ToRay(Vector3{ center.x, center.y, baseZ + 28.0f });
        DrawCubeWires(at, size * 0.86f, 56.0f, size * 0.86f, Fade(GOLD, 0.55f));
    }

    if (u.kind != UnitKind::Mine)
    {
        const float top = baseZ + 74.0f;
        if (!u.complete || u.hp < stats.maxHp || selected)
            QueueHealthBar(cam, Vector3{ center.x, center.y, top }, size * 0.8f, u.hp, stats.maxHp);

        // 공사 / 생산 진행 막대
        float progress = -1.0f;
        if (!u.complete) progress = static_cast<float>(u.progress) / stats.buildTicks;
        else if (!u.queue.empty()) progress = static_cast<float>(u.progress) / StatsOf(u.queue.front()).buildTicks;
        if (progress >= 0.0f)
            QueueBar(cam, Vector3{ center.x, center.y, top + 9.0f }, size * 0.8f, progress, GOLD);
    }

    if (selected)
    {
        DrawGroundRect(map, r, kLineLift, GOLD);
        if (u.hasRally && u.team == TEAM_PLAYER)
        {
            DrawGroundLine(map, center, XY(u.rally), kLineLift, Fade(GREEN, 0.5f));
            DrawGroundRing(map, XY(u.rally), 9.0f, GREEN, 16);
        }
    }
}

// 유닛이 향한 방향(도). 모델의 정면이 로컬 +X이므로 시뮬 평면 방향 (dx, dy)는 -atan2(dy, dx)가 된다.
float YawOf(Vector2 direction)
{
    return -std::atan2(direction.y, direction.x) * RAD2DEG;
}

// 현재 각도에서 목표 각도로 최단 방향으로 돌린다 (프레임 시간 기준이라 보간과 무관)
float TurnToward(float current, float target, float frameTime)
{
    float delta = std::fmod(target - current + 540.0f, 360.0f) - 180.0f;
    const float step = 720.0f * frameTime;
    if (delta > step) delta = step;
    if (delta < -step) delta = -step;
    return std::fmod(current + delta + 360.0f, 360.0f);
}

void DrawMobile(const World& world, const Unit& u, std::size_t slot, RenderCache& cache, float alpha, bool selected,
                const Camera3D& cam, float frameTime)
{
    const TileMap& map       = world.map;
    const Vector3  p         = RenderPositionOf(u, alpha);
    const Vector2  ground{ p.x, p.y };
    const Vector2  step      = Vec2Sub(XY(u.position), XY(u.previousPosition));
    const bool     moving    = LengthSq(step) > 1.0f;
    const bool     attacking = u.attackTick != 0 && world.tick - u.attackTick < 4;
    const bool     flash     = u.hitTick != 0 && world.tick - u.hitTick < 3;

    if (cache.ids[slot] != u.id)
    {
        cache.ids[slot] = u.id;
        cache.yaw[slot] = u.team == TEAM_ENEMY ? 180.0f : 0.0f;
    }
    if (attacking) cache.yaw[slot] = TurnToward(cache.yaw[slot], YawOf(Vec2Sub(XY(u.attackPoint), XY(u.position))), frameTime);
    else if (moving) cache.yaw[slot] = TurnToward(cache.yaw[slot], YawOf(step), frameTime);
    const float yaw = cache.yaw[slot];

    if (selected) DrawGroundRing(map, ground, u.radius + 4.0f, GOLD);

    // 걸을 때 살짝 들썩이게 (유닛마다 위상을 어긋나게)
    const float bob   = moving ? std::sin((world.tick + alpha) * 1.1f + u.id) * 1.2f : 0.0f;
    const float scale = u.radius / std::fmax(1.0f, StatsOf(u.kind).radius);
    const Color tint  = flash ? Color{ 255, 150, 150, 255 } : WHITE;
    if (g_unitModelsLoaded)
    {
        DrawModelEx(g_unitModel[ModelKindIndex(u.kind)][ModelTeamIndex(u.team)],
                    ToRay(Vector3{ p.x, p.y, p.z + bob }), Vector3{ 0.0f, 1.0f, 0.0f }, yaw,
                    Vector3{ scale, scale, scale }, tint);
    }
    else
    {
        DrawBlock(ground, u.radius * 1.4f, u.radius * 1.4f, p.z, u.radius * 1.6f,
                  flash ? WHITE : TeamColor(u.team));
    }

    // 총구 섬광
    if (attacking)
    {
        const float   yawRad = -yaw * DEG2RAD;
        const Vector2 muzzle{ ground.x + std::cos(yawRad) * u.radius * 1.3f,
                              ground.y + std::sin(yawRad) * u.radius * 1.3f };
        DrawCube(ToRay(Vector3{ muzzle.x, muzzle.y, p.z + u.radius * 1.05f }), 5.0f, 5.0f, 5.0f,
                 Fade(Color{ 255, 232, 150, 255 }, 0.85f));
    }

    // 위치 고수: 발밑에 금색 표지
    if (u.order == UnitOrder::Hold)
        DrawCubeWires(ToRay(Vector3{ ground.x, ground.y, p.z + 1.0f }), u.radius * 1.9f, 2.0f, u.radius * 1.9f, GOLD);

    // 일꾼이 든 광물
    if (u.kind == UnitKind::Worker && u.carrying > 0)
    {
        DrawCube(ToRay(Vector3{ ground.x, ground.y, p.z + u.radius * 2.0f }), 7.0f, 7.0f, 7.0f,
                 Color{ 150, 230, 240, 255 });
    }

    if (u.hp < StatsOf(u.kind).maxHp || selected)
    {
        QueueHealthBar(cam, Vector3{ ground.x, ground.y, p.z + u.radius * 2.5f }, u.radius * 2.2f, u.hp,
                       StatsOf(u.kind).maxHp);
    }
}

// 선택 유닛의 남은 이동 경로. F3이면 모든 유닛의 계산된 경로를 보여 준다.
void DrawPaths(const World& world, const InputState& state, float alpha)
{
    const TileMap& map = world.map;
    for (UnitHandle handle : state.selection.units)
    {
        const Unit* u = Resolve(world, handle);
        if (u == nullptr) continue;

        // 순찰 구간: 두 끝점을 잇는 선. waypoints 체인과 무관하게 항상 보여 준다.
        if (u->order == UnitOrder::Patrol)
        {
            DrawGroundLine(map, XY(u->patrolA), XY(u->patrolB), kLineLift, Fade(SKYBLUE, 0.4f));
            DrawGroundRing(map, XY(u->patrolA), 6.0f, Fade(SKYBLUE, 0.8f), 12);
            DrawGroundRing(map, XY(u->patrolB), 6.0f, Fade(SKYBLUE, 0.8f), 12);
            continue;
        }

        if (u->waypoints.empty() || (u->order != UnitOrder::Move && u->order != UnitOrder::AttackMove)) continue;

        Vector2 from = XY(RenderPositionOf(*u, alpha));
        DrawGroundLine(map, from, XY(u->target), kLineLift, Fade(GREEN, 0.35f));
        from = XY(u->target);
        DrawGroundRing(map, from, 5.0f, Fade(GREEN, 0.8f), 12);
        for (const Vector3& to : u->waypoints)
        {
            DrawGroundLine(map, from, XY(to), kLineLift, Fade(GREEN, 0.35f));
            DrawGroundRing(map, XY(to), 5.0f, Fade(GREEN, 0.8f), 12);
            from = XY(to);
        }
    }

    if (!state.showPaths) return;
    for (const Unit& u : world.units)
    {
        if (!u.alive || IsStructure(u.kind) || !CanSee(world, ViewTeam(state), u)) continue;
        Vector2 from = XY(RenderPositionOf(u, alpha));
        for (const Vector3& to : u.path)
        {
            DrawGroundLine(map, from, XY(to), kLineLift, Fade(MAGENTA, 0.7f));
            from = XY(to);
        }
    }
}

// 명령 목표 지점 마커 (맥동하는 고리 + 솟는 빛기둥)
void DrawMarker(const TileMap& map, const MoveMarker& marker)
{
    if (marker.timeLeft <= 0.0f) return;

    const float fade  = ClampF(marker.timeLeft / 0.35f, 0.0f, 1.0f);
    const Color color = Fade(marker.attack ? RED : GREEN, fade);
    const float pulse = 1.0f + 0.12f * std::sin(static_cast<float>(GetTime()) * 12.0f);
    const float z     = HeightAt(map, marker.position);

    DrawGroundRing(map, marker.position, 12.0f * pulse, color, 24);
    DrawLine3D(ToRay(XYZ(marker.position, z + kLineLift)), ToRay(XYZ(marker.position, z + 30.0f * fade)), color);
}

void DrawPlacementGhost(const World& world, const RtsCamera& camera, const InputState& state)
{
    if (state.mode != InputMode::Place) return;

    Vector2 ground{ 0.0f, 0.0f };
    if (!ScreenRayToGround(camera, world.map, GetMousePosition(), ground)) return;

    const TileCoord t    = FootprintTile(world.map, state.placing, ground);
    const float     size = StatsOf(state.placing).tiles * TILE_SIZE;
    const Rectangle r{ world.map.origin.x + t.x * TILE_SIZE, world.map.origin.y + t.y * TILE_SIZE, size, size };
    const Vector2   center{ r.x + size * 0.5f, r.y + size * 0.5f };
    const bool      ok    = BuildError(world, TEAM_PLAYER, state.placing, ground) == nullptr;
    const Color     color = ok ? GREEN : RED;
    const float     baseZ = HeightAt(world.map, center);

    DrawBlock(center, size * 0.84f, size * 0.84f, baseZ, 34.0f, Fade(color, 0.3f));
    DrawGroundRect(world.map, r, kLineLift, color);
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------
void DrawPanel(Rectangle r)
{
    DrawRectangleRec(r, Fade(BLACK, 0.74f));
    DrawRectangleLinesEx(r, 1.0f, Fade(RAYWHITE, 0.20f));
}

void DrawButton(const UiButton& button, float fontSize)
{
    const bool hover = CheckCollisionPointRec(GetMousePosition(), button.rect);
    DrawRectangleRec(button.rect, hover ? Color{ 66, 80, 110, 255 } : Color{ 40, 48, 68, 255 });
    DrawRectangleLinesEx(button.rect, 1.0f, Fade(RAYWHITE, 0.35f));
    Text(button.label.c_str(), button.rect.x + (button.rect.width - TextWidth(button.label.c_str(), fontSize)) * 0.5f,
         button.rect.y + (button.rect.height - fontSize) * 0.5f, fontSize, RAYWHITE);
}

void DrawTooltip(const UiButton& button)
{
    if (button.tooltip.empty() || !CheckCollisionPointRec(GetMousePosition(), button.rect)) return;
    const float width = TextWidth(button.tooltip.c_str(), 16.0f) + 20.0f;
    const float x = ClampF(button.rect.x, 4.0f, GetScreenWidth() - width - 4.0f);
    const Rectangle box{ x, CommandPanelRect().y - 32.0f, width, 28.0f };
    DrawPanel(box);
    Text(button.tooltip.c_str(), box.x + 10.0f, box.y + 6.0f, 16.0f, RAYWHITE);
}

// 미니맵은 지상 평면(x, y)만 쓰므로 3D가 돼도 그대로다. 높이는 표시하지 않는다.
void DrawMinimap(const World& world, const RtsCamera& camera, int viewTeam)
{
    const TileMap&  map = world.map;
    const Rectangle r   = MinimapRect(map);
    DrawPanel(Rectangle{ r.x - 3.0f, r.y - 3.0f, r.width + 6.0f, r.height + 6.0f });
    DrawRectangleRec(r, Color{ 36, 44, 46, 255 });

    const float cell = r.width / map.width;
    const bool  fog  = world.fog && viewTeam != TEAM_NEUTRAL && !world.visible[0].empty();
    for (int y = 0; y < map.height; ++y)
    {
        for (int x = 0; x < map.width; ++x)
        {
            const Vector2 p{ r.x + x * cell, r.y + y * cell };
            // 고도를 밝기로 보여 준다 (높을수록 밝게)
            const int level = map.LevelAt(x, y);
            if (level > 0 && !map.IsWall(x, y))
                DrawRectangleV(p, Vector2{ cell, cell },
                               Fade(RAYWHITE, 0.06f * static_cast<float>(level)));
            if (map.IsWall(x, y)) DrawRectangleV(p, Vector2{ cell, cell }, Color{ 120, 112, 100, 255 });
            const std::size_t i = static_cast<std::size_t>(y * map.width + x);
            if (fog && !world.visible[viewTeam - 1][i])
                DrawRectangleV(p, Vector2{ cell, cell },
                               Fade(BLACK, world.explored[viewTeam - 1][i] ? 0.45f : 0.85f));
        }
    }

    for (const Unit& u : world.units)
    {
        if (!u.alive) continue;
        if (IsStructure(u.kind) ? !StructureShown(world, viewTeam, u) : !CanSee(world, viewTeam, u)) continue;
        const Vector2 p = WorldToMinimap(map, XY(u.position));
        const float size = IsStructure(u.kind) ? StatsOf(u.kind).tiles * cell : 3.0f;
        DrawRectangleV(Vector2{ p.x - size * 0.5f, p.y - size * 0.5f }, Vector2{ size, size }, TeamColor(u.team));
    }

    // 현재 화면이 보는 영역: 화면 네 귀퉁이에서 쏜 광선이 지형과 만나는 지점 (사다리꼴)
    const float   w = static_cast<float>(GetScreenWidth()), h = static_cast<float>(GetScreenHeight());
    const Vector2 screenCorners[4] = { { 0.0f, 0.0f }, { w, 0.0f }, { w, h }, { 0.0f, h } };
    Vector2       corner[4];
    bool          allHit = true;
    for (int i = 0; i < 4 && allHit; ++i)
    {
        Vector2 hit{ 0.0f, 0.0f };
        allHit = ScreenRayToGround(camera, map, screenCorners[i], hit);
        if (allHit) corner[i] = WorldToMinimap(map, hit);
    }

    BeginScissorMode(static_cast<int>(r.x), static_cast<int>(r.y), static_cast<int>(r.width),
                     static_cast<int>(r.height));
    if (allHit)
    {
        for (int i = 0; i < 4; ++i) DrawLineV(corner[i], corner[(i + 1) % 4], RAYWHITE);
    }
    else
    {
        // 지평선을 보고 있어 광선이 빗나가면 초점 둘레의 사각형으로 대신한다
        const float   half = camera.distance * 0.5f;
        const Vector2 a    = WorldToMinimap(map, Vector2{ camera.focus.x - half, camera.focus.y - half });
        const Vector2 b    = WorldToMinimap(map, Vector2{ camera.focus.x + half, camera.focus.y + half });
        DrawRectangleLinesEx(MakeRectFromPoints(a, b), 1.0f, RAYWHITE);
    }
    EndScissorMode();
}

const char* OrderText(const Unit& u, Language lang)
{
    switch (u.order)
    {
    case UnitOrder::Idle:       return Tr(lang, "대기");
    case UnitOrder::Move:       return Tr(lang, "이동");
    case UnitOrder::Hold:       return Tr(lang, "위치 고수");
    case UnitOrder::Attack:     return Tr(lang, "공격");
    case UnitOrder::AttackMove: return Tr(lang, "공격 이동");
    case UnitOrder::Gather:     return Tr(lang, "채집");
    case UnitOrder::Build:      return Tr(lang, "건설");
    case UnitOrder::Patrol:     return Tr(lang, "순찰");
    }
    return "";
}

// 한 개체의 초상과 상세 정보
void DrawUnitInfo(const World& world, const Unit& u, Rectangle panel, Language lang)
{
    const KindStats& stats = StatsOf(u.kind);
    const Rectangle portrait{ panel.x + 10.0f, panel.y + 8.0f, 56.0f, 56.0f };
    DrawRectangleRec(portrait, Color{ 30, 36, 52, 255 });
    if (IsStructure(u.kind))
    {
        if (IsTextureValid(g_buildings)) StructureSprite(u, portrait, WHITE);
    }
    else if (IsTextureValid(g_units))
    {
        UnitSprite(u, 0, 0, Vector2{ portrait.x + 28.0f, portrait.y + 28.0f }, 1.15f);
    }

    const float x = panel.x + 78.0f, y = panel.y + 8.0f;
    if (u.kind == UnitKind::Mine)
    {
        Text(Tr(lang, "광산"), x, y, 20, GOLD);
        Text(TextFormat(Tr(lang, "남은 광물 %d"), u.resources), x, y + 26, 17, RAYWHITE);
        return;
    }

    Text(TextFormat("%s%s", u.team == TEAM_ENEMY ? Tr(lang, "적 ") : "", DisplayName(u.kind, lang)), x, y, 20, GOLD);
    Text(TextFormat(Tr(lang, "체력 %d / %d"), u.hp, stats.maxHp), x + 130, y + 2, 17, RAYWHITE);

    if (!u.complete)
    {
        Text(TextFormat(Tr(lang, "공사 %d%%  (일꾼으로 우클릭하면 이어 짓기)"), u.progress * 100 / stats.buildTicks),
             x, y + 28, 16, RAYWHITE);
    }
    else if (!u.queue.empty())
    {
        Text(TextFormat(Tr(lang, "%s 생산 %d%%   대기열 %d / %d"), DisplayName(u.queue.front(), lang),
                        u.progress * 100 / StatsOf(u.queue.front()).buildTicks, static_cast<int>(u.queue.size()),
                        MAX_QUEUE), x, y + 28, 16, RAYWHITE);
    }
    else if (IsStructure(u.kind))
    {
        if (stats.supplyProvided > 0)
            Text(TextFormat(Tr(lang, "인구 +%d"), stats.supplyProvided), x, y + 28, 16, RAYWHITE);
        if (u.team == TEAM_PLAYER && u.kind != UnitKind::Depot)
            Text(Tr(lang, "우클릭: 집결 지점 지정"), x + 100, y + 28, 16, LIGHTGRAY);
    }
    else
    {
        Text(TextFormat(Tr(lang, "공격 %d   사거리 %.0f   속도 %.0f"), stats.damage, stats.range, stats.speed), x,
             y + 28, 16, RAYWHITE);
        const char* order = OrderText(u, lang);
        Text(u.carrying > 0 ? TextFormat(Tr(lang, "%s · 광물 %d"), order, u.carrying) : order, x + 310, y + 28, 16,
             LIGHTGRAY);
    }

    // 3D가 되면서 생긴 정보: 서 있는 지형의 고도 단계
    if (world.map.Enabled() && !world.map.levels.empty())
    {
        const TileCoord t = world.map.TileAt(XY(u.position));
        Text(TextFormat(Tr(lang, "고도 %d"), world.map.LevelAt(t.x, t.y)), panel.x + panel.width - 90.0f, y + 2, 16,
             LIGHTGRAY);
    }
}

// 선택 정보 + 명령 버튼
void DrawSelectionPanel(const World& world, const InputState& state)
{
    if (state.selection.units.empty()) return;
    const Rectangle panel = CommandPanelRect();
    DrawPanel(panel);

    int workers = 0, soldiers = 0, buildings = 0, hp = 0, maxHp = 0;
    const Unit* first = nullptr;
    for (UnitHandle h : state.selection.units)
    {
        const Unit* u = Resolve(world, h);
        if (u == nullptr) continue;
        if (first == nullptr) first = u;
        if (IsStructure(u->kind)) ++buildings;
        else if (u->kind == UnitKind::Worker) ++workers;
        else ++soldiers;
        hp    += u->hp;
        maxHp += StatsOf(u->kind).maxHp;
    }
    if (first == nullptr) return;

    if (state.selection.units.size() == 1) DrawUnitInfo(world, *first, panel, state.language);
    else
    {
        Text(TextFormat(Tr(state.language, "선택:  일꾼 %d   병사 %d   건물 %d"), workers, soldiers, buildings),
             panel.x + 12, panel.y + 10, 19, GOLD);
        Text(TextFormat(Tr(state.language, "전체 체력 %d%%"), maxHp > 0 ? hp * 100 / maxHp : 0), panel.x + 12,
             panel.y + 38, 16, RAYWHITE);
    }

    if (state.spectator) return;
    const std::vector<UiButton> buttons = CommandButtons(world, state.selection, state.keys, state.language);
    for (const UiButton& b : buttons) DrawButton(b, 16);
    for (const UiButton& b : buttons) DrawTooltip(b);
}

void DrawHelp(const InputState& state)
{
    const KeyBindings& k    = state.keys;
    const Language     lang = state.language;
    struct HelpLine { std::string key; const char* action; };
    auto key = [](int code) { return std::string("[") + KeyName(code) + "]"; };
    std::vector<HelpLine> lines = {
        { Tr(lang, "[왼쪽 클릭 / 드래그]"), Tr(lang, "선택   (Shift: 추가·토글)") },
        { Tr(lang, "[오른쪽 클릭]"), Tr(lang, "이동·공격·채집·집결   (Shift: 경유지)") },
        { key(k.attackMove) + " + [클릭]", Tr(lang, "공격 이동") },
        { key(k.stop) + " / " + key(k.hold), Tr(lang, "정지 / 위치 고수") },
        { key(k.buildBarracks) + " / " + key(k.buildDepot), Tr(lang, "병영 / 보급고 건설 (일꾼)") },
        { key(k.train), Tr(lang, "생산 (건물 선택)") },
        { key(k.patrol) + " + [클릭]", Tr(lang, "두 지점 왕복 순찰 (만나는 적은 자동 교전)") },
        { Tr(lang, "[Ctrl+1~9] / [1~9]"), Tr(lang, "그룹 지정 / 선택  (두 번: 화면 이동)") },
        { key(k.panUp) + key(k.panLeft) + key(k.panDown) + key(k.panRight),
          Tr(lang, "화면 이동 (방향키, 가장자리, 휠 줌, 미니맵)") },
        { key(k.rotateLeft) + " / " + key(k.rotateRight), Tr(lang, "화면 회전 (가운데 버튼 드래그)") },
        { key(k.speedDown) + " / " + key(k.speedUp), Tr(lang, "게임 속도") },
        { key(k.quickSave) + " / " + key(k.quickLoad), Tr(lang, "빠른 저장 / 불러오기") },
        { key(k.paths), Tr(lang, "경로 표시") },
        { key(k.language), Tr(lang, "언어 전환") },
        { Tr(lang, "[Esc]"), Tr(lang, "취소 / 일시정지") },
    };
    if (state.sandbox)
        lines.push_back({ key(k.spawn) + " / " + key(k.remove), Tr(lang, "병사 100기 생성 / 선택 제거") });

    const Rectangle panel{ 12.0f, 56.0f, 530.0f, lines.size() * 23.0f + 20.0f };
    DrawPanel(panel);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        Text(lines[i].key.c_str(), 24, 66.0f + i * 23, 16, Color{ 200, 210, 230, 255 });
        Text(lines[i].action, 220, 66.0f + i * 23, 16, RAYWHITE);
    }
}

} // namespace

void LoadRenderAssets()
{
    // 작업 디렉터리와 무관하게 실행 파일 위치 기준으로 찾는다. 글자 목록: ASCII + 한글 2350자
    char* charset = LoadFileText(TextFormat("%sassets/fonts/charset.txt", GetApplicationDirectory()));
    if (charset != nullptr)
    {
        int  count  = 0;
        int* points = LoadCodepoints(charset, &count);
        g_font = LoadFontEx(TextFormat("%sassets/fonts/NanumGothic.ttf", GetApplicationDirectory()),
                            kHudFontBaseSize, points, count);
        UnloadCodepoints(points);
        UnloadFileText(charset);
        // 실패하면 raylib이 기본 폰트를 돌려주므로 글자 수로 확인한다
        g_fontLoaded = IsFontValid(g_font) && g_font.glyphCount == count;
        if (g_fontLoaded) SetTextureFilter(g_font.texture, TEXTURE_FILTER_BILINEAR);
    }
    if (!g_fontLoaded) std::fprintf(stderr, "[rts_starter] Korean HUD font not loaded - text will be unreadable\n");

    g_units     = LoadSprite("units.png");
    g_buildings = LoadSprite("buildings.png");
    g_mine      = LoadSprite("mine.png");

    // 지형 메시에는 정점 색(고도/경사 음영)이 곱해지므로 원본 타일 그림 그대로면 거의 검게 나온다.
    // 파일은 그대로 두고 불러온 뒤에만 한 번 밝혀 둔다.
    Image tiles = LoadImage(TextFormat("%sassets/sprites/tiles.png", GetApplicationDirectory()));
    if (IsImageValid(tiles))
    {
        ImageColorBrightness(&tiles, 46);
        g_tiles = LoadTextureFromImage(tiles);
        UnloadImage(tiles);
        SetTextureFilter(g_tiles, TEXTURE_FILTER_BILINEAR);
        SetTextureWrap(g_tiles, TEXTURE_WRAP_CLAMP);
    }

    LoadUnitModels();
}

void UnloadRenderAssets()
{
    UnloadUnitModels();
    UnloadTerrain(); // 재질이 g_tiles를 참조하므로 텍스처보다 먼저 (UnloadModel은 텍스처를 해제하지 않는다)

    if (g_fontLoaded) UnloadFont(g_font);
    g_fontLoaded = false;
    for (Texture2D* t : { &g_units, &g_buildings, &g_mine, &g_tiles })
    {
        if (IsTextureValid(*t)) UnloadTexture(*t);
        *t = Texture2D{};
    }
}

void DrawWorld(const World& world, const RtsCamera& camera, const InputState& state, RenderCache& cache,
               float alpha)
{
    const int        view      = ViewTeam(state);
    const Camera3D   cam       = ToCamera3D(camera, world.map);
    const float      frameTime = GetFrameTime();
    const TileRange  range     = VisibleTiles(world.map, camera);

    EnsureTerrain(world.map); // 지형이 바뀌었을 때만 메시를 다시 만든다
    cache.ids.resize(world.units.size(), 0);
    cache.yaw.resize(world.units.size(), 0.0f);
    g_bars.clear();
    g_selected.assign(world.units.size(), 0);
    for (UnitHandle h : state.selection.units)
    {
        if (Resolve(world, h) != nullptr) g_selected[h.index] = 1;
    }

    rlSetClipPlanes(kClipNear, kClipFar); // BeginMode3D가 이 값으로 투영 행렬을 만든다
    BeginMode3D(cam);

    DrawTerrain(world.map);

    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && IsStructure(u.kind) && StructureShown(world, view, u))
            DrawStructure(world, u, g_selected[i] != 0, CanSee(world, view, u), cam);
    }
    DrawFog(world, range, view);

    DrawPaths(world, state, alpha);
    DrawMarker(world.map, state.marker);

    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && !IsStructure(u.kind) && CanSee(world, view, u))
            DrawMobile(world, u, i, cache, alpha, g_selected[i] != 0, cam, frameTime);
    }

    // 공격 선 (방금 공격한 유닛): 가늘어지는 예광탄
    for (const Unit& u : world.units)
    {
        if (!u.alive || u.attackTick == 0 || world.tick - u.attackTick >= 2) continue;
        if (!CanSee(world, view, u)) continue;
        const Vector3 p    = RenderPositionOf(u, alpha);
        const Vector3 from = ToRay(Vector3{ p.x, p.y, p.z + u.radius * 1.05f });
        const Vector3 to   = ToRay(Vector3{ u.attackPoint.x, u.attackPoint.y, u.attackPoint.z + u.radius * 0.8f });
        DrawCylinderEx(from, to, 1.6f, 0.5f, 4, Fade(YELLOW, 0.7f));
    }

    DrawPlacementGhost(world, camera, state);

    EndMode3D();

    // 항상 카메라를 향해야 하는 막대들 (화면 공간)
    DrawQueuedBars();
}

void DrawHud(const World& world, const InputState& state, const RtsCamera& camera, const SimStats& stats,
             float speed, const char* modeLabel)
{
    // 드래그 박스 (화면 좌표)
    const SelectionInput& drag = state.selectionInput;
    if (drag.dragging)
    {
        const Rectangle box = MakeRectFromPoints(drag.dragStartScreen, drag.dragCurrentScreen);
        if (box.width + box.height >= CLICK_DRAG_THRESHOLD_PX)
        {
            DrawRectangleRec(box, Fade(SKYBLUE, 0.12f));
            DrawRectangleLinesEx(box, 1.5f, Fade(SKYBLUE, 0.9f));
        }
    }

    // 상단 막대
    const Language lang    = state.language;
    const int      seconds = static_cast<int>(world.tick * FIXED_DT);
    DrawPanel(Rectangle{ 0.0f, 0.0f, static_cast<float>(GetScreenWidth()), 44.0f });
    if (state.sandbox || state.spectator)
    {
        Text(TextFormat(Tr(lang, "%s   파랑 %d  /  빨강 %d"), modeLabel, world.minerals[1], world.minerals[2]), 14,
             12, 19, GOLD);
    }
    else
    {
        Text(TextFormat(Tr(lang, "광물 %d     인구 %d / %d"), world.minerals[TEAM_PLAYER],
                        SupplyUsed(world, TEAM_PLAYER), SupplyCap(world, TEAM_PLAYER)), 14, 12, 19, GOLD);
    }
    int units = 0;
    for (const Unit& u : world.units)
    {
        if (u.alive && !IsStructure(u.kind) && CanSee(world, ViewTeam(state), u)) ++units;
    }
    const char* info = TextFormat(Tr(lang, "%02d:%02d  x%.1f  |  FPS %d  |  Tick %llu  |  Sim %.2f ms (최대 %.2f)  |  "
                                  "유닛 %d  |  %s 도움말"), seconds / 60, seconds % 60, speed, GetFPS(),
                                  static_cast<unsigned long long>(world.tick), stats.averageMs, stats.peakMs, units,
                                  KeyName(state.keys.help));
    Text(info, GetScreenWidth() - TextWidth(info, 16) - 14, 14, 16, RAYWHITE);

    const char* hint = state.mode == InputMode::AttackMove ? Tr(lang, "공격 이동: 지점을 왼쪽 클릭 (Esc 취소)")
                     : state.mode == InputMode::Place      ? Tr(lang, "왼쪽 클릭으로 건물 배치 (Esc 취소)")
                     : state.mode == InputMode::Patrol      ? Tr(lang, "순찰: 왕복할 지점을 왼쪽 클릭 (Esc 취소)")
                     : (state.messageTime > 0.0f ? state.message : nullptr);
    if (hint != nullptr) Text(hint, (GetScreenWidth() - TextWidth(hint, 20)) / 2, 56, 20, GOLD);

    if (state.showHelp) DrawHelp(state);
    DrawSelectionPanel(world, state);
    if (world.map.Enabled()) DrawMinimap(world, camera, ViewTeam(state));

    const UiButton langButton = LanguageButton(lang, state.keys.language);
    DrawButton(langButton, 16);
    DrawTooltip(langButton);
}

void DrawMenu(MenuKind kind, const char* title, const char* subtitle, bool hasSave, bool hasReplay, Language lang,
              int languageKey)
{
    DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, kind == MenuKind::Main ? 0.0f : 0.55f));
    const float cy = GetScreenHeight() * 0.5f;
    Text(title, (GetScreenWidth() - TextWidth(title, 48)) / 2, cy - 200, 48, GOLD);
    Text(subtitle, (GetScreenWidth() - TextWidth(subtitle, 20)) / 2, cy - 136, 20, RAYWHITE);
    for (const UiButton& b : MenuButtons(kind, hasSave, hasReplay, lang)) DrawButton(b, 20);

    const UiButton langButton = LanguageButton(lang, languageKey);
    DrawButton(langButton, 16);
    DrawTooltip(langButton);
}

} // namespace rts
