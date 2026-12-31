// ============================================================================
//  rules.h - 게임 밸런스 값 (assets/data/rules.json에서 덮어쓴다)
//
//  시작할 때 한 번만 SetRules()로 바꾼다. 게임 도중에 바꾸면 결정론이 깨진다.
//  저장/리플레이 파일은 RulesFingerprint()를 담아, 다른 밸런스로 재생하는 것을 막는다.
// ============================================================================
#pragma once

#include "core/config.h"

#include <cstdint>
#include <string>

namespace rts
{

constexpr int UNIT_KIND_COUNT = 11;

// 종류별 능력치 (틱 = 1/20초)
struct KindStats
{
    const char* name;         // JSON의 키이기도 하다 (파일에서 바꾸지 않는다)
    int   maxHp;
    float radius;             // 유닛의 충돌/선택 반경 (건물은 0: 타일 사각형을 쓴다)
    float speed;
    int   damage;
    float range;              // 몸체 가장자리부터의 사거리
    int   cooldownTicks;
    int   cost;
    int   buildTicks;         // 생산/건설 시간
    int   supplyUsed;
    int   supplyProvided;
    int   tiles;              // 건물 한 변의 타일 수 (0 = 움직이는 유닛)
    float sight;              // 시야 반경
};

struct Rules
{
    KindStats kinds[UNIT_KIND_COUNT] = {
        // name        hp    radius       speed       dmg range   cd  cost build use give tiles sight
        { "Worker",    40,   11.0f,       150.0f,     4,  8.0f,   20, 50,  160,  1,  0,   0,    240.0f },
        { "Soldier",   80,   UNIT_RADIUS, UNIT_SPEED, 10, 60.0f,  20, 75,  200,  2,  0,   0,    280.0f },
        // 해병: 유일한 대공 지상군. 사거리가 길지만 비싸고 한 방이 약하다.
        { "Marine",    70,   UNIT_RADIUS, 150.0f,     9,  110.0f, 22, 100, 260,  2,  0,   0,    300.0f },
        // 전투기: 비싸고 무르지만 빠르고 지형을 무시한다. 사거리는 병사보다 길다.
        { "Fighter",   70,   16.0f,       230.0f,     12, 90.0f,  16, 125, 320,  3,  0,   0,    340.0f },
        // 드론: 모함이 내보내는 소형 요격기. 혼자서는 약하고, 인구는 모함이 대신 낸다(0).
        { "Drone",     26,   9.0f,        235.0f,     5,  50.0f,  12, 40,  140,  0,  0,   0,    200.0f },
        // 드론 항공모함: 스스로는 쏘지 않는다(공격 0). range는 "드론을 내보내는 거리"다.
        // radius는 rules.json 검사 상한(타일 반)에 맞춘 값이고, 화면에 그리는 선체는 그보다 크다.
        { "Carrier",   420,  18.0f,       115.0f,     0,  200.0f, 0,  400, 900,  6,  0,   0,    420.0f },
        { "Base",      2000, 0.0f,        0.0f,       0,  0.0f,   0,  0,   0,    0,  10,  3,    360.0f },
        { "Barracks",  600,  0.0f,        0.0f,       0,  0.0f,   0,  150, 500,  0,  0,   3,    280.0f },
        { "Airfield",  500,  0.0f,        0.0f,       0,  0.0f,   0,  225, 700,  0,  0,   3,    300.0f },
        { "Depot",     300,  0.0f,        0.0f,       0,  0.0f,   0,  100, 300,  0,  8,   2,    240.0f },
        { "Mine",      1,    0.0f,        0.0f,       0,  0.0f,   0,  0,   0,    0,  0,   2,    0.0f },
    };

    int startMinerals = 150;
    int startWorkers  = 5;
    int mineAmount    = 2500; // 광산 하나의 매장량
    int carryAmount   = 8;    // 일꾼이 한 번에 나르는 광물
    int gatherTicks   = 40;   // 한 번 캐는 데 걸리는 틱
    int maxSupply     = 100;

    int aiWorkers      = 11;
    int aiBarracks     = 2;
    int aiAirfields    = 1;   // 병영을 다 지은 뒤 짓는 공항 수 (0이면 AI는 공군을 안 쓴다)
    int aiCarriers     = 1;   // AI가 굴리는 드론 항공모함 수 (0이면 쓰지 않는다)
    int aiFirstWaveSec = 300; // 첫 공격 시각 (초)
    int aiWaveSize     = 10;  // 첫 공격 병력
};

const Rules& GetRules();
void         SetRules(const Rules& rules);

// text의 값으로 rules를 덮어쓴다 (적지 않은 값은 그대로).
// 모르는 키나 범위를 벗어난 값이 있으면 false와 error, rules는 바뀌지 않는다.
bool LoadRulesJson(const std::string& text, Rules& rules, std::string& error);

std::uint64_t RulesFingerprint(const Rules& rules);

} // namespace rts
