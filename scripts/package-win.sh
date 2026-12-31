#!/usr/bin/env bash
# =============================================================================
# RTStrategy Windows 배포 번들 생성 (mingw-w64 크로스컴파일)
#
#   build-win/(이미 configure되어 있으면 재사용, 아니면 cmake/toolchain-mingw-w64.cmake로
#   새로 configure)를 빌드하고, 실행 파일 + 안내문을 묶어
#   dist/rts_starter-<버전>-windows-x86_64.zip 을 생성한다.
#
#   - 테스트(rts_tests)는 크로스컴파일 빌드라 이 스크립트에서 실행하지 않는다
#     (CMakeLists.txt가 크로스컴파일 시 RTS_BUILD_TESTS 기본값을 OFF로 두므로 애초에 빌드되지 않는다).
#     배포 전에는 네이티브 build/에서 `ctest --test-dir build --output-on-failure`가
#     통과했는지 따로 확인해 둔다.
#   - raylib와 mingw 런타임(libstdc++/libgcc) 모두 정적 링크되어 있어
#     대상 Windows PC에 별도 DLL 설치가 필요 없다.
#
# 사용법:
#   bash scripts/package-win.sh
#
# 필요 패키지: g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix, zip
#
# 버전: CMakeLists.txt의 project(... VERSION x.y.z) 값 + git 짧은 해시
# =============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build-win"
DIST_DIR="${ROOT}/dist"
TOOLCHAIN="${ROOT}/cmake/toolchain-mingw-w64.cmake"

command -v zip > /dev/null || { echo "zip 명령이 없습니다. 설치: sudo apt-get install zip" >&2; exit 1; }
command -v x86_64-w64-mingw32-g++ > /dev/null || {
    echo "mingw-w64 크로스컴파일러가 없습니다. 설치: sudo apt-get install g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix" >&2
    exit 1
}

VERSION="$(sed -nE 's/^project\(rts_starter VERSION ([0-9.]+).*/\1/p' "${ROOT}/CMakeLists.txt")"
[[ -n "${VERSION}" ]] || { echo "CMakeLists.txt에서 VERSION을 찾지 못했습니다." >&2; exit 1; }
GIT_HASH="$(git -C "${ROOT}" rev-parse --short HEAD 2>/dev/null || echo nogit)"
NAME="rts_starter-${VERSION}-windows-x86_64"
STAGE="${DIST_DIR}/${NAME}"

echo "[1/3] Windows 크로스컴파일 빌드 (${BUILD_DIR})"
if [[ ! -f "${BUILD_DIR}/CMakeCache.txt" ]]; then
    cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_TOOLCHAIN_FILE="${TOOLCHAIN}" > /dev/null
fi
cmake --build "${BUILD_DIR}" -j

echo "[2/3] 번들 조립 (${STAGE})"
rm -rf "${STAGE}"
mkdir -p "${STAGE}"
cp "${BUILD_DIR}/rts_starter.exe" "${STAGE}/rts_starter.exe"
x86_64-w64-mingw32-strip "${STAGE}/rts_starter.exe"
cp -r "${ROOT}/assets" "${STAGE}/assets"   # 폰트(+OFL), 그림, 소리, 셰이더, 맵, 밸런스 데이터 — 실행 파일 옆에 있어야 함
cp "${ROOT}/docs/5. 사용자 설명서.md" "${STAGE}/MANUAL.md"

cat > "${STAGE}/README.txt" <<TXT
RTStrategy ${VERSION} (build ${GIT_HASH}, $(date +%Y-%m-%d)) - Windows용

[실행]
  rts_starter.exe를 더블클릭하거나, 명령 프롬프트/PowerShell에서
  .\rts_starter.exe 로 실행합니다.

[백신 경고 안내]
  서명되지 않은(unknown publisher) 실행 파일이라 Windows Defender SmartScreen이나
  백신이 경고를 띄울 수 있습니다. "추가 정보 -> 실행" 등으로 진행하면 됩니다.

[DLL 설치 필요 없음]
  raylib와 mingw 런타임(libstdc++/libgcc)이 모두 정적 링크되어 있어
  별도의 DLL(런타임) 설치 없이 바로 실행됩니다.

[게임 방법과 조작법]
  MANUAL.md를 보세요. 게임 중에는 F1.

[폰트]
  assets/fonts/NanumGothic.ttf (SIL Open Font License 1.1, assets/fonts/OFL.txt)
TXT

echo "[3/3] 압축 (${DIST_DIR}/${NAME}.zip)"
mkdir -p "${DIST_DIR}"
( cd "${DIST_DIR}" && rm -f "${NAME}.zip" && zip -rq "${NAME}.zip" "${NAME}" )
( cd "${DIST_DIR}" && sha256sum "${NAME}.zip" > "${NAME}.zip.sha256" )

echo
echo "완료: ${DIST_DIR}/${NAME}.zip"
ls -lh "${DIST_DIR}/${NAME}.zip"
