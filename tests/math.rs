// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn math_functions_under_libc_so() {
    let extra = vec!["-fno-builtin", "-frounding-math"];
    let output = common::run_fixture("math", &extra);

    assert_eq!(String::from_utf8_lossy(&output.stdout), "math ok\n");
}
