#!/usr/bin/env bash
# 一键 Release 构建并输出绿色目录 + tar.gz（Linux / macOS）。
#
# 用法:
#   source scripts/env-local.sh   # 可选，提供 VCPKG_ROOT / TRIPLET
#   ./scripts/package-portable.sh
#
# 环境变量:
#   VCPKG_ROOT, VCPKG_DEFAULT_TRIPLET 或自动探测 triplet
#
# 参数:
#   --out-name NAME   默认 NetPulse-linux-x64 / NetPulse-macos-arm64 等

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_ROOT"

OUT_NAME=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --out-name) OUT_NAME="${2:?}"; shift 2 ;;
    *) echo "未知参数: $1"; exit 2 ;;
  esac
done

if [[ -f "$REPO_ROOT/scripts/env-local.sh" ]]; then
  # shellcheck source=/dev/null
  source "$REPO_ROOT/scripts/env-local.sh"
fi

: "${VCPKG_ROOT:?请设置 VCPKG_ROOT 或先运行 setup-env.sh}"
[[ -x "$VCPKG_ROOT/vcpkg" ]] || { echo "无效 VCPKG_ROOT: $VCPKG_ROOT"; exit 1; }

detect_triplet() {
  local os arch
  os="$(uname -s)"
  arch="$(uname -m)"
  case "$os.$arch" in
    Linux.x86_64) echo "x64-linux" ;;
    Linux.aarch64) echo "arm64-linux" ;;
    Darwin.arm64) echo "arm64-osx" ;;
    Darwin.x86_64) echo "x64-osx" ;;
    *) echo ""; return 1 ;;
  esac
}

TRIPLET="${VCPKG_DEFAULT_TRIPLET:-}"
if [[ -z "$TRIPLET" ]]; then
  TRIPLET="$(detect_triplet)" || { echo "无法识别平台"; exit 1; }
fi

OS_KIND="$(uname -s)"
if [[ -z "$OUT_NAME" ]]; then
  case "$OS_KIND.$TRIPLET" in
    Linux.x64-linux) OUT_NAME="NetPulse-linux-x64" ;;
    Linux.arm64-linux) OUT_NAME="NetPulse-linux-arm64" ;;
    Darwin.arm64-osx) OUT_NAME="NetPulse-macos-arm64" ;;
    Darwin.x64-osx) OUT_NAME="NetPulse-macos-x64" ;;
    *) OUT_NAME="NetPulse-$(uname -s | tr '[:upper:]' '[:lower:]')-$(uname -m)" ;;
  esac
fi

command -v cmake >/dev/null 2>&1 || { echo "缺少 cmake"; exit 1; }
command -v node >/dev/null 2>&1 || { echo "缺少 node"; exit 1; }

echo "=== 构建前端 web/dist ==="
if [[ ! -f "$REPO_ROOT/web/dist/index.html" ]]; then
  (cd "$REPO_ROOT/web" && (test -d node_modules || (test -f package-lock.json && npm ci || npm install)) && npm run build)
fi
[[ -f "$REPO_ROOT/web/dist/index.html" ]] || { echo "web 构建失败"; exit 1; }

BUILD_DIR="$REPO_ROOT/build/portable"
TOOLCHAIN="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"

echo "=== CMake / 编译 (Release) ==="
if command -v ninja >/dev/null 2>&1; then
  cmake -S "$REPO_ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DVCPKG_TARGET_TRIPLET="$TRIPLET"
  cmake --build "$BUILD_DIR"
else
  cmake -S "$REPO_ROOT" -B "$BUILD_DIR" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DVCPKG_TARGET_TRIPLET="$TRIPLET"
  cmake --build "$BUILD_DIR" --config Release
fi

EXE="$(find "$BUILD_DIR" -type f -name netpulse-desktop 2>/dev/null | head -n1 || true)"
if [[ -z "$EXE" || ! -f "$EXE" ]]; then
  echo "未找到 netpulse-desktop。请确认已安装 libpcap 且 CMake 能找到 PcapPlusPlus。"
  exit 1
fi

DIST_ROOT="$REPO_ROOT/dist"
STAGE="$DIST_ROOT/$OUT_NAME"
rm -rf "$STAGE"
mkdir -p "$STAGE"

echo "=== 组装: $STAGE ==="
cp -f "$EXE" "$STAGE/netpulse-desktop"
chmod +x "$STAGE/netpulse-desktop"

INSTALLED="$VCPKG_ROOT/installed/$TRIPLET"
if [[ -d "$INSTALLED/lib" ]]; then
  (
    shopt -s nullglob
    for f in "$INSTALLED/lib"/libssl*.so* "$INSTALLED/lib"/libcrypto*.so* "$INSTALLED/lib"/libsqlite*.so*; do
      cp -f "$f" "$STAGE/"
    done
    for f in "$INSTALLED/lib"/libssl*.dylib "$INSTALLED/lib"/libcrypto*.dylib "$INSTALLED/lib"/libsqlite*.dylib; do
      cp -f "$f" "$STAGE/"
    done
  ) || true
fi
if [[ -d "$INSTALLED/bin" ]]; then
  (
    shopt -s nullglob
    for f in "$INSTALLED/bin"/*.dll "$INSTALLED/bin"/*.so* "$INSTALLED/bin"/*.dylib; do
      base="$(basename "$f")"
      [[ "$base" =~ ^(wpcap|Packet) ]] && continue
      cp -f "$f" "$STAGE/"
    done
  ) || true
fi

mkdir -p "$STAGE/gui"
cp -R "$REPO_ROOT/web/dist/." "$STAGE/gui/"
mkdir -p "$STAGE/data"

cat > "$STAGE/start.sh" <<'EOS'
#!/bin/sh
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
export LD_LIBRARY_PATH="$DIR:${LD_LIBRARY_PATH:-}"
export DYLD_LIBRARY_PATH="$DIR:${DYLD_LIBRARY_PATH:-}"
exec "$DIR/netpulse-desktop" --gui "$DIR/gui" --data "$DIR/data"
EOS
chmod +x "$STAGE/start.sh"

cat > "$STAGE/README_PORTABLE.txt" <<EOF
NetPulse 绿色版 ($(uname -s) / $TRIPLET)
================================

1. 确保已安装抓包依赖:
   - Linux: libpcap (一般已通过包管理器安装)
   - macOS: 系统通常已带 pcap 框架；若缺失请使用 brew install libpcap

2. 运行: ./start.sh
   浏览器访问 http://127.0.0.1:8081

3. 数据目录: ./data/

说明: 若启动报找不到动态库，请确认已将 vcpkg 提供的 .so/.dylib 一并解压到本目录（脚本已尽量复制）。

nDPI 为 LGPL-3.0，分发二进制时请遵守许可义务。
EOF

ARCHIVE="$DIST_ROOT/${OUT_NAME}.tar.gz"
mkdir -p "$DIST_ROOT"
tar -C "$DIST_ROOT" -czvf "$ARCHIVE" "$OUT_NAME"

echo ""
echo "完成:"
echo "  目录: $STAGE"
echo "  归档: $ARCHIVE"
