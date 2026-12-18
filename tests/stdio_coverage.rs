// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn stdio_family_coverage_under_libc_so() {
    let output = common::run_fixture(
        "stdio_coverage",
        &["-D_GNU_SOURCE", "-std=c11", "-fno-builtin"],
    );
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "stdio coverage ok\n"
    );
}
