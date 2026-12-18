# Real workload matrix

This page answers a single question: **do real, unmodified musl-linked programs
run under keel?** Thirteen applications from Alpine 3.23 are executed in two
identical chroots — one with the stock musl loader, one with keel's
`libc.so` — and the observable output is compared.

Everything below is a snapshot from **2026-11-19** on x86\_64, taken with
keel **0.1.5**, which includes the `scandir` and regex-capture fixes recorded
in the Bash and PHP reports.  The current release is **0.1.7**; re-run the
matrix to refresh these results for it.  The results are reproducible with the
commands in each report.

## Result

✅ **All thirteen workloads pass.** For every application, keel produces the
same exit status and the same relevant stdout as the musl baseline.

| Workload | Version | Status | Report | Scope |
|---|---|---:|:---:|---|
| BusyBox | 1.37.0 | ✅ | [busybox.md](workloads/busybox.md) | 304 applets available; representative set includes `sh`, `ls`, `grep`, `awk`, `sed`, `find`, `wget`, `ps` |
| curl | 8.23.0 | ✅ | [curl.md](workloads/curl.md) | `file://`, HTTP, HTTPS (OpenSSL), proxy |
| Git | 2.52.1 | ✅ | [git.md](workloads/git.md) | init, add, commit, log, diff, status, clone, fsck |
| SQLite | 3.53.4 | ✅ | [sqlite.md](workloads/sqlite.md) | SQL, WAL mode, indexes, in-memory DB |
| nginx | 1.28.3 | ✅ | [nginx.md](workloads/nginx.md) | config test, master/worker, HTTP 1.1, graceful shutdown |
| Redis | 8.4.2 | ✅ | [redis.md](workloads/redis.md) | strings, counters, lists, hashes, `SAVE`, shutdown |
| CPython | 3.12.16 | ✅ | [python.md](workloads/python.md) | pure Python, `ssl`, `sqlite3`, `ctypes`, `zlib`/`bz2`/`lzma` |
| Node.js | 24.22.3 | ✅ | [node.md](workloads/node.md) | JS runtime, `fs`, HTTP client, `zlib`, `crypto` |
| PostgreSQL | 18.7 | ✅ | [postgres.md](workloads/postgres.md) | initdb, server start/stop, DDL, DML, index, `psql` |
| Bash | 5.3.3 | ✅ | [bash.md](workloads/bash.md) | arrays, process substitution, job control, `coproc`, regex captures |
| PHP | 8.3.36 | ✅ | [php.md](workloads/php.md) | CLI, `dlopen` extensions, PCRE, OpenSSL, SQLite, `pcntl`, streams |
| Ruby | 3.4.12 | ✅ | [ruby.md](workloads/ruby.md) | threads, fibers (`libucontext`), OpenSSL, zlib, YAML, sockets |
| FFmpeg | 8.0.1 | ✅ | [ffmpeg.md](workloads/ffmpeg.md) | `libav*`, filters, threaded encode/decode, raw and MD5 output |

## Environment

- Alpine Linux **3.23.8**, x86\_64, musl 1.2.6 ABI.
- All binaries are the stock Alpine packages (`apk add`), unmodified.
- keel **0.1.5** (`cargo build --release -p keel-libc`).
- Two chroots:
  - `alpine-root`: pristine musl loader and libc.
  - `alpine-keel`: same files, but `/lib/ld-musl-x86_64.so.1` is keel's
    `libc.so`, and `/lib/libc.musl-x86_64.so.1` points at the same file.
- `/proc`, `/dev`, `/sys` and a shared `/work` directory are bind-mounted into
  both chroots. PostgreSQL runs as its package user (uid/gid 70); the other
  workloads run as root inside the chroot, as they would in a container.

## Method

1. Install the packages into a clean rootfs with `apk --root ... --initdb`.
2. Clone the rootfs; replace only the loader and libc in the second copy.
3. Run the same shell script in both chroots.
4. A workload passes when it exits 0, prints its completion marker, and the
   functional output matches the musl baseline.

The scripts use only the packaged binaries; no recompilation, no patches and no
keel-specific build flags are involved.

The same scripts live under `scripts/workloads/` and are used by CI.
`workloads-prepare` builds one Alpine rootfs in parallel with `build-and-test`,
then `workloads-matrix` runs every program in its own matrix job, all in
parallel, once both succeed.

This matrix is a smoke test.  For the programs' own test suites — CPython's
`test` package, Git's `t/` scripts and `nginx-tests` — see
[workload-suites.md](workload-suites.md).

## Function coverage

The weekly/manual `Workload coverage` workflow runs the thirteen programs,
**the upstream libc-test suites and the repository integration fixtures** under
an instrumented `libc.so` and reports which exported functions they exercised.
The real programs supply the file, process and network paths; libc-test
supplies the API and math functions that the programs never call; the fixture
suite reaches compatibility APIs that neither of them exercises. It is separate
from `ci.yml` because the instrumented library is slower and the report is
informational until a baseline is recorded.

`workloads-prepare.yml` builds the normal release `libc.so` and a second
`libc-cov.so` with:

```bash
CARGO_TARGET_DIR=/tmp/opencode/keel-cov-target \
CARGO_PROFILE_RELEASE_STRIP=none CARGO_PROFILE_RELEASE_DEBUG=1 \
RUSTFLAGS='-C instrument-coverage' \
cargo build --release -p keel-libc --target x86_64-unknown-linux-gnu \
  --features coverage
```

The `coverage` feature makes `keel`'s loader run the interpreter's own
`DT_INIT`/`DT_INIT_ARRAY` (so compiler-rt's profile constructor runs),
initializes `__environ` before constructors (so the runtime sees
`LLVM_PROFILE_FILE`), and exports the glibc-only `__strdup` alias used by
compiler-rt. None of these changes are enabled in a normal build.

Each workload job runs once under keel with
`LLVM_PROFILE_FILE=/cov/<workload>-%p-%m.profraw` and uploads its profraw
files. The `libc-test` job checks out the pinned upstream tree and runs
`scripts/libc-test-harness/run.sh all` with `LIBC_SO=libc-cov.so` and an
absolute `LLVM_PROFILE_FILE`, so every test binary writes its own profraw.
The `fixtures` job builds the workspace normally, replaces
`target/debug/libc.so` with `libc-cov.so`, and runs `cargo test --workspace`
with `LIBC_TEST_DIR` pointed at a nonexistent path (so the libc-test harness
is not run twice) and `LLVM_PROFILE_FILE` set for the fixture processes. The
report job merges all of them with `llvm-profdata`, reads the function
counts from `llvm-cov export`, and compares them with the TEXT symbols exported
by `libc.so`. To reproduce locally:

```bash
sudo ./scripts/workloads/setup-rootfs.sh /tmp/opencode/keel-workload
cp /tmp/opencode/keel-cov-target/x86_64-unknown-linux-gnu/release/libc.so \
  /tmp/opencode/keel-workload/libc-cov.so
sudo -E env COVERAGE=1 ./scripts/workloads/run-workload.sh busybox /tmp/opencode/keel-workload

mkdir -p /tmp/opencode/libc-test-cov
LIBC_TEST_DIR=/path/to/libc-test \
LIBC_SO=/tmp/opencode/keel-workload/libc-cov.so \
LLVM_PROFILE_FILE=/tmp/opencode/libc-test-cov/%p-%m.profraw \
  ./scripts/libc-test-harness/run.sh all

# Fixture suite: run this in a disposable checkout or rebuild afterwards,
# because it replaces the debug libc.so with the instrumented one.
cargo build --workspace
mkdir -p /tmp/opencode/fixtures-cov
cp /tmp/opencode/keel-workload/libc-cov.so target/debug/libc.so
touch /tmp/keel-ci-seed
LIBC_TEST_DIR=/nonexistent \
LLVM_PROFILE_FILE=/tmp/opencode/fixtures-cov/%p-%m.profraw \
  cargo test --workspace --no-fail-fast

mkdir -p /tmp/opencode/coverage-all
cp /tmp/opencode/keel-workload/cov/*.profraw /tmp/opencode/coverage-all/
cp /tmp/opencode/libc-test-cov/*.profraw /tmp/opencode/coverage-all/
cp /tmp/opencode/fixtures-cov/*.profraw /tmp/opencode/coverage-all/
./scripts/workloads/coverage-report.sh /tmp/opencode/keel-workload /tmp/opencode/coverage-all
```

The first local run (2026-11-30) exercised 429 of 1673 exported TEXT functions
(25.6%) and 31.6% of `libc/src` lines with the workloads alone, and 725 of 1673
(43.3%) with the pinned libc-test suites added. libc-test is the larger single
driver; the workload set is a smoke test, so the uncovered list is the useful
output, not the release gate.

On 2026-12-18, after adding targeted fixtures for math, stdio, POSIX/SysV IPC,
and remaining compatibility APIs, the repository fixture suite alone covered
1555 of 1675 exported TEXT functions (92.8%) and 71.4% of `libc/src` lines.
The remaining 120 uncovered exports are mostly x86\_64 long-double ABI assembly
stubs, loader/startup assembly symbols, child-process exit paths whose profiles
are not flushed, and a few privileged or legacy entry points.

`scripts/workloads/coverage-allowlist.txt` records those accepted gaps. The
report job now fails if any other exported function becomes uncovered. Static
binaries, `asm` stubs and symbol aliases cannot be instrumented and belong in
the allowlist; timing-dependent error paths can move the count by a few
functions between runs, so compare consecutive reports before updating it.

## Known issues and scope

There are **no passing-to-failing differences** in this matrix. The notes below
describe what was *not* exercised, so the matrix is not over-read:

- **nginx**: TLS termination was not exercised (plaintext HTTP only). The
  packaged OpenSSL path is covered by curl and Python.
- **PostgreSQL**: `initdb` uses `--no-locale`; client authentication is local
  (`-k /tmp`, no TCP password setup). Replication and extension loading were
  not exercised.
- **Git**: only local repositories (`init`, `clone` over `file://`); network
  transports (`git://`, SSH, HTTP) were not exercised.
- **curl**: HTTPS was tested through the lab proxy; no client certificates.
- **BusyBox**: a representative set of applets, not all 304.
- **Node.js**: exited worker threads keep their TLS mapping alive in the
  current implementation. This is deliberate: V8 retains pointers into a
  joined thread's TLS and dereferences them during teardown, so unmapping the
  block turns shutdown into `SIGSEGV`. The retained block is small
  (`TLS_TOTAL_SIZE + TCB_SIZE`, about 8 KiB per thread). It is a compatibility
  trade-off, not a functional failure.
- **Redis** prints the stock `vm.overcommit_memory` warning in the container;
  the musl baseline prints it too.
- **Bash**: the script runs non-interactively; readline line editing was not
  exercised through a TTY. Job control is limited to `set -m`, a background
  child, `kill -0` and `wait`.
- **PHP**: only the CLI SAPI and the listed extensions are installed. FPM,
  Apache, `gd`/`intl`/`zip` and other optional extensions were not exercised.
- **Ruby**: the base interpreter and its standard-library extensions are
  covered; third-party native gems were not installed.
- **FFmpeg**: a synthetic `testsrc`/`sine` encode-decode round trip; hardware
  acceleration, network protocols and real-world media containers were not
  exercised.

## Reproducing

The general shape of the setup:

```bash
# 1. Build keel (dev or release; release is what the container used)
cargo build --release -p keel-libc --target x86_64-unknown-linux-gnu

# 2. Create the pristine rootfs (Docker is only used for apk)
docker run --rm --network host -v "$PWD/alpine-root:/rootfs" alpine:3.23 \
  sh -c 'apk --root /rootfs --initdb --arch x86_64 -U --allow-untrusted \
    -X https://dl-cdn.alpinelinux.org/alpine/v3.23/main \
    -X https://dl-cdn.alpinelinux.org/alpine/v3.23/community \
    add alpine-baselayout busybox bash curl git sqlite nginx redis python3 \
        nodejs postgresql postgresql-client openssl ca-certificates \
        php83 php83-openssl php83-sqlite3 php83-pdo_sqlite php83-mbstring \
        php83-iconv php83-curl php83-phar php83-posix php83-pcntl \
        php83-sockets ruby ffmpeg'

# 3. Clone it and install keel as the runtime
cp -a alpine-root alpine-keel
mkdir -p alpine-keel/opt/keel
cp target/x86_64-unknown-linux-gnu/release/libc.so alpine-keel/opt/keel/
cp alpine-keel/lib/ld-musl-x86_64.so.1 alpine-keel/lib/ld-musl-x86_64.so.1.musl
cp alpine-keel/opt/keel/libc.so alpine-keel/lib/ld-musl-x86_64.so.1
ln -sfn /opt/keel/libc.so alpine-keel/lib/libc.musl-x86_64.so.1

# 4. Run a script in a chroot
chroot alpine-keel /bin/sh /work/busybox.sh
chroot alpine-root /bin/sh /work/busybox.sh   # baseline
```

Each report lists the exact commands and the expected output.
