---
name: simulation
description: "RTStrategy 고정 틱 시뮬레이션 개발 워크플로우 — 유닛 이동/충돌 회피/대형, 새 유닛 상태·명령 추가, 유닛 생성·제거와 핸들, 경로탐색/전투/자원 같은 게임 규칙 추가에 사용. 'SimulateTick', '유닛', '이동', 'separation', '대형', 'formation', '틱', '결정론', '경로탐색', '전투' 등을 언급하면 사용할 것."
---

# Simulation 개발 가이드

## 틱 구조 (`main()`)
```
frameTime = min(GetFrameTime(), MAX_FRAME_TIME)
accumulator += frameTime
while accumulator >= FIXED_DT: SimulateTick(units, FIXED_DT); accumulator -= FIXED_DT; ++tickCount
alpha = accumulator / FIXED_DT   // 렌더 보간 비율
```
입력 처리는 틱 루프 **뒤에** 실행되므로 입력으로 바꾼 상태는 다음 틱부터 반영된다.

## 새 유닛 상태(필드) 추가 절차
0. 파일: `Unit` = `src/core/unit.h`, 로직 = `src/core/simulation.cpp`, 상수 = `src/core/config.h` (창/입력/시간 API 금지)
1. `Unit`에 필드 추가 + 기본값 초기화(멤버 초기화자)
2. `CreateInitialUnits`에서 초기값 설정이 필요하면 추가
3. `SimulateTick`에서 갱신 — `dt`만 사용
4. 렌더에서 부드럽게 보여야 하는 값이면 `previousX`/`X` 쌍으로 두고 틱 시작 시 `previousX = X` 저장
5. rendering 에이전트에 시각화 요청 (필드명·의미·보간 여부 전달)

## 새 명령 추가 절차 (예: 정지, 공격 이동)
1. `IssueXxxCommand(std::vector<Unit>&, ...)` 형태로 "상태만 기록하는" 함수 작성 — 이동은 하지 않는다
2. 필요하면 `Unit`에 명령 종류(enum class) 필드 추가, `SimulateTick`에서 분기
3. 입력 바인딩(키/마우스)은 input-camera 에이전트에 인터페이스 전달

## 유닛 생성/제거 도입 시 (핸들 패턴)
- 제거된 슬롯은 `alive=false`로 표시하고 free list에 넣어 재사용, 재사용 시 `generation++`
- 다른 유닛을 가리키는 필드는 `UnitHandle { std::uint32_t index; std::uint32_t generation; }`
- 조회 함수 `Unit* Resolve(units, handle)` — 범위 밖이거나 generation 불일치면 `nullptr`
- 모든 순회 루프에 `alive` 체크 추가 (선택/렌더 포함 — 해당 에이전트에 통지)

## 테스트 (`tests/test_simulation.cpp`)
```cpp
TEST(Feature_Behavior)
{
    std::vector<Unit> units{ MakeUnit(0.0f, 0.0f) };   // 헬퍼: MakeUnit, RunTicks, Dist, NoBodyOverlap
    ...
    RunTicks(units, 20);
    CHECK(...);  CHECK_NEAR(a, b, 1e-4);
}
```
- 새 규칙/명령마다 테스트 추가. 기존 `Determinism_SameInputsSameResult`가 계속 통과해야 한다
- 테스트가 정말 잡는지 의심되면 구현을 잠시 망가뜨려 실패를 확인(이전 틱 값 검사는 2틱 이상 돌려야 함)

## 확인 절차
1. `cmake --build build -j && ctest --test-dir build --output-on-failure` — 경고·테스트 결과 보고
2. 가능하면 `timeout 5 ./build/rts_starter`로 실행 확인 (exit 124 = 정상 실행 후 타임아웃)
3. 동작 변화(이동감, 겹침 등)는 직접 확인하지 못했으면 "사용자 확인 필요"로 명시
