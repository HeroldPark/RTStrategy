// ============================================================================
//  soak.cpp - AI 대 AI를 창 없이 여러 판 돌려 크래시, 결정론, 불변식을 검사한다
//
//  사용: rts_soak [판 수=200] [assets 경로]
//  판마다: 같은 시드로 리플레이를 재생해 최종 상태가 바이트 단위로 같은지,
//          중간에 저장했다 불러와도 같은지, 1초마다 불변식이 지켜지는지 확인한다.
// ============================================================================
#include "core/ai.h"
#include "core/match.h"
#include "core/save.h"
#include "core/simulation.h"

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

using namespace rts;

namespace
{

constexpr int kMaxTicks = 20 * 60 * 40; // 40분

// 어긋난 불변식 이름, 없으면 nullptr
const char* Broken(const World& world)
{
    for (int team = TEAM_PLAYER; team <= TEAM_ENEMY; ++team)
    {
        if (world.minerals[team] < 0) return "negative minerals";
        if (SupplyUsed(world, team) > GetRules().maxSupply) return "supply over the limit";
    }
    for (const Unit& u : world.units)
    {
        if (!u.alive) continue;
        if (u.kind != UnitKind::Mine && u.hp <= 0) return "dead unit still alive";
        if (IsStructure(u.kind)) continue;
        const TileCoord t = world.map.TileAt(XY(u.position));
        if (!world.map.InBounds(t.x, t.y)) return "unit outside the map";
        // 나는 유닛은 벽 위를 지나가는 것이 정상이다. 대신 지형 위 FLIGHT_HEIGHT에 떠 있어야 한다.
        if (IsFlying(u.kind))
        {
            const float expected = world.map.HeightAt(XY(u.position)) + FLIGHT_HEIGHT;
            if (std::fabs(u.position.z - expected) > 0.5f) return "flier off its cruising height";
            continue;
        }
        if (world.map.IsWall(t.x, t.y)) return "unit inside a wall";
    }
    return nullptr;
}

} // namespace

int main(int argc, char** argv)
{
    const int         games  = argc > 1 ? std::atoi(argv[1]) : 200;
    const std::string assets = argc > 2 ? argv[2] : "assets";

    std::ifstream      file(assets + "/maps/default.txt");
    std::ostringstream text;
    text << file.rdbuf();
    MapData     map;
    std::string error;
    if (!ParseMap(text.str(), map, error)) { std::fprintf(stderr, "map: %s\n", error.c_str()); return 2; }

    int    failures = 0, wins[4] = {};
    double minutes = 0.0, longest = 0.0;
    for (int game = 0; game < games; ++game)
    {
        World   world = CreateMatch(map);
        AiState ai[2] = { AiState(TEAM_PLAYER, game * 2u + 1u), AiState(TEAM_ENEMY, game * 2u + 2u) };
        const std::string start = SerializeWorld(world);

        const char* problem = nullptr;
        World       resumed;
        AiState     resumedAi[2];
        const int   saveAt = 1000 + (game * 397) % 5000;
        bool        saved  = false;

        for (int tick = 0; tick < kMaxTicks && world.winner == 0 && !problem; ++tick)
        {
            if (tick == saveAt)
            {
                SavedGame out, in;
                out.world = world; out.ai[0] = ai[0]; out.ai[1] = ai[1]; out.aiCount = 2; out.start = start;
                if (!DeserializeGame(SerializeGame(out), in, error)) problem = "save cannot be read back";
                resumed = in.world; resumedAi[0] = in.ai[0]; resumedAi[1] = in.ai[1];
                saved = true;
            }
            for (AiState& a : ai) UpdateAi(world, a);
            SimulateTick(world, FIXED_DT);
            if (tick % 20 == 0) problem = Broken(world);
        }

        const std::string final = SerializeWorld(world);
        if (!problem && world.winner == 0) problem = "no winner after 40 minutes";

        if (!problem && saved)
        {
            while (resumed.tick < world.tick)
            {
                for (AiState& a : resumedAi) UpdateAi(resumed, a);
                SimulateTick(resumed, FIXED_DT);
            }
            if (SerializeWorld(resumed) != final) problem = "resumed game differs";
        }

        if (!problem)
        {
            Replay replay;
            if (!DeserializeReplay(SerializeReplay(start, world), replay, error)) problem = "replay cannot be read";
            else
            {
                while (!ReplayFinished(replay, replay.world))
                {
                    FeedReplay(replay, replay.world);
                    SimulateTick(replay.world, FIXED_DT);
                }
                if (SerializeWorld(replay.world) != final) problem = "replay differs";
            }
        }

        const double length = world.tick * FIXED_DT / 60.0;
        minutes += length;
        longest = length > longest ? length : longest;
        ++wins[world.winner];
        if (problem)
        {
            ++failures;
            std::printf("game %d FAILED: %s (tick %llu)\n", game, problem,
                        static_cast<unsigned long long>(world.tick));
        }
        std::fflush(stdout);
    }

    std::printf("%d games: %d failed | blue %d, red %d, draw %d, unfinished %d | avg %.1f min, longest %.1f min\n",
                games, failures, wins[1], wins[2], wins[3], wins[0], games ? minutes / games : 0.0, longest);
    return failures == 0 ? 0 : 1;
}
