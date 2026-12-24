// ============================================================================
//  keys.h - 바꿀 수 있는 단축키 (~/.config/rts/settings.json의 "keys")
// ============================================================================
#pragma once

#include "raylib.h"

namespace rts
{

struct KeyBindings
{
    int panUp = KEY_W, panDown = KEY_S, panLeft = KEY_A, panRight = KEY_D; // 방향키는 항상 동작
    int attackMove = KEY_F, stop = KEY_X, hold = KEY_H;
    int buildBarracks = KEY_B, buildDepot = KEY_V, train = KEY_Q;
    int help = KEY_F1, paths = KEY_F3, quickSave = KEY_F5, quickLoad = KEY_F9;
    int speedUp = KEY_EQUAL, speedDown = KEY_MINUS;
    int spawn = KEY_F2, remove = KEY_DELETE; // 샌드박스 전용
};

// 설정 파일과 HUD에 쓰는 이름 ("F", "F5", "DELETE" ...)
const char* KeyName(int key);
int         KeyFromName(const char* name); // 모르면 0

} // namespace rts
