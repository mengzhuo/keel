# keel-utils

[![CI](https://github.com/mengzhuo/keel/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mengzhuo/keel/actions/workflows/ci.yml)
[![crates.io](https://img.shields.io/crates/v/keel-utils.svg)](https://crates.io/crates/keel-utils)
[![license](https://img.shields.io/badge/license-BSD--3--Clause-blue.svg)](../LICENSE)

Rust replacements for the utilities shipped in Alpine's `musl-utils`
package. The package installs one multicall binary, `/usr/bin/keel-utils`,
and symlinks for the individual commands:

```text
getconf  getent  iconv  ldd  ldconfig
```

Invoke it directly to print the command list, or run one command through
the multicall interface (`keel-utils --help` prints the same list to stdout):

```sh
keel-utils            # usage summary on stderr; exits 1
keel-utils getconf PAGESIZE
keel-utils ldd /bin/sh
```

When invoked through one of the symlinks it behaves like the corresponding
command, matching the `musl-utils` interface.

## License

[BSD-3-Clause](../LICENSE); musl-derived parts are covered by the
MIT notice in [NOTICE](../NOTICE).
