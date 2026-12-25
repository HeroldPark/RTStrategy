#!/usr/bin/env bash
# =============================================================================
# RTStrategy Linux 배포 번들 생성
#
#   Release 빌드 + 단위 테스트(실패 시 중단) (별도 build-release/ 디렉터리 — 개발용 build/는 건드리지 않음)를 만들고
#   실행 파일 + 실행 스크립트 + 안내문을 묶어
#   dist/rts_starter-<버전>-linux-x86_64.tar.gz 를 생성한 뒤,
#   번들 내용(rts_starter, assets/, run.sh, README.txt, MANUAL.md)을 ~/rts 아래로 복사한다.
#
#   - raylib는 정적 링크, libstdc++/libgcc도 정적 링크해 배포 대상 PC의
#     GCC 버전에 덜 의존하도록 한다. (glibc는 동적 — 빌드한 Ubuntu와 같거나 더 최신 배포판 필요)
#   - OpenGL/X11 라이브러리는 GLFW가 실행 시 동적으로 로드하므로 대상 PC에 설치되어 있어야 한다.
#
# 사용법:
#   bash scripts/package.sh
#   INSTALL_DIR=/다른/경로 bash scripts/package.sh   # 복사 위치 변경 (기본 ~/rts)
#   INSTALL_DIR= bash scripts/package.sh             # 빈 값이면 복사하지 않고 dist/만 생성
#
# 버전: CMakeLists.txt의 project(... VERSION x.y.z) 값 + git 짧은 해시
# =============================================================================
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT}/build-release"
DIST_DIR="${ROOT}/dist"
INSTALL_DIR="${INSTALL_DIR-${HOME}/rts}"

VERSION="$(sed -nE 's/^project\(rts_starter VERSION ([0-9.]+).*/\1/p' "${ROOT}/CMakeLists.txt")"
[[ -n "${VERSION}" ]] || { echo "CMakeLists.txt에서 VERSION을 찾지 못했습니다." >&2; exit 1; }
GIT_HASH="$(git -C "${ROOT}" rev-parse --short HEAD 2>/dev/null || echo nogit)"
NAME="rts_starter-${VERSION}-linux-x86_64"
STAGE="${DIST_DIR}/${NAME}"

echo "[1/4] Release 빌드 (${BUILD_DIR})"
cmake -S "${ROOT}" -B "${BUILD_DIR}" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" > /dev/null
cmake --build "${BUILD_DIR}" -j

echo "[1/4] 단위 테스트 (실패하면 배포 중단)"
ctest --test-dir "${BUILD_DIR}" --output-on-failure

echo "[2/4] 번들 조립 (${STAGE})"
rm -rf "${STAGE}"
mkdir -p "${STAGE}"
install -m 755 "${BUILD_DIR}/rts_starter" "${STAGE}/rts_starter"
strip "${STAGE}/rts_starter"
cp -r "${ROOT}/assets" "${STAGE}/assets"   # 폰트(+OFL), 그림, 소리, 셰이더, 맵, 밸런스 데이터 — 실행 파일 옆에 있어야 함
cp "${ROOT}/docs/5. 사용자 설명서.md" "${STAGE}/MANUAL.md"
GLIBC_MIN="$(objdump -T "${STAGE}/rts_starter" | grep -oE 'GLIBC_[0-9.]+' | sed 's/GLIBC_//' | sort -Vu | tail -1)"

cat > "${STAGE}/run.sh" <<'RUN'
#!/usr/bin/env bash
# RTStrategy 실행 스크립트
#   bash run.sh                 # 기본 실행
#   bash run.sh --software      # GPU 드라이버 문제 시 소프트웨어 렌더링(LIBGL_ALWAYS_SOFTWARE=1)
#   bash run.sh --keep-display  # DISPLAY/LIBGL_ALWAYS_INDIRECT를 바꾸지 않고 그대로 실행
#
# MobaXterm 등 SSH X11 포워딩 터미널은 DISPLAY=localhost:10.0 + LIBGL_ALWAYS_INDIRECT=1을
# 설정한다. 간접 GLX는 OpenGL 3.3 core 컨텍스트를 만들 수 없어 raylib 창 생성이
# "GLXBadFBConfig"로 실패하므로, WSLg 디스플레이(:0)가 있으면 그쪽으로 전환한다.
# (창은 MobaXterm 안이 아니라 Windows 바탕화면에 WSLg 창으로 뜬다)
cd "$(dirname "${BASH_SOURCE[0]}")"
KEEP_DISPLAY=0
for arg in "$@"; do
    case "${arg}" in
        --software)     export LIBGL_ALWAYS_SOFTWARE=1 ;;
        --keep-display) KEEP_DISPLAY=1 ;;
    esac
done
if [[ "${KEEP_DISPLAY}" == 0 && -S /tmp/.X11-unix/X0 ]]; then
    if [[ "${DISPLAY:-}" != ":0" || -n "${LIBGL_ALWAYS_INDIRECT:-}" ]]; then
        echo "[run.sh] WSLg 디스플레이 사용: DISPLAY=${DISPLAY:-<없음>} -> :0, LIBGL_ALWAYS_INDIRECT 해제" >&2
    fi
    export DISPLAY=:0
    unset LIBGL_ALWAYS_INDIRECT
fi
# WSL2: 기본값은 소프트웨어 렌더링(llvmpipe)이 잡히는 경우가 있어 GPU(D3D12) 드라이버를 지정한다
if [[ -e /dev/dxg && -z "${GALLIUM_DRIVER:-}" && -z "${LIBGL_ALWAYS_SOFTWARE:-}" ]]; then
    export GALLIUM_DRIVER=d3d12
fi
# SSH 터미널에는 WSLg의 소리 서버 주소가 없다
if [[ -z "${PULSE_SERVER:-}" && -S /mnt/wslg/PulseServer ]]; then
    export PULSE_SERVER=unix:/mnt/wslg/PulseServer
fi
exec ./rts_starter "$@"
RUN
chmod 755 "${STAGE}/run.sh"

cat > "${STAGE}/README.txt" <<TXT
RTStrategy ${VERSION} (build ${GIT_HASH}, $(date +%Y-%m-%d))

[실행]
  ./run.sh              (또는 ./rts_starter)
  ./run.sh --software   창이 안 뜨거나 OpenGL/GLX 오류가 날 때
  RTS_NO_MSAA=1 ./run.sh  4x MSAA 없이 실행 (MSAA 미지원 드라이버는 자동으로 재시도함)
  ./run.sh --keep-display  DISPLAY를 바꾸지 않고 실행

[MobaXterm 등 SSH X11 포워딩 터미널에서 실행할 때]
  이런 터미널은 DISPLAY=localhost:10.0, LIBGL_ALWAYS_INDIRECT=1을 설정하는데,
  간접 GLX로는 OpenGL 3.3 창을 만들 수 없어 GLXBadFBConfig 오류가 납니다.
  run.sh는 WSLg 디스플레이(:0)가 있으면 자동으로 그쪽을 사용합니다.
  → 게임 창은 MobaXterm 안이 아니라 Windows 바탕화면에 뜹니다.

[필요 런타임 패키지 - Ubuntu/Debian]
  sudo apt install -y libgl1 libgl1-mesa-dri libx11-6 libxrandr2 libxinerama1 libxcursor1 libxi6 libpulse0
  glibc ${GLIBC_MIN} 이상 필요 (빌드 환경 기준, 예: Ubuntu 24.04 이상).
  WSL2에서는 WSLg(Windows 11 또는 Windows 10 21H2 이상)가 필요합니다.

[게임 방법과 조작법]
  MANUAL.md를 보세요. 게임 중에는 F1.

[폰트]
  assets/fonts/NanumGothic.ttf (SIL Open Font License 1.1, assets/fonts/OFL.txt)
TXT

echo "[3/4] 압축 (${DIST_DIR}/${NAME}.tar.gz)"
tar -C "${DIST_DIR}" -czf "${DIST_DIR}/${NAME}.tar.gz" "${NAME}"
( cd "${DIST_DIR}" && sha256sum "${NAME}.tar.gz" > "${NAME}.tar.gz.sha256" )

if [[ -n "${INSTALL_DIR}" ]]; then
    echo "[4/4] 복사 (${INSTALL_DIR})"
    # 번들 파일만 덮어쓴다 — 디렉터리 안의 다른 파일(사용자가 둔 파일 등)은 지우지 않는다.
    mkdir -p "${INSTALL_DIR}"
    cp -f "${STAGE}/rts_starter" "${STAGE}/run.sh" "${STAGE}/README.txt" "${STAGE}/MANUAL.md" "${INSTALL_DIR}/"
    rm -f "${INSTALL_DIR}/assets/fonts/NotoSans-Regular.ttf"   # 0.x의 HUD 폰트
    cp -rf "${STAGE}/assets" "${INSTALL_DIR}/"
else
    echo "[4/4] 복사 생략 (INSTALL_DIR 비어 있음)"
fi

echo
echo "완료: ${DIST_DIR}/${NAME}.tar.gz"
ls -lh "${DIST_DIR}/${NAME}.tar.gz"
[[ -n "${INSTALL_DIR}" ]] && echo "실행: ${INSTALL_DIR}/run.sh"
