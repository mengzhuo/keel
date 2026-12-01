// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

mod common;

#[test]
fn sigev_thread_timer_under_libc_so() {
    let output = common::run_fixture("timer", &["-lpthread"]);

    assert_eq!(
        String::from_utf8_lossy(&output.stdout),
        "timer ok\n",
        "stderr: {}",
        String::from_utf8_lossy(&output.stderr)
    );
}
