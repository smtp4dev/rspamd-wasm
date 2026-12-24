#!/usr/bin/env bash
# Build Rspamd for Windows using the MSYS2 MSYS (Cygwin-compatible) runtime.
#
# Run this from an MSYS2 MSYS2 shell (MSYSTEM=MSYS) after installing the
# dependencies listed in win32/README.md and building libsodium in /usr/local.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-/c/rspamd-build}"
STAGE_DIR="${STAGE_DIR:-/c/rspamd-stage}"
RAGEL_WRAPPER="${RAGEL_WRAPPER:-/usr/local/bin/ragel-wrapper}"

if [ ! -x "$RAGEL_WRAPPER" ]; then
  mkdir -p "$(dirname "$RAGEL_WRAPPER")"
  cat > "$RAGEL_WRAPPER" <<'EOF'
#!/usr/bin/env bash
# The mingw64 Ragel binary is a native Windows executable. MSYS2 converts
# POSIX paths to Windows paths for it, but it needs the include directory
# passed explicitly and the -o argument separated.
args=()
for a in "$@"; do
  case "$a" in
    -o/*) args+=("-o" "${a#-o}") ;;
    *) args+=("$a") ;;
  esac
done
exec /mingw64/bin/ragel.exe -I/tmp/rspamd-src/src/ragel "${args[@]}"
EOF
  chmod +x "$RAGEL_WRAPPER"
fi

# Make sure the source tree used by the Ragel wrapper is the current repo.
if [ -e /tmp/rspamd-src ] && [ ! -L /tmp/rspamd-src ]; then
  rm -rf /tmp/rspamd-src
fi
ln -sfn "$(cygpath -u "$REPO_DIR")" /tmp/rspamd-src

rm -rf "$BUILD_DIR"
cmake -S /tmp/rspamd-src -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DENABLE_LUAJIT=OFF \
  -DENABLE_HYPERSCAN=OFF \
  -DENABLE_JEMALLOC=OFF \
  -DENABLE_BACKWARD=OFF \
  -DINSTALL_WEBUI=OFF \
  -DINSTALL_EXAMPLES=OFF \
  -DGPL_RSPAMD_BINARY=1 \
  -DNO_SHARED=ON \
  -DRAGEL_EXECUTABLE="$RAGEL_WRAPPER" \
  -DCMAKE_PREFIX_PATH=/usr/local \
  -DCMAKE_C_FLAGS="-DIOV_MAX=1024" \
  -DCMAKE_CXX_FLAGS="-DIOV_MAX=1024"

ninja -C "$BUILD_DIR" -j"$(nproc)"

rm -rf "$STAGE_DIR"
DESTDIR="$STAGE_DIR" ninja -C "$BUILD_DIR" install
echo "Rspamd built and staged successfully."
echo "  Build: $BUILD_DIR"
echo "  Stage: $STAGE_DIR"
