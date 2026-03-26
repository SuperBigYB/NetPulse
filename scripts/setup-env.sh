#!/usr/bin/env bash
# 一键准备 NetPulse 桌面端开发/打包环境（Linux / macOS）。
#
# 用法:
#   chmod +x scripts/setup-env.sh
#   ./scripts/setup-env.sh
#
# 环境变量:
#   VCPKG_ROOT   若已设置则使用该目录；否则默认 <仓库根>/vcpkg
#
# 参数:
#   --triplet TRIPLET   默认按架构自动选择 (x64-linux / arm64-linux / arm64-osx / x64-osx)
#   --skip-vcpkg-install
#   --skip-npm
#   --vcpkg-root PATH

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_ROOT"

SKIP_VCPKG=0
SKIP_NPM=0
VCPKG_ROOT_ARG=""
TRIPLET=""

while [[ $# -gt 0 ]]; do
  case "$1" in
    --skip-vcpkg-install) SKIP_VCPKG=1; shift ;;
    --skip-npm) SKIP_NPM=1; shift ;;
    --vcpkg-root) VCPKG_ROOT_ARG="${2:?}"; shift 2 ;;
    --triplet) TRIPLET="${2:?}"; shift 2 ;;
    *) echo "未知参数: $1"; exit 2 ;;
  esac
done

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

if [[ -z "$TRIPLET" ]]; then
  TRIPLET="$(detect_triplet)" || { echo "无法识别平台架构"; exit 1; }
fi

echo "=== NetPulse 环境安装 ($TRIPLET) ==="
echo "仓库: $REPO_ROOT"

if [[ "$(uname -s)" == "Linux" ]]; then
  if command -v apt-get >/dev/null 2>&1; then
    echo "=== 安装依赖 (apt) ==="
    sudo apt-get update -qq
    sudo apt-get install -y build-essential cmake ninja-build git pkg-config curl zip unzip tar \
      libpcap-dev libsqlite3-dev nodejs npm || true
    if ! command -v node >/dev/null 2>&1; then
      echo "请手动安装 Node.js 18+: https://nodejs.org/"
      exit 1
    fi
  elif command -v dnf >/dev/null 2>&1; then
    echo "=== 安装依赖 (dnf) ==="
    sudo dnf install -y gcc-c++ cmake ninja-build git pkg-config libpcap-devel sqlite-devel nodejs npm || true
  elif command -v pacman >/dev/null 2>&1; then
    echo "=== 安装依赖 (pacman) ==="
    sudo pacman -Sy --needed base-devel cmake ninja git pkgconf libpcap sqlite nodejs npm || true
  else
    echo "未识别的 Linux 包管理器，请自行安装: cmake ninja git pkg-config libpcap-dev libsqlite3-dev node npm"
  fi
  echo "可选: sudo apt install libndpi-dev   # nDPI（Debian/Ubuntu）"
elif [[ "$(uname -s)" == "Darwin" ]]; then
  echo "=== macOS: 建议使用 Homebrew ==="
  if command -v brew >/dev/null 2>&1; then
    brew install cmake ninja git pkg-config libpcap sqlite node || true
  else
    echo "请安装 Homebrew: https://brew.sh/  然后: brew install cmake ninja git pkg-config libpcap sqlite node"
  fi
fi

for cmd in cmake git ninja node npm; do
  command -v "$cmd" >/dev/null 2>&1 || { echo "缺少命令: $cmd"; exit 1; }
done

if [[ -n "$VCPKG_ROOT_ARG" ]]; then
  VCPKG_ROOT="$VCPKG_ROOT_ARG"
elif [[ -n "${VCPKG_ROOT:-}" ]]; then
  :
else
  VCPKG_ROOT="${REPO_ROOT}/vcpkg"
fi

export VCPKG_ROOT
{
  echo "# 由 setup-env.sh 生成: source scripts/env-local.sh"
  echo "export VCPKG_ROOT=\"$VCPKG_ROOT\""
  echo "export VCPKG_DEFAULT_TRIPLET=\"$TRIPLET\""
} > "$REPO_ROOT/scripts/env-local.sh"
echo "已写入 scripts/env-local.sh（请使用: source scripts/env-local.sh）"

if [[ ! -f "$VCPKG_ROOT/vcpkg" ]]; then
  echo "=== 克隆 vcpkg ==="
  mkdir -p "$(dirname "$VCPKG_ROOT")"
  git clone https://github.com/microsoft/vcpkg.git "$VCPKG_ROOT"
fi

if [[ ! -x "$VCPKG_ROOT/vcpkg" ]]; then
  echo "=== bootstrap vcpkg ==="
  (cd "$VCPKG_ROOT" && ./bootstrap-vcpkg.sh)
fi

if [[ "$SKIP_VCPKG" -eq 0 ]]; then
  echo "=== vcpkg manifest install ==="
  (cd "$REPO_ROOT" && "$VCPKG_ROOT/vcpkg" install --triplet "$TRIPLET")
else
  echo "已跳过 vcpkg install"
fi

if [[ "$SKIP_NPM" -eq 0 ]]; then
  echo "=== npm install (web) ==="
  (cd "$REPO_ROOT/web" && (test -f package-lock.json && npm ci || npm install))
else
  echo "已跳过 npm"
fi

echo "=== 完成 ==="
echo "配置 CMake 示例:"
echo "  cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=\"$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake\" -DVCPKG_TARGET_TRIPLET=$TRIPLET"
echo "打包:"
echo "  source scripts/env-local.sh && ./scripts/package-portable.sh"
