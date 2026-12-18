// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn c11_threads_under_libc_so() {
    let output = common::run_fixture("c11_threads", &["-std=c11", "-fno-builtin"]);
    assert_eq!(String::from_utf8_lossy(&output.stdout), "c11 threads ok\n");
}
