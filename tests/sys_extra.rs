// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn linux_system_apis_under_libc_so() {
    let output = common::run_fixture("sys_extra", &["-D_GNU_SOURCE", "-lpthread", "-fno-builtin"]);
    assert_eq!(String::from_utf8_lossy(&output.stdout), "sys extra ok\n");
}
