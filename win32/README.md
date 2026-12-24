# Windows build using MSYS2 (x86_64)

Rspamd can be built on Windows as an MSYS2 MSYS application (using the MSYS2
POSIX runtime, which provides `fork`, signals, `poll` and the other POSIX APIs
Rspamd relies on). The resulting `rspamd.exe` is a normal Windows executable
that needs the bundled MSYS2 runtime DLLs and runtime data directories; it does
not require MSYS2 to be installed on the target machine when shipped with the
relocatable bundle produced by `package-msys2.sh`.

## Prerequisites

Install [MSYS2](https://www.msys2.org/) and open the **MSYS2 MSYS** shell
(`MSYSTEM=MSYS`), then install the build dependencies:

```bash
pacman -S --needed --noconfirm \
  gcc make cmake ninja pkgconf glib2-devel pcre2-devel libsqlite-devel \
  icu-devel libarchive-devel openssl-devel zlib-devel perl lua \
  autoconf automake libtool patch git mingw-w64-x86_64-ragel

# libsodium is not packaged for the MSYS target, build it into /usr/local:
curl -L -o /tmp/libsodium.tar.gz \
  https://github.com/jedisct1/libsodium/releases/download/1.0.20-RELEASE/libsodium-1.0.20.tar.gz
tar -xzf /tmp/libsodium.tar.gz -C /tmp
cd /tmp/libsodium-1.0.20
./configure --prefix=/usr/local --disable-static
make -j"$(nproc)" && make install
```

## Build and package

```bash
bash win32/build-msys2.sh
bash win32/package-msys2.sh
```

The second command produces a self-contained runtime tree at
`/c/rspamd-bundle/rspamd` (about 70 MB uncompressed). Zip that directory, or let
`build-msys2.sh` stage the install first.

## Running the bundle

```powershell
# From Windows (no MSYS2 installation required)
.\rspamd\usr\bin\rspamd.exe -f -i
```

The default configuration binds the normal HTTP worker to `localhost:11333`,
the controller to `localhost:11334` and the proxy to `localhost:11332`. Logs and
state are written below `var\log\rspamd` and `var\lib\rspamd` inside the bundle.
Test a scan with:

```powershell
Invoke-WebRequest http://127.0.0.1:11333/ping -UseBasicParsing
Invoke-WebRequest http://127.0.0.1:11333/checkv2 -Method Post -InFile message.eml -ContentType application/octet-stream
```

## Portability notes

- `ENABLE_LUAJIT=OFF` is used because LuaJIT is not available for MSYS; the MSYS
  Lua 5.5 runtime is used instead.
- Hyperscan, jemalloc, backward-cpp and WebUI assets are disabled.
- The cryptobox AVX/AVX2/SSE2 `.S` files use ELF assembly directives and are
  skipped on MSYS2/Cygwin; portable C fallbacks are used.
- Internal helper libraries are built statically to avoid PE/COFF symbol
  export limitations of the shared-library build on Cygwin/MSYS.
