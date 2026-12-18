# Known limitations

keel implements the musl 1.2.6 public symbol surface, but it is still
experimental (`0.1.x`).  This page records behaviours that are intentionally
different from musl or currently simplified, so they are not mistaken for
regressions.  It is not an exhaustive security review.

## stdio and formatting

- **printf width and precision are capped.**  To keep the formatter's stack
  buffers bounded, width is capped at 4096, integer precision at 1022,
  `%f`/`%a` precision at 1099, and `%e`/`%g` precision at 18.  Larger values
  are clamped; `snprintf` counts the clamped output.  This prevents stack
  overflows on attacker-controlled `*` width/precision, but differs from C
  for extreme values.

## Port status

- **powerpc64le and loongarch64 are bring-up targets.**  Both build a
  working `libc.so`, startup objects and standalone loader, and pass the
  `scripts/cross-smoke.sh` fixture set under qemu-user (including pthreads,
  TLS, `dlopen`, `setjmp`, fenv and math).  They have not been validated on
  native hardware, and the release workflow and APK packaging still list
  only x86\_64, aarch64 and riscv64.  `libc.so` for these targets is linked
  with the cross GCC driver because the stable musl Rust targets cannot emit
  a cdylib.
- **powerpc64le follows ELFv2's `TP_OFFSET`/`DTP_OFFSET` bias.**  The thread
  pointer sits 0x7000 bytes above the TLS variable area and DTP-relative
  pointers carry an 0x8000 bias, matching the ABI the static linker assumes.

## Threading

- **`dlopen()` rejects initial-exec TLS that resolves to a post-startup
  module once another thread exists.**  The main thread's block can still be
  extended while the process is single-threaded, and threads created after
  the load use the new layout; after that, the static TP offset cannot be
  fixed in existing threads, so `dlopen` fails with `initial-exec TLS
  resolves to a dynamic definition`.  musl rejects the module in all cases;
  glibc reserves a static TLS surplus so it can always load.  Global-dynamic
  and TLSDESC TLS are unaffected and work in threads created before the
  load.
- **`/etc/hosts` and service-database lookups serialize on a resolver lock.**
  DNS queries and reverse lookups run concurrently; only the short static
  `/etc/hosts` and `/etc/services` parses are serialized, so this is a
  throughput detail rather than a correctness restriction.
- **`fork()` in a multithreaded process is only portable for
  async-signal-safe calls in the child.**  keel resets its allocator,
  random, stdio, `fgetln`, resolver, AIO and semaphore-table locks so the
  common fork-and-continue patterns do not deadlock.  A fork that interrupts
  an in-flight resolver/AIO update can still observe that module's partially
  updated state, so use `fork()` followed by `exec` when possible.
- **`malloc`/`free` are not async-signal-safe.**  The per-thread small-object
  cache uses a per-thread busy flag so a signal handler falls back to the
  global free lists instead of racing a half-updated cache, but allocation
  from a signal handler still has the same reentrancy hazard as musl.  Each
  thread must own its TCB; a raw `clone(CLONE_VM)` that shares a parent's
  TCB would also share its cache.  A non-local exit (`siglongjmp`) out of
  the cache leaves the busy flag set, so that thread permanently uses the
  global lists.  The child of `fork()` keeps the flag on purpose: a fork
  from a signal handler that interrupted the cache fast path leaves the
  interrupted frame owning its cached block until it resumes and clears
  the flag.  A reused Thread slot is flushed under the allocator shard lock
  in `pthread_create()`, so allocating from a signal handler during thread
  creation can still spin.
- **stdio locks are per-stream.**  `fgetc`, `fputc`, `fread`, `fwrite`,
  `fgets`, `getline`, `printf`/`scanf` and their wide equivalents take the
  recursive `FILE` lock, shared with `flockfile`/`funlockfile`.  `fopen`,
  `fclose` and `fflush(NULL)` also serialize the open-file list.  A `FILE`
  must not be closed while another thread is still using it; that is the
  same POSIX rule as for any other implementation.
- **`lrand48()` and the rest of the `*rand48` family are process-global.**
  musl does not lock this state either, so callers must serialize those
  functions themselves.  `random`/`srandom`/`initstate`/`setstate` are
  serialized by keel with a spin lock, matching musl.

## Locale and wide characters

- **Locale data is minimal.**  `setlocale` recognizes `C`, `POSIX` and a
  UTF-8 ctype mode; there is no locale database, collation data, monetary
  formatting or localized time formatting beyond the C locale.
- **The default C locale decodes UTF-8.**  `mbrtowc`/`wcrtomb` accept valid
  UTF-8 sequences where musl's C locale reports `EILSEQ`.  Applications that
  require byte-for-byte C-locale semantics must validate non-ASCII input
  themselves; locale conversion is not a security boundary.
- **`iconv` supports a fixed encoding set.**  UTF-8/16/32, ASCII, the
  ISO-8859 family, Windows-1251/1252, KOI8-R, GBK/GB2312, Big5, EUC-JP and
  Shift-JIS are implemented; other musl charmaps are not available.

## Process and file APIs

- **The base page size is hardcoded to 4096.**  `getpagesize` and
  `sysconf(_SC_PAGE_SIZE)` do not query `AT_PAGESZ`, so they are wrong on
  aarch64/riscv64 kernels configured with 16 KiB or 64 KiB pages.
- **`fnmatch` rejects long components.**  Path components longer than 1024
  bytes return `FNM_NOMATCH` instead of being matched with a heap buffer.
- **`glob` drops a literal trailing slash and does not filter `*/` to
  directories.**  `glob("dir/*/", 0)` returns every entry, and
  `glob("dir/sub/", 0)` returns `dir/sub`.  `GLOB_MARK` decides
  directory-ness with `lstat`, so a symlink to a directory is not marked
  with `/`.  `GLOB_ONLYDIR` and `GLOB_BRACE` use keel's header values
  (`0x200` and `0x800`); glibc uses `0x2000` and `0x400`, so a binary built
  against glibc headers will not get the intended semantics (musl does not
  define `GLOB_ONLYDIR`).  These differ from musl/glibc but are not memory
  safety issues.
- **`wordexp` supports a subset of shell parameter expansion.**  `$VAR`,
  `${VAR}`, `$$`, command substitution and globbing work; `${VAR:-word}`,
  `${VAR:+word}`, `$?` and positional parameters are not expanded.

## Loader

- **The standalone `keel` mapper drops the environment.**  It builds an
  `argv` and auxiliary vector for the target but gives it an empty `envp`.
  Dynamic binaries using `libc.so` as the interpreter are not affected.
- **The standalone mapper shares ELF parsing, mapping and startup with the
  dynamic linker, but not symbol relocation.**  Static executables have no
  dynamic symbol table, so the mapper only applies RELATIVE and RELR
  relocations.
- **`dlclose` does not unload.**  It validates the handle but does not unmap
  objects or run `DT_FINI`/`DT_FINI_ARRAY`, matching musl's behaviour.
- **`RTLD_DEEPBIND` is not provided.**  It is not part of musl's API.
- **The loader applies every dynamic relocation type musl handles on the
  supported architectures.**  RELA and RELR tables, `COPY`, `GLOB_DAT`,
  `JUMP_SLOT`, `R_*_ADDR64`/`R_*_64`, TLS `DTPMOD`/`DTPREL`/`TPREL`, and
  TLSDESC (aarch64, x86\_64, riscv64, loongarch64) are supported;
  powerpc64le also applies `R_PPC64_UADDR64` and x86\_64 applies
  `R_X86_64_PC32`.  IFUNC (`R_*_IRELATIVE`) is not supported, matching
  musl.
- **PLT relocations are bound eagerly.**  `RTLD_LAZY` behaves like
  `RTLD_NOW`; both are valid ABI behaviour, but the loader does not defer
  `JUMP_SLOT` resolution.

## Regular expressions

- **The regex engine implements POSIX BRE/ERE matching and capture groups,
  but not backreferences, interval expressions (`{m,n}`) or
  collating/equivalence classes.**  `REG_NEWLINE` is accepted but does not
  change `^`/`$` or `.` handling.  Braces are matched literally, so a pattern
  such as `^[0-9]{4}$` does not mean "exactly four digits".  Patterns outside
  this subset may compile differently from musl.
- **Unanchored matches use leftmost-first rather than leftmost-longest
  selection.**  For example `(a|ab)*` against `"ab"` returns the `[0,1]`
  match instead of musl's `[0,2]`; anchored forms (`^(a|ab)*$`) and the
  common cases agree.  The engine is a backtracking VM with an empty-loop
  guard, not musl's parallel TNFA.

## Math

- **x86\_64 `long double` uses the 80-bit ABI but computes through `f64`.**
  Stock x86\_64 C code passes `long double` as a 16-byte stack object, returns
  it in x87 `ST(0)`, and reads `%L` varargs from 16-byte slots.  keel matches
  that ABI via `libc/src/f80.rs` and the naked entry points in
  `libc/src/ld80_abi.rs`, but every value is narrowed to `f64` internally.
  This makes stock binaries such as GNU coreutils, bash and redis work, while
  losing precision and exponent range beyond `f64`; long-double math and
  `strtold` tests that need a 64-bit significand are skipped.  The conversion
  can also raise an extra INEXACT flag on the x87 stack, so long-double
  libc-test fenv checks are not expected to match musl.
- **The `long double complex` entry points do not implement the long-double ABI.**
  `cabsl` through `catanhl` are exported as aliases of the double-complex
  implementations, whose `(double, double)` calling convention does not match
  C's `_Complex long double` arguments or return values.  Use the `double` or
  `float` complex variants until proper long-double wrappers are added.
- **Some f32/f64 math functions delegate to the `libm` crate.**  This is
  deliberate where libm matches musl's fenv and last-bit behavior.  `log*`,
  `pow*`, `sin*`/`cos*`/`tan*`, `lgamma*`, `tgamma*`, `y0`, `sinh*`,
  `exp`/`expf` and `round*` keep local ports because libm changes observable
  flags or results there.
- **128-bit long-double math computes through `f64`.**  aarch64, riscv64
  and loongarch64 use IEEE binary128 and powerpc64le uses IBM double-double;
  the function signatures match those ABIs, but `math_long_double.rs`,
  `strtold` and `printf`'s `%Lf` convert through `f64`, so results lose
  precision and range beyond double.
- **powerpc64le follows the IBM double-double long-double ABI.**  This is
  the historical ppc64le default and what musl toolchains built with GCC 14
  or older use.  GCC configured with `--with-long-double-format=ieee`
  (Ubuntu 26.04's cross compiler) must compile against keel with
  `-mabi=ibmlongdouble`; `scripts/cross-smoke.sh` does this for its
  fixtures.  Mixing IEEE and IBM long-double objects is not supported.
- **loongarch64 `printf("%Lf")` reads variadic long doubles as one `f64`.**
  The value and alignment of a 16-byte variadic long double in the
  loongarch64 va_list are not decoded yet, so multiple or 128-bit long
  double arguments can print wrong values.  The other targets use the
  correct 16-byte vararg convention.
- **`vfork` forwards to `fork` and `posix_spawn` uses `fork`.**  The
  semantics are the portable ones; the copy-on-write/`vfork` performance
  optimisation is not implemented.

## Security-relevant gaps

This section is not a vulnerability list; it records behaviours that a
security-sensitive application must account for.

- **Path-based filesystem APIs are subject to TOCTOU.**  `realpath`, `glob`,
  `fts` and `nftw` use `lstat`/`readlink`/`open` sequences.  A local attacker
  who can rename symlinks concurrently can race them.  Privileged code should
  use `openat2(RESOLVE_BENEATH)`, `O_NOFOLLOW` and directory file descriptors.
- **`tmpnam` is inherently unsafe.**  `tmpfile`/`mkstemp` use `O_EXCL` and
  kernel randomness; `tmpnam` returns a predictable name and must not be used
  to create a file.
- **`getlogin()` returns `$LOGNAME`.**  This matches musl 1.2.6, but the
  environment is attacker-controlled in a setuid process.  Use
  `getuid()`/`geteuid()` for authorization, not `getlogin()`.
- **`printf`/`scanf` positional arguments are not implemented.**  `%1$s` and
  `%2$d` are emitted literally.  The GNU `printf` `%m` extension is supported,
  but the `scanf` `%m` allocation modifier is not.  Use ordinary conversions
  in portable code.
- **Locale state is process-global.**  `setlocale`/`uselocale` are not
  thread-local and only C/POSIX/UTF-8 ctype modes exist.  Do not use locale
  conversions as a security boundary.
- **APK packages are unsigned unless the release environment provides the
  `APK_SIGN_KEY_B64` secret.**  Verify `SHA256SUMS` from the GitHub release
  before using `apk add --allow-untrusted`.
