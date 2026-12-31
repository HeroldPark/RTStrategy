// ============================================================================
//  render.cpp - 렌더링 (최대 60fps)
//
//  월드는 3D(BeginMode3D)로, HUD/메뉴/미니맵은 화면 공간 2D로 그린다.
//  시뮬레이션 좌표는 z-up(x,y = 지상 평면 / z = 높이)이고 raylib 3D API는 y-up이므로,
//  raylib에 좌표를 넘기는 모든 자리에서 ToRay()를 거친다 (core/math_util.h).
// ============================================================================
#include "render/render.h"

#include "core/visibility.h"
// raymath.h는 `Matrix result = { 0 }` 식의 초기화를 많이 써서 우리 타깃의 -Wextra에 걸린다.
// 외부 헤더라 고칠 수 없으므로 이 포함 구간에서만 해당 경고를 끈다 (빌드는 경고 0을 유지).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#include "raymath.h"
#pragma GCC diagnostic pop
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

// 월드 지오메트리용 셰이더 (그림자 + 거리 안개). 컴파일에 실패하면 g_sceneReady가 false로
// 남고 모든 모델이 raylib 기본 셰이더를 그대로 쓴다 = 셰이더 도입 전과 똑같은 그림.
Shader g_sceneShader{};
Shader g_depthShader{};
bool   g_sceneReady = false;

// 메시를 새로 구울 때마다 불러 준다. 셰이더가 없으면 아무것도 하지 않는다.
void UseSceneShader(Model& model)
{
    if (!g_sceneReady) return;
    for (int i = 0; i < model.materialCount; ++i) model.materials[i].shader = g_sceneShader;
}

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
    // UnitKind 순서와 같아야 한다
    static const char* names[] = { "일꾼", "병사", "해병",   "전투기", "드론", "항공모함",
                                   "본진", "병영", "공항",   "보급고", "광산" };
    return Tr(lang, names[static_cast<int>(kind)]);
}

void Sprite(Texture2D sheet, Rectangle source, Rectangle dest, Color tint = WHITE)
{
    DrawTexturePro(sheet, source, dest, Vector2{ 0.0f, 0.0f }, 0.0f, tint);
}

// units.png: 가로 8방향, 세로 (팀 2) x (일꾼, 병사, 전투기) x (정지, 걷기1, 걷기2, 공격).
// 월드는 3D 모델로 그리므로 이 스프라이트는 선택 패널의 초상에만 쓴다.
// tools/gen_assets.py의 units_sheet()와 순서가 같아야 한다.
int SpriteKindIndex(UnitKind kind)
{
    if (kind == UnitKind::Soldier) return 1;
    if (kind == UnitKind::Marine) return 2;
    if (kind == UnitKind::Fighter) return 3;
    if (kind == UnitKind::Drone) return 4;
    if (kind == UnitKind::Carrier) return 5;
    return 0;
}
constexpr int kSpriteKinds = 6;

void UnitSprite(const Unit& u, int facing, int frame, Vector2 center, float scale, Color tint = WHITE)
{
    const int row = (u.team == TEAM_ENEMY ? kSpriteKinds * 4 : 0) + SpriteKindIndex(u.kind) * 4 + frame;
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
    // buildings.png 열 순서: 본진, 병영, 공항, 보급고 (gen_assets.py와 같아야 한다)
    const int column = u.kind == UnitKind::Base     ? 0
                     : u.kind == UnitKind::Barracks ? 1
                     : u.kind == UnitKind::Airfield ? 2
                                                    : 3;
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

    // 삼각형 하나. 초목 모델은 텍스처를 쓰지 않으므로(기본 흰 재질) uv는 아무 값이나 좋다.
    void Tri(Vector3 a, Vector3 b, Vector3 c, Vector3 n, Color color)
    {
        const Vector2 uv{ 0.5f, 0.5f };
        Vertex(a, uv, n, color);
        Vertex(b, uv, n, color);
        Vertex(c, uv, n, color);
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
// caps = false면 위아래 면을 빼고 옆면 넷만 만든다 (나무 줄기처럼 끝이 가려지는 기둥용).
void AddBox(MeshBuilder& b, Vector3 center, Vector3 size, Color color, bool caps = true)
{
    const float x0 = center.x - size.x * 0.5f, x1 = center.x + size.x * 0.5f;
    const float y0 = center.y - size.y * 0.5f, y1 = center.y + size.y * 0.5f;
    const float z0 = center.z - size.z * 0.5f, z1 = center.z + size.z * 0.5f;
    const Rectangle uv{ 0.0f, 0.0f, 1.0f, 1.0f };

    auto face = [&](Vector3 p1, Vector3 p2, Vector3 p3, Vector3 p4, Vector3 simNormal) {
        const Color c = Shade(color, FaceLight(simNormal));
        b.Quad(p1, p2, p3, p4, uv, ToRay(simNormal), c, c, c, c);
    };
    if (caps)
    {
        face({ x0, y1, z0 }, { x0, y1, z1 }, { x1, y1, z1 }, { x1, y1, z0 }, { 0.0f, 0.0f, 1.0f });  // 윗면
        face({ x0, y0, z1 }, { x0, y0, z0 }, { x1, y0, z0 }, { x1, y0, z1 }, { 0.0f, 0.0f, -1.0f }); // 아랫면
    }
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
// 넘을 수 없는 절벽 면의 색. 고도 그라데이션의 어느 색보다도 어둡고 채도가 낮아,
// 밝은 대지와 붙어 있을 때 "여기로는 못 올라간다"가 바로 읽힌다.
constexpr Color kCliffRock{ 74, 62, 54, 255 };

constexpr float kWallRise = TILE_HEIGHT_STEP * 1.7f; // 벽 타일이 지면에서 솟는 높이
constexpr float kFogLift  = 0.9f;                    // 안개 덮개를 지형에서 띄우는 높이
constexpr float kLineLift = 2.5f;                    // 지면에 붙는 선/고리를 띄우는 높이

// raylib의 기본 절단면은 0.01 ~ 1000이라 맵(수천 단위)과 최대 줌 거리(CAMERA_MAX_DIST)를
// 전혀 담지 못한다. 설정하지 않으면 월드가 통째로 잘려 아무것도 안 보인다.
constexpr double kClipNear = 10.0;
constexpr double kClipFar  = 16000.0;

// ---------------------------------------------------------------------------
// 결정론적 해시와 값 노이즈
//  바닥 재질과 초목은 전부 렌더 전용 장식이다. 맵 파일이나 World에 데이터를 두지 않고
//  타일 좌표에서만 파생시키므로, 같은 맵이면 항상 같은 모습이 나오고 시뮬레이션에는
//  아무 영향이 없다 (충돌/통행/저장 포맷 모두 그대로).
// ---------------------------------------------------------------------------
std::uint32_t Hash32(std::uint32_t x, std::uint32_t y, std::uint32_t seed)
{
    std::uint32_t h = seed + x * 374761393u + y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

// 타일 좌표 -> 0~1. 음수 좌표도 쓰므로 큰 양수로 밀어 둔다.
float Hash01(int x, int y, std::uint32_t seed)
{
    return Hash32(static_cast<std::uint32_t>(x + 8192), static_cast<std::uint32_t>(y + 8192), seed) *
           (1.0f / 4294967296.0f);
}

// 격자 값 노이즈 (스무스스텝 보간). 입력을 나눌수록 큰 덩어리가 된다.
float ValueNoise(float x, float y, std::uint32_t seed)
{
    const float fx = std::floor(x), fy = std::floor(y);
    const int   ix = static_cast<int>(fx), iy = static_cast<int>(fy);
    const float tx = x - fx, ty = y - fy;
    const float ux = tx * tx * (3.0f - 2.0f * tx);
    const float uy = ty * ty * (3.0f - 2.0f * ty);
    const float top = Hash01(ix, iy, seed) + (Hash01(ix + 1, iy, seed) - Hash01(ix, iy, seed)) * ux;
    const float bot = Hash01(ix, iy + 1, seed) + (Hash01(ix + 1, iy + 1, seed) - Hash01(ix, iy + 1, seed)) * ux;
    return top + (bot - top) * uy;
}

// 두 옥타브. 한 옥타브만 쓰면 경계가 너무 매끈해 인공적으로 보인다.
float Fbm(float x, float y, std::uint32_t seed)
{
    return ValueNoise(x, y, seed) * 0.66f +
           ValueNoise(x * 2.7f + 11.3f, y * 2.7f - 7.1f, seed ^ 0x9e3779b9u) * 0.34f;
}

// ---------------------------------------------------------------------------
// 바닥 재질 (고도 x 습도 바이옴)
//  고도만 쓰면 재질이 등고선을 따라가 인공적으로 보이므로, 지형과 다른 시드의 값 노이즈로
//  "습도"를 하나 더 만들어 두 축으로 재질을 고른다.
// ---------------------------------------------------------------------------
enum class Material : std::uint8_t
{
    Grass,
    Dirt,
    Sand,
    Mud,
    Gravel,
    Stone
};
constexpr int kMaterialCount = 6;

// 재질 바탕색. tiles.png는 회색조 요철뿐이라 땅의 색은 전부 여기서 나온다.
// 그려질 때 (텍스처 ~0.85) x (경사 음영 0.42~1.0) x (고도 밝기 0.80~1.16)이 곱해지므로 밝게 잡는다.
constexpr Color kMaterialColor[kMaterialCount] = {
    { 126, 164, 92, 255 },  // 풀
    { 158, 126, 84, 255 },  // 흙
    { 214, 196, 138, 255 }, // 모래
    { 100, 88, 66, 255 },   // 진흙
    { 158, 154, 144, 255 }, // 자갈
    { 178, 178, 174, 255 }, // 돌
};
// tiles.png의 칸 배치 (tools/gen_assets.py의 GROUND_TILES와 순서가 같아야 한다)
// tools/gen_assets.py의 GROUND_TILES / TILE_PX와 반드시 같아야 한다
constexpr int   kTileColumns                    = 22;
constexpr float kTilePixels                     = 128.0f;
constexpr int   kMaterialColumn[kMaterialCount]   = { 0, 4, 7, 10, 13, 16 };
constexpr int   kMaterialVariants[kMaterialCount] = { 4, 3, 3, 3, 3, 3 };
constexpr int   kRockColumn                       = 19; // 벽과 절벽 수직 면
constexpr int   kRockVariants                     = 3;

constexpr std::uint32_t kSeedMoisture = 0x5bf03635u;
constexpr std::uint32_t kSeedEdge     = 0x1b873593u;
constexpr std::uint32_t kSeedForest   = 0x27d4eb2fu;
constexpr std::uint32_t kSeedRockN    = 0x85ebca6bu;

// 습도 0~1. 큰 덩어리로 뭉치게 스케일을 크게 잡고, 타일 좌표를 조금 흔들어
// 재질 경계가 타일 격자를 따라 칼로 자른 듯 보이지 않게 한다.
float MoistureAt(int x, int y)
{
    const float jx = (Hash01(x, y, kSeedEdge) - 0.5f) * 1.7f;
    const float jy = (Hash01(x, y, kSeedEdge ^ 0x5au) - 0.5f) * 1.7f;
    const float n  = Fbm((x + jx) / 15.0f, (y + jy) / 15.0f, kSeedMoisture);
    return ClampF(0.5f + (n - 0.5f) * 1.6f, 0.0f, 1.0f); // 값 노이즈는 0.5 둘레로 몰리므로 펼친다
}

Material MaterialAt(const TileMap& map, int x, int y, int maxLevel)
{
    const float e = maxLevel > 0 ? static_cast<float>(map.LevelAt(x, y)) / maxLevel : 0.0f;
    const float m = MoistureAt(x, y);

    Material mat;
    if (e >= 0.82f) mat = Material::Stone;                                      // 꼭대기: 맨바위
    else if (e >= 0.58f) mat = (m > 0.62f) ? Material::Dirt : Material::Gravel; // 고지대: 자갈
    else
    {
        // 높을수록 물이 빠져 건조하게 읽히도록 고도를 습도에서 덜어낸다
        const float w = m - 0.26f * e;
        if (w > 0.70f) mat = (e < 0.30f) ? Material::Mud : Material::Grass; // 아주 습함: 저지대는 진흙
        else if (w > 0.42f) mat = Material::Grass;
        else if (w > 0.26f) mat = Material::Dirt;
        else mat = Material::Sand; // 낮고 건조: 모래
    }
    // 절벽에 접한 타일(평평하게 그려지는 바위 턱)은 한 단계 더 돌에 가깝게 — 고원의 테두리가 드러난다
    if (map.BordersCliff(x, y) && mat != Material::Stone)
        mat = (mat == Material::Gravel) ? Material::Stone : Material::Gravel;
    return mat;
}

std::vector<std::uint8_t> g_materials; // 타일별 Material (지형/초목 메시가 함께 쓴다)

void ComputeMaterials(const TileMap& map)
{
    int maxLevel = 0;
    for (int y = 0; y < map.height; ++y)
        for (int x = 0; x < map.width; ++x) maxLevel = std::max(maxLevel, map.LevelAt(x, y));

    g_materials.assign(static_cast<std::size_t>(map.width) * map.height, 0);
    for (int y = 0; y < map.height; ++y)
        for (int x = 0; x < map.width; ++x)
            g_materials[static_cast<std::size_t>(y * map.width + x)] =
                static_cast<std::uint8_t>(MaterialAt(map, x, y, maxLevel));
}

Material MaterialOf(const TileMap& map, int x, int y)
{
    return static_cast<Material>(g_materials[static_cast<std::size_t>(y * map.width + x)]);
}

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

// tiles.png = kTilePixels 정사각 타일 kTileColumns칸. 양옆 반 텍셀을 잘라 이웃 칸이 번지지 않게 한다.
Rectangle TileUv(int column)
{
    constexpr float kColumn = 1.0f / kTileColumns;
    constexpr float kInsetU = 0.5f / (kTilePixels * kTileColumns);
    constexpr float kInsetV = 0.5f / kTilePixels;
    return Rectangle{ column * kColumn + kInsetU, kInsetV, kColumn - kInsetU * 2.0f, 1.0f - kInsetV * 2.0f };
}

// 재질 색 + 고도 밝기 (텍스처가 회색조라 여기서 나온 색이 그대로 땅의 색이 된다).
// span = 이 맵에서 가장 높은 지점의 높이. 고정값으로 나누면 고도를 조금만 쓰는 맵은
// 색 범위의 아래쪽만 써서 고저 대비가 약해지므로, 맵마다 전체 범위를 쓰도록 정규화한다.
// 재질 색과 싸우지 않도록 고도는 색조를 거의 바꾸지 않고 밝기(0.80~1.16)만 움직인다.
// 그래도 "고지대가 저지대보다 밝다"는 성질은 유지된다.
Color GroundTint(Color material, float height, float light, float span)
{
    const float t = ClampF(height / std::fmax(span, TILE_HEIGHT_STEP), 0.0f, 1.0f);
    const Color cool{ 150, 166, 184, 255 }; // 낮은 곳: 푸르스름하게 가라앉는다
    const Color sun{ 255, 248, 226, 255 };  // 높은 곳: 햇빛에 살짝 탈색된다
    Color       c = MixColor(material, cool, 0.15f * (1.0f - t));
    c             = MixColor(c, sun, 0.16f * t);
    return Shade(c, light * (0.80f + 0.36f * t));
}

// 꼭짓점 (cx,cy)에 닿는 타일들의 재질색 평균. 재질 경계를 정점 색으로 번지게 해
// 타일 경계에 칼금이 생기지 않게 한다 (텍스처는 타일 단위라도 색은 이어진다).
Color CornerMaterial(const TileMap& map, int cx, int cy)
{
    int r = 0, g = 0, b = 0, n = 0;
    for (int dy = -1; dy <= 0; ++dy)
    {
        for (int dx = -1; dx <= 0; ++dx)
        {
            if (!map.InBounds(cx + dx, cy + dy)) continue;
            const Color c = kMaterialColor[static_cast<int>(MaterialOf(map, cx + dx, cy + dy))];
            r += c.r;
            g += c.g;
            b += c.b;
            ++n;
        }
    }
    if (n == 0) return kMaterialColor[0];
    return Color{ static_cast<unsigned char>(r / n), static_cast<unsigned char>(g / n),
                  static_cast<unsigned char>(b / n), 255 };
}

// ---------------------------------------------------------------------------
// 앰비언트 오클루전 (지형 메시를 구울 때 정점 색에 한 번 구워 넣는다 -> 런타임 비용 0)
//  "주변이 나보다 높으면 하늘이 그만큼 가려진다"는 아주 단순한 근사다. 골짜기, 절벽 밑동,
//  벽 옆이 어두워져 지형이 서로 맞닿아 있다는 느낌(접지감)이 생긴다. 해가 만드는 그림자는
//  섀도 맵이 따로 그리므로, 여기서는 방향과 무관한 가림만 다룬다.
// ---------------------------------------------------------------------------
constexpr float kAoStrength = 0.40f; // 완전히 파묻힌 곳의 어두워지는 정도 (밝기 1 - 이 값)
constexpr float kAoContact  = 0.62f; // 절벽/벽 수직 면의 "밑동" 밝기 배수

// 가림 높이: 지형 높이에 벽이 솟은 만큼을 더한다 (벽도 주변을 가린다).
float CornerOccluderHeight(const TileMap& map, int cx, int cy)
{
    const float h = map.CornerHeight(cx, cy);
    for (int dy = -1; dy <= 0; ++dy)
        for (int dx = -1; dx <= 0; ++dx)
            if (map.IsWall(cx + dx, cy + dy)) return h + kWallRise;
    return h;
}

constexpr int kAoRingDx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
constexpr int kAoRingDy[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };

// 꼭짓점 (cx,cy)의 밝기 배수 (1 = 탁 트인 곳, 1 - kAoStrength = 가장 깊이 파묻힌 곳)
float CornerAo(const TileMap& map, int cx, int cy)
{
    const float h     = CornerOccluderHeight(map, cx, cy);
    float       occl  = 0.0f;
    float       total = 0.0f;
    for (int r = 1; r <= 3; ++r)
    {
        const float weight = 1.0f / r; // 가까운 이웃이 더 많이 가린다
        for (int k = 0; k < 8; ++k)
        {
            const float dh = CornerOccluderHeight(map, cx + kAoRingDx[k] * r, cy + kAoRingDy[k] * r) - h;
            occl += weight * ClampF(dh / (TILE_HEIGHT_STEP * r), 0.0f, 1.0f);
            total += weight;
        }
    }
    return 1.0f - kAoStrength * ClampF(occl / total, 0.0f, 1.0f);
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

// 벽 타일의 윗면 높이 (벽은 밑의 지형에서 kWallRise만큼 솟은 덩어리로 그린다)
float WallTopOf(const TileMap& map, int x, int y)
{
    return std::fmax(std::fmax(map.CornerHeight(x, y), map.CornerHeight(x + 1, y)),
                     std::fmax(map.CornerHeight(x, y + 1), map.CornerHeight(x + 1, y + 1))) +
           kWallRise;
}

void BuildTerrainModel(const TileMap& map)
{
    MeshBuilder b;
    b.Reserve(static_cast<std::size_t>(map.width) * map.height * 12);

    // 이 맵에서 가장 높은 지점. 고도 색을 여기에 맞춰 늘려 어떤 맵이든 대비가 살아 있게 한다.
    float span = 0.0f;
    for (int y = 0; y <= map.height; ++y)
        for (int x = 0; x <= map.width; ++x)
            span = std::fmax(span, map.CornerHeight(x, y));

    // 꼭짓점 AO를 한 장 미리 구워 둔다 (타일마다 네 꼭짓점을 다시 계산하지 않도록)
    const int          aoStride = map.width + 1;
    std::vector<float> ao(static_cast<std::size_t>(aoStride) * (map.height + 1), 1.0f);
    for (int y = 0; y <= map.height; ++y)
        for (int x = 0; x <= map.width; ++x)
            ao[static_cast<std::size_t>(y) * aoStride + x] = CornerAo(map, x, y);
    auto aoAt = [&](int cx, int cy) { return ao[static_cast<std::size_t>(cy) * aoStride + cx]; };

    // 타일 (tx,ty)가 꼭짓점 (cx,cy)에서 "실제로 그리는" 표면 높이.
    //  절벽에 접한 타일은 (HeightAt과 똑같이) 제 고도로 평평하게 그리므로 이중선형 꼭짓점
    //  높이와 다르다. 이걸 모른 채 이웃끼리 모서리를 맞추면 두 면 사이에 틈이 생기는데,
    //  지형은 속이 빈 표면이라 틈으로 하늘이 그대로 비쳐 밝은 띠처럼 보인다.
    //  그래서 모든 타일이 이 높이까지 아래로 치마를 둘러 틈을 막는다.
    auto drawnHeight = [&](int tx, int ty, int cx, int cy) {
        if (map.InBounds(tx, ty) && !map.IsWall(tx, ty) && map.BordersCliff(tx, ty))
            return map.LevelAt(tx, ty) * TILE_HEIGHT_STEP;
        return map.CornerHeight(cx, cy);
    };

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
            const bool  wall   = map.IsWall(x, y);
            // 기울기가 아니라 "실제로 못 넘는가"로 판정한다. 경사로도 기울기는 가파르므로
            // 급경사로 칠하면 올라갈 수 있는 길까지 절벽처럼 보여 플레이어를 속이게 된다.
            const bool  cliff  = map.StepBlocked(x, y, x - 1, y) || map.StepBlocked(x, y, x + 1, y) ||
                                 map.StepBlocked(x, y, x, y - 1) || map.StepBlocked(x, y, x, y + 1);
            const int       mat       = static_cast<int>(MaterialOf(map, x, y));
            const unsigned  variation  = Hash32(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 0x3f1u);
            const int       groundCol  = kMaterialColumn[mat] + static_cast<int>(variation % kMaterialVariants[mat]);
            const Rectangle uv = TileUv((wall || cliff) ? kRockColumn + static_cast<int>(variation % kRockVariants)
                                                        : groundCol);
            // 네 꼭짓점의 재질색(이웃과 섞인 값)
            const Color m00 = CornerMaterial(map, x, y);
            const Color m10 = CornerMaterial(map, x + 1, y);
            const Color m01 = CornerMaterial(map, x, y + 1);
            const Color m11 = CornerMaterial(map, x + 1, y + 1);

            if (!wall && cliff)
            {
                // 절벽에 접한 타일: HeightAt과 똑같이 제 고도로 평평하게 그린다.
                // 윗면은 걸어 다닐 수 있는 땅이므로 고도색을 그대로 쓰고(평지처럼 보여야 한다),
                // 어두운 바위색은 올라갈 수 없는 "수직 면"에만 쓴다.
                const float topZ = map.LevelAt(x, y) * TILE_HEIGHT_STEP;
                const float flat = TerrainLight(Vector3{ 0.0f, 0.0f, 1.0f });
                b.Quad(Vector3{ x0, topZ, z0 }, Vector3{ x0, topZ, z1 }, Vector3{ x1, topZ, z1 },
                       Vector3{ x1, topZ, z0 }, TileUv(groundCol), Vector3{ 0.0f, 1.0f, 0.0f },
                       GroundTint(m00, topZ, flat * aoAt(x, y), span),
                       GroundTint(m01, topZ, flat * aoAt(x, y + 1), span),
                       GroundTint(m11, topZ, flat * aoAt(x + 1, y + 1), span),
                       GroundTint(m10, topZ, flat * aoAt(x + 1, y), span));

                // 네 방향 모두, 이웃이 그리는 표면이 내 윗면보다 낮으면 그 높이까지 수직 면을 세운다.
                //  - 진짜 절벽(올라갈 수 없는 단차)이면 어두운 바위색으로 칠해 "못 올라간다"를 보여 주고,
                //  - 그냥 표면이 어긋나 생긴 틈이면 제 땅 색을 어둡게 해 메우기만 한다 (틈만 막으면 된다).
                // 밑동(아래 두 정점)은 더 어둡게 해 바닥과 맞닿은 자리가 뜨지 않게 한다.
                auto face = [&](int nx, int ny, Vector3 simNormal, float ha, float hb, Vector3 p1, Vector3 p2,
                                Vector3 p3, Vector3 p4) {
                    const bool rock = map.StepBlocked(x, y, nx, ny) && map.LevelAt(x, y) > map.LevelAt(nx, ny);
                    const Color base = rock ? kCliffRock : Shade(GroundTint(m00, topZ, 1.0f, span), 0.78f);
                    const Color c    = Shade(base, TerrainLight(simNormal));
                    const Color d    = Shade(c, kAoContact);
                    b.Quad(p1, Vector3{ p2.x, ha, p2.z }, Vector3{ p3.x, hb, p3.z }, p4, uv, ToRay(simNormal), c, d,
                           d, c);
                };
                // 이웃 쪽으로 내려가야 하는 높이 (두 꼭짓점 각각)
                auto down = [&](int nx, int ny, int caX, int caY, int cbX, int cbY, float& ha, float& hb) {
                    ha = std::fmin(topZ, drawnHeight(nx, ny, caX, caY));
                    hb = std::fmin(topZ, drawnHeight(nx, ny, cbX, cbY));
                    return ha < topZ || hb < topZ;
                };
                float ha = 0.0f, hb = 0.0f;
                if (down(x, y - 1, x, y, x + 1, y, ha, hb))
                    face(x, y - 1, { 0.0f, -1.0f, 0.0f }, ha, hb, { x0, topZ, z0 }, { x0, ha, z0 }, { x1, hb, z0 },
                         { x1, topZ, z0 });
                if (down(x, y + 1, x + 1, y + 1, x, y + 1, ha, hb))
                    face(x, y + 1, { 0.0f, 1.0f, 0.0f }, ha, hb, { x1, topZ, z1 }, { x1, ha, z1 }, { x0, hb, z1 },
                         { x0, topZ, z1 });
                if (down(x - 1, y, x, y + 1, x, y, ha, hb))
                    face(x - 1, y, { -1.0f, 0.0f, 0.0f }, ha, hb, { x0, topZ, z1 }, { x0, ha, z1 }, { x0, hb, z0 },
                         { x0, topZ, z0 });
                if (down(x + 1, y, x + 1, y, x + 1, y + 1, ha, hb))
                    face(x + 1, y, { 1.0f, 0.0f, 0.0f }, ha, hb, { x1, topZ, z0 }, { x1, ha, z0 }, { x1, hb, z1 },
                         { x1, topZ, z1 });
                continue;
            }

            if (!wall)
            {
                const float light = TerrainLight(n);
                b.Quad(Vector3{ x0, c00, z0 }, Vector3{ x0, c01, z1 }, Vector3{ x1, c11, z1 },
                       Vector3{ x1, c10, z0 }, uv, ToRay(n), GroundTint(m00, c00, light * aoAt(x, y), span),
                       GroundTint(m01, c01, light * aoAt(x, y + 1), span),
                       GroundTint(m11, c11, light * aoAt(x + 1, y + 1), span),
                       GroundTint(m10, c10, light * aoAt(x + 1, y), span));

                // 평평하게 그리는 절벽 타일과 맞닿는 모서리에는 틈이 생긴다. 이웃이 더 낮으면 막는다.
                auto skirt = [&](int nx, int ny, Vector3 simNormal, float ta, float tb, int caX, int caY, int cbX,
                                 int cbY, Vector3 pA, Vector3 pB) {
                    const float ha = std::fmin(ta, drawnHeight(nx, ny, caX, caY));
                    const float hb = std::fmin(tb, drawnHeight(nx, ny, cbX, cbY));
                    if (ha >= ta && hb >= tb) return;
                    const Color c = Shade(GroundTint(m00, (ta + tb) * 0.5f, TerrainLight(simNormal), span), 0.78f);
                    const Color d = Shade(c, kAoContact);
                    b.Quad(pA, Vector3{ pA.x, ha, pA.z }, Vector3{ pB.x, hb, pB.z }, pB, uv, ToRay(simNormal), c, d,
                           d, c);
                };
                skirt(x, y - 1, { 0.0f, -1.0f, 0.0f }, c00, c10, x, y, x + 1, y, { x0, c00, z0 }, { x1, c10, z0 });
                skirt(x, y + 1, { 0.0f, 1.0f, 0.0f }, c11, c01, x + 1, y + 1, x, y + 1, { x1, c11, z1 },
                      { x0, c01, z1 });
                skirt(x - 1, y, { -1.0f, 0.0f, 0.0f }, c01, c00, x, y + 1, x, y, { x0, c01, z1 }, { x0, c00, z0 });
                skirt(x + 1, y, { 1.0f, 0.0f, 0.0f }, c10, c11, x + 1, y, x + 1, y + 1, { x1, c10, z0 },
                      { x1, c11, z1 });
                continue;
            }

            // 벽: 평평한 윗면 + 이웃이 벽이 아닌 쪽의 옆면
            const float top   = hi + kWallRise;
            const float capAo = (aoAt(x, y) + aoAt(x + 1, y) + aoAt(x, y + 1) + aoAt(x + 1, y + 1)) * 0.25f;
            const Color cap = Shade(Color{ 240, 232, 214, 255 }, TerrainLight(Vector3{ 0.0f, 0.0f, 1.0f }) * capAo);
            b.Quad(Vector3{ x0, top, z0 }, Vector3{ x0, top, z1 }, Vector3{ x1, top, z1 }, Vector3{ x1, top, z0 },
                   uv, Vector3{ 0.0f, 1.0f, 0.0f }, cap, cap, cap, cap);

            // 옆면은 이웃이 그리는 표면까지 내린다. 꼭짓점 높이에서 끊으면 평평하게 그리는
            // 절벽 타일과 만나는 자리에 틈이 남아 하늘이 비친다.
            //  이웃도 벽이면 보통 면이 필요 없지만, 두 벽의 윗면 높이는 밑의 지형을 따라
            //  달라질 수 있다. 그 단차를 비워 두면 벽 사이로 하늘이 보이므로 낮은 쪽을 메운다.
            auto side = [&](int nx, int ny, Vector3 simNormal, float ta, float tb, int caX, int caY, int cbX,
                            int cbY, float ax, float az, float bx, float bz) {
                float ha = 0.0f, hb = 0.0f;
                if (map.IsWall(nx, ny))
                {
                    const float neighbourTop = WallTopOf(map, nx, ny);
                    if (neighbourTop >= top) return; // 이웃이 더 높으면 그쪽 면이 막아 준다
                    ha = hb = neighbourTop;
                }
                else
                {
                    ha = std::fmin(ta, drawnHeight(nx, ny, caX, caY));
                    hb = std::fmin(tb, drawnHeight(nx, ny, cbX, cbY));
                }
                const Color c  = Shade(Color{ 228, 218, 200, 255 }, TerrainLight(simNormal) * capAo);
                const Color d  = Shade(c, kAoContact); // 지면과 닿는 아래쪽
                b.Quad(Vector3{ ax, top, az }, Vector3{ ax, ha, az }, Vector3{ bx, hb, bz },
                       Vector3{ bx, top, bz }, uv, ToRay(simNormal), c, d, d, c);
            };
            side(x, y - 1, { 0.0f, -1.0f, 0.0f }, c00, c10, x, y, x + 1, y, x0, z0, x1, z0);
            side(x, y + 1, { 0.0f, 1.0f, 0.0f }, c11, c01, x + 1, y + 1, x, y + 1, x1, z1, x0, z1);
            side(x - 1, y, { -1.0f, 0.0f, 0.0f }, c01, c00, x, y + 1, x, y, x0, z1, x0, z0);
            side(x + 1, y, { 1.0f, 0.0f, 0.0f }, c10, c11, x + 1, y, x + 1, y + 1, x1, z0, x1, z1);
        }
    }

    if (g_terrain.loaded) UnloadModel(g_terrain.model);
    g_terrain.model  = LoadModelFromMesh(b.Upload());
    g_terrain.loaded = true;
    // 기존 타일 그림을 그대로 입힌다 (UnloadModel은 재질의 텍스처를 해제하지 않으므로 공유해도 된다)
    if (IsTextureValid(g_tiles)) g_terrain.model.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture = g_tiles;
    UseSceneShader(g_terrain.model);
}

// ---------------------------------------------------------------------------
// 초목과 바위 (이 프로젝트 고유의 단순 입체 — 순수 장식, 유닛을 막지 않는다)
//  개체마다 DrawModel을 부르면 수천 드로우콜이 나므로, 지형과 똑같이 맵 전체를
//  메시 하나로 구워 두고 드로우콜 한 번으로 그린다.
// ---------------------------------------------------------------------------
// 지면에 놓이는 다각뿔 (침엽수의 가지층). 밑면은 보이지 않으므로 옆면만 만든다.
void AddCone(MeshBuilder& b, Vector2 at, float baseZ, float radius, float height, int sides, float spin, Color color)
{
    const Vector3 top = ToRay(Vector3{ at.x, at.y, baseZ + height });
    for (int i = 0; i < sides; ++i)
    {
        const float   a0 = spin + (i * 2.0f * PI) / sides, a1 = spin + ((i + 1) * 2.0f * PI) / sides;
        const Vector3 p0{ at.x + std::cos(a0) * radius, at.y + std::sin(a0) * radius, baseZ };
        const Vector3 p1{ at.x + std::cos(a1) * radius, at.y + std::sin(a1) * radius, baseZ };
        const float   am = (a0 + a1) * 0.5f;
        const Vector3 n{ std::cos(am) * 0.72f, std::sin(am) * 0.72f, 0.69f };
        b.Tri(ToRay(p0), ToRay(p1), top, ToRay(n), Shade(color, FaceLight(n)));
    }
}

// 둥근 덩어리 (활엽수 수관, 바위). 고리 둘 + 꼭대기로 만든다.
// rough로 고리의 반지름과 높이를 흔들어 규칙적인 다면체로 보이지 않게 한다.
void AddBlob(MeshBuilder& b, Vector2 at, float baseZ, float height, float lowRadius, float midRadius, int sides,
             float spin, Color color, float rough, std::uint32_t seed)
{
    const Rectangle uv{ 0.5f, 0.5f, 0.0f, 0.0f };
    auto ring = [&](int i, float radius, float z, std::uint32_t salt) {
        const int   k = i % sides;
        const float a = spin + (k * 2.0f * PI) / sides;
        const float r = radius * (1.0f - rough * Hash01(k, 0, seed ^ salt));
        return Vector3{ at.x + std::cos(a) * r, at.y + std::sin(a) * r,
                        z + height * rough * 0.3f * (Hash01(k, 1, seed ^ salt) - 0.5f) };
    };
    const Vector3 top = ToRay(Vector3{ at.x, at.y, baseZ + height });
    const float   midZ = baseZ + height * 0.45f;
    for (int i = 0; i < sides; ++i)
    {
        const float   am = spin + (i + 0.5f) * 2.0f * PI / sides;
        const Vector3 lo0 = ring(i, lowRadius, baseZ, 0x11u), lo1 = ring(i + 1, lowRadius, baseZ, 0x11u);
        const Vector3 mi0 = ring(i, midRadius, midZ, 0x22u), mi1 = ring(i + 1, midRadius, midZ, 0x22u);
        const Vector3 nSide{ std::cos(am), std::sin(am), 0.25f };
        const Color   cSide = Shade(color, FaceLight(nSide));
        b.Quad(ToRay(mi0), ToRay(lo0), ToRay(lo1), ToRay(mi1), uv, ToRay(nSide), cSide, cSide, cSide, cSide);

        const Vector3 nCap{ std::cos(am) * 0.55f, std::sin(am) * 0.55f, 0.84f };
        b.Tri(ToRay(mi0), ToRay(mi1), top, ToRay(nCap), Shade(color, FaceLight(nCap)));
    }
}

// 침엽수: 가는 줄기 + 아래로 갈수록 넓어지는 가지층 셋
void AddConifer(MeshBuilder& b, Vector2 at, float baseZ, float scale, float spin, Color leaf)
{
    const Color trunk{ 86, 66, 48, 255 };
    const float h = 36.0f * scale, r = 10.5f * scale;
    AddBox(b, Vector3{ at.x, baseZ + h * 0.17f, at.y }, Vector3{ 3.4f * scale, h * 0.34f, 3.4f * scale }, trunk);
    AddCone(b, at, baseZ + h * 0.20f, r, h * 0.40f, 6, spin, Shade(leaf, 0.84f));
    AddCone(b, at, baseZ + h * 0.46f, r * 0.76f, h * 0.38f, 6, spin + 0.5f, Shade(leaf, 0.98f));
    AddCone(b, at, baseZ + h * 0.70f, r * 0.50f, h * 0.34f, 5, spin + 1.0f, Shade(leaf, 1.14f));
}

// 활엽수: 굵은 줄기 + 둥근 수관
void AddBroadleaf(MeshBuilder& b, Vector2 at, float baseZ, float scale, float spin, Color leaf,
                  std::uint32_t seed)
{
    const Color trunk{ 98, 76, 54, 255 };
    const float h = 31.0f * scale, r = 12.5f * scale;
    AddBox(b, Vector3{ at.x, baseZ + h * 0.25f, at.y }, Vector3{ 4.2f * scale, h * 0.5f, 4.2f * scale }, trunk);
    AddBlob(b, at, baseZ + h * 0.40f, h * 0.62f, r * 0.60f, r, 7, spin, leaf, 0.17f, seed);
}

// 바위: 큰 덩어리 하나 + 옆에 붙은 조각 (실루엣을 비대칭으로)
void AddBoulder(MeshBuilder& b, Vector2 at, float baseZ, float scale, float spin, std::uint32_t seed)
{
    const Color rock{ 152, 148, 140, 255 };
    AddBlob(b, at, baseZ - 3.0f, 15.0f * scale, 10.5f * scale, 11.5f * scale, 6, spin, rock, 0.34f, seed);
    AddBlob(b, Vector2{ at.x + 8.0f * scale, at.y - 5.5f * scale }, baseZ - 3.0f, 8.5f * scale, 6.0f * scale,
            6.8f * scale, 5, spin + 0.9f, Shade(rock, 0.88f), 0.32f, seed ^ 0x77u);
}

// 재질별 나무 밀도 (풀/흙에 많이, 모래·돌에는 거의 없음)
constexpr float kTreeBias[kMaterialCount] = { 1.00f, 0.60f, 0.05f, 0.28f, 0.10f, 0.0f };
// 재질별 바위 밀도 (자갈·고지대에 많이)
constexpr float kRockBias[kMaterialCount] = { 0.10f, 0.16f, 0.12f, 0.05f, 0.55f, 0.72f };

struct ScatterCache
{
    Model         model{};
    bool          loaded = false;
    std::uint64_t hash   = 0; // walls + levels + occupied (건물 자리에는 초목을 두지 않는다)
};

ScatterCache g_scatter;

std::uint64_t ScatterHash(const TileMap& map)
{
    std::uint64_t h = 1469598103934665603ULL; // FNV-1a
    auto feed = [&h](std::uint8_t byte) {
        h ^= byte;
        h *= 1099511628211ULL;
    };
    for (std::uint8_t v : map.walls) feed(v);
    for (std::uint8_t v : map.levels) feed(v);
    for (std::uint8_t v : map.occupied) feed(v);
    return h;
}

void BuildScatterModel(const TileMap& map)
{
    MeshBuilder b;
    b.Reserve(static_cast<std::size_t>(map.width) * map.height * 24);

    // 벽에서 한 칸, 건물/광산에서 두 칸은 비워 둔다 (본진 앞마당과 채집로가 가려지면 안 된다)
    auto nearBlocked = [&](int x, int y, int reach, bool structures) {
        for (int dy = -reach; dy <= reach; ++dy)
            for (int dx = -reach; dx <= reach; ++dx)
            {
                if (!map.InBounds(x + dx, y + dy)) continue;
                const std::size_t i = static_cast<std::size_t>((y + dy) * map.width + (x + dx));
                if (structures ? map.occupied[i] != 0 : map.walls[i] != 0) return true;
            }
        return false;
    };

    for (int y = 0; y < map.height; ++y)
    {
        for (int x = 0; x < map.width; ++x)
        {
            // 절벽에 접한 타일은 통째로 비운다: 수직 면을 가리면 "못 올라간다"가 안 읽힌다
            if (map.IsWall(x, y) || map.BordersCliff(x, y)) continue;
            if (nearBlocked(x, y, 1, false) || nearBlocked(x, y, 2, true)) continue;

            const int   mat    = static_cast<int>(MaterialOf(map, x, y));
            const float cx     = map.origin.x + (x + 0.5f) * TILE_SIZE;
            const float cy     = map.origin.y + (y + 0.5f) * TILE_SIZE;
            // 숲 밀도: 지형·습도와 또 다른 시드. 임계값을 넘는 곳에만 나무를 두어 덩어리로 뭉치게 한다.
            const float forest = ClampF((Fbm(x / 9.5f, y / 9.5f, kSeedForest) - 0.47f) * 3.6f, 0.0f, 1.0f);
            const float chance = forest * kTreeBias[mat];

            bool planted = false;
            for (int k = 0; k < 2; ++k) // 숲의 한가운데는 한 칸에 두 그루까지
            {
                if (Hash01(x, y, 0x1000u + static_cast<std::uint32_t>(k) * 0x9e37u) > chance * (k == 0 ? 0.92f : 0.42f))
                    continue;
                const float   ox = (Hash01(x * 2 + k, y, 0x51u) - 0.5f) * TILE_SIZE * 0.6f;
                const float   oy = (Hash01(x, y * 2 + k, 0x93u) - 0.5f) * TILE_SIZE * 0.6f;
                const Vector2 at{ cx + ox, cy + oy };
                const float   baseZ = map.HeightAt(at);
                const float   scale = 0.78f + 0.42f * Hash01(x + k * 7, y - k * 5, 0x2bu);
                const float   spin  = Hash01(x - k * 3, y + k * 9, 0x61u) * 2.0f * PI;
                const float   vary  = 0.86f + 0.3f * Hash01(x + k, y + k, 0xa7u);
                // 건조하고 높은 쪽일수록 침엽수가 많다
                const bool    conifer = Hash01(x, y, 0x5c0u + static_cast<std::uint32_t>(k)) <
                                        (mat == static_cast<int>(Material::Grass) ? 0.45f : 0.75f);
                if (conifer) AddConifer(b, at, baseZ, scale, spin, Shade(Color{ 68, 110, 64, 255 }, vary));
                else
                    AddBroadleaf(b, at, baseZ, scale, spin, Shade(Color{ 110, 146, 72, 255 }, vary),
                                 Hash32(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 0x31u));
                planted = true;
            }
            if (planted) continue;

            // 바위도 고르게 흩지 않고 또 다른 노이즈로 몰리게 한다
            const float rockN = ClampF((Fbm(x / 6.5f, y / 6.5f, kSeedRockN) - 0.40f) * 2.4f, 0.0f, 1.0f);
            if (Hash01(x, y, 0x2000u) < rockN * kRockBias[mat])
            {
                const float   ox = (Hash01(x, y, 0x71u) - 0.5f) * TILE_SIZE * 0.5f;
                const float   oy = (Hash01(x, y, 0xb3u) - 0.5f) * TILE_SIZE * 0.5f;
                const Vector2 at{ cx + ox, cy + oy };
                AddBoulder(b, at, map.HeightAt(at), 0.6f + 0.6f * Hash01(x, y, 0x17u),
                           Hash01(x, y, 0x29u) * 2.0f * PI,
                           Hash32(static_cast<std::uint32_t>(x), static_cast<std::uint32_t>(y), 0x59u));
            }
        }
    }

    if (g_scatter.loaded) UnloadModel(g_scatter.model);
    g_scatter.model  = LoadModelFromMesh(b.Upload());
    g_scatter.loaded = true;
    UseSceneShader(g_scatter.model);
}

void EnsureTerrain(const TileMap& map)
{
    if (!map.Enabled()) return;

    const bool sameShape = g_terrain.loaded && g_terrain.width == map.width && g_terrain.height == map.height &&
                           g_terrain.origin.x == map.origin.x && g_terrain.origin.y == map.origin.y;
    if (sameShape && g_terrain.version == map.version && g_scatter.loaded) return;

    g_terrain.version = map.version;
    g_terrain.width   = map.width;
    g_terrain.height  = map.height;
    g_terrain.origin  = map.origin;

    // version은 건물 점유만 바뀌어도 올라가므로, 실제 지형(벽/고도)이 바뀌었을 때만 다시 만든다
    const std::uint64_t hash = TerrainHash(map);
    if (!sameShape || g_terrain.hash != hash)
    {
        g_terrain.hash = hash;
        ComputeMaterials(map); // 초목 메시도 이 재질 표를 쓴다
        BuildTerrainModel(map);
    }

    // 초목은 건물 자리를 비워야 하므로 점유까지 본다 (건물을 짓는 순간에만 다시 굽는다)
    const std::uint64_t scatterHash = ScatterHash(map);
    if (!g_scatter.loaded || g_scatter.hash != scatterHash)
    {
        g_scatter.hash = scatterHash;
        BuildScatterModel(map);
    }
}

void UnloadTerrain()
{
    if (g_terrain.loaded) UnloadModel(g_terrain.model);
    if (g_scatter.loaded) UnloadModel(g_scatter.model);
    g_terrain = TerrainCache{};
    g_scatter = ScatterCache{};
    g_materials.clear();
}

// ---------------------------------------------------------------------------
// 유닛 모델 (이 프로젝트 고유의 디자인)
//  "운반기": 궤도 위에 집게를 단 작업 기계.  "강습 보병": 각진 장갑과 단순한 총열.
//  "요격기": 뒤로 젖힌 삼각 날개의 작은 제트기.
//  종류 x 팀마다 한 번만 만들어 두고 DrawModelEx로 그린다 -> 한 기당 드로우콜 한 번.
//  모델의 정면은 로컬 +X, 발바닥은 y = 0이다 (전투기는 기체 아랫면이 y = 0).
// ---------------------------------------------------------------------------
// [0] 운반기 / [1] 강습 보병 / [2] 해병 / [3] 요격기 / [4] 드론 / [5] 드론 항공모함, [팀] 0 = 파랑, 1 = 빨강
constexpr int kUnitModelKinds = kSpriteKinds;
Model g_unitModel[kUnitModelKinds][2]{};
bool  g_unitModelsLoaded = false;

// 3D 모델과 초상 스프라이트는 같은 순서를 쓴다 (한 곳만 고치면 되도록)
int ModelKindIndex(UnitKind kind) { return SpriteKindIndex(kind); }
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

// 해병: 병사보다 무거운 장갑에 하늘을 겨누는 대공 발사관을 멨다.
// 위에서 내려다볼 때 병사와 구별되는 표식은 "비스듬히 선 발사관"이다.
void BuildMarineModel(MeshBuilder& b, Color team)
{
    const float r = StatsOf(UnitKind::Marine).radius;
    const Color armor    = Shade(team, 0.88f);
    const Color armorLit = Shade(team, 1.3f);
    const Color metal{ 70, 76, 88, 255 };
    const Color metalDark{ 44, 48, 58, 255 };
    const Color visor{ 150, 230, 240, 255 };
    const Color warhead{ 250, 196, 110, 255 };

    AddBox(b, { 0.0f, r * 0.34f, -r * 0.32f }, { r * 0.46f, r * 0.68f, r * 0.36f }, metalDark); // 다리
    AddBox(b, { 0.0f, r * 0.34f, r * 0.32f }, { r * 0.46f, r * 0.68f, r * 0.36f }, metalDark);
    AddBox(b, { 0.0f, r * 1.02f, 0.0f }, { r * 0.7f, r * 0.7f, r * 1.0f }, armor);              // 몸통
    AddBox(b, { 0.0f, r * 1.3f, -r * 0.6f }, { r * 0.6f, r * 0.34f, r * 0.34f }, armorLit);     // 어깨 장갑
    AddBox(b, { 0.0f, r * 1.3f, r * 0.6f }, { r * 0.6f, r * 0.34f, r * 0.34f }, armorLit);
    AddBox(b, { r * 0.02f, r * 1.58f, 0.0f }, { r * 0.46f, r * 0.4f, r * 0.48f }, metalDark);   // 헬멧
    AddBox(b, { r * 0.26f, r * 1.58f, 0.0f }, { r * 0.12f, r * 0.16f, r * 0.38f }, visor);      // 바이저

    // 등에 멘 대공 발사관: 뒤로 눕히지 않고 앞위로 들어 올려 하늘을 겨눈다
    AddBox(b, { -r * 0.5f, r * 1.26f, 0.0f }, { r * 0.4f, r * 0.7f, r * 0.7f }, metal);
    for (int side = -1; side <= 1; side += 2)
    {
        const float z = side * r * 0.22f;
        AddBox(b, { -r * 0.3f, r * 1.75f, z }, { r * 0.26f, r * 0.8f, r * 0.26f }, metal);
        AddBox(b, { -r * 0.3f, r * 2.2f, z }, { r * 0.2f, r * 0.2f, r * 0.2f }, warhead);
    }
}

// 수평으로 누운 삼각판 (날개). 모서리 세 점은 raylib 좌표의 (x, z) 평면,
// y = baseY가 판의 가운데 높이다. 유닛은 뒷면 컬링이 켜져 있으므로 위/아래 면과 옆면을 모두 만든다.
void AddWing(MeshBuilder& b, Vector2 p0, Vector2 p1, Vector2 p2, float baseY, float thickness, Color color)
{
    const float up = baseY + thickness * 0.5f, down = baseY - thickness * 0.5f;
    const Vector3 t0{ p0.x, up, p0.y }, t1{ p1.x, up, p1.y }, t2{ p2.x, up, p2.y };
    const Vector3 b0{ p0.x, down, p0.y }, b1{ p1.x, down, p1.y }, b2{ p2.x, down, p2.y };

    const Color lit = Shade(color, FaceLight(Vector3{ 0.0f, 0.0f, 1.0f }));
    const Color dim = Shade(color, FaceLight(Vector3{ 0.0f, 0.0f, -1.0f }));
    b.Tri(t0, t1, t2, Vector3{ 0.0f, 1.0f, 0.0f }, lit);
    b.Tri(b2, b1, b0, Vector3{ 0.0f, -1.0f, 0.0f }, dim);

    // 옆면 셋 (두께가 보이는 가장자리)
    const Vector3 tops[3] = { t0, t1, t2 };
    const Vector3 bots[3] = { b0, b1, b2 };
    for (int i = 0; i < 3; ++i)
    {
        const int     j = (i + 1) % 3;
        const Vector2 edge{ tops[j].z - tops[i].z, -(tops[j].x - tops[i].x) }; // 바깥을 향하는 수평 법선
        const float   len = std::sqrt(LengthSq(edge));
        const Vector3 simNormal = len > 0.0001f ? Vector3{ edge.x / len, edge.y / len, 0.0f }
                                                : Vector3{ 1.0f, 0.0f, 0.0f };
        const Color   c = Shade(color, FaceLight(simNormal));
        b.Quad(tops[i], bots[i], bots[j], tops[j], Rectangle{ 0.0f, 0.0f, 1.0f, 1.0f }, ToRay(simNormal), c, c, c, c);
    }
}

// 요격기: 날씬한 동체 + 뒤로 젖힌 삼각 날개 + 꼬리날개 + 엔진 불꽃.
// 하늘에서 내려다볼 때 실루엣만으로 지상 유닛과 구별되어야 하므로 날개를 크게 잡는다.
// 정면은 로컬 +X (AddBox와 같은 규약), 날개는 -Z / +Z로 뻗는다.
void BuildFighterModel(MeshBuilder& b, Color team)
{
    const float r = StatsOf(UnitKind::Fighter).radius;
    const Color hull     = Shade(team, 0.92f);
    const Color hullLit  = Shade(team, 1.22f);
    const Color metal{ 82, 88, 100, 255 };
    const Color canopy{ 150, 230, 240, 255 };
    const Color flame{ 255, 180, 90, 255 };

    AddBox(b, { -r * 0.05f, r * 0.30f, 0.0f }, { r * 1.9f, r * 0.32f, r * 0.38f }, hull);   // 동체
    AddBox(b, { r * 1.05f, r * 0.30f, 0.0f }, { r * 0.7f, r * 0.18f, r * 0.2f }, metal);    // 기수
    AddBox(b, { r * 0.32f, r * 0.49f, 0.0f }, { r * 0.52f, r * 0.18f, r * 0.24f }, canopy); // 조종석

    // 주익: 앞전은 날카롭게 뒤로 젖히고 뒷전은 동체 끝에 맞춘다 (삼각익)
    for (int side = -1; side <= 1; side += 2)
    {
        const float s = static_cast<float>(side);
        AddWing(b, Vector2{ r * 0.55f, s * r * 0.18f }, Vector2{ -r * 0.70f, s * r * 1.95f },
                Vector2{ -r * 1.00f, s * r * 0.18f }, r * 0.30f, r * 0.12f, hullLit);
        AddBox(b, { -r * 0.35f, r * 0.30f, s * r * 1.05f }, { r * 1.0f, r * 0.16f, r * 0.14f }, metal); // 날개 끝 미사일
    }
    // 수평 꼬리날개 (작은 삼각판)
    for (int side = -1; side <= 1; side += 2)
    {
        const float s = static_cast<float>(side);
        AddWing(b, Vector2{ -r * 0.80f, s * r * 0.16f }, Vector2{ -r * 1.00f, s * r * 0.75f },
                Vector2{ -r * 1.00f, s * r * 0.16f }, r * 0.30f, r * 0.10f, hullLit);
    }
    AddBox(b, { -r * 0.80f, r * 0.62f, 0.0f }, { r * 0.55f, r * 0.46f, r * 0.1f }, hullLit); // 수직 꼬리날개
    AddBox(b, { -r * 1.08f, r * 0.30f, 0.0f }, { r * 0.26f, r * 0.24f, r * 0.26f }, flame);  // 엔진
}

// 드론: 모함에서 쏟아져 나오는 작은 사발형 기체. 네 팔 끝에 로터가 달렸다.
void BuildDroneModel(MeshBuilder& b, Color team)
{
    const float r = StatsOf(UnitKind::Drone).radius;
    const Color hull = Shade(team, 1.05f);
    const Color metal{ 70, 76, 88, 255 };
    const Color eye{ 255, 196, 120, 255 };

    AddBox(b, { 0.0f, r * 0.5f, 0.0f }, { r * 1.1f, r * 0.5f, r * 0.9f }, hull);        // 몸체
    AddBox(b, { r * 0.6f, r * 0.5f, 0.0f }, { r * 0.4f, r * 0.26f, r * 0.26f }, eye);   // 앞쪽 센서
    for (int sx = -1; sx <= 1; sx += 2)
        for (int sz = -1; sz <= 1; sz += 2)
        {
            const float x = sx * r * 0.7f, z = sz * r * 0.7f;
            AddBox(b, { x, r * 0.5f, z }, { r * 0.5f, r * 0.12f, r * 0.5f }, metal);    // 팔
            AddBox(b, { x, r * 0.72f, z }, { r * 0.8f, r * 0.08f, r * 0.8f }, metal);   // 로터
        }
}

// 세 점/네 점의 기하 법선으로 음영을 넣어 면을 더한다 (raylib 좌표).
// 상자가 아닌 곡면(타원 선체 등)은 면마다 법선이 달라 AddBox처럼 미리 줄 수 없다.
void AddLitTri(MeshBuilder& b, Vector3 a, Vector3 c, Vector3 d, Color color)
{
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(c, a), Vector3Subtract(d, a)));
    b.Tri(a, c, d, n, Shade(color, FaceLight(FromRay(n))));
}

void AddLitQuad(MeshBuilder& b, Vector3 a, Vector3 c, Vector3 d, Vector3 e, Color color)
{
    const Vector3 n = Vector3Normalize(Vector3CrossProduct(Vector3Subtract(c, a), Vector3Subtract(e, a)));
    const Color   lit = Shade(color, FaceLight(FromRay(n)));
    b.Quad(a, c, d, e, Rectangle{ 0.0f, 0.0f, 1.0f, 1.0f }, n, lit, lit, lit, lit);
}

// 수평으로 누운 타원 슬래브. 가운데를 dome만큼 부풀려 렌즈처럼 만든다.
// center/반지름은 AddBox와 같은 raylib 좌표: x = 앞뒤(+X가 정면), y = 위, z = 좌우.
void AddEllipseSlab(MeshBuilder& b, Vector3 center, float ax, float az, float thickness, float dome, int sides,
                    Color color)
{
    const float up = center.y + thickness * 0.5f, down = center.y - thickness * 0.5f;
    auto rim = [&](int i, float y) {
        const float t = (static_cast<float>(i % sides) / sides) * 2.0f * PI;
        return Vector3{ center.x + std::cos(t) * ax, y, center.z + std::sin(t) * az };
    };
    const Vector3 topHub{ center.x, up + dome, center.z };
    const Vector3 botHub{ center.x, down - dome * 0.35f, center.z };
    for (int i = 0; i < sides; ++i)
    {
        const Vector3 t0 = rim(i, up), t1 = rim(i + 1, up);
        const Vector3 b0 = rim(i, down), b1 = rim(i + 1, down);
        AddLitTri(b, topHub, t1, t0, color);  // 윗면
        AddLitTri(b, botHub, b0, b1, color);  // 아랫면
        AddLitQuad(b, t0, b0, b1, t1, color); // 테두리(두께)
    }
}

// 드론 항공모함: 타원형 렌즈 선체 + 그 위의 타원 비행 갑판 + 함교 + 뒤쪽 엔진.
// 충돌 반경(rules.json 상한)보다 선체를 크게 그린다 — 화면에서 "모함"으로 읽혀야 한다.
void BuildCarrierModel(MeshBuilder& b, Color team)
{
    const float r = StatsOf(UnitKind::Carrier).radius;
    const Color hull    = Shade(team, 0.85f);
    const Color hullLit = Shade(team, 1.12f);
    const Color deck{ 212, 208, 196, 255 };
    const Color metal{ 76, 82, 94, 255 };
    const Color bay{ 36, 40, 50, 255 };
    const Color glow{ 150, 230, 240, 255 };
    const Color flame{ 255, 180, 90, 255 };

    // 선체: 앞뒤로 길쭉한 타원 렌즈 (위에서 내려다보는 게임이라 가로세로 비를 넉넉히 준다)
    AddEllipseSlab(b, { 0.0f, r * 0.42f, 0.0f }, r * 2.1f, r * 1.0f, r * 0.44f, r * 0.26f, 24, hull);
    // 비행 갑판: 선체 위에 얹은 한 겹 작은 타원
    AddEllipseSlab(b, { r * 0.05f, r * 0.74f, 0.0f }, r * 1.55f, r * 0.68f, r * 0.1f, r * 0.05f, 24, deck);
    // 갑판 중심선
    AddBox(b, { r * 0.05f, r * 0.81f, 0.0f }, { r * 2.1f, r * 0.04f, r * 0.1f }, Shade(deck, 0.82f));

    // 갑판에 난 격납구 둘 (위에서 보이는 자리에 둔다)
    for (int side = -1; side <= 1; side += 2)
        AddEllipseSlab(b, { -r * 0.45f, r * 0.8f, side * r * 0.38f }, r * 0.5f, r * 0.14f, r * 0.04f, 0.0f, 12, bay);

    // 함교: 갑판 오른쪽 뒤에 솟은 작은 타원 + 유리
    AddEllipseSlab(b, { -r * 0.95f, r * 1.0f, r * 0.42f }, r * 0.4f, r * 0.24f, r * 0.42f, r * 0.08f, 14, hullLit);
    AddEllipseSlab(b, { -r * 0.95f, r * 1.24f, r * 0.42f }, r * 0.28f, r * 0.16f, r * 0.1f, r * 0.04f, 14, glow);

    // 뒤쪽 엔진 두 기: 선체 테두리에 파묻어 발처럼 보이지 않게 한다
    for (int side = -1; side <= 1; side += 2)
    {
        const float z = side * r * 0.46f;
        AddEllipseSlab(b, { -r * 1.78f, r * 0.42f, z }, r * 0.42f, r * 0.3f, r * 0.38f, r * 0.04f, 12, metal);
        AddEllipseSlab(b, { -r * 2.08f, r * 0.42f, z }, r * 0.2f, r * 0.24f, r * 0.3f, r * 0.04f, 12, flame);
    }
}

void LoadUnitModels()
{
    for (int t = 0; t < 2; ++t)
    {
        const Color team = TeamColor(t == 0 ? TEAM_PLAYER : TEAM_ENEMY);
        MeshBuilder parts[kUnitModelKinds];
        for (MeshBuilder& mb : parts) mb.Reserve(384);
        BuildWorkerModel(parts[0], team);
        BuildSoldierModel(parts[1], team);
        BuildMarineModel(parts[2], team);
        BuildFighterModel(parts[3], team);
        BuildDroneModel(parts[4], team);
        BuildCarrierModel(parts[5], team);
        for (int k = 0; k < kUnitModelKinds; ++k)
        {
            g_unitModel[k][t] = LoadModelFromMesh(parts[k].Upload());
            UseSceneShader(g_unitModel[k][t]);
        }
    }
    g_unitModelsLoaded = true;
}

void UnloadUnitModels()
{
    if (!g_unitModelsLoaded) return;
    for (int k = 0; k < kUnitModelKinds; ++k)
        for (int t = 0; t < 2; ++t) UnloadModel(g_unitModel[k][t]);
    g_unitModelsLoaded = false;
}

// ---------------------------------------------------------------------------
// 섀도 맵 (방향광 1캐스케이드)
//  해의 눈으로 장면을 한 번 그려 깊이만 저장해 두고(섀도 맵), 본 패스에서 각 픽셀이
//  그 깊이보다 뒤에 있으면 그늘로 판정한다. 맵 전체가 아니라 "지금 카메라가 보는 범위"만
//  덮어 해상도를 아낀다 -> 카메라가 움직이면 빛 절두체도 같이 따라간다.
//
//  좌표계 주의: 섀도 맵은 전부 raylib 좌표(y-up)에서 돈다. 지형/초목/유닛 메시가 이미
//  raylib 좌표로 구워져 있고 모델 행렬이 단위행렬이기 때문이다. 시뮬 좌표가 들어오는
//  자리(카메라 초점, 태양 방향)에서만 ToRay()를 거친다.
// ---------------------------------------------------------------------------
constexpr int   kShadowMapSize = 2048;
constexpr float kShadowDist    = 6000.0f; // 빛 카메라를 장면에서 이만큼 물려 세운다
constexpr float kShadowStep    = 256.0f;  // 절두체 크기를 이 단위로 끊어 줌 중 깜빡임을 줄인다

// 그늘에서 색에 곱하는 값. 그냥 어둡게만 하면 죽은 색이 되므로 하늘빛을 받아 살짝 푸르게 둔다.
constexpr float kShadowTint[3] = { 0.54f, 0.57f, 0.65f };

// 거리 안개 = 지평선 색. 하늘 그라디언트의 아래쪽과 같은 색이라 먼 지형이 하늘로 녹아든다.
constexpr float kFogColor[3] = { 0.76f, 0.79f, 0.81f };
constexpr float kFogMax      = 0.42f; // 가장 먼 곳도 이 비율까지만 먹는다 (유닛이 안 보이면 곤란하다)

RenderTexture2D g_shadowMap{};
bool            g_shadowReady = false;
Matrix          g_lightViewProj{};

struct SceneUniforms
{
    int lightViewProj = -1, lightDir = -1, shadowTint = -1, shadowTexel = -1, shadowOn = -1, shadowMap = -1;
    int viewPos = -1, fogColor = -1, fogStart = -1, fogEnd = -1, fogMax = -1;
};
SceneUniforms g_u;

// 깊이만 담는 프레임버퍼. raylib의 LoadRenderTexture는 깊이를 렌더버퍼로 잡아 샘플링할 수
// 없으므로 (raylib 예제 shaders_shadowmap과 같은 방식으로) 직접 만든다.
RenderTexture2D LoadShadowmap(int size)
{
    RenderTexture2D target{};
    target.id            = rlLoadFramebuffer();
    target.texture.width = size;
    target.texture.height = size;
    if (target.id == 0) return target;

    rlEnableFramebuffer(target.id);
    target.depth.id      = rlLoadTextureDepth(size, size, false); // false = 렌더버퍼 대신 텍스처
    target.depth.width   = size;
    target.depth.height  = size;
    target.depth.format  = 19; // DEPTH_COMPONENT_24BIT
    target.depth.mipmaps = 1;
    rlFramebufferAttach(target.id, target.depth.id, RL_ATTACHMENT_DEPTH, RL_ATTACHMENT_TEXTURE2D, 0);
    const bool complete = rlFramebufferComplete(target.id);
    rlDisableFramebuffer();
    if (!complete)
    {
        rlUnloadFramebuffer(target.id);
        target.id = 0;
    }
    return target;
}

void LoadSceneShaders()
{
    const char* dir = GetApplicationDirectory();
    g_sceneShader = LoadShader(TextFormat("%sassets/shaders/scene.vs", dir),
                               TextFormat("%sassets/shaders/scene.fs", dir));
    g_depthShader = LoadShader(TextFormat("%sassets/shaders/depth.vs", dir),
                               TextFormat("%sassets/shaders/depth.fs", dir));
    g_sceneReady = IsShaderValid(g_sceneShader) && IsShaderValid(g_depthShader);
    if (!g_sceneReady)
    {
        // 소프트웨어 렌더링 등으로 GLSL 330을 못 쓰는 환경: 기본 셰이더로 예전과 똑같이 그린다
        std::fprintf(stderr, "[rts_starter] scene shaders unavailable - shadows and fog are off\n");
        return;
    }

    g_u.lightViewProj = GetShaderLocation(g_sceneShader, "lightViewProj");
    g_u.lightDir      = GetShaderLocation(g_sceneShader, "lightDir");
    g_u.shadowTint    = GetShaderLocation(g_sceneShader, "shadowTint");
    g_u.shadowTexel   = GetShaderLocation(g_sceneShader, "shadowTexel");
    g_u.shadowOn      = GetShaderLocation(g_sceneShader, "shadowOn");
    g_u.shadowMap     = GetShaderLocation(g_sceneShader, "shadowMap");
    g_u.viewPos       = GetShaderLocation(g_sceneShader, "viewPos");
    g_u.fogColor      = GetShaderLocation(g_sceneShader, "fogColor");
    g_u.fogStart      = GetShaderLocation(g_sceneShader, "fogStart");
    g_u.fogEnd        = GetShaderLocation(g_sceneShader, "fogEnd");
    g_u.fogMax        = GetShaderLocation(g_sceneShader, "fogMax");

    g_shadowMap   = LoadShadowmap(kShadowMapSize);
    g_shadowReady = g_shadowMap.id != 0;
    if (!g_shadowReady) std::fprintf(stderr, "[rts_starter] shadowmap framebuffer failed - shadows are off\n");

    // 변하지 않는 값은 한 번만 넣는다
    const Vector3 sun   = ToRay(kSunSim); // 지면에서 해를 향하는 방향
    const float   texel = 1.0f / kShadowMapSize;
    const float   on    = g_shadowReady ? 1.0f : 0.0f;
    SetShaderValue(g_sceneShader, g_u.lightDir, &sun, SHADER_UNIFORM_VEC3);
    SetShaderValue(g_sceneShader, g_u.shadowTexel, &texel, SHADER_UNIFORM_FLOAT);
    SetShaderValue(g_sceneShader, g_u.shadowOn, &on, SHADER_UNIFORM_FLOAT);
    SetShaderValue(g_sceneShader, g_u.shadowTint, kShadowTint, SHADER_UNIFORM_VEC3);
    SetShaderValue(g_sceneShader, g_u.fogColor, kFogColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(g_sceneShader, g_u.fogMax, &kFogMax, SHADER_UNIFORM_FLOAT);
}

void UnloadSceneShaders()
{
    if (g_shadowReady)
    {
        rlUnloadTexture(g_shadowMap.depth.id);
        rlUnloadFramebuffer(g_shadowMap.id);
        g_shadowMap   = RenderTexture2D{};
        g_shadowReady = false;
    }
    if (g_sceneReady)
    {
        UnloadShader(g_sceneShader);
        UnloadShader(g_depthShader);
        g_sceneShader = Shader{};
        g_depthShader = Shader{};
        g_sceneReady  = false;
    }
}

// 깊이 패스 동안만 모델의 셰이더를 바꾼다 (즉시 모드 지오메트리는 BeginShaderMode로 처리)
void SetWorldModelShader(Shader s)
{
    if (g_terrain.loaded) g_terrain.model.materials[0].shader = s;
    if (g_scatter.loaded) g_scatter.model.materials[0].shader = s;
    if (g_unitModelsLoaded)
        for (int k = 0; k < kUnitModelKinds; ++k)
            for (int t = 0; t < 2; ++t) g_unitModel[k][t].materials[0].shader = s;
}

// 카메라가 보는 범위를 덮는 빛 카메라. 초점을 섀도 맵 텍셀 격자에 맞춰 끊어
// 화면을 밀 때 그림자 가장자리가 기어다니지 않게 한다.
Camera3D LightCamera(const RtsCamera& camera, const TileMap& map, float& coverage)
{
    coverage = 2.0f * (camera.distance * 1.35f + TILE_SIZE * 5.0f);
    coverage = std::ceil(coverage / kShadowStep) * kShadowStep;

    const Vector3 sun   = Vector3Normalize(ToRay(kSunSim));
    const Vector3 up0{ 0.0f, 1.0f, 0.0f };
    const Vector3 right = Vector3Normalize(Vector3CrossProduct(up0, sun));
    const Vector3 up    = Vector3CrossProduct(sun, right);

    const float focusZ = map.Enabled() ? map.HeightAt(camera.focus) : 0.0f;
    Vector3     focus  = ToRay(XYZ(camera.focus, focusZ));
    const float texel = coverage / kShadowMapSize;
    const float u     = std::floor(Vector3DotProduct(focus, right) / texel) * texel;
    const float v     = std::floor(Vector3DotProduct(focus, up) / texel) * texel;
    const float w     = Vector3DotProduct(focus, sun);
    focus = Vector3Add(Vector3Add(Vector3Scale(right, u), Vector3Scale(up, v)), Vector3Scale(sun, w));

    Camera3D light{};
    light.position   = Vector3Add(focus, Vector3Scale(sun, kShadowDist));
    light.target     = focus;
    light.up         = up0;
    light.fovy       = coverage; // 직교 투영에서는 세로로 담는 월드 크기
    light.projection = CAMERA_ORTHOGRAPHIC;
    return light;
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
    // 숲과 바위: 맵 전체가 메시 하나라 드로우콜 한 번
    if (g_scatter.loaded) DrawModel(g_scatter.model, Vector3{ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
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

// 공사 진척에 따른 높이 배수 (공사 중이면 낮게 솟아 있다)
float StructureGrow(const Unit& u)
{
    if (u.complete) return 1.0f;
    return 0.3f + 0.7f * ClampF(static_cast<float>(u.progress) / StatsOf(u.kind).buildTicks, 0.0f, 1.0f);
}

// 건물/광산의 "몸통"만 그린다. 본 패스와 섀도 맵 깊이 패스가 똑같은 형태를 그려야 하므로
// (다르면 그림자가 몸통과 어긋난다) 선택 고리·체력 막대 같은 덤은 DrawStructure에 남긴다.
void DrawStructureBody(const Unit& u, float light, bool flash)
{
    const Rectangle r     = FootprintOf(u);
    const Vector2   center{ u.position.x, u.position.y };
    const float     baseZ = u.position.z;
    const float     size  = r.width;
    const float     grow  = StructureGrow(u);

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

    case UnitKind::Airfield:
    {
        // 공항: 넓고 납작한 활주 갑판 + 한쪽에 관제탑 + 갑판에 착륙 표시
        DrawBlock(center, size * 0.92f, size * 0.92f, baseZ, 14.0f * grow, body(Shade(team, 0.78f)));
        DrawBlock(center, size * 0.74f, size * 0.30f, baseZ + 14.0f * grow, 2.0f * grow,
                  body(Color{ 236, 232, 220, 255 })); // 활주 중심선
        DrawBlock(Vector2{ center.x - size * 0.32f, center.y + size * 0.30f }, size * 0.22f, size * 0.22f,
                  baseZ + 14.0f * grow, 34.0f * grow, body(Shade(team, 1.1f))); // 관제탑
        DrawBlock(Vector2{ center.x - size * 0.32f, center.y + size * 0.30f }, size * 0.28f, size * 0.28f,
                  baseZ + (14.0f + 34.0f) * grow, 8.0f * grow, body(Color{ 150, 230, 240, 255 })); // 관제실 유리
        break;
    }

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
}

void DrawStructure(const World& world, const Unit& u, bool selected, bool seen, const Camera3D& cam)
{
    const TileMap&   map   = world.map;
    const Rectangle  r     = FootprintOf(u);
    const KindStats& stats = StatsOf(u.kind);
    const Vector2    center{ u.position.x, u.position.y };
    const float      baseZ = u.position.z;
    const float      size  = r.width;

    // 기억만 하고 있는 적 건물이면 어둡게
    const float light = (seen ? 1.0f : 0.45f) * (u.complete ? 1.0f : 0.8f);
    const bool  flash = u.hitTick != 0 && world.tick - u.hitTick < 3;
    DrawStructureBody(u, light, flash);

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

bool UnitMoving(const Unit& u) { return LengthSq(Vec2Sub(XY(u.position), XY(u.previousPosition))) > 1.0f; }

// 유닛이 바라보는 각도를 갱신한다. 프레임 시간으로 도는 연출 상태라 틱과 무관하며,
// 섀도 맵 패스와 본 패스가 같은 각도를 써야 하므로 그리기 전에 한 번만 돌린다.
void UpdateUnitFacing(const World& world, RenderCache& cache, float frameTime)
{
    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive || IsStructure(u.kind)) continue;
        if (cache.ids[i] != u.id)
        {
            cache.ids[i] = u.id;
            cache.yaw[i] = u.team == TEAM_ENEMY ? 180.0f : 0.0f;
        }
        const bool attacking = u.attackTick != 0 && world.tick - u.attackTick < 4;
        if (attacking)
            cache.yaw[i] = TurnToward(cache.yaw[i], YawOf(Vec2Sub(XY(u.attackPoint), XY(u.position))), frameTime);
        else if (UnitMoving(u))
            cache.yaw[i] = TurnToward(cache.yaw[i], YawOf(Vec2Sub(XY(u.position), XY(u.previousPosition))), frameTime);
    }
}

// 유닛 모델의 몸통만 그린다 (본 패스와 깊이 패스가 공유 -> 그림자가 몸통과 어긋나지 않는다)
void DrawMobileBody(const Unit& u, float yaw, float alpha, std::uint64_t tick, bool flash)
{
    const Vector3 p     = RenderPositionOf(u, alpha);
    // 걸을 때 살짝 들썩이게 (유닛마다 위상을 어긋나게)
    const float   bob   = UnitMoving(u) ? std::sin((tick + alpha) * 1.1f + u.id) * 1.2f : 0.0f;
    const float   scale = u.radius / std::fmax(1.0f, StatsOf(u.kind).radius);
    if (g_unitModelsLoaded)
    {
        DrawModelEx(g_unitModel[ModelKindIndex(u.kind)][ModelTeamIndex(u.team)],
                    ToRay(Vector3{ p.x, p.y, p.z + bob }), Vector3{ 0.0f, 1.0f, 0.0f }, yaw,
                    Vector3{ scale, scale, scale }, flash ? Color{ 255, 150, 150, 255 } : WHITE);
    }
    else
    {
        DrawBlock(Vector2{ p.x, p.y }, u.radius * 1.4f, u.radius * 1.4f, p.z, u.radius * 1.6f,
                  flash ? WHITE : TeamColor(u.team));
    }
}

void DrawMobile(const World& world, const Unit& u, std::size_t slot, RenderCache& cache, float alpha, bool selected,
                const Camera3D& cam, float frameTime)
{
    (void)frameTime; // 방향은 UpdateUnitFacing이 미리 돌려 둔다
    const TileMap& map       = world.map;
    const Vector3  p         = RenderPositionOf(u, alpha);
    const Vector2  ground{ p.x, p.y };
    const bool     attacking = u.attackTick != 0 && world.tick - u.attackTick < 4;
    const bool     flash     = u.hitTick != 0 && world.tick - u.hitTick < 3;
    const float    yaw       = cache.yaw[slot];

    if (selected) DrawGroundRing(map, ground, u.radius + 4.0f, GOLD);

    // 나는 유닛은 지면에서 떨어져 있어 "어디 위에 있는지" 읽기 어렵다.
    // 고른 기체는 지면까지 가는 가는 선을 그어 지상 좌표를 알려 준다 (그림자만으로는 부족하다).
    if (selected && IsFlying(u.kind))
    {
        const float groundZ = HeightAt(map, ground);
        DrawLine3D(ToRay(Vector3{ ground.x, ground.y, groundZ + kLineLift }), ToRay(Vector3{ ground.x, ground.y, p.z }),
                   Fade(GOLD, 0.5f));
    }

    DrawMobileBody(u, yaw, alpha, world.tick, flash);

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
    else if (u.kind == UnitKind::Carrier)
    {
        // 모함은 스스로 쏘지 않는다. 대신 격납 상황을 보여 준다 (나가 있는 드론 포함).
        const int total = DroneTotal(world, u);
        Text(TextFormat(Tr(lang, "드론 %d / %d (격납 %d)   출격 거리 %.0f"), total, CARRIER_DRONES_MAX,
                        u.drones, stats.range),
             x, y + 28, 16, RAYWHITE);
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

    int workers = 0, soldiers = 0, fighters = 0, buildings = 0, hp = 0, maxHp = 0;
    const Unit* first = nullptr;
    for (UnitHandle h : state.selection.units)
    {
        const Unit* u = Resolve(world, h);
        if (u == nullptr) continue;
        if (first == nullptr) first = u;
        if (IsStructure(u->kind)) ++buildings;
        else if (u->kind == UnitKind::Worker) ++workers;
        else if (IsFlying(u->kind)) ++fighters; // 전투기·항공모함 (드론은 고를 수 없다)
        else ++soldiers;                        // 병사·해병
        hp    += u->hp;
        maxHp += StatsOf(u->kind).maxHp;
    }
    if (first == nullptr) return;

    if (state.selection.units.size() == 1) DrawUnitInfo(world, *first, panel, state.language);
    else
    {
        Text(TextFormat(Tr(state.language, "선택:  일꾼 %d   보병 %d   공중 %d   건물 %d"), workers, soldiers,
                        fighters, buildings),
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
        { key(k.buildBarracks) + " / " + key(k.buildDepot) + " / " + key(k.buildAirfield),
          Tr(lang, "병영 / 보급고 / 공항 건설 (일꾼)") },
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

    LoadSceneShaders(); // 모델을 만들기 전에: UseSceneShader가 이 셰이더를 물려 준다
    LoadUnitModels();
}

void UnloadRenderAssets()
{
    UnloadUnitModels();
    UnloadTerrain(); // 재질이 g_tiles를 참조하므로 텍스처보다 먼저 (UnloadModel은 텍스처를 해제하지 않는다)
    UnloadSceneShaders();

    if (g_fontLoaded) UnloadFont(g_font);
    g_fontLoaded = false;
    for (Texture2D* t : { &g_units, &g_buildings, &g_mine, &g_tiles })
    {
        if (IsTextureValid(*t)) UnloadTexture(*t);
        *t = Texture2D{};
    }
}

// ---------------------------------------------------------------------------
// 섀도 맵 패스와 하늘
// ---------------------------------------------------------------------------
constexpr int kShadowSlot = 12; // 재질 맵이 0~11을 쓰므로 그 바깥을 쓴다

// 해의 눈으로 장면을 한 번 그려 깊이만 남긴다. 그리는 형태가 본 패스와 같아야 그림자가
// 몸통과 어긋나지 않으므로, 양쪽 모두 *Body 함수를 쓴다.
void RenderShadowMap(const World& world, const RtsCamera& camera, const RenderCache& cache, float alpha, int view)
{
    if (!g_shadowReady) return;

    float          coverage = 0.0f;
    const Camera3D light    = LightCamera(camera, world.map, coverage);

    SetWorldModelShader(g_depthShader);
    BeginTextureMode(g_shadowMap);
    ClearBackground(WHITE);
    BeginMode3D(light);
    g_lightViewProj = MatrixMultiply(rlGetMatrixModelview(), rlGetMatrixProjection());

    rlDisableBackfaceCulling(); // 지형과 같은 규칙 (옆면 와인딩에 기대지 않는다)
    BeginShaderMode(g_depthShader); // 즉시 모드로 그리는 건물/광산용 (DrawModel은 재질 셰이더를 쓴다)
    if (g_terrain.loaded) DrawModel(g_terrain.model, Vector3{ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);
    if (g_scatter.loaded) DrawModel(g_scatter.model, Vector3{ 0.0f, 0.0f, 0.0f }, 1.0f, WHITE);

    // 안개에 가려 보이지 않는 개체는 그림자도 만들지 않는다 (그림자로 적 위치가 새면 안 된다)
    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (!u.alive) continue;
        if (IsStructure(u.kind))
        {
            if (StructureShown(world, view, u)) DrawStructureBody(u, 1.0f, false);
        }
        else if (CanSee(world, view, u))
        {
            DrawMobileBody(u, cache.yaw[i], alpha, world.tick, false);
        }
    }
    EndShaderMode();
    rlEnableBackfaceCulling();

    EndMode3D();
    EndTextureMode();
    SetWorldModelShader(g_sceneShader);
}

// 장면 셰이더가 매 프레임 쓰는 값 (카메라 위치, 빛 행렬, 안개 거리)
void UpdateSceneUniforms(const Camera3D& cam, const RtsCamera& camera)
{
    if (!g_sceneReady) return;

    // 안개 거리를 줌에 비례시킨다. 고정값으로 두면 가까이 당겼을 때는 전혀 안 보이고
    // 멀리 뺐을 때는 화면 절반이 안개가 되어, 줌마다 분위기가 달라진다.
    const float fogStart = camera.distance * 1.6f + 600.0f;
    const float fogEnd   = camera.distance * 4.0f + 3000.0f;
    SetShaderValue(g_sceneShader, g_u.viewPos, &cam.position, SHADER_UNIFORM_VEC3);
    SetShaderValue(g_sceneShader, g_u.fogStart, &fogStart, SHADER_UNIFORM_FLOAT);
    SetShaderValue(g_sceneShader, g_u.fogEnd, &fogEnd, SHADER_UNIFORM_FLOAT);
    if (!g_shadowReady) return;

    SetShaderValueMatrix(g_sceneShader, g_u.lightViewProj, g_lightViewProj);
    rlEnableShader(g_sceneShader.id);
    rlActiveTextureSlot(kShadowSlot);
    rlEnableTexture(g_shadowMap.depth.id);
    const int slot = kShadowSlot;
    rlSetUniform(g_u.shadowMap, &slot, SHADER_UNIFORM_INT, 1);
    rlActiveTextureSlot(0);
}

// 하늘: 화면 공간 세로 그라디언트. 아래쪽(지평선)은 거리 안개와 같은 색이라 먼 지형이
// 하늘로 녹아든다. 3D를 그리기 전에 화면 전체를 덮는다.
void DrawSky()
{
    DrawRectangleGradientV(0, 0, GetScreenWidth(), GetScreenHeight(), Color{ 108, 148, 196, 255 },
                           Color{ 194, 201, 207, 255 });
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

    // 섀도 맵과 본 패스가 같은 각도를 쓰도록 유닛 방향을 먼저 돌려 둔다
    UpdateUnitFacing(world, cache, frameTime);
    RenderShadowMap(world, camera, cache, alpha, view);

    DrawSky(); // 화면 공간 (BeginMode3D 전)
    UpdateSceneUniforms(cam, camera);

    BeginMode3D(cam);

    DrawTerrain(world.map);

    // 건물/광산은 즉시 모드라 재질 셰이더가 없다. 지형과 같은 그림자/안개를 받도록 묶어 준다.
    if (g_sceneReady) BeginShaderMode(g_sceneShader);
    for (std::size_t i = 0; i < world.units.size(); ++i)
    {
        const Unit& u = world.units[i];
        if (u.alive && IsStructure(u.kind) && StructureShown(world, view, u))
            DrawStructure(world, u, g_selected[i] != 0, CanSee(world, view, u), cam);
    }
    if (g_sceneReady) EndShaderMode();

    DrawFog(world, range, view); // 전장의 안개 덮개는 거리 안개/그림자를 받으면 안 된다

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
