// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn miscellaneous_compatibility_apis_under_libc_so() {
    let output = common::run_fixture("misc_extra", &["-D_GNU_SOURCE", "-fno-builtin"]);
    assert_eq!(String::from_utf8_lossy(&output.stdout), "misc extra ok\n");
}
