// ============================================================================
//  save.cpp - 직렬화. 같은 Visit 함수를 쓰기와 읽기에 함께 쓴다.
//  구조체에 필드를 추가하면 여기에도 추가하고 kVersion을 올린다.
// ============================================================================
#include "core/save.h"

#include "core/visibility.h"

#include <cmath>
#include <cstring>
#include <type_traits>

namespace rts
{

namespace
{

constexpr std::uint32_t kVersion     = 5; // v5: 드론 항공모함 — Unit에 carrier/drones 추가, UnitKind 값이 또 밀렸다
constexpr std::uint32_t kWorldMagic  = 0x57535452; // "RTSW"
constexpr std::uint32_t kGameMagic   = 0x47535452; // "RTSG"
constexpr std::uint32_t kReplayMagic = 0x52535452; // "RTSR"
constexpr int           kMaxMapSide  = 512;

struct Writer
{
    static constexpr bool kReading = false;
    std::string out;
    bool        ok = true;
    void Raw(void* p, std::size_t n) { out.append(static_cast<const char*>(p), n); }
};

struct Reader
{
    static constexpr bool kReading = true;
    const std::string&    in;
    std::size_t           at = 0;
    bool                  ok = true;
    void Raw(void* p, std::size_t n)
    {
        if (!ok || n > in.size() - at) { ok = false; std::memset(p, 0, n); return; }
        std::memcpy(p, in.data() + at, n);
        at += n;
    }
};

template <class A, class T>
std::enable_if_t<std::is_arithmetic<T>::value || std::is_enum<T>::value> Visit(A& a, T& v) { a.Raw(&v, sizeof v); }

template <class A> void Visit(A& a, bool& v)
{
    std::uint8_t byte = v ? 1 : 0;
    a.Raw(&byte, 1);
    if (byte > 1) a.ok = false;
    v = byte == 1;
}
template <class A> void Visit(A& a, Vector2& v)
{
    Visit(a, v.x);
    Visit(a, v.y);
    if (!std::isfinite(v.x) || !std::isfinite(v.y)) a.ok = false;
}
template <class A> void Visit(A& a, Vector3& v)
{
    Visit(a, v.x);
    Visit(a, v.y);
    Visit(a, v.z);
    if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) a.ok = false;
}
template <class A> void Visit(A& a, UnitHandle& h) { Visit(a, h.index); Visit(a, h.generation); }

template <class A, class T> void Visit(A& a, std::vector<T>& v)
{
    std::uint32_t size = static_cast<std::uint32_t>(v.size());
    Visit(a, size);
    if constexpr (A::kReading)
    {
        // 원소는 1바이트 이상이므로 남은 크기보다 큰 길이는 손상된 것이다
        if (!a.ok || size > a.in.size() - a.at) { a.ok = false; return; }
        v.assign(size, T{});
    }
    for (T& item : v) Visit(a, item);
}

template <class A> void Visit(A& a, std::string& s)
{
    std::uint32_t size = static_cast<std::uint32_t>(s.size());
    Visit(a, size);
    if constexpr (A::kReading)
    {
        if (!a.ok || size > a.in.size() - a.at) { a.ok = false; return; }
        s.resize(size);
    }
    if (size > 0) a.Raw(&s[0], size);
}

template <class A> void Visit(A& a, Unit& u)
{
    Visit(a, u.id);       Visit(a, u.generation);  Visit(a, u.alive);
    Visit(a, u.kind);     Visit(a, u.team);        Visit(a, u.hp);        Visit(a, u.radius);
    Visit(a, u.position); Visit(a, u.previousPosition);
    Visit(a, u.order);    Visit(a, u.target);      Visit(a, u.waypoints);
    Visit(a, u.targetUnit); Visit(a, u.engage);
    Visit(a, u.patrolA);  Visit(a, u.patrolB);     Visit(a, u.patrolForward);
    Visit(a, u.navGoal);  Visit(a, u.path);        Visit(a, u.needsPath); Visit(a, u.stuckTicks);
    Visit(a, u.cooldown); Visit(a, u.attackTick);  Visit(a, u.hitTick);   Visit(a, u.attackPoint);
    Visit(a, u.carrying); Visit(a, u.workTicks);   Visit(a, u.resources);
    Visit(a, u.carrier);  Visit(a, u.drones);
    Visit(a, u.tileX);    Visit(a, u.tileY);       Visit(a, u.complete);  Visit(a, u.progress);
    Visit(a, u.queue);    Visit(a, u.rally);       Visit(a, u.hasRally);
}

template <class A> void Visit(A& a, Command& c)
{
    Visit(a, c.type);     Visit(a, c.team);   Visit(a, c.units);  Visit(a, c.target);
    Visit(a, c.position); Visit(a, c.kind);   Visit(a, c.queued); Visit(a, c.count);  Visit(a, c.tick);
}

template <class A> void Visit(A& a, TileMap& m)
{
    Visit(a, m.width); Visit(a, m.height); Visit(a, m.origin);
    Visit(a, m.walls); Visit(a, m.occupied); Visit(a, m.levels); Visit(a, m.version);
}

template <class A> void Visit(A& a, World& w)
{
    Visit(a, w.map);    Visit(a, w.units);  Visit(a, w.freeSlots); Visit(a, w.pending); Visit(a, w.history);
    Visit(a, w.tick);   Visit(a, w.nextId);
    for (int& m : w.minerals) Visit(a, m);
    Visit(a, w.matchActive); Visit(a, w.winner); Visit(a, w.pathCursor); Visit(a, w.fog);
    for (auto& v : w.visible) Visit(a, v);
    for (auto& v : w.explored) Visit(a, v);
}

template <class A> void Visit(A& a, AiState& ai) { Visit(a, ai.team); Visit(a, ai.rng); Visit(a, ai.waveSize); }

bool ValidKind(UnitKind k) { return static_cast<int>(k) < UNIT_KIND_COUNT; }

bool ValidCommand(const Command& c)
{
    return c.type <= CommandType::Remove && ValidKind(c.kind) && c.team <= TEAM_ENEMY && c.count >= 0 &&
           c.count <= 10000;
}

// 읽은 값이 배열 범위를 벗어나게 만들지 않는지 확인
bool Valid(const World& w)
{
    const TileMap& m = w.map;
    if (m.width < 0 || m.height < 0 || m.width > kMaxMapSide || m.height > kMaxMapSide) return false;
    const std::size_t cells = static_cast<std::size_t>(m.width) * m.height;
    if (m.walls.size() != cells || m.occupied.size() != cells) return false;
    for (int i = 0; i < 2; ++i)
    {
        if (!w.visible[i].empty() && w.visible[i].size() != cells) return false;
        if (!w.explored[i].empty() && w.explored[i].size() != cells) return false;
    }

    std::size_t dead = 0;
    for (const Unit& u : w.units)
    {
        if (!ValidKind(u.kind) || u.order > UnitOrder::Patrol || u.team > TEAM_ENEMY) return false;
        for (UnitKind k : u.queue)
            if (!ValidKind(k)) return false;
        if (!u.alive) { ++dead; continue; }
        if (IsStructure(u.kind) && m.Enabled() && (!m.InBounds(u.tileX, u.tileY) ||
            !m.InBounds(u.tileX + StatsOf(u.kind).tiles - 1, u.tileY + StatsOf(u.kind).tiles - 1)))
            return false;
    }

    if (w.freeSlots.size() != dead) return false;
    std::vector<char> seen(w.units.size(), 0);
    for (std::uint32_t slot : w.freeSlots)
    {
        if (slot >= w.units.size() || w.units[slot].alive || seen[slot]) return false;
        seen[slot] = 1;
    }
    for (const Command& c : w.pending)
        if (!ValidCommand(c)) return false;
    for (const Command& c : w.history)
        if (!ValidCommand(c)) return false;
    return w.winner >= 0 && w.winner <= 3;
}

bool Header(Reader& r, std::uint32_t magic, std::string& error)
{
    std::uint32_t foundMagic = 0, version = 0;
    std::uint64_t rules = 0;
    Visit(r, foundMagic);
    Visit(r, version);
    Visit(r, rules);
    if (!r.ok || foundMagic != magic) error = "not a valid file";
    else if (version != kVersion) error = "made by a different version";
    else if (rules != RulesFingerprint(GetRules())) error = "made with different game rules";
    else return true;
    return false;
}

Writer Begin(std::uint32_t magic)
{
    Writer        w;
    std::uint32_t version = kVersion;
    std::uint64_t rules   = RulesFingerprint(GetRules());
    Visit(w, magic);
    Visit(w, version);
    Visit(w, rules);
    return w;
}

} // namespace

std::string SerializeWorld(const World& world)
{
    Writer w = Begin(kWorldMagic);
    Visit(w, const_cast<World&>(world)); // Writer는 값을 바꾸지 않는다
    return std::move(w.out);
}

bool DeserializeWorld(const std::string& data, World& world, std::string& error)
{
    Reader r{ data };
    if (!Header(r, kWorldMagic, error)) return false;
    World loaded;
    Visit(r, loaded);
    if (!r.ok || r.at != data.size() || !Valid(loaded)) { error = "file is damaged"; return false; }
    world = std::move(loaded);
    return true;
}

std::string SerializeGame(const SavedGame& game)
{
    Writer     w = Begin(kGameMagic);
    SavedGame& g = const_cast<SavedGame&>(game);
    Visit(w, g.world);
    for (AiState& ai : g.ai) Visit(w, ai);
    Visit(w, g.aiCount);
    Visit(w, g.mode);
    Visit(w, g.start);
    return std::move(w.out);
}

bool DeserializeGame(const std::string& data, SavedGame& game, std::string& error)
{
    Reader r{ data };
    if (!Header(r, kGameMagic, error)) return false;
    SavedGame g;
    Visit(r, g.world);
    for (AiState& ai : g.ai) Visit(r, ai);
    Visit(r, g.aiCount);
    Visit(r, g.mode);
    Visit(r, g.start);
    const bool aiOk = g.aiCount >= 0 && g.aiCount <= 2 && g.ai[0].team >= 1 && g.ai[0].team <= 2 &&
                      g.ai[1].team >= 1 && g.ai[1].team <= 2;
    if (!r.ok || r.at != data.size() || !aiOk || !Valid(g.world)) { error = "file is damaged"; return false; }
    game = std::move(g);
    return true;
}

std::string SerializeReplay(const std::string& start, const World& finished)
{
    Writer        w       = Begin(kReplayMagic);
    std::string   first   = start;
    std::uint64_t endTick = finished.tick;
    Visit(w, first);
    Visit(w, const_cast<std::vector<Command>&>(finished.history));
    Visit(w, endTick);
    return std::move(w.out);
}

bool DeserializeReplay(const std::string& data, Replay& replay, std::string& error)
{
    Reader r{ data };
    if (!Header(r, kReplayMagic, error)) return false;
    Replay      loaded;
    std::string start;
    Visit(r, start);
    Visit(r, loaded.commands);
    Visit(r, loaded.endTick);
    bool ok = r.ok && r.at == data.size();
    for (const Command& c : loaded.commands) ok = ok && ValidCommand(c);
    if (!ok || !DeserializeWorld(start, loaded.world, error)) { error = "file is damaged"; return false; }
    // 시작 상태에 남아 있던 명령은 적용 시 history에도 기록됐으므로 비운다
    loaded.world.pending.clear();
    loaded.world.history.clear();
    replay = std::move(loaded);
    return true;
}

void FeedReplay(Replay& replay, World& world)
{
    while (replay.cursor < replay.commands.size() && replay.commands[replay.cursor].tick <= world.tick)
    {
        EnqueueCommand(world, replay.commands[replay.cursor++]);
    }
}

} // namespace rts
