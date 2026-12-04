#!/bin/bash
# Build OpenDash:  ./build.sh --platform linux|android|web [--debug] [--gl] [--clean]
set -e
ROOT=$(cd "$(dirname "$0")" && pwd -P)
GAME=$ROOT/game
PLATFORM=linux; CONFIG=Release; API=; CLEAN=
while [ $# -gt 0 ]; do
  case $1 in
    --platform) PLATFORM=$2; shift ;;
    --debug)    CONFIG=Debug ;;
    --gl)       API=gl ;;
    --clean)    CLEAN=1 ;;
    *) sed -n 2p "$0"; exit 1 ;;
  esac
  shift
done

# engine: upstream axmol at the pinned commit, with engine/overlay copied over it
export AX_ROOT=${AX_ROOT:-$ROOT/axmol-v3}
if [ ! -d "$AX_ROOT" ]; then
  git init -q "$AX_ROOT"
  git -C "$AX_ROOT" remote add origin https://github.com/axmolengine/axmol.git
  git -C "$AX_ROOT" fetch -q --depth 1 origin "$(cat "$ROOT/engine/AXMOL_COMMIT")"
  git -C "$AX_ROOT" checkout -q FETCH_HEAD
  git -C "$AX_ROOT" submodule update --init --recursive --depth 1
  cp -a "$ROOT/engine/overlay/." "$AX_ROOT/"
fi

# shader compiler
AXSLCC=$AX_ROOT/tools/external/axslcc/axslcc
if [ ! -x "$AXSLCC" ]; then
  mkdir -p "$(dirname "$AXSLCC")"
  curl -fsSL "https://github.com/axmolengine/axslcc/releases/download/v3.6.0/axslcc-3.6.0-linux-$(uname -m | sed 's/x86_64/x64/;s/aarch64/arm64/').tar.gz" \
    | tar xz -C "$(dirname "$AXSLCC")"
fi

BUILD=$GAME/build_$PLATFORM
[ -n "$CLEAN" ] && rm -rf "$BUILD"

case $PLATFORM in
  linux)
    cmake -S "$GAME" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=$CONFIG \
      -DCMAKE_C_COMPILER=${CC:-clang} -DCMAKE_CXX_COMPILER=${CXX:-clang++} \
      -DAX_RENDER_API=${API:-vk} -DAX_ENABLE_WAYLAND=ON -DAXSLCC_EXE="$AXSLCC"
    cmake --build "$BUILD"
    echo "built: $BUILD/bin/OpenDash/OpenDash"
    ;;
  web)
    command -v emcmake > /dev/null || source "${EMSDK:-$HOME/emsdk}/emsdk_env.sh"
    emcmake cmake -S "$GAME" -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=$CONFIG \
      -DAX_RENDER_API=${API:-wgpu,gl} -DAX_WASM_THREADS=14 -DAXSLCC_EXE="$AXSLCC" \
      -DAX_WASM_SHELL_FILE="$GAME/proj.wasm/shell_opendash.html"
    cmake --build "$BUILD"
    echo "built: $BUILD/bin/OpenDash/"
    ;;
  android)
    export ANDROID_HOME=${ANDROID_HOME:-$HOME/Android/Sdk}
    export JAVA_HOME=${JAVA_HOME:-/usr/lib/jvm/java-21-openjdk}
    # axmol's gradle scripts read the SDK location from these two files
    touch "$AX_ROOT/1k/.env"
    sed -i '/^android_sdk_root=/d' "$AX_ROOT/1k/.env"
    echo "android_sdk_root=$ANDROID_HOME" >> "$AX_ROOT/1k/.env"
    grep -q '^active_mirror=' "$AX_ROOT/1k/.env" || echo "active_mirror=origin" >> "$AX_ROOT/1k/.env"
    echo "sdk.dir=$ANDROID_HOME" > "$GAME/proj.android/local.properties"
    cd "$GAME/proj.android"
    [ -n "$CLEAN" ] && bash ./gradlew clean --console=plain
    bash ./gradlew ":OpenDash:assemble$CONFIG" --console=plain -P_1K_AX_RENDER_API=${API:-vk}
    echo "built: $(ls "$PWD"/app/build/outputs/apk/${CONFIG,,}/*.apk)"
    ;;
  *) sed -n 2p "$0"; exit 1 ;;
esac
