// ============================================================================
//  keys.cpp - 키 이름 <-> raylib 키 코드
// ============================================================================
#include "input/keys.h"

#include <cstring>

namespace rts
{

namespace
{

struct Named { const char* name; int key; };

constexpr Named kKeys[] = {
    { "A", KEY_A }, { "B", KEY_B }, { "C", KEY_C }, { "D", KEY_D }, { "E", KEY_E }, { "F", KEY_F },
    { "G", KEY_G }, { "H", KEY_H }, { "I", KEY_I }, { "J", KEY_J }, { "K", KEY_K }, { "L", KEY_L },
    { "M", KEY_M }, { "N", KEY_N }, { "O", KEY_O }, { "P", KEY_P }, { "Q", KEY_Q }, { "R", KEY_R },
    { "S", KEY_S }, { "T", KEY_T }, { "U", KEY_U }, { "V", KEY_V }, { "W", KEY_W }, { "X", KEY_X },
    { "Y", KEY_Y }, { "Z", KEY_Z },
    { "F1", KEY_F1 }, { "F2", KEY_F2 }, { "F3", KEY_F3 }, { "F4", KEY_F4 }, { "F5", KEY_F5 },
    { "F6", KEY_F6 }, { "F7", KEY_F7 }, { "F8", KEY_F8 }, { "F9", KEY_F9 }, { "F10", KEY_F10 },
    { "F11", KEY_F11 }, { "F12", KEY_F12 },
    { "SPACE", KEY_SPACE }, { "TAB", KEY_TAB }, { "DELETE", KEY_DELETE }, { "INSERT", KEY_INSERT },
    { "HOME", KEY_HOME }, { "END", KEY_END }, { "=", KEY_EQUAL }, { "-", KEY_MINUS },
    { "COMMA", KEY_COMMA }, { "PERIOD", KEY_PERIOD },
};

} // namespace

const char* KeyName(int key)
{
    for (const Named& k : kKeys)
    {
        if (k.key == key) return k.name;
    }
    return "?";
}

int KeyFromName(const char* name)
{
    for (const Named& k : kKeys)
    {
        if (std::strcmp(k.name, name) == 0) return k.key;
    }
    return 0;
}

} // namespace rts
