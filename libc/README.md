# keel-libc

[![CI](https://github.com/mengzhuo/keel/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mengzhuo/keel/actions/workflows/ci.yml)
[![crates.io](https://img.shields.io/crates/v/keel-libc.svg)](https://crates.io/crates/keel-libc)
[![license](https://img.shields.io/badge/license-BSD--3--Clause-blue.svg)](../LICENSE)

A `no_std` Rust implementation of musl-compatible libc. Produces `libc.so` and `libc.a` for running unmodified musl-linked ELF binaries.

## Usage

This crate is not intended for direct use as a Rust library. It produces C-compatible shared/static libraries:

- `libc.so` — dynamic library
- `libc.a` — static library

Build with:
```bash
cargo build -p keel-libc
```

Output is in `target/debug/libc.so` and `target/debug/libc.a`.

## Features

- Implements the musl 1.2.6 public C API (stdio, stdlib, string, math,
  pthread, and more)
- `no_std` — no Rust standard library dependency
- Targets the musl ABI for x86_64, aarch64 and riscv64; powerpc64le and
  loongarch64 are bring-up targets with qemu smoke coverage
- Uses the x86_64 80-bit x87 `long double` ABI (arithmetic is
  computed through `f64`); aarch64 and riscv64 use `f128` signatures and also
  compute through `f64`
- Architecture selection and syscall numbers live in `src/arch.rs`

## License

[BSD-3-Clause](../LICENSE); musl-derived parts are covered by the
MIT notice in [NOTICE](../NOTICE).
