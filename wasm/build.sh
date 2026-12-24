#!/bin/sh
# Build the Rspamd wasm32-wasip1 scanner and stage its runtime asset tree.
#
# Tested inputs:
#   - official wasi-sdk 35.x (clang 23, wasm32-wasip1 sysroot)
#   - wasi-deps-v1 release asset (static dependency prefix, see wasm/README.md)
#
# Environment knobs:
#   RSPAMD_SOURCE_DIR  source checkout (default: repository containing this script)
#   DIST_DIR           output directory for wasm + runtime tree (default: <repo>/dist-wasi)
#   WORK_DIR           CMake build directory (default: <DIST_DIR>/build)
#   DEPS_PREFIX        dependency prefix (default: /opt/wasi-prefix)
#   WASI_SDK_ROOT      wasi-sdk root (default: /opt/wasi-sdk-official)
#   WASI_SYSROOT       wasi sysroot (default: $WASI_SDK_ROOT/share/wasi-sysroot)
#   WASI_COMPAT_DIR    staging dir for compat headers/stubs (default: /opt/wasi-src)
#   WASI_CC/WASI_CXX   optional compiler wrappers (default: wasi-sdk clang/clang++)
#   WASI_DEPS_URL      dependency prefix tarball URL (default: fork wasi-deps-v1 asset)
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
REPO_ROOT=${RSPAMD_SOURCE_DIR:-$(CDPATH= cd -- "$SCRIPT_DIR/.." && pwd)}
DIST_DIR=${DIST_DIR:-"$REPO_ROOT/dist-wasi"}
WORK_DIR=${WORK_DIR:-"$DIST_DIR/build"}
DEPS_PREFIX=${DEPS_PREFIX:-/opt/wasi-prefix}
WASI_SDK_ROOT=${WASI_SDK_ROOT:-/opt/wasi-sdk-official}
WASI_SYSROOT=${WASI_SYSROOT:-"$WASI_SDK_ROOT/share/wasi-sysroot"}
WASI_COMPAT_DIR=${WASI_COMPAT_DIR:-/opt/wasi-src}
WASI_DEPS_URL=${WASI_DEPS_URL:-https://github.com/smtp4dev/rspamd-wasm/releases/download/wasi-deps-v1/wasi-prefix.tar.gz}

log() { printf '[wasi-build] %s\n' "$*" >&2; }

fetch_deps() {
    parent=$(dirname "$DEPS_PREFIX")
    mkdir -p "$parent"
    tarball=$(mktemp "${TMPDIR:-/tmp}/wasi-prefix.XXXXXX.tar.gz")
    log "downloading dependency prefix from $WASI_DEPS_URL"
    curl -fL --retry 3 -o "$tarball" "$WASI_DEPS_URL"
    tar -xzf "$tarball" -C "$parent"
    rm -f "$tarball"
}

if [ ! -f "$DEPS_PREFIX/lib/libglib-2.0.a" ]; then
    if [ -n "${WASI_DEPS_URL:-}" ] && command -v curl >/dev/null 2>&1; then
        fetch_deps
    else
        echo "dependency prefix $DEPS_PREFIX not found and no download URL available" >&2
        exit 1
    fi
fi

if [ ! -x "$WASI_SDK_ROOT/bin/clang" ]; then
    echo "wasi-sdk not found at $WASI_SDK_ROOT; set WASI_SDK_ROOT" >&2
    exit 1
fi

# Stage the compatibility headers and central stubs into the build tree.
mkdir -p "$WASI_COMPAT_DIR"
cp "$REPO_ROOT/win32/wasi-compat.h" "$WASI_COMPAT_DIR/wasi-compat.h"
cp "$REPO_ROOT/win32/wasi_stubs.c" "$WASI_COMPAT_DIR/wasi_stubs.c"
rm -rf "$WASI_COMPAT_DIR/wasi-compat-include"
cp -a "$REPO_ROOT/win32/wasi-compat-include" "$WASI_COMPAT_DIR/wasi-compat-include"

mkdir -p "$WORK_DIR"
cd "$WORK_DIR"

# Rebuild the project-owned stubs archive so changes to win32/wasi_stubs.c are
# always reflected, even when reusing a cached dependency prefix.
EMU_FLAGS="-D_WASI_EMULATED_SIGNAL -D_WASI_EMULATED_PROCESS_CLOCKS -D_WASI_EMULATED_MMAN -D_WASI_EMULATED_GETPID"
C_COMPILER=${WASI_CC:-"$WASI_SDK_ROOT/bin/clang"}
"$C_COMPILER" --target=wasm32-wasip1 --sysroot="$WASI_SYSROOT" -O2 \
    -I"$WASI_COMPAT_DIR/wasi-compat-include" \
    -include "$WASI_COMPAT_DIR/wasi-compat.h" $EMU_FLAGS \
    -c "$WASI_COMPAT_DIR/wasi_stubs.c" -o "$WORK_DIR/wasi_stubs.o"
rm -f "$DEPS_PREFIX/lib/libwasi_stubs.a"
"$WASI_SDK_ROOT/bin/llvm-ar" rcs "$DEPS_PREFIX/lib/libwasi_stubs.a" "$WORK_DIR/wasi_stubs.o"

export PKG_CONFIG_LIBDIR="$DEPS_PREFIX/lib/pkgconfig:$DEPS_PREFIX/share/pkgconfig"
export PKG_CONFIG_PATH=
export WASI_SDK_ROOT WASI_SYSROOT DEPS_PREFIX WASI_COMPAT_DIR
export WASI_PREFIX="$DEPS_PREFIX"
if [ -n "${WASI_CC:-}" ]; then export WASI_CC; fi
if [ -n "${WASI_CXX:-}" ]; then export WASI_CXX; fi

if [ ! -f "$WORK_DIR/build.ninja" ]; then
    log "configuring Rspamd (WASI) in $WORK_DIR"
    cmake -S "$REPO_ROOT" -B "$WORK_DIR" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$REPO_ROOT/win32/wasi-toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_PREFIX_PATH="$DEPS_PREFIX" \
        -DENABLE_SNOWBALL=OFF \
        -DENABLE_LUAJIT=OFF \
        -DENABLE_HYPERSCAN=OFF \
        -DENABLE_JEMALLOC=OFF \
        -DENABLE_BACKWARD=OFF \
        -DENABLE_CLANG_PLUGIN=OFF \
        -DLINKER_NAME=lld \
        -DENABLE_LTO=OFF \
        -DINSTALL_WEBUI=OFF \
        -DINSTALL_EXAMPLES=OFF \
        -DGPL_RSPAMD_BINARY=1 \
        -DNO_SHARED=ON \
        -DENABLE_PCRE2=ON \
        -DHAVE_ATOMIC_BUILTINS_EXITCODE=0 \
        -D_CAN_RUN_EXITCODE=1 \
        -D_CAN_RUN=1
fi

log "building rspamd-wasi-scan"
ninja -C "$WORK_DIR" -j"$(nproc 2>/dev/null || echo 4)" rspamd-wasi-scan

# Stage the runtime tree that is preopened as guest / by the host.
R="$DIST_DIR/runtime"
rm -rf "$R"
mkdir -p "$R/usr/local/etc/rspamd" \
         "$R/usr/local/share/rspamd/rules" \
         "$R/usr/local/share/rspamd/lualib" \
         "$R/usr/local/share/rspamd/lua" \
         "$R/usr/local/share/rspamd/plugins" \
         "$R/usr/local/share/rspamd/languages" \
         "$R/tmp" "$R/var/lib/rspamd" "$R/var/log/rspamd" "$R/var/run/rspamd"
cp -a "$REPO_ROOT/conf/." "$R/usr/local/etc/rspamd/"
cp -a "$REPO_ROOT/rules/." "$R/usr/local/share/rspamd/rules/"
cp -a "$REPO_ROOT/lualib/." "$R/usr/local/share/rspamd/lualib/"
if [ -d "$REPO_ROOT/src/plugins/lua" ]; then
    cp -a "$REPO_ROOT/src/plugins/lua/." "$R/usr/local/share/rspamd/plugins/"
fi
if [ -d "$REPO_ROOT/contrib/languages-data" ]; then
    cp -a "$REPO_ROOT/contrib/languages-data/." "$R/usr/local/share/rspamd/languages/"
fi
cp "$REPO_ROOT/contrib/lua-fun/fun.lua" "$R/usr/local/share/rspamd/lualib/fun.lua"
cp "$REPO_ROOT/contrib/lua-argparse/argparse.lua" "$R/usr/local/share/rspamd/lualib/argparse.lua"
cp "$REPO_ROOT/contrib/lua-lupa/lupa.lua" "$R/usr/local/share/rspamd/lualib/lupa.lua"
cp "$REPO_ROOT/contrib/lua-lpeg/lpegre.lua" "$R/usr/local/share/rspamd/lualib/lpegre.lua"

cp "$WORK_DIR/src/rspamd-wasi-scan" "$DIST_DIR/rspamd-wasi-scan.wasm"

# Provenance information for release artifacts.
UPSTREAM_COMMIT=$(git -C "$REPO_ROOT" ls-remote https://github.com/rspamd/rspamd.git refs/heads/master 2>/dev/null | awk '{print $1}' || true)
cat > "$DIST_DIR/BUILD_INFO.txt" <<EOF
wasm=rspamd-wasi-scan
target=wasm32-wasip1
wasi_sdk=$WASI_SDK_ROOT
deps=wasi-deps-v1
source_commit=$(git -C "$REPO_ROOT" rev-parse HEAD 2>/dev/null || echo unknown)
upstream_master=${UPSTREAM_COMMIT:-unknown}
built_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)
EOF

log "staged $DIST_DIR/rspamd-wasi-scan.wasm and $DIST_DIR/runtime"
