// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn extra_math_functions_under_libc_so() {
    let output = common::run_fixture("math_extra", &["-std=c11", "-fno-builtin"]);
    assert_eq!(String::from_utf8_lossy(&output.stdout), "math extra ok\n");
}
