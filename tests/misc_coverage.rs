// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn misc_compatibility_apis_under_libc_so() {
    let output = common::run_fixture(
        "misc_coverage",
        &["-D_GNU_SOURCE", "-std=gnu11", "-fno-builtin", "-lpthread"],
    );
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "misc coverage ok\n"
    );
}
