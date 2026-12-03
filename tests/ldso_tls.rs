// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

use std::process::Command;

#[test]
fn ldso_sets_up_tls() {
    let manifest_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR"));
    let fixtures = manifest_dir.join("tests/fixtures");
    let out = manifest_dir.join("target/fixtures");
    std::fs::create_dir_all(&out).expect("create target/fixtures");
    let tlstest_src = fixtures.join("tlstest.c");
    let tlstest_bin = out.join("tlstest");

    let ldso_path = manifest_dir.join("target/debug/libc.so");
    assert!(
        ldso_path.exists(),
        "libc.so not found at {}",
        ldso_path.display()
    );

    let status = Command::new("musl-gcc")
        .args([
            "-fPIE",
            "-pie",
            "-nostdlib",
            "-nostartfiles",
            "-Wl,--dynamic-linker",
            ldso_path.to_str().unwrap(),
            tlstest_src.to_str().unwrap(),
            "-o",
            tlstest_bin.to_str().unwrap(),
        ])
        .status()
        .expect("failed to run musl-gcc for tlstest");
    assert!(status.success(), "musl-gcc tlstest compilation failed");

    let output = Command::new(&tlstest_bin)
        .output()
        .expect("failed to run tlstest");

    assert!(
        output.status.success(),
        "tlstest exited with {:?}, stderr: {}",
        output.status.code(),
        String::from_utf8_lossy(&output.stderr)
    );
    assert_eq!(String::from_utf8_lossy(&output.stdout), "ok\n");
}

#[test]
fn dlopen_rejects_dynamic_initial_exec_tls() {
    let manifest_dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR"));
    let fixtures = manifest_dir.join("tests/fixtures");
    let out = manifest_dir.join("target/fixtures");
    std::fs::create_dir_all(&out).expect("create target/fixtures");
    let dso = out.join("ie_tls_dso.so");
    let bin = out.join("dlopen_ie_tls_test");
    let ldso_path = manifest_dir.join("target/debug/libc.so");
    assert!(ldso_path.exists(), "libc.so not found");

    let status = Command::new("musl-gcc")
        .args([
            "-shared",
            "-fPIC",
            "-ftls-model=initial-exec",
            fixtures.join("ie_tls_dso.c").to_str().unwrap(),
            "-o",
            dso.to_str().unwrap(),
        ])
        .status()
        .expect("failed to compile ie_tls_dso.so");
    assert!(status.success(), "musl-gcc DSO compilation failed");

    let status = Command::new("musl-gcc")
        .args([
            "-fPIE",
            "-pie",
            "-pthread",
            "-I",
            manifest_dir.join("include").to_str().unwrap(),
            "-Wl,--dynamic-linker",
            ldso_path.to_str().unwrap(),
            "-L",
            manifest_dir.join("target/debug").to_str().unwrap(),
            fixtures.join("dlopen_ie_tls_test.c").to_str().unwrap(),
            "-lc",
            "-Wl,--allow-shlib-undefined",
            "-o",
            bin.to_str().unwrap(),
        ])
        .status()
        .expect("failed to compile dlopen_ie_tls_test");
    assert!(status.success(), "musl-gcc test compilation failed");

    let output = Command::new(&bin)
        .arg(&dso)
        .env("LD_LIBRARY_PATH", manifest_dir.join("target/debug"))
        .output()
        .expect("failed to run dlopen_ie_tls_test");
    assert!(
        output.status.success(),
        "unexpected exit {:?}: {}",
        output.status.code(),
        String::from_utf8_lossy(&output.stderr)
    );
    assert_eq!(String::from_utf8_lossy(&output.stdout), "ie tls rejected\n");
}
