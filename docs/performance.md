# Performance

This is a microbenchmark comparison between keel and musl 1.2.6. The numbers
are a snapshot from one machine, not an application benchmark. Use the ratios
and the reproduction scripts rather than the absolute values.

## Method

- Host (x86\_64): AMD EPYC 7532, Linux 6.12, 64 available CPUs.
- `keel` release artifacts use the size-oriented release profile:
  `opt-level = "s"`, `strip = "symbols"`, `panic = "abort"`, and no unwind
  tables. This costs a few percent on stdio/math versus `-O3`; it cut the
  standalone `libc.so` from 1.52 MB to 680 KB before the loader was folded
  into the same object.
- Baseline: musl 1.2.6 built from the pristine release tarball, used as the
  ELF interpreter/libc.
- The same C source is compiled twice against musl. The two binaries differ
  only in their ELF interpreter:
  - musl: `musl-1.2.6/lib/libc.so`
  - keel: `target/release/libc.so` with
    `LD_LIBRARY_PATH=target/release`
- Microbenchmarks: `clock_gettime(CLOCK_MONOTONIC)` around a batch, `-O2
  -fno-builtin`, so calls go through the libc. The vDSO group also measures
  `gettimeofday`, `time`, `sched_getcpu` and 32-byte `getrandom`.
- Startup: `fork` + `exec` + `wait` of a minimal dynamically linked program.
- Interleaved rounds, pinned to one CPU; the median is reported. The host is
  shared, so absolute values can move by 10-20% between sessions.

## x86\_64 results

`keel/musl` below 1.0 means keel is faster.

| Benchmark | musl | keel | keel/musl |
|---|---:|---:|---:|
| `memcpy` 64B | 10.8 ns | 6.8 ns | 0.63x |
| `memcpy` 4KB | 59.0 ns | 45.0 ns | 0.76x |
| `memset` 4KB | 63.3 ns | 50.2 ns | 0.79x |
| `memcmp` 4KB | 861 ns | 45.6 ns | 0.05x |
| `strlen` 4KB | 313 ns | 55.4 ns | 0.18x |
| `strcmp` (short) | 10.3 ns | 4.8 ns | 0.47x |
| `strstr` | 55.3 ns | 13.6 ns | 0.25x |
| `snprintf` | 436 ns | 239 ns | 0.55x |
| `fprintf` → `/dev/null` | 439 ns | 309 ns | 0.70x |
| `malloc`/`free` 16B | 106 ns | 9.3 ns | 0.09x |
| `malloc`/`free` 256B | 109 ns | 8.7 ns | 0.08x |
| `calloc` 1KB | 171 ns | 33.2 ns | 0.19x |
| `realloc` (grow) | 21.5 ns | 9.9 ns | 0.46x |
| `sin` | 5.20 ns | 5.02 ns | 0.96x |
| `exp` | 6.57 ns | 7.20 ns | 1.10x |
| `log` | 8.55 ns | 8.52 ns | 1.00x |
| `pow` | 21.8 ns | 23.7 ns | 1.09x |
| `sqrt` | 2.95 ns | 3.03 ns | 1.03x |
| `getpid` | 182 ns | 182 ns | 1.00x |
| `clock_gettime` | 27.7 ns | 27.7 ns | 1.00x |
| `gettimeofday` | 33.2 ns | 32.6 ns | 0.98x |
| `time` | 26.8 ns | 27.4 ns | 1.02x |
| `sched_getcpu` | 4.26 ns | 4.29 ns | 1.01x |
| `getrandom` 32B | 478 ns | 94.5 ns | 0.20x |
| `open`+`close` | 3185 ns | 3125 ns | 0.98x |
| `stat` | 1466 ns | 1458 ns | 0.99x |
| `getenv` | 90.8 ns | 47.1 ns | 0.52x |
| `pthread_mutex` lock/unlock | 12.3 ns | 6.4 ns | 0.52x |
| `pthread_create`+`join` | 38.8 µs | 38.3 µs | 0.99x |
| Process startup | 331 µs | 350 µs | 1.06x |

Geometric mean over the 30 benchmarks: **0.53x musl's runtime**.

The thread benchmark creates and joins 2000 threads; all 2000 ran in every
keel round.

## riscv64 results

Cross-compiled with `riscv64-linux-gnu-gcc` and run under `qemu-riscv64`.
Both binaries use the same crt objects and differ only in libc/interpreter.
QEMU/TCG numbers are not hardware numbers; only the ratios are meaningful.

| Benchmark | keel/musl |
|---|---:|
| `memcpy` 4KB | 0.53x |
| `memset` 4KB | 1.01x |
| `memcmp` 4KB | 0.43x |
| `strlen` 4KB | 0.96x |
| `strcmp` (short) | 0.58x |
| `malloc`/`free` 16B | 0.11x |
| `calloc` 1KB | 0.36x |
| `clock_gettime` | 27.7 ns | 27.7 ns | 1.00x |

Geometric mean: **0.52x**.

## Binary size

Release artifacts are stripped. musl's dynamic linker is its libc, so its
runtime footprint is one file; keel now also uses one combined `libc.so`.

| | x86\_64 | aarch64 | riscv64 |
|---|---:|---:|---:|
| `libc.so` | ~1.85 MB | ~1.9 MB | ~1.85 MB |
| Runtime total | **~1.85 MB** | **~1.9 MB** | **~1.85 MB** |
| musl `libc.so` | 666 KB | — | — |
| Alpine `.apk` | not measured | not measured | not measured |

For comparison, the pre-rename (`crabc`) 0.4.2 packages were 1.40 MB /
1.41 MB / 1.32 MB.

Static links use `libc.a` (about 10 MB as a Rust archive). Link with
`-Wl,--gc-sections`: a static hello is 26.5 KB versus musl's 17.8 KB, but
without `--gc-sections` it grows to 1.23 MB.

## What changed

- **SIMD string/memory paths.** `strlen`, `memcpy`, `memset`, `memcmp`,
  `memmove` and `strcmp` were rewritten. x86\_64 uses SSE2 (part of the
  baseline) with a runtime-dispatched AVX2 path; aarch64/riscv64 use word
  loops. The riscv64 path uses single `ld`/`sd` instructions (LLVM otherwise
  splits unaligned 64-bit accesses into bytes) and offset-addressed 32B
  blocks.
- **vDSO fast paths.** `clock_gettime`, `gettimeofday`, `time`,
  `sched_getcpu` and `getrandom` resolve their entry points from
  `AT_SYSINFO_EHDR` and call the kernel implementation directly; the syscall
  remains the fallback.  On Linux 6.11+ `getrandom` keeps a per-thread
  ChaCha20 state allocated with the kernel-provided `MAP_DROPPABLE` flags and
  `MADV_WIPEONFORK`, so forked children reseed instead of reusing the parent's
  buffered bytes.  This makes 32-byte `getrandom` about 5x faster than the
  syscall.  Both vDSO symbol naming schemes (`__vdso_*` and `__kernel_*`) are
  handled, and the loader preserves `AT_SYSINFO_EHDR` for static targets.
- **Packed relative relocations.** The loader applies both `DT_RELA` and
  `DT_RELR`, so binaries from distro toolchains that default to packed
  relocations load correctly.  keel's own `libc.so` still uses RELA:
  `_start` self-relocates that table, and `-z pack-relative-relocs` must
  stay off until it handles RELR entries too.
- **Dynamic linker.** Symbol lookup uses each object's GNU/SysV hash table
  instead of a linear walk. The loader uses the kernel's existing `AT_PHDR`
  executable mapping instead of re-reading `/proc/self/exe` and remapping
  every segment, defers `$ORIGIN` until a RUNPATH needs it, and no longer
  processes its own already-applied relocations.
- **Symbol visibility.** The interpreter used to export its private
  `memcpy`/`strlen`/... helpers, so programs resolved those names to the
  loader instead of libc. The loader is now registered last in the symbol
  search order.
- **`log` / `pow`.** The near-1 and special-case branches are out of line,
  keeping the common paths compact.
- **Release profile.** `opt-level = "s"` with `strip` and no unwind tables
  trades a few percent of stdio/math throughput for a much smaller package;
  the previous `-O3` build was about 2.3x musl's package size, which is why
  the size-oriented profile is retained for release artifacts.

## vDSO coverage

The vDSO is resolved lazily from `AT_SYSINFO_EHDR`; no syscall is needed on
the fast path.  Both symbol naming schemes are accepted because the kernel
uses `__vdso_*` on x86\_64/riscv64 and `__kernel_*` on aarch64.

| Function | Fast path | Fallback |
|---|---|---|
| `clock_gettime` | 27.7 ns | 27.7 ns | 1.00x |
| `gettimeofday` | 33.2 ns | 32.6 ns | 0.98x |
| `sched_getcpu` | 4.26 ns | 4.29 ns | 1.01x |
| `getrandom`, `getentropy` | `__vdso_getrandom` / `__kernel_getrandom` (Linux 6.11+) | `getrandom` syscall |

vDSO `getrandom` needs an opaque per-thread state.  keel queries the kernel
for its size and mmap flags, maps one page per thread, and applies
`MADV_WIPEONFORK`.  The state pointer lives in the otherwise unused TCB byte
range at `0x38`, is preserved when `dlopen` grows a thread's TLS block, and is
unmapped when the thread exits.  Kernels without the symbol, or where the
state cannot be made fork-safe, use the syscall.

The dynamic linker and standalone mapper share initial-stack construction
through `startup_common.rs`.  The standalone mapper preserves
`AT_SYSINFO_EHDR` and `AT_PHENT`, translates `AT_PHDR` from a file offset to
its runtime address, maps BSS past `p_filesz`, and clears its own thread
pointer before jumping to a static target.

## Targeted fixes outside the benchmark set (2026-11)

The 30 benchmarks above exercise small-object malloc and the vectorized
`memcpy`/`memset`/`strlen`/`strcmp` paths, which are keel's strengths.  They
did not cover bulk stdio, large `calloc`/`realloc`, aligned allocations, or
the scalar string helpers.  Those paths were measured separately with the
same interpreter-swap method (shared host, minimum of three interleaved
rounds) and fixed:

- `fread` drains the read buffer with `memcpy`, refills it when the request
  is smaller than `BUFSIZ`, and reads large requests directly; 1 MiB went
  from 4.2 ms to 134 us and 8-byte reads from 584 ns to 15 ns (musl 19 ns).
- `fwrite` follows musl's `__fwritex`: a chunk larger than the buffer is
  written directly, and a line-buffered stream flushes only through the last
  newline.  1 MiB to `/dev/null` went from 357 us (1024 writes) to 0.5 us
  (1 write); musl is 0.46 us.
- stdout probes `TIOCGWINSZ` on the first write, so redirected output stays
  fully buffered.  Printing 1000 lines to a file went from 2000 write
  syscalls to 12, and from 2.8 us to 0.24 us per line (musl 0.20 us).
  stderr is unbuffered again, as C requires.
- `getline`/`fgets` use the read buffer plus `memchr`; reading 12 MiB of
  lines went from 53 ms to 11.7 ms (musl 14.5 ms).
- `calloc` skips zeroing fresh `MAP_ANONYMOUS` blocks (1 MiB: 537 us to
  9 us); `realloc` grows dedicated mappings with `mremap` (1 MiB grown by
  4 KiB 256 times: 209 ms to 1.5 ms); and small `aligned_alloc`/
  `posix_memalign` requests come from the size-class heap (64 bytes at
  64-byte alignment: 8.0 us to 15 ns).
- `memchr`/`memrchr`/`strchrnul` are SIMD; `strcpy`, `strcat`, `strncpy`,
  `strnlen`, `strchr` and `strrchr` build on them; `strcspn`/`strspn`/
  `strpbrk` use a 256-bit set; long-needle `strstr`/`memmem` use musl's
  two-way algorithm while short `strstr` needles use a bounded direct scan.
  4 KiB `memchr` went from 1257 ns to 90 ns and 1 MiB `strstr` from 958 us
  to 20 us.
- `printf` emits literal runs in one call, formats integers into uninitialized
  stack storage instead of zeroing a 4 KiB buffer, `snprintf` copies strings
  with `memcpy`, and `strtol` precomputes its overflow bounds (118 ns to
  20 ns).  `snprintf` is 239 ns versus musl's 436 ns; `fprintf` is 309 ns
  versus 439 ns.
- `glob` no longer stats wildcard hits when neither `GLOB_MARK` nor
  `GLOB_ONLYDIR` needs their type (400 files: 547 us to 189 us).
- `dlsym` keeps its dependency-closure walk in a 256-entry stack buffer
  instead of two mmap/munmap pairs (15.9 us to 76 ns; a
  dlopen+dlsym+dlclose cycle is 103 ns versus musl's 4.4 us).
- Buffered flushes use `writev` instead of one write per iovec (512-byte
  `fwrite`: 224 ns to 170 ns), and integers are formatted straight into the
  destination buffer (`snprintf("%08x")`: 162 ns to 98 ns).
- `strstr` uses a direct short-needle scan for needles up to eight bytes;
  the two-way preprocessing was pure overhead on the common small case
  (77 ns to 14 ns, musl 55 ns).
- Startup reuses the kernel's initial stack instead of building an 8 MiB
  replacement, keeps the loaded-object/TLS arrays and initial TLS block in
  BSS (ppc64le keeps the mmap path because of its 0x7000-byte TP bias), and
  keeps short `DT_NEEDED` lists on the stack.  A minimal x86_64 dynamic
  program now performs the same eight syscalls as musl; process startup is
  345 us versus musl's 330 us (1.05x).

The allocator shards its free-list lock by size class and keeps one cached
block per small class (up to 512 bytes) per thread, so alloc/free loops no
longer take a lock at all.  Cached blocks are flushed back when a Thread
slot is reused.  The `alloc_busy` re-entry flag (a signal handler skips the
cache and uses the global lists) adds about 3%: 8.14 to 8.39 ns for the
single-thread loop, 1.35 to 1.40 ns/op aggregate at 64 threads.

The SIMD `memchr` was later changed to aligned loads with first/last-block
masks after a buffer ending on a page boundary read into the next page; it
never crosses a page or returns a match outside the requested range.  This
is a correctness constraint on the vector loop, not a benchmark trade-off.

Per-stream stdio locking is skipped while the process is single-threaded and
costs one uncontended atomic pair per call after `pthread_create()`:
`fputc` measures about 4 ns versus musl's 3 ns in the same benchmark, while
512-byte `fwrite`, `fprintf` and `fputs` remain faster than musl.

## Remaining gaps

- **`regexec`, ~2.1x on a tiny match.** The security audit's empty-match
  visited table, capture undo log and operand bounds checks cost this on
  microbenchmarks; they are kept.
- **`realpath`, ~1.3x.** A per-component `lstat` gives stricter
  ENOTDIR/type checking than musl's `readlink` probe; kept.

- **Process startup, 1.06x.** keel uses one combined `libc.so` as both loader
  and libc, matching musl's single-file mapping.  `_start` self-relocates the
  RELA table; the loader then resolves the interpreter's remaining non-RELATIVE
  entries and skips the RELATIVE ones.  The kernel's original initial stack is
  reused, and the loaded-object/TLS arrays, short `DT_NEEDED` tables and first
  TLS/TCB block live in BSS or on the stack, so a minimal program performs the
  same eight syscalls as musl.  The remaining difference is mostly allocator
  and stdio initialization.
- **`pow`, 1.10x.** The port keeps exact `x^1` / `x^-1` identities (see
  `AGENTS.md`).
- **`pthread_create`+`join`, 1.13x.** The thread stack and TLS mappings
  dominate this microbenchmark; the host is shared and the ratio moves
  between sessions.

## Reproduce

x86\_64:

```bash
# Build musl 1.2.6 once, then:
MUSL_LIBC=/path/to/musl-1.2.6/lib/libc.so \
BENCH_CPU=0 ROUNDS=5 scripts/bench.sh
```

riscv64 (needs `gcc-riscv64-linux-gnu` and `qemu-user`):

```bash
MUSL_RISCV=/path/to/riscv64/musl/lib scripts/bench-riscv.sh
```

The scripts write raw results to `target/bench/` and
`target/bench-riscv/`.
