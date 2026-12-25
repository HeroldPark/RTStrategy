// ============================================================================
//  math_util.h - 작은 수학 헬퍼 (raymath.h를 쓰지 않아도 되도록 직접 정의)
//
//  [좌표 규약] 시뮬레이션의 월드 좌표는 Vector3{x, y, z}이고
//    x, y = 지상 평면 (2D 시절과 의미가 완전히 같다. 타일맵 인덱싱·A*·대형이 이 평면에서 돈다)
//    z    = 높이 (위가 +z)
//  raylib의 3D API는 y-up이므로, 렌더 계층에서만 {x, z, y}로 바꿔 넘긴다(render.cpp의 ToRay).
//  core/는 절대 raylib의 y-up 규약을 쓰지 않는다 — 섞이면 조용히 틀린다.
// ============================================================================
#pragma once

#include "raylib.h"

#include <cmath>

namespace rts
{

// --- 평면(2D) ---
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

// --- 공간(3D) ---
inline Vector3 Vec3Sub(Vector3 a, Vector3 b)
{
    return Vector3{ a.x - b.x, a.y - b.y, a.z - b.z };
}

inline Vector3 Vec3Add(Vector3 a, Vector3 b)
{
    return Vector3{ a.x + b.x, a.y + b.y, a.z + b.z };
}

inline Vector3 Vec3Scale(Vector3 v, float s)
{
    return Vector3{ v.x * s, v.y * s, v.z * s };
}

inline float LengthSq(Vector3 v)
{
    return v.x * v.x + v.y * v.y + v.z * v.z;
}

inline Vector3 LerpVec3(Vector3 a, Vector3 b, float t)
{
    return Vector3{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}

// 지상 평면만 꺼낸다. 이동/경로/충돌처럼 높이를 무시해야 하는 계산에 쓴다.
inline Vector2 XY(Vector3 v) { return Vector2{ v.x, v.y }; }

// 평면 좌표에 높이를 붙여 월드 좌표로
inline Vector3 XYZ(Vector2 ground, float z) { return Vector3{ ground.x, ground.y, z }; }

// 높이를 뺀 평면 거리의 제곱. 유닛은 서로 위로 쌓이지 않으므로 이동·분리는 이 값을 쓴다.
inline float GroundDistSq(Vector3 a, Vector3 b) { return LengthSq(Vec2Sub(XY(a), XY(b))); }

// 시뮬레이션 좌표(z-up) -> raylib 3D 좌표(y-up). 렌더/카메라 경계에서만 쓴다.
// 이 함수를 거치지 않고 raylib 3D API에 좌표를 넘기면 축이 뒤섞인다.
inline Vector3 ToRay(Vector3 v) { return Vector3{ v.x, v.z, v.y }; }

// raylib 3D 좌표(y-up) -> 시뮬레이션 좌표(z-up)
inline Vector3 FromRay(Vector3 v) { return Vector3{ v.x, v.z, v.y }; }

inline float ClampF(float value, float minValue, float maxValue)
{
    if (value < minValue) return minValue;
    if (value > maxValue) return maxValue;
    return value;
}

// 두 점을 꼭짓점으로 하는 사각형(항상 양수 width/height)을 만든다.
// 화면 좌표(드래그 박스)와 지상 평면 좌표(선택 판정) 양쪽에 그대로 쓸 수 있다.
inline Rectangle MakeRectFromPoints(Vector2 a, Vector2 b)
{
    const float x = std::fmin(a.x, b.x);
    const float y = std::fmin(a.y, b.y);
    return Rectangle{ x, y, std::fabs(b.x - a.x), std::fabs(b.y - a.y) };
}

} // namespace rts
