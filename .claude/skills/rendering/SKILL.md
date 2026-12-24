---
name: rendering
description: "RTStrategy 렌더링·HUD 개발 워크플로우 — 유닛/격자/마커/선택 박스 그리기, HUD 정보 추가, 보간, 색상·시각 효과, 폰트(한글 포함)·텍스처 로딩에 사용. '그리기', 'Draw', 'HUD', '화면 표시', '색상', '보간', '폰트', '스프라이트', '텍스처', '체력바' 등을 언급하면 사용할 것."
---

# Rendering 개발 가이드

담당 파일: `src/render/render.h/.cpp` (호출 순서는 `src/main.cpp`).

## 그리기 순서 (`main()`)
```
BeginDrawing → ClearBackground({20,23,32,255})
  BeginMode2D(camera): DrawWorld(world, camera, input, alpha)                       // 월드 공간
  EndMode2D
  DrawHud → (일시정지·결과면) DrawMenu                                              // 화면 공간
EndDrawing
```
뒤에 그린 것이 위에 덮인다. 새 월드 요소는 레이어 의도에 맞는 위치에 삽입한다.

## 새 시각 요소 추가 절차
1. `void DrawXxx(const ...& state, ...)` — 상태는 const로만 받는다
2. 움직이는 대상이면 보간 위치(`RenderPositionOf` 또는 같은 lerp 패턴) 사용
3. 월드/화면 공간 중 어디에 속하는지 결정해 위 순서에 삽입
4. 줌과 무관하게 일정해야 하는 선 두께/크기는 `/ camera.zoom` 보정

## HUD 규칙
- **화면 글자는 한글**이며 `render.cpp`의 `Text`/`TextWidth`로 그린다. 폰트는 `assets/fonts/NanumGothic.ttf`, 구울 글자는 `assets/fonts/charset.txt`(`tools/gen_assets.py`가 생성) — 목록에 없는 글자는 `?`로 나온다.
- `kMargin` 등 기존 레이아웃 상수를 따라 배치, `TextFormat`으로 값 표시
- 조작 안내 문구는 실제 바인딩과 일치해야 함 (input-camera와 확인)

## 한글 폰트가 필요할 때
- `LoadFontEx(path, size, codepoints, count)`에 한글 코드포인트 배열 전달(`LoadCodepoints`로 표시할 문자열에서 추출하는 방식이 메모리에 유리)
- `InitWindow` 뒤 로드, `CloseWindow` 전 `UnloadFont`
- 폰트 파일 위치/복사 규칙은 build-ops와 합의

## 확인 절차
1. `cmake --build build -j`
2. 시각 변화는 `./build/rts_starter` 실행으로만 확인 가능 — 확인 여부 명시
3. 창이 안 뜨면 `LIBGL_ALWAYS_SOFTWARE=1 ./build/rts_starter`
