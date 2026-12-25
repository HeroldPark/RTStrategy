// ============================================================================
//  settings.h - 사용자 설정과 저장 파일 위치
//
//  설정: $XDG_CONFIG_HOME/rts/settings.json (기본 ~/.config/rts/)
//  저장/리플레이: $XDG_DATA_HOME/rts/ (기본 ~/.local/share/rts/)
// ============================================================================
#pragma once

#include "input/keys.h"

#include <string>

namespace rts
{

struct Settings
{
    int         width    = 1280;
    int         height   = 720;
    float       volume   = 0.7f; // 0 ~ 1
    Language    language = Language::Korean;
    KeyBindings keys;
};

// 파일이 없으면 기본값으로 만든다. 잘못된 항목은 경고를 출력하고 기본값을 쓴다.
Settings LoadSettings();
// 설정이 바뀌었을 때(예: 언어 전환) 다시 써서 다음 실행에도 남긴다.
bool     SaveSettings(const Settings& settings);

std::string DataDir(); // 저장 파일 폴더 (끝에 '/', 없으면 만든다)
bool        ReadFile(const std::string& path, std::string& out);
// 임시 파일에 쓴 뒤 이름을 바꿔, 중간에 끊겨도 기존 파일이 남는다
bool        WriteFile(const std::string& path, const std::string& data);

} // namespace rts
