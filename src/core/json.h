// ============================================================================
//  json.h - 외부 의존성 없는 작은 JSON 해석기 (데이터/설정 파일용)
// ============================================================================
#pragma once

#include <map>
#include <string>
#include <vector>

namespace rts
{

struct JsonValue
{
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type                             type    = Type::Null;
    bool                             boolean = false;
    double                           number  = 0.0;
    std::string                      string;
    std::vector<JsonValue>           array;
    std::map<std::string, JsonValue> object;

    const JsonValue* Find(const std::string& key) const
    {
        const auto it = object.find(key);
        return it == object.end() ? nullptr : &it->second;
    }
};

// 실패하면 false와 "line N: 이유"
bool ParseJson(const std::string& text, JsonValue& out, std::string& error);

} // namespace rts
