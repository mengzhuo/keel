// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn extended_math_functions_under_libc_so() {
    let output = common::run_fixture(
        "math_coverage",
        &["-std=c11", "-fno-builtin", "-frounding-math"],
    );
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "math coverage ok\n"
    );
}
