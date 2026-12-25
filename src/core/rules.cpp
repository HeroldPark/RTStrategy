// ============================================================================
//  rules.cpp - 밸런스 값 읽기와 검증
// ============================================================================
#include "core/rules.h"

#include "core/json.h"

#include <cmath>
#include <cstring>

namespace rts
{

namespace
{

Rules g_rules;

struct IntField   { const char* key; int   KindStats::*member; int   min, max; };
struct FloatField { const char* key; float KindStats::*member; float min, max; };
struct RuleField  { const char* key; int   Rules::*member;     int   min, max; };

constexpr IntField kIntFields[] = {
    { "hp", &KindStats::maxHp, 1, 100000 },        { "damage", &KindStats::damage, 0, 100000 },
    { "cooldown", &KindStats::cooldownTicks, 0, 10000 }, { "cost", &KindStats::cost, 0, 100000 },
    { "build_ticks", &KindStats::buildTicks, 1, 100000 }, { "supply_used", &KindStats::supplyUsed, 0, 100 },
    { "supply_provided", &KindStats::supplyProvided, 0, 1000 },
};
// 반경은 타일 반보다 작아야 경로탐색이 성립한다. 속도는 UNIT_MAX_SPEED까지.
constexpr FloatField kFloatFields[] = {
    { "radius", &KindStats::radius, 4.0f, TILE_SIZE * 0.45f }, { "speed", &KindStats::speed, 10.0f, UNIT_MAX_SPEED },
    { "range", &KindStats::range, 0.0f, 200.0f },              { "sight", &KindStats::sight, 40.0f, 800.0f },
};
constexpr RuleField kRuleFields[] = {
    { "start_minerals", &Rules::startMinerals, 0, 1000000 }, { "start_workers", &Rules::startWorkers, 0, 20 },
    { "mine_amount", &Rules::mineAmount, 1, 1000000 },       { "carry_amount", &Rules::carryAmount, 1, 1000 },
    { "gather_ticks", &Rules::gatherTicks, 1, 10000 },       { "max_supply", &Rules::maxSupply, 1, 1000 },
    { "ai_workers", &Rules::aiWorkers, 1, 100 },             { "ai_barracks", &Rules::aiBarracks, 0, 10 },
    { "ai_airfields", &Rules::aiAirfields, 0, 10 }, { "ai_carriers", &Rules::aiCarriers, 0, 10 },
    { "ai_first_wave_sec", &Rules::aiFirstWaveSec, 0, 3600 }, { "ai_wave_size", &Rules::aiWaveSize, 1, 200 },
};

bool Integer(const JsonValue& v, int min, int max, int& out)
{
    if (v.type != JsonValue::Type::Number || v.number != std::floor(v.number) || v.number < min || v.number > max)
        return false;
    out = static_cast<int>(v.number);
    return true;
}

bool ApplyKind(const std::string& name, const JsonValue& values, KindStats& stats, std::string& error)
{
    const bool mobile = stats.tiles == 0;
    for (const auto& entry : values.object)
    {
        bool known = false;
        bool ok    = false;
        for (const IntField& f : kIntFields)
        {
            if (entry.first != f.key) continue;
            known = true;
            ok    = Integer(entry.second, f.min, f.max, stats.*(f.member));
        }
        for (const FloatField& f : kFloatFields)
        {
            if (entry.first != f.key) continue;
            // 건물의 반경/속도/사거리는 타일 크기로 정해진다
            if (!mobile && entry.first != "sight") break;
            known = true;
            ok    = entry.second.type == JsonValue::Type::Number && entry.second.number >= f.min &&
                    entry.second.number <= f.max;
            if (ok) stats.*(f.member) = static_cast<float>(entry.second.number);
        }
        if (!known) { error = name + ": unknown key '" + entry.first + "'"; return false; }
        if (!ok) { error = name + "." + entry.first + ": value out of range"; return false; }
    }
    return true;
}

} // namespace

const Rules& GetRules() { return g_rules; }
void         SetRules(const Rules& rules) { g_rules = rules; }

bool LoadRulesJson(const std::string& text, Rules& rules, std::string& error)
{
    JsonValue root;
    if (!ParseJson(text, root, error)) return false;
    if (root.type != JsonValue::Type::Object) { error = "top level must be an object"; return false; }

    Rules next = rules;
    for (const auto& entry : root.object)
    {
        if (entry.first == "units")
        {
            for (const auto& unit : entry.second.object)
            {
                KindStats* stats = nullptr;
                for (KindStats& k : next.kinds)
                {
                    if (unit.first == k.name) stats = &k;
                }
                if (stats == nullptr) { error = "unknown unit '" + unit.first + "'"; return false; }
                if (!ApplyKind(unit.first, unit.second, *stats, error)) return false;
            }
            continue;
        }

        bool known = false;
        for (const RuleField& f : kRuleFields)
        {
            if (entry.first != f.key) continue;
            known = true;
            if (!Integer(entry.second, f.min, f.max, next.*(f.member)))
            {
                error = entry.first + ": value out of range";
                return false;
            }
        }
        if (!known) { error = "unknown key '" + entry.first + "'"; return false; }
    }
    rules = next;
    return true;
}

std::uint64_t RulesFingerprint(const Rules& rules)
{
    std::uint64_t hash = 1469598103934665603ull; // FNV-1a
    auto mix = [&hash](const void* data, std::size_t size) {
        const unsigned char* p = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < size; ++i) hash = (hash ^ p[i]) * 1099511628211ull;
    };
    for (const KindStats& k : rules.kinds)
    {
        for (const IntField& f : kIntFields) mix(&(k.*(f.member)), sizeof(int));
        for (const FloatField& f : kFloatFields) mix(&(k.*(f.member)), sizeof(float));
    }
    for (const RuleField& f : kRuleFields) mix(&(rules.*(f.member)), sizeof(int));
    return hash;
}

} // namespace rts
