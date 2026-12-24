#!/usr/bin/env bash
# Create a relocatable Windows runtime bundle from the staged MSYS2 build.
# The output directory can be zipped and extracted anywhere on Windows.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
REPO_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
STAGE_DIR="${STAGE_DIR:-/c/rspamd-stage}"
OUT_DIR="${OUT_DIR:-/c/rspamd-bundle/rspamd}"
PREFIX_DIR="${PREFIX_DIR:-/usr/local}"

rm -rf "$(dirname "$OUT_DIR")"
mkdir -p "$OUT_DIR/usr/bin" "$OUT_DIR/usr/local/bin" "$OUT_DIR/usr/local/etc" \
  "$OUT_DIR/usr/local/share" "$OUT_DIR/var/log/rspamd" "$OUT_DIR/var/lib/rspamd" \
  "$OUT_DIR/var/run/rspamd" "$OUT_DIR/licenses"

# The executable must sit next to msys-2.0.dll so Windows can load the MSYS
# runtime and the runtime determines the bundle root from this directory.
cp "$PREFIX_DIR/bin/rspamd.exe" "$OUT_DIR/usr/bin/"
cp "$PREFIX_DIR/bin/cygsodium-26.dll" "$OUT_DIR/usr/bin/"
cp -a "$STAGE_DIR/usr/local/etc/rspamd" "$OUT_DIR/usr/local/etc/rspamd"
cp -a "$STAGE_DIR/usr/local/share/rspamd" "$OUT_DIR/usr/local/share/rspamd"

ldd "$PREFIX_DIR/bin/rspamd.exe" | awk '/msys-.*\.dll/ {print $3}' | sort -u | while read -r dll; do
  cp "$dll" "$OUT_DIR/usr/bin/"
done

# Pull in transitive MSYS runtime DLL dependencies.
for _ in 1 2 3; do
  for dll in "$OUT_DIR"/usr/bin/*.dll; do
    ldd "$dll" 2>/dev/null | awk '/msys-.*\.dll/ {print $3}' | sort -u | while read -r dep; do
      base="$(basename "$dep")"
      if [ ! -f "$OUT_DIR/usr/bin/$base" ]; then
        cp "$dep" "$OUT_DIR/usr/bin/"
      fi
    done
  done
done

cp "$REPO_DIR/LICENSE.md" "$OUT_DIR/licenses/Rspamd-LICENSE.md"
cp "$REPO_DIR/README.md" "$OUT_DIR/licenses/Rspamd-README.md"

strip "$OUT_DIR/usr/bin/rspamd.exe" 2>/dev/null || true
echo "Runtime bundle created at $OUT_DIR"
du -sh "$OUT_DIR"
