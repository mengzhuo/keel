// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn wide_character_apis_under_libc_so() {
    let output = common::run_fixture(
        "wchar_extra",
        &["-D_GNU_SOURCE", "-std=c11", "-fno-builtin"],
    );
    assert_eq!(String::from_utf8_lossy(&output.stdout), "wchar extra ok\n");
}
