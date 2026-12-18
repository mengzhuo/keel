// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn extra_posix_api_families_under_libc_so() {
    let output = common::run_fixture(
        "api_extra",
        &["-D_GNU_SOURCE", "-lpthread", "-lrt", "-fno-builtin"],
    );
    assert_eq!(String::from_utf8_lossy(&output.stdout), "api extra ok\n");
}
