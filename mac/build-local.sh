#!/bin/bash
# Builds P5M with stock Homebrew packages and only the Command Line Tools.
#
# Once:
#   brew install qtbase qtdeclarative qtsvg qttools qtshadertools qtwebengine \
#                ffmpeg opus openssl@3 protobuf@29 sdl2-compat json-c libevent \
#                miniupnpc speexdsp libplacebo cmake ninja nasm pkgconf
#   git submodule update --init --depth 1 test/munit third-party/{nanopb,jerasure,gf-complete,curl,cpp-steam-tools}
#   python3 -m venv ~/development/.p5m-tools/venv
#   ~/development/.p5m-tools/venv/bin/pip install 'protobuf>=5,<6' setuptools
#
# Usage: mac/build-local.sh [cmake target ...]     (default: chiaki)
# Output: build-mac/gui/chiaki.app
# An open copy keeps running while this builds, on the code it started with;
# reopen it to get the new one. While it streams, the build stays on the
# efficiency cores. Saved changes to gui/src/qml show in the open copy at once,
# with no build.
# P5M_PYTHON overrides the Python used by nanopb; P5M_JOBS limits the compile jobs;
# P5M_BUILD_DIR builds elsewhere (build-*), e.g. while build-mac is in use.

set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
export PATH="/opt/homebrew/bin:$PATH"
BREW="$(brew --prefix)"
BUILD="${P5M_BUILD_DIR:-build-mac}"
PYTHON="${P5M_PYTHON:-$HOME/development/.p5m-tools/venv/bin/python}"

export PKG_CONFIG_PATH="$BREW/opt/sdl2-compat/lib/pkgconfig:$BREW/opt/openssl@3/lib/pkgconfig:$BREW/lib/pkgconfig"
export CPATH="$BREW/opt/ffmpeg/include"

# Homebrew Qt is split into packages that only meet under $BREW, so $BREW goes
# last in the prefix path: the pinned openssl@3 and protobuf@29 must win.
cmake -S . -B "$BUILD" -G Ninja \
	-DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DCMAKE_OSX_DEPLOYMENT_TARGET=27.0 \
	-DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
	-DP5M_DEV_BUILD=ON \
	-DCHIAKI_ENABLE_CLI=OFF \
	-DCHIAKI_ENABLE_STEAMDECK_NATIVE=OFF \
	-DPYTHON_EXECUTABLE="$PYTHON" \
	-DPython3_EXECUTABLE="$PYTHON" \
	-DCMAKE_PREFIX_PATH="$BREW/opt/sdl2-compat;$BREW/opt/openssl@3;$BREW/opt/protobuf@29;$BREW" \
	-DOPENSSL_ROOT_DIR="$BREW/opt/openssl@3" \
	-DCMAKE_PROJECT_INCLUDE="$PWD/mac/openssl3-first.cmake" \
	-DOpus_INCLUDE_DIRS="$BREW/opt/opus/include"

LOW=()
# Not grep -q: it stops reading early, which pipefail takes for a failure.
if pmset -g assertions | grep '"Remote Play session"' >/dev/null; then
	echo "P5M is streaming: building at low priority"
	LOW=(taskpolicy -b)
fi
${LOW[@]+"${LOW[@]}"} cmake --build "$BUILD" ${P5M_JOBS:+-j "$P5M_JOBS"} --target "${@:-chiaki}"
