// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn netdb_database_and_ether_apis_under_libc_so() {
    let output = common::run_fixture("netdb_db", &["-D_GNU_SOURCE", "-fno-builtin"]);
    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "netdb database ok\n"
    );
}
