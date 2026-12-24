---
name: input-camera
description: "RTStrategy 입력·카메라 개발 워크플로우 — 선택(클릭/드래그/Shift), 우클릭 명령, 단축키·컨트롤 그룹 추가, 카메라 패닝/줌/엣지 스크롤, 좌표 변환 버그 수정에 사용. '선택', '드래그', '클릭', '우클릭', '단축키', '카메라', '줌', '패닝', '좌표' 등을 언급하면 사용할 것."
---

# Input-Camera 개발 가이드

담당 파일: `src/input/input.h/.cpp`. 화면 표시용 상태(`MoveMarker` 등)는 여기서 설정하고, 게임 상태 변경은 `core/command.h`의 `Command`를 `EnqueueCommand`로 넣는다.

## 좌표 변환 규칙
| 값 | 공간 | 변환 |
|----|------|------|
| `GetMousePosition()` | 화면(px) | `GetScreenToWorld2D(p, camera)` → 월드 |
| 클릭 패딩, 드래그 임계값 | 화면(px) | 월드 거리로 쓸 땐 `/ camera.zoom` |
| 유닛 위치 | 월드 | 선택 판정은 `RenderPositionOf(u, alpha)` 사용 |
| 드래그 박스 | 시작/현재를 화면 좌표로 저장 | 판정 시 양 모서리를 월드로 변환 후 `MakeRectFromPoints` |

## 새 조작 추가 절차
1. 키/버튼 결정 — 기존 바인딩(WASD/방향키 패닝, 좌클릭 선택, 우클릭 이동/Shift 경유지, X 정지, H 고수, Ctrl+1~9·1~9 그룹, F 공격 이동, B/V 건설, Q 생산, F1/F3, -/= 속도, 휠 줌, Esc 취소·일시정지)과 충돌 확인
2. `Update...Input` 함수에 입력 판정 추가 (`IsKeyPressed` = 한 번, `IsKeyDown` = 누르는 동안)
3. 게임 상태 변경이 필요하면 `EnqueueCommand`로 명령을 넣음 (필요한 `CommandType`이 없으면 simulation 에이전트와 합의)
4. rendering 에이전트에 `DrawHud` 조작 안내 갱신 요청 (영어 텍스트)
5. docs-writer에 README 조작법 표 갱신 내용 전달

## 카메라
- 패닝 속도는 `CAMERA_PAN_SPEED / camera.zoom` (줌 인 시 화면상 속도 일정)
- 휠 줌: 줌 전 커서 아래 월드 좌표 → zoom 변경(`ZOOM_STEP`, `CAMERA_MIN/MAX_ZOOM` 클램프) → 줌 후 같은 커서의 월드 좌표 차이만큼 `target` 보정
- `camera.offset`은 매 프레임 화면 중앙으로 갱신 (창 리사이즈 대응)

## 확인 절차
1. `cmake --build build -j`
2. 조작은 실제 실행으로만 검증 가능 — `./build/rts_starter`로 확인했는지, 사용자 확인이 필요한지 명시해 보고
