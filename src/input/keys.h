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
    int buildBarracks = KEY_B, buildDepot = KEY_V, buildAirfield = KEY_N;
    int train = KEY_Q, train2 = KEY_E; // 한 건물이 두 가지를 뽑을 때 두 번째 (공항: Q 전투기 / E 항공모함)
    int help = KEY_F1, paths = KEY_F3, quickSave = KEY_F5, quickLoad = KEY_F9;
    int speedUp = KEY_EQUAL, speedDown = KEY_MINUS;
    int spawn = KEY_F2, remove = KEY_DELETE; // 샌드박스 전용
    int language = KEY_F10;                  // 한글/영어 전환
    int patrol   = KEY_P;                    // 순찰: 지점을 클릭하면 지금 위치와 왕복
    // 카메라 수평 회전 (가운데 마우스 버튼 드래그로도 된다)
    int rotateLeft = KEY_Z, rotateRight = KEY_C;
};

// 설정 파일과 HUD에 쓰는 이름 ("F", "F5", "DELETE" ...)
const char* KeyName(int key);
int         KeyFromName(const char* name); // 모르면 0

// 화면 표시 언어. 모든 Draw 함수는 결과를 const char*로 돌려주므로 캐시나 전역 상태를 갖지 않는다.
enum class Language { Korean, English };

// 한글 원문 리터럴을 받아 lang == English면 번역 표에서 찾아 돌려준다 (없으면 원문 그대로).
// lang == Korean이면 항상 원문을 그대로 돌려준다. 돌려주는 포인터는 TextFormat처럼 임시 버퍼가
// 아니라 정적 테이블을 가리키므로 호출 뒤에도 안전하게 쓸 수 있다.
const char* Tr(Language lang, const char* korean);

} // namespace rts
