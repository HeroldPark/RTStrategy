// ============================================================================
//  settings.cpp - 사용자 설정, 파일 읽기/쓰기
// ============================================================================
#include "platform/settings.h"

#include "core/json.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace rts
{

namespace
{

std::string BaseDir(const char* variable, const char* fallback)
{
    const char* xdg = std::getenv(variable);
#if defined(_WIN32)
    const char* home = std::getenv("USERPROFILE"); // Windows에는 XDG_*/HOME이 없다
#else
    const char* home = std::getenv("HOME");
#endif
    std::string dir  = (xdg != nullptr && xdg[0] == '/') ? std::string(xdg)
                                                         : std::string(home ? home : ".") + fallback;
    dir += "/rts/";
    std::error_code ignored;
    std::filesystem::create_directories(dir, ignored);
    return dir;
}

struct KeyEntry { const char* name; int KeyBindings::*member; };

constexpr KeyEntry kEntries[] = {
    { "pan_up", &KeyBindings::panUp },       { "pan_down", &KeyBindings::panDown },
    { "pan_left", &KeyBindings::panLeft },   { "pan_right", &KeyBindings::panRight },
    { "attack_move", &KeyBindings::attackMove }, { "stop", &KeyBindings::stop },
    { "hold", &KeyBindings::hold },          { "build_barracks", &KeyBindings::buildBarracks },
    { "build_depot", &KeyBindings::buildDepot }, { "build_airfield", &KeyBindings::buildAirfield },
    { "train", &KeyBindings::train },       { "train2", &KeyBindings::train2 },
    { "help", &KeyBindings::help },          { "paths", &KeyBindings::paths },
    { "quick_save", &KeyBindings::quickSave }, { "quick_load", &KeyBindings::quickLoad },
    { "speed_up", &KeyBindings::speedUp },   { "speed_down", &KeyBindings::speedDown },
    { "spawn", &KeyBindings::spawn },        { "remove", &KeyBindings::remove },
    { "language", &KeyBindings::language },
    { "patrol", &KeyBindings::patrol },
    { "rotate_left", &KeyBindings::rotateLeft }, { "rotate_right", &KeyBindings::rotateRight },
};

const char* LanguageName(Language language) { return language == Language::English ? "en" : "ko"; }

Language LanguageFromName(const std::string& name) { return name == "en" ? Language::English : Language::Korean; }

std::string ToJson(const Settings& s)
{
    std::ostringstream out;
    out << "{\n  \"width\": " << s.width << ",\n  \"height\": " << s.height << ",\n  \"volume\": " << s.volume
        << ",\n  \"language\": \"" << LanguageName(s.language) << "\",\n  \"keys\": {\n";
    const int count = static_cast<int>(sizeof(kEntries) / sizeof(kEntries[0]));
    for (int i = 0; i < count; ++i)
    {
        out << "    \"" << kEntries[i].name << "\": \"" << KeyName(s.keys.*(kEntries[i].member)) << "\""
            << (i + 1 < count ? "," : "") << "\n";
    }
    out << "  }\n}\n";
    return out.str();
}

void Warn(const std::string& why)
{
    std::fprintf(stderr, "[rts_starter] settings.json: %s\n", why.c_str());
}

void ReadNumber(const JsonValue& root, const char* key, double min, double max, double& value)
{
    const JsonValue* v = root.Find(key);
    if (v == nullptr) return;
    if (v->type == JsonValue::Type::Number && v->number >= min && v->number <= max) value = v->number;
    else Warn(std::string(key) + " out of range");
}

std::string SettingsPath() { return BaseDir("XDG_CONFIG_HOME", "/.config") + "settings.json"; }

} // namespace

std::string DataDir() { return BaseDir("XDG_DATA_HOME", "/.local/share"); }

bool ReadFile(const std::string& path, std::string& out)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::ostringstream content;
    content << file.rdbuf();
    out = content.str();
    return true;
}

bool WriteFile(const std::string& path, const std::string& data)
{
    const std::string temp = path + ".tmp";
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        file.write(data.data(), static_cast<std::streamsize>(data.size()));
        if (!file.flush()) return false;
    }
    std::error_code error;
    std::filesystem::rename(temp, path, error);
    return !error;
}

bool SaveSettings(const Settings& settings) { return WriteFile(SettingsPath(), ToJson(settings)); }

Settings LoadSettings()
{
    Settings          settings;
    const std::string path = SettingsPath();

    std::string text;
    if (!ReadFile(path, text))
    {
        WriteFile(path, ToJson(settings));
        return settings;
    }

    JsonValue   root;
    std::string error;
    if (!ParseJson(text, root, error) || root.type != JsonValue::Type::Object)
    {
        Warn(error.empty() ? "not an object" : error);
        return settings;
    }

    double width = settings.width, height = settings.height, volume = settings.volume;
    ReadNumber(root, "width", 1024, 7680, width);
    ReadNumber(root, "height", 600, 4320, height);
    ReadNumber(root, "volume", 0.0, 1.0, volume);
    settings.width  = static_cast<int>(width);
    settings.height = static_cast<int>(height);
    settings.volume = static_cast<float>(volume);

    if (const JsonValue* language = root.Find("language"); language != nullptr)
    {
        if (language->type == JsonValue::Type::String) settings.language = LanguageFromName(language->string);
        else Warn("language must be a string");
    }

    if (const JsonValue* keys = root.Find("keys"))
    {
        KeyBindings bound;
        for (const auto& item : keys->object)
        {
            bool found = false;
            for (const KeyEntry& entry : kEntries)
            {
                if (item.first != entry.name) continue;
                found         = true;
                const int key = KeyFromName(item.second.string.c_str());
                if (key != 0) bound.*(entry.member) = key;
                else Warn("unknown key name '" + item.second.string + "' for " + item.first);
            }
            if (!found) Warn("unknown action '" + item.first + "'");
        }
        // 한 키에 두 동작이 겹치면 전부 기본값
        for (const KeyEntry& a : kEntries)
        {
            for (const KeyEntry& b : kEntries)
            {
                if (&a != &b && bound.*(a.member) == bound.*(b.member))
                {
                    Warn(std::string(a.name) + " and " + b.name + " use the same key - using default keys");
                    return settings;
                }
            }
        }
        settings.keys = bound;
    }
    return settings;
}

} // namespace rts
