---
name: docs-writer
description: "RTStrategy 문서화 — README.md 본문(조작법/튜닝 포인트/빌드)과 docs/5. 사용자 설명서.md를 함께 동기화, README 끝 날짜별 개발 로그 기록, docs/ 번호 매긴 설계 문서 작성에 사용. '문서화', '변경 이력', '개발 로그', 'README 업데이트', '사용자 설명서', '설계 문서' 등을 언급하면 사용할 것."
---

# Docs-Writer 가이드

## README.md 끝 개발 로그
파일 맨 끝에 append (기존 항목 수정/삭제 금지):
```markdown
# {YYYY-MM-DD}
   - {변경 사항}
```
- 기존 형식: `# 2026-12-18` 헤더, 공백 3칸 + `- ` 불릿
- 오늘 날짜 헤더가 이미 있으면 그 아래 불릿만 추가
- 한 줄에 "무엇을 + (필요하면) 왜"를 간결하게

## README 본문 동기화 체크리스트
- 조작법 표 ↔ `src/input/input.cpp`의 `UpdateCameraInput`/`UpdateGameInput` 실제 바인딩 ↔ `src/render/render.cpp` `DrawHud` 안내 ↔ `scripts/package.sh` 안의 README.txt 조작법
- 튜닝 포인트 표 ↔ `src/core/config.h` `constexpr` 값 — 숫자는 코드에서 직접 복사
- 코드 읽기 가이드 ↔ 함수/파일 이름 (파일 분리 시 특히)
- 파일 구조 블록 ↔ 실제 트리
- `# github` 섹션은 사용자 개인 메모 — 건드리지 않음

## `docs/5. 사용자 설명서.md` 동기화 (README와 같이, 빠뜨리지 말 것)
기능 추가/조작법 변경/설정 항목 변경이 있으면 README 본문과 **반드시 함께** 이 파일도 갱신한다:
- 조작법 표, 메뉴/게임 방법 설명 ↔ README 조작법 표와 같은 내용
- `## 설정`의 `settings.json` 예시·설명 ↔ `src/platform/settings.h`의 `Settings` 필드
- 밸런스 표(개체 비용/HP/역할) ↔ `assets/data/rules.json` / `core/rules.h`

## 설계 문서
1. `docs/` 확인 → 최대 번호 + 1 (없으면 `docs/` 생성 후 `1.`)
2. `docs/{번호}. {제목}.md`, 한국어
3. 구성: 배경/목표 → 설계(자료구조, 틱/프레임 어디서 실행되는지) → 트레이드오프 → 튜닝 상수 → 향후 과제

## 원칙
변경 내용은 전달받은 요약이나 `git diff`로 확인한 사실만 기록한다.
