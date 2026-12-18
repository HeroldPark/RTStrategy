// ============================================================================
//  math_util.h - 작은 수학 헬퍼 (raymath.h를 쓰지 않아도 되도록 직접 정의)
// ============================================================================
#pragma once

#include "raylib.h"

#include <cmath>

namespace rts
{

inline Vector2 Vec2Sub(Vector2 a, Vector2 b)
{
    return Vector2{ a.x - b.x, a.y - b.y };
}

inline float LengthSq(Vector2 v)
{
    return v.x * v.x + v.y * v.y;
}

inline Vector2 LerpVec2(Vector2 a, Vector2 b, float t)
{
    return Vector2{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
}

inline float ClampF(float value, float minValue, float maxValue)
{
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

// 두 점을 꼭짓점으로 하는 사각형(항상 양수 width/height)을 만든다.
// 화면 좌표(드래그 박스)와 월드 좌표(선택 판정) 양쪽에 그대로 쓸 수 있다.
inline Rectangle MakeRectFromPoints(Vector2 a, Vector2 b)
{
    const float x = std::fmin(a.x, b.x);
    const float y = std::fmin(a.y, b.y);
    return Rectangle{ x, y, std::fabs(b.x - a.x), std::fabs(b.y - a.y) };
}

} // namespace rts
