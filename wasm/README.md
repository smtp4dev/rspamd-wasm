# Rspamd on WebAssembly (WASI) + Wasmtime host

This directory contains the reproducible build, runtime packaging, Wasmtime host and
upstream-tracking automation for a **single-process Rspamd scanner compiled to
`wasm32-wasip1`**.

The fork [`smtp4dev/rspamd-wasm`](https://github.com/smtp4dev/rspamd-wasm) branch is
`wasm-wasi`, based on Rspamd `master` (currently 4.3.x). The WASI port builds the normal Rspamd libraries
(regexp, mime, html, lua, stat-less scoring, DKIM crypto primitives, ICU, PCRE2,
OpenSSL, SQLite, GLib, libarchive, Lua 5.4) and a small `rspamd-wasi-scan`
command module. It reads one RFC 5322 message on stdin, loads a staged copy of the
usual Rspamd rules/lualib/plugins tree from a preopened directory, processes the
task, and writes the `/checkv2`-style UCL/JSON result to stdout.

## What works

- Header/body/HTML/MIME parsing, regexp rules, Lua rules and composites.
- Scores, required score, action, thresholds, messages, nonzero `symbols`.
- Offline operation inside WASI: no sockets, DNS, Redis, fork/exec or worker
  processes. Network-dependent plugins skip cleanly; config parsing uses a numeric
  IPv4/localhost resolver stub and an offline DNS resolver (`r->r == NULL`).
- Sample results from the smoke test (fresh build, envelope headers supplied):
  - benign test message: `no action`, low score;
  - `html_phishing.eml`: `reject`;
  - `advance_fee_fraud.eml`: `add header`.

## Build

Pinned toolchain and dependency stack:

- official **wasi-sdk 35** (`clang 23`, `wasm32-wasip1`, standard Wasm exceptions);
- prebuilt static dependency prefix published as release asset
  [`wasi-deps-v1/wasi-prefix.tar.gz`](https://github.com/smtp4dev/rspamd-wasm/releases/download/wasi-deps-v1/wasi-prefix.tar.gz).

The dependency prefix contains static libraries built from these pinned sources:
zlib 1.3.1, PCRE2 10.45, OpenSSL 3.6.5 (no-sock/no-threads), ICU 78.3 (data symbol
fixed for single wasm object), Lua 5.4.7 (compiled as C++ with Wasm exceptions),
SQLite 3.45.1, libsodium 1.0.20, libarchive 3.7.7 and GLib 2.82.4. Build helpers
for those libraries live beside the compatibility files in `win32/wasi-*`.

```sh
# On Linux with wasi-sdk at /opt/wasi-sdk-official:
# downloads wasi-prefix.tar.gz into /opt automatically if absent
bash wasm/build.sh
# output:
#   dist-wasi/rspamd-wasi-scan.wasm
#   dist-wasi/runtime/usr/local/{etc/rspamd,share/rspamd/{rules,lualib,lua,plugins,languages}}
#   dist-wasi/BUILD_INFO.txt
```

`wasm/build.sh` rebuilds the project-owned `libwasi_stubs.a` from
`win32/wasi_stubs.c` on every run, so changes to the compatibility stubs are never
lost in a cached dependency prefix. Rspamd WASI source adjustments are guarded by
`__wasi__` in the usual tree (`cmake/`, `contrib/libev`, `contrib/libucl`,
`contrib/lc-btrie`, `src/libcryptobox`, `src/libutil`, `src/libserver/logger`,
`src/wasi_scan.c`, `src/CMakeLists.txt`) so non-WASI builds are unaffected.

## Host (Wasmtime)

`wasm/host-dotnet` is a .NET 10 host embedding **Wasmtime 48** (NuGet `Wasmtime`).
It compiles the module once, enables the WebAssembly exceptions proposal, and for
each request configures a fresh WASI store with:

- guest `/` preopened read-only to the staged runtime tree;
- stdin/stdout/stderr redirected to per-request temporary files;
- scanner arguments (`--config`, `--from`, `--rcpt`, `--helo`, `--ip`, ...).

Modes:

```sh
# CLI scan (stdin -> JSON stdout)
dotnet run --project wasm/host-dotnet -c Release -- scan \
  --wasm dist-wasi/rspamd-wasi-scan.wasm --runtime dist-wasi/runtime \
  --from sender@example.com --rcpt recipient@example.com < message.eml > result.json

# HTTP server compatible with smtp4dev's RspamdService (POST /checkv2)
dotnet run --project wasm/host-dotnet -c Release -- serve \
  --wasm dist-wasi/rspamd-wasi-scan.wasm --runtime dist-wasi/runtime \
  --listen http://127.0.0.1:11333
```

Headers accepted on `/checkv2`: `From`, `Rcpt`, `Helo`, `Ip`, `Hostname`,
`Queue-Id`. `/ping` and `/healthy` return `{"success":true}`. smtp4dev embeds the
same scanner in-process with Wasmtime (`WasmRspamdScanner`); this standalone host
remains useful for testing and for serving `/checkv2` over HTTP. The same JSON
field names (`score`, `required_score`, `action`, `is_skipped`,
`symbols[*].score`) are returned.

Build and smoke-test the host:

```sh
dotnet publish wasm/host-dotnet/RspamdWasmHost.csproj -c Release -o dist-wasi/host
python3 wasm/smoke-test.py \
  --host-dll dist-wasi/host/RspamdWasmHost.dll \
  --wasm dist-wasi/rspamd-wasi-scan.wasm \
  --runtime dist-wasi/runtime --source-dir .
```

## Automation and upstream tracking

- `.github/workflows/wasi-build.yml` builds the wasm scanner + runtime, publishes
  and builds the Wasmtime host, runs `wasm/smoke-test.py`, uploads the
  `rspamd-wasi-runtime` artifact, and publishes a GitHub release when a
  `wasi-runtime-*` tag is pushed. The WASI runtime bundle is universal and is used
  for all smtp4dev platforms; there are no platform-specific Rspamd runtime packs.
- `.github/workflows/wasi-upstream-sync.yml` runs weekly (and on manual dispatch):
  it fetches `https://github.com/rspamd/rspamd.git` `master`, checks whether the
  fork branch `wasm-wasi` is behind, merges upstream when it can fast-forward/merge
  cleanly, pushes the merge, and dispatches the WASI build workflow. If the merge
  conflicts, the workflow fails with the upstream SHA and leaves `wasm-wasi`
  unchanged for a manual resolution.

The build is intentionally split so upstream Rspamd changes can be rebuilt without
rebuilding the heavy dependency prefix; bumping a dependency means publishing a
new `wasi-deps-vN` release and updating `WASI_DEPS_URL` in `wasm/build.sh` and the
workflow.

## Limits of this port

WASI preview1 has no network stack, process creation, signals, or shared memory.
This port therefore provides deterministic offline stubs for sockets, fork/exec,
Redis and user/group lookups. DNS-dependent rules (SPF/DKIM/DMARC/RBL/fuzzy) cannot
resolve and are skipped; they do not fail a scan. A future networked deployment
would require WASI Preview 2 sockets or a host-side resolver/Redis bridge.
