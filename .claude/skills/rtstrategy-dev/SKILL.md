---
name: rtstrategy-dev
description: "RTStrategy 프로젝트(C++17 + raylib 5.5 RTS 엔진: 고정 틱 시뮬레이션, 입력/카메라, 렌더링/HUD, CMake/WSL 빌드, 문서)에서 어떤 전문 에이전트를 호출할지 라우팅하는 오케스트레이터. 코드 변경, 버그 수정, 기능 추가, 빌드 문제, 문서화 등 이 저장소의 실질적 개발 작업 요청 시 사용. 재실행/부분 수정/이어서 작업/여러 영역에 걸친 변경 요청에도 사용."
---

# RTStrategy-Dev Orchestrator — 전문가 풀 라우터

RTStrategy 저장소의 작업 요청을 분석해 적합한 전문 에이전트(들)에게 라우팅한다. 아키텍처 패턴: **전문가 풀(Expert Pool)**. 실행 모드: **하이브리드**(단일 도메인 = 서브 에이전트, 교차 도메인 = 계약 합의 후 병렬/순차 실행).

## 에이전트 구성

| 에이전트 | 스킬 | 담당 |
|---------|------|------|
| `simulation` | simulation | `SimulateTick`, `Unit`, 이동/separation/대형, 명령 적용, 핸들, 게임 규칙 |
| `input-camera` | input-camera | 선택/드래그/Shift, 우클릭·단축키 입력, `Camera2D` 패닝/줌, 좌표 변환 |
| `rendering` | rendering | Draw 함수, 보간, HUD, 폰트/텍스처, 시각 효과 |
| `build-ops` | build-ops | `CMakeLists.txt`, raylib FetchContent, 파일 분리, 에셋, WSL2/WSLg 환경 |
| `docs-writer` | docs-writer | `README.md` 본문 동기화·날짜별 개발 로그, `docs/` 설계 문서 |

각 에이전트는 `.claude/agents/{name}.md`로 정의되어 있고 동일 이름의 스킬을 참조한다.

## 워크플로우

### Phase 1: 요청 분류

판단 기준은 "어느 함수/파일을 건드려야 하는가"다:

| 요청 성격 | 도메인 |
|----------|--------|
| 유닛이 어떻게 움직이고/싸우고/상호작용하는가, 틱 로직, 튜닝 값 | simulation |
| 어떤 키/마우스로 무엇을 하는가, 카메라, 클릭 판정 | input-camera |
| 화면에 어떻게 보이는가, HUD, 색, 폰트 | rendering |
| 빌드가 안 된다, 파일 구조, 의존성, 창이 안 뜬다 | build-ops |
| 문서, 변경 이력, README | docs-writer |

**전형적인 교차 도메인 예:**
- "정지(S) 명령 추가" → input-camera(키) + simulation(명령 적용) + rendering(HUD 안내) + docs-writer(조작법 표)
- "유닛 체력/전투 추가" → simulation + rendering(체력바) (+ input-camera: 공격 명령)
- "새 모듈/라이브러리 추가" → build-ops 주도 (다른 도메인은 경계 검토만)
- "유닛 수 500개로 늘려도 버티게" → simulation(공간 분할) + rendering(그리기 비용)

단일 도메인이면 Phase 2, 2개 이상이면 Phase 3. 애매하면 `src/`를 `Grep`으로 훑어 실제 영향 범위를 확인한 뒤 분류한다.

**아주 작은 변경**(상수 하나 수정, 오타, 한두 줄 버그)은 에이전트를 띄우지 않고 직접 처리해도 된다 — 에이전트는 컨텍스트를 새로 파악하는 비용이 든다. 단, 해당 도메인 스킬의 원칙(예: 시뮬레이션에서 `GetFrameTime()` 금지, README 표 동기화)은 그대로 지킨다.

### Phase 2: 단일 도메인 — 서브 에이전트 모드

```
Agent({
  subagent_type: "{도메인}",
  description: "{짧은 설명}",
  prompt: "{사용자 요청 원문 + 관련 배경. 새 인스턴스이므로 파일 경로, 이미 알아낸 사실,
            제약 조건, 완료 기준(빌드 통과/경고 없음/실행 확인)을 모두 포함한다.}"
})
```
- 결과를 받아 사용자에게 요약 보고
- 반환 메시지만 믿지 말고 `git diff`와 `cmake --build build -j`로 직접 검증

### Phase 3: 교차 도메인

파일이 도메인별로 나뉘어 있다: simulation → `src/core/simulation.*`·`tests/`, input-camera → `src/input/input.*`, rendering → `src/render/render.*`, build-ops → `CMakeLists.txt`·`src/platform/platform.*`·`scripts/`·`.vscode/`, docs-writer → `README.md`·`docs/`. 공유 파일은 `src/core/unit.h`·`src/core/config.h`·`src/main.cpp`(호출 순서). 따라서:

1. **계약 먼저 정한다**: 공유되는 이름/시그니처(새 `Unit` 필드, `Issue...Command` 함수 시그니처, enum 값, 상수명)를 리더(오케스트레이터)가 먼저 확정해 모든 에이전트 프롬프트에 동일하게 넣는다.
2. **실행 순서**: 공유 파일(`core/unit.h`, `core/config.h`, `main.cpp`)을 바꾸는 쪽(보통 simulation)을 **먼저** 실행해 계약을 코드로 확정한다. 그 뒤 담당 파일이 겹치지 않는 에이전트들은 병렬로 실행할 수 있다. 확신이 없으면 순차: — `simulation`(상태/명령) → `input-camera`(바인딩) → `rendering`(시각화/HUD) → `docs-writer`(문서). `build-ops`가 파일 구조를 바꾸는 작업이면 가장 먼저.
3. **병렬은 파일이 겹치지 않을 때만**: 예) input-camera(`src/input/`) + rendering(`src/render/`) + docs-writer(`README.md`). 같은 파일을 병렬로 고쳐야 하면 `isolation: "worktree"`를 쓰고 리더가 병합한다.
4. 각 단계가 끝나면 리더가 `cmake --build build -j && ctest --test-dir build --output-on-failure`로 확인 후 다음 에이전트에 "앞 단계에서 실제로 바뀐 내용"(diff 요약)을 전달한다.
5. 마지막에 사용자에게 도메인별 변경 요약 + 빌드/실행 검증 결과 보고. 사용자에게 보이는 변화(조작, 튜닝 값, 빌드 절차)가 있으면 docs-writer를 포함한다.

## 데이터 흐름
```
[사용자 요청]
  → Phase 1: 도메인 분류
      사소함   → 직접 처리 (도메인 원칙 준수)
      단일     → Phase 2: Agent(서브 에이전트) → 검증 → 보고
      교차     → Phase 3: 계약 확정 → 순차(또는 비충돌 병렬) 실행 → 단계별 빌드 → 문서 → 보고
```

## 에러 핸들링

| 상황 | 전략 |
|------|------|
| 서브 에이전트 실패 | 원인 확인 후 1회 재시도, 재실패 시 구체적 에러와 함께 사용자 보고 |
| 빌드 실패가 다른 도메인 변경 때문 | 해당 도메인 에이전트에 에러 출력 전체를 넘겨 수정 요청 |
| 도메인 분류가 애매함 | 관련성 있는 도메인을 포함하는 쪽으로 — 빠뜨리는 것보다 낫다 |
| 계약 불일치 발견(필드명/시그니처) | 리더가 기준을 정해 양쪽에 재전달, 결정이 사용자 취향 문제면 사용자에게 확인 |
| GUI 실행 확인 불가(WSLg 없음 등) | "빌드는 통과, 실행 확인은 사용자 필요"로 명확히 보고 — 확인한 척하지 않는다 |

## 테스트 시나리오

**단일 도메인:** "유닛이 목표 근처에서 떨려" → simulation → 도착 반경/오버슈트/separation 균형 점검·수정 → 빌드 → 보고

**교차 도메인:** "S 키로 정지 명령 추가하고 문서화" → 계약: `void IssueStopCommand(std::vector<Unit>&)` (선택 유닛의 `hasTarget=false`) → simulation 구현 → input-camera가 `KEY_S` 바인딩(주의: 현재 S는 카메라 패닝 — 충돌을 발견하면 사용자에게 대체 키 확인) → rendering이 HUD 안내 → docs-writer가 README 조작법 표 + 개발 로그 → 보고

**에러 흐름:** rendering이 존재하지 않는 `Unit::hp`를 가정해 빌드 실패 → 리더가 빌드 출력에서 감지 → simulation에 필드명 재확인 → 계약 재전달 → rendering 재작업 → 최종 보고에 조정 사항 명시
