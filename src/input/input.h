// ============================================================================
//  input.h - 입력 처리(프레임 단위)와 카메라
//
//  규칙: 마우스 좌표는 월드 상태에 닿기 전에 반드시 GetScreenToWorld2D로 변환한다.
//        입력은 유닛을 직접 이동시키지 않고 명령(simulation의 Issue*Command)만 내린다.
// ============================================================================
#pragma once

#include "core/unit.h"

#include <vector>

namespace rts
{

// 왼쪽 버튼 클릭/드래그 상태 (입력 계층 전용)
struct SelectionInput
{
    bool    dragging = false;              // 왼쪽 버튼을 누르고 있는 동안 true
    Vector2 dragStartScreen{ 0.0f, 0.0f }; // 누른 순간의 화면 좌표
    Vector2 dragCurrentScreen{ 0.0f, 0.0f };
};

// 우클릭 이동 목표 지점 표시 (프레젠테이션 상태 - 프레임 시간으로 줄어든다)
struct MoveMarker
{
    Vector2 position{ 0.0f, 0.0f };
    float   timeLeft = 0.0f;               // 0보다 크면 화면에 표시
};

Camera2D CreateCamera();

// WASD/방향키 이동 + 마우스 휠 줌 (커서 아래 월드 좌표 고정)
void UpdateCameraInput(Camera2D& camera, float frameTime);

// 왼쪽 클릭(단일 선택) / 왼쪽 드래그(박스 선택), Shift = 추가/토글.
// 판정은 보간된 렌더 위치 기준이라 alpha가 필요하다.
void UpdateSelectionInput(std::vector<Unit>& units, const Camera2D& camera,
                          SelectionInput& input, float alpha);

// 우클릭: 커서 위치로 선택 유닛 이동 명령 + 도착 지점 마커 표시
void UpdateMoveCommandInput(std::vector<Unit>& units, const Camera2D& camera, MoveMarker& marker);

} // namespace rts
