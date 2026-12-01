# Packages

keel's Alpine packages mirror Alpine's `musl`, `musl-dev` and `musl-utils`
split:

| Package | Contents | Installed size |
|---|---|---|
| `keel` | `libc.so` (loader + libc), `keel-loader` | about 2.3 MiB |
| `keel-dev` | headers, `libc.a`, Rust-built CRT objects, linker stubs | about 11 MiB |
| `keel-utils` | `getconf`, `getent`, `iconv`, `ldd`, `ldconfig` | about 0.7 MiB |

All three are built for `x86_64`, `aarch64` and `riscv64`.

## keel

Installs the runtime libraries under `/usr/lib/keel`:

```text
/usr/lib/keel/libc.so
/usr/lib/keel/libc.musl-<arch>.so.1 -> libc.so
/usr/bin/keel-loader
```

The `/usr/lib/keel/libc.musl-<arch>.so.1` alias lets third-party DSOs that
record the musl SONAME (notably `libgcc_s.so.1`) resolve to keel libc.

`keel-loader` is the standalone mapper for static PIE and static ELF
binaries.  Dynamic binaries use `libc.so` as their ELF interpreter.

The package also installs symlinks at the canonical musl paths:

```text
/lib/ld-musl-<arch>.so.1 -> /usr/lib/keel/libc.so
/lib/libc.musl-<arch>.so.1 -> /usr/lib/keel/libc.so
```

It declares `provides: musl`, `provides: so:libc.musl-<arch>.so.1` and
`replaces: musl`, so installing `keel` automatically purges the `musl`
package and switches the whole system (including `apk` and `/bin/sh`) to
keel.  Do not run `apk fix musl` while keel owns those paths.

## keel-dev

Development files mirror `musl-dev`:

```text
/usr/include/...            224 headers: all 217 musl-dev headers plus 7 keel extras
/usr/lib/libc.a             keel static libc
/usr/lib/crt1.o             non-PIE startup object
/usr/lib/Scrt1.o            PIE startup object
/usr/lib/rcrt1.o            static-PIE self-relocating startup object
/usr/lib/crti.o             .init/.fini prologue
/usr/lib/crtn.o             .init/.fini epilogue
/usr/lib/libc.so -> /usr/lib/keel/libc.so
/usr/lib/libm.a             empty archives, because musl/keel keeps
/usr/lib/libpthread.a       these symbols in libc
...
```

The CRT objects are generated from Rust `global_asm!` sources in `crt/` by
`scripts/build-crt.sh`; no musl C or musl object files are copied.  The
`libc.so` symlink lets `-lc` select keel libc when `keel-dev` is installed.

Static PIE is supported through the Rust-built `rcrt1.o`; static linking
works with either `-static` (static PIE) or `-static -no-pie`.  Static
constructors and initial-exec TLS are initialized by the libc startup path.

`gcc`/`g++` work after `keel-dev` replaces `musl-dev`.  `libc.so` exports a
`__tls_get_addr` entry so `libstdc++.so` links; dynamically the loader
installs its multi-module resolver before constructors, while static
executables use the single-module fallback.  Dynamic, static and static-PIE
C++ programs have been built and run.

All public headers are checked in CI against musl 1.2.6: every musl ABI macro
must be present, expand to the same tokens in C and C++, and numeric macros
must agree with the Rust implementation.  There are no allowlisted expansion
differences; the x86_64 80-bit long-double macros match musl.

`keel-dev` declares `provides: libc-dev musl-dev` and
`replaces: musl-dev`.  Because it provides the `musl-dev` name itself,
packages that depend on `musl-dev` (notably `g++` and `build-base`) are
satisfied without installing Alpine's `musl-dev`.  Installing `keel-dev`
over an existing `build-base` automatically purges `musl-dev` and keeps
`gcc`/`g++` working.  No manual removal step is needed.

## keel-utils

`keel-utils` is one Rust multicall binary, `/usr/bin/keel-utils`, with
symlinks matching `musl-utils`:

```text
/usr/bin/getconf
/usr/bin/getent
/usr/bin/iconv
/usr/bin/ldd
/sbin/ldconfig
```

The binary is statically linked, so the tools do not depend on a dynamic
loader, libc or `libgcc_s`.  All three targets link against Rust's
self-contained musl sysroot; riscv64 goes through `rust-lld` because that
target has no `crt-static-default`.  `ldd` still inspects keel and musl
binaries by parsing their ELF files.

`ldd` parses ELF files directly because keel's loader is not a command-line
interpreter; it prints dependency paths but not load addresses.  `ldconfig`
reads SONAME entries directly and does not require `scanelf`.

The package declares `provides: libc-utils musl-utils` plus the `cmd:*`
virtuals and uses `replaces: musl-utils`.  Because it provides the
`musl-utils` name itself, installing `keel-utils` on a stock Alpine image
automatically purges `musl-utils` (and its `scanelf` dependency); no manual
removal step is needed:

```sh
apk add --allow-untrusted keel-utils-<version>-r0.<arch>.apk
```

## Building packages

```sh
cargo build --release -p keel-libc --target x86_64-unknown-linux-gnu
CARGO_TARGET_X86_64_UNKNOWN_LINUX_MUSL_LINKER=musl-gcc \
  cargo build --release -p keel-rt --target x86_64-unknown-linux-musl
# ... aarch64 and riscv64 builds ...

./scripts/build-crt.sh
./scripts/build-utils.sh
./scripts/package-apk.sh
```

`scripts/build-utils.sh` builds a static musl multicall binary for each
target; riscv64 uses `rust-lld` and Rust's self-contained musl sysroot.

## Releasing

Packages are published by `.github/workflows/release.yml` on `v*` tags. The
workflow first verifies that the tag matches all three crate manifests, then
requires the existing `CI status` check for the tagged commit's `main` push
to be complete and successful. It does not start another CI run, so push the
commit to `main` and wait for CI before tagging. A missing, still-running
(beyond the gate timeout) or failed run prevents any crate or APK from being
published. The `publish` job, including every release build and APK smoke
test, only starts after that gate passes.

The multi-arch Docker image (`mengzhuo/keel-alpine:<version>`) is published by
`.github/workflows/docker.yml` when the GitHub release is published, or by
manual dispatch. It uses the `DOCKERHUB_USERNAME` and `DOCKERHUB_TOKEN`
repository secrets and builds from the release APKs.

### Signing and reproducibility

Release packages are signed with `apk mkpkg --sign-key` when the release
environment provides `APK_SIGN_KEY_B64` (an apk-tools RSA private key,
base64-encoded).  The corresponding public key is not installed by the
packages; verify the signature with your own copy of that key, or verify
`SHA256SUMS` from the GitHub release.  Without the secret the packages are
unsigned and require `--allow-untrusted`.

`SOURCE_DATE_EPOCH` is set from the tagged commit's timestamp, so the package
metadata is stable for a given commit.  The payload file mtimes and the Rust
build are not yet bit-for-bit reproducible; `SHA256SUMS` is generated per
release.
