// ============================================================================
//  test_data.cpp - 밸런스 JSON, 저장/불러오기, 리플레이, 전장의 안개
// ============================================================================
#include "test_framework.h"
#include "test_helpers.h"

#include "core/json.h"
#include "core/match.h"
#include "core/save.h"
#include "core/visibility.h"

#include <fstream>
#include <sstream>
#include <string>

namespace
{

std::string ReadAsset(const char* name)
{
    std::ifstream      file(std::string(RTS_ASSET_DIR) + "/" + name);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

World Match()
{
    MapData     data;
    std::string error;
    ParseMap(ReadAsset("maps/default.txt"), data, error);
    return CreateMatch(data);
}

void Play(World& world, AiState* ai, int ticks)
{
    for (int i = 0; i < ticks && world.winner == 0; ++i)
    {
        UpdateAi(world, ai[0]);
        UpdateAi(world, ai[1]);
        SimulateTick(world, FIXED_DT);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// 밸런스 데이터
// ---------------------------------------------------------------------------
TEST(Data_ShippedRulesMatchDefaults)
{
    Rules       rules;
    std::string error;
    CHECK(LoadRulesJson(ReadAsset("data/rules.json"), rules, error));
    if (!error.empty()) std::printf("    %s\n", error.c_str());
    CHECK(RulesFingerprint(rules) == RulesFingerprint(Rules{}));
}

TEST(Data_RulesChangeValuesInGame)
{
    Rules       rules;
    std::string error;
    CHECK(LoadRulesJson(R"({ "start_minerals": 999, "units": { "Soldier": { "hp": 123 } } })", rules, error));
    CHECK(rules.startMinerals == 999);

    SetRules(rules);
    World world = Match();
    CHECK(world.minerals[TEAM_PLAYER] == 999);
    const UnitHandle soldier = SpawnUnit(world, Vector2{ 0.0f, 0.0f });
    CHECK(Resolve(world, soldier)->hp == 123);
    SetRules(Rules{});
}

TEST(Data_BadRulesAreRejectedAndChangeNothing)
{
    const char* bad[] = {
        "{ \"start_minerals\": -1 }",
        "{ \"start_minerals\": 1.5 }",
        "{ \"strat_minerals\": 5 }",
        "{ \"units\": { \"Tank\": {} } }",
        "{ \"units\": { \"Soldier\": { \"radius\": 80 } } }",
        "{ \"units\": { \"Base\": { \"speed\": 50 } } }",
        "{ \"start_minerals\": 5, \"units\": { \"Soldier\": { \"hp\": 0 } } }",
        "{ \"start_minerals\": 5 ",
        "[1]",
    };
    for (const char* text : bad)
    {
        Rules       rules;
        std::string error;
        CHECK(!LoadRulesJson(text, rules, error));
        CHECK(!error.empty());
        CHECK(RulesFingerprint(rules) == RulesFingerprint(Rules{}));
    }
}

TEST(Data_JsonParsesNestedValues)
{
    JsonValue   v;
    std::string error;
    CHECK(ParseJson(R"({"a":[1,-2.5,true,null,"x\"y"],"b":{}})", v, error));
    CHECK(v.Find("a")->array.size() == 5);
    CHECK_NEAR(v.Find("a")->array[1].number, -2.5, 1e-9);
    CHECK(v.Find("a")->array[4].string == "x\"y");
    CHECK(!ParseJson(std::string(1000, '['), v, error)); // 깊이 제한
}

// ---------------------------------------------------------------------------
// 저장 / 리플레이
// ---------------------------------------------------------------------------
TEST(Save_LoadedGameContinuesIdentically)
{
    SavedGame game;
    game.world   = Match();
    game.ai[0]   = AiState(TEAM_PLAYER, 3u);
    game.ai[1]   = AiState(TEAM_ENEMY, 9u);
    game.aiCount = 2;
    Play(game.world, game.ai, 20 * 60 * 5 + 7); // 전투가 시작된 뒤, 시야 갱신 주기 중간

    const std::string file = SerializeGame(game);
    SavedGame   loaded;
    std::string error;
    CHECK(DeserializeGame(file, loaded, error));

    Play(game.world, game.ai, 1200);
    Play(loaded.world, loaded.ai, 1200);
    CHECK(SerializeWorld(game.world) == SerializeWorld(loaded.world));
}

TEST(Replay_ReproducesTheGame)
{
    SavedGame game;
    game.world = Match();
    game.ai[0] = AiState(TEAM_PLAYER, 11u);
    game.ai[1] = AiState(TEAM_ENEMY, 12u);
    const std::string start = SerializeWorld(game.world);
    Play(game.world, game.ai, 20 * 60 * 30);
    CHECK(game.world.winner != 0);

    Replay      replay;
    std::string error;
    CHECK(DeserializeReplay(SerializeReplay(start, game.world), replay, error));
    while (!ReplayFinished(replay, replay.world))
    {
        FeedReplay(replay, replay.world);
        SimulateTick(replay.world, FIXED_DT);
    }
    CHECK(replay.world.winner == game.world.winner);
    CHECK(SerializeWorld(replay.world) == SerializeWorld(game.world));
}

TEST(Save_DamagedOrForeignFilesAreRejected)
{
    SavedGame game;
    game.world = Match();
    const std::string file = SerializeGame(game);
    SavedGame   out;
    std::string error;

    CHECK(!DeserializeGame("hello", out, error));
    for (std::size_t cut = 0; cut < file.size(); cut += 97)
        CHECK(!DeserializeGame(file.substr(0, cut), out, error));
    CHECK(!DeserializeGame(file + "x", out, error));
    // 바이트를 하나씩 망가뜨려도 죽지 않는다 (받아들여지면 한 틱 진행도 안전해야 한다)
    for (std::size_t i = 16; i < file.size(); i += 131)
    {
        std::string broken = file;
        broken[i] = static_cast<char>(broken[i] ^ 0x5a);
        SavedGame g;
        if (DeserializeGame(broken, g, error)) SimulateTick(g.world, FIXED_DT);
    }

    Rules rules;
    rules.carryAmount = 9;
    SetRules(rules);
    CHECK(!DeserializeGame(file, out, error));
    CHECK(error == "made with different game rules");
    SetRules(Rules{});
}

// ---------------------------------------------------------------------------
// 전장의 안개
// ---------------------------------------------------------------------------
TEST(Fog_SeesOnlyAroundOwnUnits)
{
    World world;
    world.map = MakeTileMap(40, 10);
    world.fog = true;
    const UnitHandle mine  = SpawnUnit(world, world.map.CenterOf({ 2, 5 }));
    const UnitHandle enemy = SpawnUnit(world, world.map.CenterOf({ 35, 5 }), UnitKind::Soldier, TEAM_ENEMY);
    UpdateVisibility(world);

    CHECK(!CanSee(world, TEAM_PLAYER, *Resolve(world, enemy)));
    CHECK(CanSee(world, TEAM_NEUTRAL, *Resolve(world, enemy))); // 관전
    CHECK(IsExploredAt(world, TEAM_PLAYER, world.map.CenterOf({ 2, 5 })));

    // 보이지 않는 적은 공격 대상으로 지정할 수 없다
    Command attack = Command::Attack({ mine }, enemy);
    attack.team = TEAM_PLAYER;
    EnqueueCommand(world, attack);
    SimulateTick(world, FIXED_DT);
    CHECK(Resolve(world, mine)->order == UnitOrder::Idle);

    // 떠난 곳은 탐색한 곳으로 남지만 보이지는 않는다
    EnqueueCommand(world, Command::Move({ mine }, world.map.CenterOf({ 30, 5 })));
    RunTicks(world, 20 * 12);
    CHECK(CanSee(world, TEAM_PLAYER, *Resolve(world, enemy)) || Resolve(world, enemy) == nullptr);
    CHECK(IsExploredAt(world, TEAM_PLAYER, world.map.CenterOf({ 2, 5 })));
    CHECK(!IsVisibleAt(world, TEAM_PLAYER, world.map.CenterOf({ 2, 5 })));
}
