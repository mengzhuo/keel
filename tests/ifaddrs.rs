// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn ifaddrs_and_interface_names_under_libc_so() {
    let output = common::run_fixture("ifaddrs", &["-D_GNU_SOURCE", "-fno-builtin"]);
    assert_eq!(String::from_utf8_lossy(&output.stdout), "ifaddrs ok\n");
}
