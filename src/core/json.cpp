// ============================================================================
//  json.cpp - 작은 JSON 해석기 (재귀 하강)
// ============================================================================
#include "core/json.h"

#include <cstdlib>

namespace rts
{

namespace
{

constexpr int kMaxDepth = 32;

struct Parser
{
    const std::string& text;
    std::size_t        at = 0;
    std::string        error;

    bool Fail(const char* why)
    {
        int line = 1;
        for (std::size_t i = 0; i < at && i < text.size(); ++i) line += text[i] == '\n' ? 1 : 0;
        error = "line " + std::to_string(line) + ": " + why;
        return false;
    }
    void Space()
    {
        while (at < text.size() && (text[at] == ' ' || text[at] == '\n' || text[at] == '\r' || text[at] == '\t')) ++at;
    }
    bool Eat(char c)
    {
        Space();
        if (at >= text.size() || text[at] != c) return false;
        ++at;
        return true;
    }
    bool String(std::string& out)
    {
        if (!Eat('"')) return Fail("expected string");
        while (at < text.size() && text[at] != '"')
        {
            char c = text[at++];
            if (c == '\\')
            {
                if (at >= text.size()) break;
                c = text[at++];
                if (c == 'n') c = '\n';
                else if (c == 't') c = '\t';
                else if (c != '"' && c != '\\' && c != '/') return Fail("unsupported escape");
            }
            out += c;
        }
        if (at >= text.size()) return Fail("unterminated string");
        ++at;
        return true;
    }
    bool Value(JsonValue& out, int depth)
    {
        if (depth > kMaxDepth) return Fail("nested too deep");
        Space();
        if (at >= text.size()) return Fail("unexpected end");

        const char c = text[at];
        if (c == '{')
        {
            ++at;
            out.type = JsonValue::Type::Object;
            if (Eat('}')) return true;
            do
            {
                std::string key;
                if (!String(key)) return false;
                if (!Eat(':')) return Fail("expected ':'");
                if (out.object.count(key)) return Fail("duplicate key");
                if (!Value(out.object[key], depth + 1)) return false;
            } while (Eat(','));
            return Eat('}') || Fail("expected '}'");
        }
        if (c == '[')
        {
            ++at;
            out.type = JsonValue::Type::Array;
            if (Eat(']')) return true;
            do
            {
                out.array.emplace_back();
                if (!Value(out.array.back(), depth + 1)) return false;
            } while (Eat(','));
            return Eat(']') || Fail("expected ']'");
        }
        if (c == '"')
        {
            out.type = JsonValue::Type::String;
            return String(out.string);
        }
        for (const char* word : { "true", "false", "null" })
        {
            const std::string w = word;
            if (text.compare(at, w.size(), w) != 0) continue;
            at += w.size();
            out.type    = w == "null" ? JsonValue::Type::Null : JsonValue::Type::Bool;
            out.boolean = w == "true";
            return true;
        }
        const char* begin = text.c_str() + at;
        char*       end   = nullptr;
        out.number        = std::strtod(begin, &end);
        if (end == begin) return Fail("unexpected character");
        out.type = JsonValue::Type::Number;
        at += static_cast<std::size_t>(end - begin);
        return true;
    }
};

} // namespace

bool ParseJson(const std::string& text, JsonValue& out, std::string& error)
{
    Parser parser{ text, 0, {} };
    out = JsonValue{};
    bool ok = parser.Value(out, 0);
    if (ok)
    {
        parser.Space();
        if (parser.at != text.size()) ok = parser.Fail("trailing characters");
    }
    error = parser.error;
    return ok;
}

} // namespace rts
