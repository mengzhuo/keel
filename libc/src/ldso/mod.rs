// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

// keel dynamic linker.
//
// Loads the executable and DT_NEEDED objects, resolves symbols, applies
// relocations, sets up TLS and transfers control to the program entry point.
// The architecture/syscall layer is in arch.rs.

use core::ffi::c_void;
use core::sync::atomic::{AtomicBool, Ordering};

include!("arch.rs");
include!("elf_common.rs");
include!("startup_common.rs");

// ============================================================
// Constants
// ============================================================

const PT_TLS: u32 = 7;

const DT_NEEDED: u64 = 1;
const DT_PLTRELSZ: u64 = 2;
const DT_HASH: u64 = 4;
const DT_STRTAB: u64 = 5;
const DT_SYMTAB: u64 = 6;
const DT_STRSZ: u64 = 10;
const DT_INIT: u64 = 12;
const DT_FINI: u64 = 13;
const DT_RPATH: u64 = 15;
const DT_JMPREL: u64 = 23;
const DT_INIT_ARRAY: u64 = 25;
const DT_FINI_ARRAY: u64 = 26;
const DT_INIT_ARRAYSZ: u64 = 27;
const DT_FINI_ARRAYSZ: u64 = 28;
const DT_RUNPATH: u64 = 29;
const DT_GNU_HASH: u64 = 0x6ffffef5;
const DT_VERSYM: u64 = 0x6ffffff0;

// Dynamic relocation types handled by process_relocations_range().  This
// matches musl's REL_* mapping for each architecture, plus the aarch64 TLSLE
// instruction fixups; RELR is applied separately by apply_relr().
const R_X86_64_64: u64 = 1;
const R_X86_64_PC32: u64 = 2;
const R_X86_64_TLSDESC: u64 = 36;
const R_X86_64_COPY: u64 = 5;
const R_X86_64_GLOB_DAT: u64 = 6;
const R_X86_64_JUMP_SLOT: u64 = 7;
const R_X86_64_DTPMOD64: u64 = 16;
const R_X86_64_DTPOFF64: u64 = 17;
const R_X86_64_TPOFF64: u64 = 18;

const R_AARCH64_NONE: u64 = 0;
const R_AARCH64_ABS64: u64 = 257;
const R_AARCH64_GLOB_DAT: u64 = 1025;
const R_AARCH64_JUMP_SLOT: u64 = 1026;
const R_AARCH64_TLS_DTPMOD64: u64 = 1028;
const R_AARCH64_TLS_DTPREL64: u64 = 1029;
const R_AARCH64_TLS_TPREL64: u64 = 1030;
const R_AARCH64_TLSLE_ADD_TPREL_HI12: u64 = 549;
const R_AARCH64_TLSLE_ADD_TPREL_LO12: u64 = 550;
const R_AARCH64_TLSLE_ADD_TPREL_LO12_NC: u64 = 551;
const R_AARCH64_TLSDESC: u64 = 1031;

const R_RISCV_64: u64 = 2;
const R_RISCV_GLOB_DAT: u64 = 5; // skipped, RISC-V uses R_RISCV_64=2 as GLOB_DAT
const R_RISCV_JUMP_SLOT: u64 = 5;
const R_RISCV_TLS_DTPMOD64: u64 = 7;
const R_RISCV_TLS_DTPREL64: u64 = 9;
const R_RISCV_TLS_TPREL64: u64 = 11;

const R_AARCH64_COPY: u64 = 1024;

#[cfg(target_arch = "x86_64")]
const R_ABS64: u64 = R_X86_64_64;
#[cfg(target_arch = "aarch64")]
const R_ABS64: u64 = R_AARCH64_ABS64;
#[cfg(target_arch = "riscv64")]
const R_ABS64: u64 = R_RISCV_64;
#[cfg(target_arch = "powerpc64")]
const R_ABS64: u64 = R_PPC64_ADDR64;
#[cfg(target_arch = "loongarch64")]
const R_ABS64: u64 = R_LARCH_64;

const R_PPC64_ADDR64: u64 = 38;
const R_PPC64_UADDR64: u64 = 43;
const R_PPC64_COPY: u64 = 19;
const R_PPC64_GLOB_DAT: u64 = 20;
const R_PPC64_JUMP_SLOT: u64 = 21;
const R_PPC64_DTPMOD64: u64 = 68;
const R_PPC64_TPREL64: u64 = 73;
const R_PPC64_DTPREL64: u64 = 78;

const R_LARCH_64: u64 = 2;
const R_LARCH_COPY: u64 = 4;
const R_LARCH_JUMP_SLOT: u64 = 5;
const R_LARCH_TLS_DTPMOD64: u64 = 7;
const R_LARCH_TLS_DTPREL64: u64 = 9;
const R_LARCH_TLS_TPREL64: u64 = 11;
const R_LARCH_TLS_DESC64: u64 = 14;

#[cfg(target_arch = "x86_64")]
const R_COPY: u64 = R_X86_64_COPY;
#[cfg(target_arch = "aarch64")]
const R_COPY: u64 = R_AARCH64_COPY;
#[cfg(target_arch = "riscv64")]
const R_COPY: u64 = R_RISCV_COPY;
#[cfg(target_arch = "powerpc64")]
const R_COPY: u64 = R_PPC64_COPY;
#[cfg(target_arch = "loongarch64")]
const R_COPY: u64 = R_LARCH_COPY;

#[cfg(target_arch = "x86_64")]
const R_GLOB_DAT: u64 = R_X86_64_GLOB_DAT;
#[cfg(target_arch = "aarch64")]
const R_GLOB_DAT: u64 = R_AARCH64_GLOB_DAT;
#[cfg(target_arch = "powerpc64")]
const R_GLOB_DAT: u64 = R_PPC64_GLOB_DAT;

#[cfg(target_arch = "x86_64")]
const R_JUMP_SLOT: u64 = R_X86_64_JUMP_SLOT;
#[cfg(target_arch = "aarch64")]
const R_JUMP_SLOT: u64 = R_AARCH64_JUMP_SLOT;
#[cfg(target_arch = "riscv64")]
const R_JUMP_SLOT: u64 = R_RISCV_JUMP_SLOT;
#[cfg(target_arch = "powerpc64")]
const R_JUMP_SLOT: u64 = R_PPC64_JUMP_SLOT;
#[cfg(target_arch = "loongarch64")]
const R_JUMP_SLOT: u64 = R_LARCH_JUMP_SLOT;

#[cfg(target_arch = "x86_64")]
const R_DTPMOD64: u64 = R_X86_64_DTPMOD64;
#[cfg(target_arch = "aarch64")]
const R_DTPMOD64: u64 = R_AARCH64_TLS_DTPMOD64;
#[cfg(target_arch = "riscv64")]
const R_DTPMOD64: u64 = R_RISCV_TLS_DTPMOD64;
#[cfg(target_arch = "powerpc64")]
const R_DTPMOD64: u64 = R_PPC64_DTPMOD64;
#[cfg(target_arch = "loongarch64")]
const R_DTPMOD64: u64 = R_LARCH_TLS_DTPMOD64;

#[cfg(target_arch = "x86_64")]
const R_DTPREL64: u64 = R_X86_64_DTPOFF64;
#[cfg(target_arch = "aarch64")]
const R_DTPREL64: u64 = R_AARCH64_TLS_DTPREL64;
#[cfg(target_arch = "riscv64")]
const R_DTPREL64: u64 = R_RISCV_TLS_DTPREL64;
#[cfg(target_arch = "powerpc64")]
const R_DTPREL64: u64 = R_PPC64_DTPREL64;
#[cfg(target_arch = "loongarch64")]
const R_DTPREL64: u64 = R_LARCH_TLS_DTPREL64;

#[cfg(target_arch = "x86_64")]
const R_TPREL64: u64 = R_X86_64_TPOFF64;
#[cfg(target_arch = "aarch64")]
const R_TPREL64: u64 = R_AARCH64_TLS_TPREL64;
#[cfg(target_arch = "riscv64")]
const R_TPREL64: u64 = R_RISCV_TLS_TPREL64;
#[cfg(target_arch = "powerpc64")]
const R_TPREL64: u64 = R_PPC64_TPREL64;
#[cfg(target_arch = "loongarch64")]
const R_TPREL64: u64 = R_LARCH_TLS_TPREL64;
const R_RISCV_TLSDESC: u64 = 12;
const R_RISCV_COPY: u64 = 4;

const RTLD_LAZY: i32 = 1;
const RTLD_NOW: i32 = 2;
const RTLD_LOCAL: i32 = 0;
const RTLD_NOLOAD: i32 = 4;
const RTLD_NODELETE: i32 = 0x1000;
const RTLD_GLOBAL: i32 = 0x100;

const MAP_FAILED: usize = !0usize;

const SYMTAB_ENT_SIZE: usize = 24;
const NO_IDX: usize = usize::MAX;
const TCB_SIZE: usize = 256;

// Word indices in the TCB. Keep in sync with libc/src/lib.rs.
const TCB_GENERATION: usize = 1;
const TCB_TLS_SIZE: usize = 2;
const TCB_MODULE_COUNT: usize = 3;
const TCB_TLSDESC: usize = 4;
const TCB_CANARY: usize = 5;
const TCB_ERRNO: usize = 6;
const TCB_GETRANDOM: usize = 7;
const TCB_THREAD: usize = 8;
const DSO_BASE_START: u64 = 0x200000000;
const DSO_BASE_STRIDE: u64 = 0x100000000;

// ============================================================
// Loaded object tracking
// ============================================================

#[repr(C)]
pub struct MapRange {
    start: u64,
    end: u64,
    prot: i32,
}

/// A PT_LOAD entry, kept by `load_dso_from_fd` for mapping and range checks.
#[derive(Copy, Clone)]
struct LoadSeg {
    p_offset: u64,
    p_vaddr: u64,
    p_filesz: u64,
    p_memsz: u64,
    p_flags: u32,
}

struct LoadedObject {
    base: u64,
    symtab: *const u8,
    sym_count: usize,
    strtab: *const u8,
    strsz: usize,
    gnu_hash: usize,
    hash: usize,
    versym: usize,
    dyn_addr: usize,
    dyn_memsz: usize,
    tls_image: *const u8,
    tls_filesz: u64,
    tls_memsz: u64,
    tls_align: u64,
    init: u64,
    init_array: u64,
    init_array_sz: u64,
    init_present: bool,
    init_array_present: bool,
    text_start: u64,
    text_end: u64,
    global: bool,
    is_self: bool,
    // Identity of the file backing this object. Different names (libc.so vs
    // libc.musl-x86_64.so.1, or symlinks in LD_LIBRARY_PATH) must not load
    // the same library twice.
    dev: u64,
    ino: u64,
    map_start: u64,
    map_end: u64,
    map_ranges: *mut MapRange,
    map_range_count: usize,
    relro_start: u64,
    relro_size: u64,
    needed_by: usize,
    dep_count: usize,
    dep_cap: usize,
    deps: *mut usize,
    deps_inline: [usize; 4],
    rpath: *const u8,
    rpath_len: usize,
    nodelete: bool,
    name: *mut u8,
    name_cap: usize,
    name_inline: [u8; 64],
}

const EMPTY_OBJ: LoadedObject = LoadedObject {
    base: 0,
    symtab: core::ptr::null(),
    sym_count: 0,
    strtab: core::ptr::null(),
    strsz: 0,
    gnu_hash: 0,
    hash: 0,
    versym: 0,
    dyn_addr: 0,
    dyn_memsz: 0,
    tls_image: core::ptr::null(),
    tls_filesz: 0,
    tls_memsz: 0,
    tls_align: 0,
    init: 0,
    init_array: 0,
    init_array_sz: 0,
    init_present: false,
    init_array_present: false,
    text_start: 0,
    text_end: 0,
    global: false,
    is_self: false,
    dev: 0,
    ino: 0,
    map_start: 0,
    map_end: 0,
    map_ranges: core::ptr::null_mut(),
    map_range_count: 0,
    relro_start: 0,
    relro_size: 0,
    needed_by: NO_IDX,
    dep_count: 0,
    dep_cap: 0,
    deps: core::ptr::null_mut(),
    deps_inline: [0; 4],
    rpath: core::ptr::null(),
    rpath_len: 0,
    nodelete: false,
    name: core::ptr::null_mut(),
    name_cap: 0,
    name_inline: [0; 64],
};

// The object table keeps stable indices but grows by mmap'ing a larger
// array and copying; dependencies use the same stable indices.
#[cfg(target_arch = "powerpc64")]
const INLINE_LOADED_CAP: usize = 0;
#[cfg(not(target_arch = "powerpc64"))]
const INLINE_LOADED_CAP: usize = 16;
static mut LOADED: *mut *mut LoadedObject = core::ptr::null_mut();
static mut LOADED_CAP: usize = 0;
static mut LOADED_COUNT: usize = 0;
// Normal startup has fewer than INLINE_LOADED_CAP objects; keeping the
// object/TLS arrays in BSS avoids five mmap+munmap pairs per exec.  ppc64le's
// 0x7000-byte TP bias makes the BSS TLS-array path intermittently fault under
// qemu, so it keeps the original mmap allocation.
static mut LOADED_INLINE: [*mut LoadedObject; INLINE_LOADED_CAP] =
    [core::ptr::null_mut(); INLINE_LOADED_CAP];
static mut TLS_OFF_INLINE: [usize; INLINE_LOADED_CAP] = [0; INLINE_LOADED_CAP];
static mut TLS_FILESZ_INLINE: [u64; INLINE_LOADED_CAP] = [0; INLINE_LOADED_CAP];
static mut TLS_MEMSZ_INLINE: [u64; INLINE_LOADED_CAP] = [0; INLINE_LOADED_CAP];
static mut TLS_IMAGE_INLINE: [*const u8; INLINE_LOADED_CAP] =
    [core::ptr::null(); INLINE_LOADED_CAP];
static mut LOADED_HEAP: bool = false;

static mut TLS_TOTAL_SIZE: usize = 0;
static mut TLS_LAYOUT_OFFSET: *mut usize = core::ptr::null_mut();
static mut TLS_FILESZ: *mut u64 = core::ptr::null_mut();
static mut TLS_MEMSZ: *mut u64 = core::ptr::null_mut();
static mut TLS_IMAGE: *mut *const u8 = core::ptr::null_mut();
static mut TLS_MODULE_COUNT: usize = 0;
const BOOT_TLS_SIZE: usize = 16 * 1024;
#[repr(align(4096))]
struct BootTls([u8; BOOT_TLS_SIZE]);
static mut BOOT_TLS: BootTls = BootTls([0; BOOT_TLS_SIZE]);
// Modules whose offsets were fixed before the initial TLS block was built can
// use the register-only static descriptor.  Modules loaded later may not fit
// in every thread's block (threads created before the dlopen keep their old
// block), so their descriptors resolve through the per-thread dynamic path.
static mut STATIC_TLS_COUNT: usize = 0;
static mut TLS_GENERATION: u64 = 1;
static TLS_LOCK: AtomicBool = AtomicBool::new(false);
static mut LD_LIBRARY_PATH: *const u8 = core::ptr::null();
// Set when the process is setuid/setgid (AT_SECURE or a uid/gid mismatch).
// musl ignores LD_LIBRARY_PATH and non-absolute $ORIGIN entries in this mode.
static mut SECURE_MODE: bool = false;
// Process-wide stack canary installed in every TCB (0x28 on x86_64).  musl
// derives one value per process and copies it into each thread's TCB.
static mut MAIN_CANARY: u64 = 0;
static mut RUNPATH: *const u8 = core::ptr::null();
static mut RUNPATH_LEN: usize = 0;
static mut ORIGIN_DIR: *mut u8 = core::ptr::null_mut();
static mut ORIGIN_CAP: usize = 0;
static mut ORIGIN_LEN: usize = 0;
static mut ORIGIN_READY: bool = false;
static mut LOADED_PATH: *mut u8 = core::ptr::null_mut();
static mut LOADED_PATH_CAP: usize = 0;
static mut LOADED_PATH_LEN: usize = 0;

#[repr(C)]
#[derive(Copy, Clone)]
struct NeededName {
    ptr: *const u8,
    len: usize,
}

unsafe fn map_zeroed(bytes: usize) -> *mut u8 {
    if bytes == 0 {
        return core::ptr::null_mut();
    }
    let p = sys_mmap(
        core::ptr::null_mut(),
        bytes,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1,
        0,
    );
    if p as usize == MAP_FAILED {
        core::ptr::null_mut()
    } else {
        p
    }
}

unsafe fn ensure_loaded_capacity(need: usize) -> bool {
    if need <= LOADED_CAP {
        return true;
    }
    let mut cap = if LOADED_CAP == 0 { 16 } else { LOADED_CAP };
    while cap < need {
        cap = match cap.checked_mul(2) {
            Some(n) => n,
            None => return false,
        };
    }
    if LOADED_CAP == 0 && cap <= INLINE_LOADED_CAP {
        LOADED = core::ptr::addr_of_mut!(LOADED_INLINE) as *mut *mut LoadedObject;
        TLS_LAYOUT_OFFSET = core::ptr::addr_of_mut!(TLS_OFF_INLINE) as *mut usize;
        TLS_FILESZ = core::ptr::addr_of_mut!(TLS_FILESZ_INLINE) as *mut u64;
        TLS_MEMSZ = core::ptr::addr_of_mut!(TLS_MEMSZ_INLINE) as *mut u64;
        TLS_IMAGE = core::ptr::addr_of_mut!(TLS_IMAGE_INLINE) as *mut *const u8;
        LOADED_CAP = cap;
        LOADED_HEAP = false;
        return true;
    }
    let obj_bytes = match cap.checked_mul(core::mem::size_of::<*mut LoadedObject>()) {
        Some(n) => n,
        None => return false,
    };
    let new_loaded = map_zeroed(obj_bytes) as *mut *mut LoadedObject;
    let new_off = map_zeroed(cap * core::mem::size_of::<usize>()) as *mut usize;
    let new_filesz = map_zeroed(cap * core::mem::size_of::<u64>()) as *mut u64;
    let new_memsz = map_zeroed(cap * core::mem::size_of::<u64>()) as *mut u64;
    let new_image = map_zeroed(cap * core::mem::size_of::<*const u8>()) as *mut *const u8;
    if new_loaded.is_null()
        || new_off.is_null()
        || new_filesz.is_null()
        || new_memsz.is_null()
        || new_image.is_null()
    {
        if !new_loaded.is_null() {
            sys_munmap(new_loaded as *mut u8, obj_bytes);
        }
        if !new_off.is_null() {
            sys_munmap(new_off as *mut u8, cap * core::mem::size_of::<usize>());
        }
        if !new_filesz.is_null() {
            sys_munmap(new_filesz as *mut u8, cap * core::mem::size_of::<u64>());
        }
        if !new_memsz.is_null() {
            sys_munmap(new_memsz as *mut u8, cap * core::mem::size_of::<u64>());
        }
        if !new_image.is_null() {
            sys_munmap(
                new_image as *mut u8,
                cap * core::mem::size_of::<*const u8>(),
            );
        }
        return false;
    }
    if !LOADED.is_null() {
        core::ptr::copy_nonoverlapping(LOADED, new_loaded, LOADED_COUNT);
        core::ptr::copy_nonoverlapping(TLS_LAYOUT_OFFSET, new_off, LOADED_COUNT);
        core::ptr::copy_nonoverlapping(TLS_FILESZ, new_filesz, LOADED_COUNT);
        core::ptr::copy_nonoverlapping(TLS_MEMSZ, new_memsz, LOADED_COUNT);
        core::ptr::copy_nonoverlapping(TLS_IMAGE, new_image, LOADED_COUNT);
        if LOADED_HEAP {
            sys_munmap(
                LOADED as *mut u8,
                LOADED_CAP * core::mem::size_of::<*mut LoadedObject>(),
            );
            sys_munmap(
                TLS_LAYOUT_OFFSET as *mut u8,
                LOADED_CAP * core::mem::size_of::<usize>(),
            );
            sys_munmap(
                TLS_FILESZ as *mut u8,
                LOADED_CAP * core::mem::size_of::<u64>(),
            );
            sys_munmap(
                TLS_MEMSZ as *mut u8,
                LOADED_CAP * core::mem::size_of::<u64>(),
            );
            sys_munmap(
                TLS_IMAGE as *mut u8,
                LOADED_CAP * core::mem::size_of::<*const u8>(),
            );
        }
    }
    LOADED = new_loaded;
    TLS_LAYOUT_OFFSET = new_off;
    TLS_FILESZ = new_filesz;
    TLS_MEMSZ = new_memsz;
    TLS_IMAGE = new_image;
    LOADED_CAP = cap;
    LOADED_HEAP = true;
    true
}

unsafe fn ensure_dep_capacity(obj: *mut LoadedObject, need: usize) -> bool {
    if need <= (*obj).dep_cap {
        return true;
    }
    if (*obj).dep_cap == 0 && need <= (*obj).deps_inline.len() {
        (*obj).deps = (*obj).deps_inline.as_mut_ptr();
        (*obj).dep_cap = (*obj).deps_inline.len();
        return true;
    }
    let mut cap = if (*obj).dep_cap == 0 {
        8
    } else {
        (*obj).dep_cap
    };
    while cap < need {
        cap = match cap.checked_mul(2) {
            Some(n) => n,
            None => return false,
        };
    }
    let bytes = cap * core::mem::size_of::<usize>();
    let deps = map_zeroed(bytes) as *mut usize;
    if deps.is_null() {
        return false;
    }
    if !(*obj).deps.is_null() {
        core::ptr::copy_nonoverlapping((*obj).deps, deps, (*obj).dep_count);
        if (*obj).deps != (*obj).deps_inline.as_mut_ptr() {
            sys_munmap(
                (*obj).deps as *mut u8,
                (*obj).dep_cap * core::mem::size_of::<usize>(),
            );
        }
    }
    (*obj).deps = deps;
    (*obj).dep_cap = cap;
    true
}

unsafe fn ensure_name_capacity(obj: *mut LoadedObject, need: usize) -> bool {
    if need <= (*obj).name_cap {
        return true;
    }
    if (*obj).name_cap == 0 && need <= (*obj).name_inline.len() {
        (*obj).name = (*obj).name_inline.as_mut_ptr();
        (*obj).name_cap = (*obj).name_inline.len();
        return true;
    }
    let mut cap = if (*obj).name_cap == 0 {
        64
    } else {
        (*obj).name_cap
    };
    while cap < need {
        cap = match cap.checked_mul(2) {
            Some(n) => n,
            None => return false,
        };
    }
    let name = map_zeroed(cap);
    if name.is_null() {
        return false;
    }
    if !(*obj).name.is_null() {
        core::ptr::copy_nonoverlapping((*obj).name, name, (*obj).name_cap);
        if (*obj).name != (*obj).name_inline.as_mut_ptr() {
            sys_munmap((*obj).name, (*obj).name_cap);
        }
    }
    (*obj).name = name;
    (*obj).name_cap = cap;
    true
}

const INLINE_OBJECTS: usize = 8;
static mut OBJECTS_INLINE: [LoadedObject; INLINE_OBJECTS] = [const { EMPTY_OBJ }; INLINE_OBJECTS];
static mut OBJECTS_INLINE_USED: usize = 0;

unsafe fn alloc_object() -> *mut LoadedObject {
    if OBJECTS_INLINE_USED < INLINE_OBJECTS {
        let obj = &mut OBJECTS_INLINE[OBJECTS_INLINE_USED];
        OBJECTS_INLINE_USED += 1;
        *obj = EMPTY_OBJ;
        return obj as *mut LoadedObject;
    }
    let obj = map_zeroed(core::mem::size_of::<LoadedObject>()) as *mut LoadedObject;
    if !obj.is_null() {
        *obj = EMPTY_OBJ;
    }
    obj
}

unsafe fn is_inline_object(obj: *mut LoadedObject) -> bool {
    let p = obj as usize;
    let start = core::ptr::addr_of_mut!(OBJECTS_INLINE) as usize;
    p >= start && p < start + core::mem::size_of::<[LoadedObject; INLINE_OBJECTS]>()
}

/// True when `addr` is inside an executable segment of the object.  For
/// objects without a range table (main executable, interpreter) fall back to
/// the recorded text range.
unsafe fn obj_exec_ok(obj: &LoadedObject, addr: u64) -> bool {
    if obj.map_range_count == 0 {
        return obj.text_end > obj.text_start && addr >= obj.text_start && addr < obj.text_end;
    }
    for i in 0..obj.map_range_count {
        let r = &*obj.map_ranges.add(i);
        if addr >= r.start && addr < r.end {
            return (r.prot & PROT_EXEC) != 0;
        }
    }
    false
}

unsafe fn free_object(obj: *mut LoadedObject) {
    if obj.is_null() {
        return;
    }
    if !(*obj).deps.is_null() && (*obj).deps != (*obj).deps_inline.as_mut_ptr() {
        sys_munmap(
            (*obj).deps as *mut u8,
            (*obj).dep_cap * core::mem::size_of::<usize>(),
        );
    }
    if !(*obj).name.is_null() && (*obj).name != (*obj).name_inline.as_mut_ptr() {
        sys_munmap((*obj).name, (*obj).name_cap);
    }
    if !(*obj).map_ranges.is_null() {
        sys_munmap(
            (*obj).map_ranges as *mut u8,
            (*obj).map_range_count * core::mem::size_of::<MapRange>(),
        );
    }
    if is_inline_object(obj) {
        *obj = EMPTY_OBJ;
    } else {
        sys_munmap(obj as *mut u8, core::mem::size_of::<LoadedObject>());
    }
}

/// True when `[addr, addr+len)` lies inside one of the object's mapped
/// PT_LOAD ranges.  Objects loaded by the kernel (the main executable and
/// the interpreter) carry no range table and are trusted.
unsafe fn obj_range_ok(obj: &LoadedObject, addr: u64, len: u64, write: bool) -> bool {
    if obj.map_range_count == 0 {
        return true;
    }
    let end = match addr.checked_add(len) {
        Some(v) => v,
        None => return false,
    };
    for i in 0..obj.map_range_count {
        let r = &*obj.map_ranges.add(i);
        if addr >= r.start && end <= r.end && (!write || (r.prot & PROT_WRITE) != 0) {
            return true;
        }
    }
    false
}

unsafe fn push_object(value: LoadedObject) -> Option<usize> {
    if !ensure_loaded_capacity(LOADED_COUNT + 1) {
        return None;
    }
    let obj = alloc_object();
    if obj.is_null() {
        return None;
    }
    *obj = value;
    *LOADED.add(LOADED_COUNT) = obj;
    LOADED_COUNT += 1;
    Some(LOADED_COUNT - 1)
}

// ============================================================
// _start: self-relocate ldso, then call run_main(sp)
// ============================================================

// Shared bootstrap used before the interpreter has applied its own
// relocations.  It walks the kernel auxv to find AT_BASE, reads the
// interpreter's program headers and dynamic section directly, applies the
// RELATIVE relocations, and only then enters Rust code that may touch
// relocated data.  Keep this function free of static references: it runs
// while libc.so's GOT and TOC are still unrelocated.
#[inline(never)]
unsafe fn ldso_self_relocate(sp: usize) -> ! {
    let argc = *(sp as *const usize);
    let mut p = sp + 8 + argc * 8;
    while *(p as *const usize) != 0 {
        p += 8;
    }
    p += 8; // skip the NULL after argv
    while *(p as *const usize) != 0 {
        p += 8;
    }
    p += 8; // skip the NULL after envp

    let mut base = 0usize;
    loop {
        let tag = *(p as *const usize);
        let val = *((p + 8) as *const usize);
        if tag == 0 {
            break;
        }
        if tag == 7 {
            base = val; // AT_BASE
        }
        p += 16;
    }

    // ELF64 header and program headers of the interpreter itself.
    let e_phoff = *((base + 32) as *const u64) as usize;
    let e_phentsize = *((base + 54) as *const u16) as usize;
    let e_phnum = *((base + 56) as *const u16) as usize;
    let mut ph = base + e_phoff;
    let mut dyn_vaddr = 0usize;
    for _ in 0..e_phnum {
        if *(ph as *const u32) == 2 {
            dyn_vaddr = *((ph + 16) as *const u64) as usize;
            break;
        }
        ph += e_phentsize;
    }

    let mut d = base + dyn_vaddr;
    let mut rela = 0usize;
    let mut relasz = 0usize;
    loop {
        let tag = *(d as *const u64);
        let val = *((d + 8) as *const u64) as usize;
        if tag == 0 {
            break;
        }
        if tag == 7 {
            rela = val; // DT_RELA
        } else if tag == 8 {
            relasz = val; // DT_RELASZ
        }
        d += 16;
    }

    if rela != 0 && relasz != 0 {
        let mut r = base + rela;
        let end = r + relasz;
        while r < end {
            let r_offset = *(r as *const u64) as usize;
            let r_info = *((r + 8) as *const u64);
            let r_addend = *((r + 16) as *const u64) as usize;
            if (r_info & 0xffff_ffff) == R_RELATIVE {
                *((base + r_offset) as *mut u64) = (base + r_addend) as u64;
            }
            r += 24;
        }
    }

    run_main(sp, base as u64)
}

#[cfg(not(test))]
#[cfg(target_arch = "x86_64")]
core::arch::global_asm!(
    ".weak _start",
    ".type _start, @function",
    "_start:",
    "mov rdi, rsp",
    "and rsp, -16",
    "call {relocate}",
    "ud2",
    relocate = sym ldso_self_relocate,
);

// aarch64 _start: hand the kernel stack to the shared Rust self-relocator
#[cfg(not(test))]
#[cfg(target_arch = "aarch64")]
core::arch::global_asm!(
    ".weak _start",
    ".type _start, %function",
    "_start:",
    "mov x0, sp",
    "and sp, x0, #-16",
    "b {relocate}",
    relocate = sym ldso_self_relocate,
);

// riscv64 _start: hand the kernel stack to the shared Rust self-relocator
#[cfg(not(test))]
#[cfg(target_arch = "riscv64")]
core::arch::global_asm!(
    ".weak _start",
    ".type _start, %function",
    "_start:",
    "mv a0, sp",
    "andi sp, sp, -16",
    "tail {relocate}",
    relocate = sym ldso_self_relocate,
);

// powerpc64le _start: hand the kernel stack to the shared Rust self-relocator
#[cfg(not(test))]
#[cfg(target_arch = "powerpc64")]
core::arch::global_asm!(
    ".weak _start",
    ".type _start, @function",
    "_start:",
    "addis 2, 12, .TOC.-_start@ha",
    "addi 2, 2, .TOC.-_start@l",
    "mr 3, 1",
    "clrrdi 1, 1, 4",
    "li 0, 0",
    "stdu 0, -32(1)",
    "addis 12, 2, {relocate}@toc@ha",
    "addi 12, 12, {relocate}@toc@l",
    "mtctr 12",
    "bctrl",
    "trap",
    relocate = sym ldso_self_relocate,
);

// loongarch64 _start: hand the kernel stack to the shared Rust self-relocator
#[cfg(not(test))]
#[cfg(target_arch = "loongarch64")]
core::arch::global_asm!(
    ".weak _start",
    ".type _start, @function",
    "_start:",
    "move $a0, $sp",
    "bstrins.d $sp, $zero, 3, 0",
    "b {relocate}",
    relocate = sym ldso_self_relocate,
);

// ============================================================
// Entry point
// ============================================================

#[no_mangle]
pub unsafe extern "C" fn run_main(sp: usize, ldso_base: u64) -> ! {
    unsafe { load_and_jump(sp, ldso_base) }
}

// ============================================================
// String helpers (no_std)
// ============================================================

unsafe fn str_len(s: *const u8) -> usize {
    let start = s as usize;
    let mut p = s;
    // Volatile keeps the byte loop from being turned back into a call to
    // strlen(), which would recurse into this function.
    while (p as usize) & 7 != 0 {
        if core::ptr::read_volatile(p) == 0 {
            return p as usize - start;
        }
        p = p.add(1);
    }
    const ONES: u64 = 0x0101_0101_0101_0101;
    const HIGHS: u64 = 0x8080_8080_8080_8080;
    loop {
        let w = core::ptr::read(p as *const u64);
        let z = w.wrapping_sub(ONES) & !w & HIGHS;
        if z != 0 {
            return (p as usize - start) + (z.trailing_zeros() as usize / 8);
        }
        p = p.add(8);
    }
}

/// Bounded variant used for DT_RPATH/DT_RUNPATH, which must stay inside
/// DT_STRTAB..DT_STRTAB+DT_STRSZ even when the DSO is malformed.
unsafe fn strn_len(s: *const u8, max: usize) -> usize {
    let mut i = 0usize;
    while i < max && *s.add(i) != 0 {
        i += 1;
    }
    i
}

unsafe fn sym_count_from_gnu_hash(gh: usize, image_end: usize) -> usize {
    // The table is part of a mapped object, but a malformed DSO must not make
    // the loader walk arbitrary memory.  Cap the bucket/bloom/chain counts and
    // keep every access inside the object's image.
    const MAX_HASH_ENTRIES: usize = 1 << 22;
    if gh.checked_add(16).is_none_or(|v| v > image_end) {
        return 0;
    }
    let nb = u32::from_le_bytes(core::ptr::read_unaligned(gh as *const [u8; 4])) as usize;
    let symoffset =
        u32::from_le_bytes(core::ptr::read_unaligned((gh + 4) as *const [u8; 4])) as usize;
    let bloom_size =
        u32::from_le_bytes(core::ptr::read_unaligned((gh + 8) as *const [u8; 4])) as usize;
    if nb == 0 || nb > MAX_HASH_ENTRIES || bloom_size > MAX_HASH_ENTRIES {
        return 0;
    }
    let buckets = match gh
        .checked_add(16)
        .and_then(|v| v.checked_add(bloom_size * 8))
    {
        Some(v) => v,
        None => return 0,
    };
    let chain = match buckets.checked_add(nb * 4) {
        Some(v) if v <= image_end => v,
        _ => return 0,
    };
    let chain_entries = (image_end - chain) / 4;
    let mut max_idx = 0usize;
    let mut has_any = false;
    for i in 0..nb {
        let symidx = u32::from_le_bytes(core::ptr::read_unaligned(
            (buckets + i * 4) as *const [u8; 4],
        )) as usize;
        if symidx == 0 || symidx < symoffset {
            continue;
        }
        let mut idx = symidx;
        let mut steps = 0usize;
        loop {
            if steps >= MAX_HASH_ENTRIES {
                break;
            }
            steps += 1;
            let cidx = idx - symoffset;
            if cidx >= chain_entries {
                break;
            }
            if cidx > max_idx {
                max_idx = cidx;
            }
            has_any = true;
            let entry = u32::from_le_bytes(core::ptr::read_unaligned(
                (chain + cidx * 4) as *const [u8; 4],
            ));
            if entry & 1 != 0 {
                break;
            }
            idx += 1;
        }
    }
    if has_any {
        symoffset + max_idx + 1
    } else {
        symoffset
    }
}

unsafe fn sym_count_from_hash(h: usize, image_end: usize) -> usize {
    if h.checked_add(8).is_none_or(|v| v > image_end) {
        return 0;
    }
    let nchain = u32::from_le_bytes(core::ptr::read_unaligned((h + 4) as *const [u8; 4])) as usize;
    if nchain > (image_end - h) / 4 {
        0
    } else {
        nchain
    }
}

unsafe fn memcmp(a: *const c_void, b: *const c_void, n: usize) -> i32 {
    let a = a as *const u8;
    let b = b as *const u8;
    let mut i = 0usize;
    while i + 8 <= n {
        let wa = core::ptr::read_unaligned(a.add(i) as *const u64);
        let wb = core::ptr::read_unaligned(b.add(i) as *const u64);
        if wa != wb {
            break;
        }
        i += 8;
    }
    while i < n {
        let va = core::ptr::read_volatile(a.add(i));
        let vb = core::ptr::read_volatile(b.add(i));
        if va != vb {
            return va as i32 - vb as i32;
        }
        i += 1;
    }
    0
}

/// Compare null-terminated `a` (with known length) against null-terminated `b`.
unsafe fn str_eq(a: *const u8, a_len: usize, b: *const u8) -> bool {
    let mut i = 0;
    while i < a_len {
        if *a.add(i) != *b.add(i) {
            return false;
        }
        i += 1;
    }
    *b.add(a_len) == 0
}

/// Walk kernel-stack envp for a var starting with `prefix` (e.g. b"LD_LIBRARY_PATH=").
/// Returns pointer to the value part (after the '=') or None.
unsafe fn find_env(sp: usize, prefix: &[u8]) -> Option<*const u8> {
    let argc = *(sp as *const u64) as usize;
    // skip: argc + argv[0..argc] + NULL
    let mut p = sp + 8 + (argc + 1) * 8;
    loop {
        let env_ptr = *(p as *const u64) as *const u8;
        if env_ptr.is_null() {
            break;
        }
        let mut matches = true;
        let mut i = 0;
        while i < prefix.len() {
            if *env_ptr.add(i) != prefix[i] {
                matches = false;
                break;
            }
            i += 1;
        }
        if matches {
            return Some(env_ptr.add(prefix.len()));
        }
        p += 8;
    }
    None
}

const AT_FDCWD: i64 = -100;

// ============================================================
// Syscall wrappers (raw, no_std)
// ============================================================

fn sys_open(path: *const u8) -> i64 {
    unsafe { <Arch as Syscalls>::syscall3(SYS_OPENAT, AT_FDCWD, path as i64, 0) }
}

fn sys_readlink(path: *const u8, buf: *mut u8, bufsz: usize) -> i64 {
    unsafe {
        <Arch as Syscalls>::syscall4(
            SYS_READLINKAT,
            AT_FDCWD,
            path as i64,
            buf as i64,
            bufsz as i64,
        )
    }
}

fn sys_read(fd: i64, buf: *mut u8, count: usize) -> i64 {
    unsafe { <Arch as Syscalls>::syscall3(SYS_READ, fd, buf as i64, count as i64) }
}

fn sys_write(fd: i64, buf: *const u8, count: usize) -> i64 {
    unsafe { <Arch as Syscalls>::syscall3(SYS_WRITE, fd, buf as i64, count as i64) }
}

fn sys_close(fd: i64) {
    unsafe {
        <Arch as Syscalls>::syscall1(SYS_CLOSE, fd);
    }
}

fn sys_mmap(addr: *mut u8, length: usize, prot: i32, flags: i32, fd: i32, offset: i64) -> *mut u8 {
    let result = unsafe {
        <Arch as Syscalls>::syscall6(
            SYS_MMAP,
            addr as i64,
            length as i64,
            prot as i64,
            flags as i64,
            fd as i64,
            offset,
        )
    };
    if result < 0 && result > -crate::SYSCALL_ERR_MAX {
        return MAP_FAILED as *mut u8;
    }
    result as *mut u8
}

fn sys_exit(code: i32) -> ! {
    unsafe { <Arch as Syscalls>::syscall_noreturn1(SYS_EXIT, code as i64) }
}

fn sys_lseek(fd: i64, offset: i64) -> i64 {
    unsafe { <Arch as Syscalls>::syscall3(SYS_LSEEK, fd, offset, 0) }
}

#[cfg(target_arch = "x86_64")]
fn sys_arch_prctl(code: i64, addr: u64) -> i64 {
    unsafe { <Arch as Syscalls>::syscall2(SYS_ARCH_PRCTL, code, addr as i64) }
}

#[cfg(target_arch = "x86_64")]
#[inline(always)]
unsafe fn read_tp() -> usize {
    let tp: usize;
    core::arch::asm!("mov {}, fs:[0]", out(reg) tp);
    tp
}

#[cfg(target_arch = "aarch64")]
#[inline(always)]
unsafe fn read_tp() -> usize {
    let tp: usize;
    core::arch::asm!("mrs {}, tpidr_el0", out(reg) tp);
    tp
}

#[cfg(target_arch = "riscv64")]
#[inline(always)]
unsafe fn read_tp() -> usize {
    let tp: usize;
    core::arch::asm!("mv {}, tp", out(reg) tp);
    tp
}

#[cfg(target_arch = "powerpc64")]
#[inline(always)]
unsafe fn read_tp() -> usize {
    let tp: usize;
    core::arch::asm!("mr {}, 13", out(reg) tp);
    tp
}

#[cfg(target_arch = "loongarch64")]
#[inline(always)]
unsafe fn read_tp() -> usize {
    let tp: usize;
    core::arch::asm!("move {}, $tp", out(reg) tp);
    tp
}

#[cfg(target_arch = "x86_64")]
#[inline(always)]
unsafe fn write_tp(addr: usize) {
    sys_arch_prctl(0x1002, addr as u64);
}

#[cfg(target_arch = "aarch64")]
#[inline(always)]
unsafe fn write_tp(addr: usize) {
    core::arch::asm!("msr tpidr_el0, {}", in(reg) addr);
}

#[cfg(target_arch = "riscv64")]
#[inline(always)]
unsafe fn write_tp(addr: usize) {
    core::arch::asm!("mv tp, {}", in(reg) addr);
}

#[cfg(target_arch = "powerpc64")]
#[inline(always)]
unsafe fn write_tp(addr: usize) {
    core::arch::asm!("mr 13, {}", in(reg) addr);
}

#[cfg(target_arch = "loongarch64")]
#[inline(always)]
unsafe fn write_tp(addr: usize) {
    core::arch::asm!("move $tp, {}", in(reg) addr);
}

unsafe fn write_stderr(msg: &[u8]) {
    let _ = sys_write(2, msg.as_ptr(), msg.len());
}

unsafe fn write_hex_stderr(v: usize) {
    let mut buf = [0u8; 18];
    buf[0] = b'0';
    buf[1] = b'x';
    for i in 0..16 {
        let nibble = ((v >> (60 - i * 4)) & 0xf) as u8;
        buf[2 + i] = if nibble < 10 {
            b'0' + nibble
        } else {
            b'a' + nibble - 10
        };
    }
    write_stderr(&buf);
}

unsafe fn die(code: i32, label: &[u8], detail: usize) -> ! {
    write_stderr(b"[ldso fatal ");
    write_stderr(label);
    write_stderr(b" ");
    write_hex_stderr(detail);
    write_stderr(b"]\n");
    sys_exit(code)
}

// ============================================================
// ELF helpers
// ============================================================

// ============================================================
// Library search
// ============================================================

unsafe fn try_open(
    dir: *const u8,
    dir_len: usize,
    lib_name: *const u8,
    lib_name_len: usize,
) -> i64 {
    let bytes = match dir_len
        .checked_add(lib_name_len)
        .and_then(|n| n.checked_add(2))
    {
        Some(n) => n,
        None => return -1,
    };
    let buf = map_zeroed(bytes);
    if buf.is_null() {
        return -1;
    }
    core::ptr::copy_nonoverlapping(dir, buf, dir_len);
    *buf.add(dir_len) = b'/';
    core::ptr::copy_nonoverlapping(lib_name, buf.add(dir_len + 1), lib_name_len);
    *buf.add(dir_len + 1 + lib_name_len) = 0;
    let fd = sys_open(buf);
    sys_munmap(buf, bytes);
    fd
}

/// Resolve $ORIGIN lazily: only binaries whose RUNPATH uses it need the
/// /proc/self/exe readlink, and skipping it keeps startup lean.
unsafe fn ensure_origin() {
    if ORIGIN_READY {
        return;
    }
    let proc_exe = b"/proc/self/exe\0";
    let mut cap = 256usize;
    let mut exe_path = map_zeroed(cap);
    if exe_path.is_null() {
        return;
    }
    let len = loop {
        let r = sys_readlink(proc_exe.as_ptr(), exe_path, cap);
        if r <= 0 {
            sys_munmap(exe_path, cap);
            return;
        }
        if (r as usize) < cap {
            break r as usize;
        }
        let next = match cap.checked_mul(2) {
            Some(n) => n,
            None => {
                sys_munmap(exe_path, cap);
                return;
            }
        };
        let grown = map_zeroed(next);
        if grown.is_null() {
            sys_munmap(exe_path, cap);
            return;
        }
        sys_munmap(exe_path, cap);
        exe_path = grown;
        cap = next;
    };
    let mut slash = len;
    while slash > 0 {
        slash -= 1;
        if *exe_path.add(slash) == b'/' {
            break;
        }
    }
    ORIGIN_LEN = slash;
    if slash > ORIGIN_CAP {
        let grown = map_zeroed(slash);
        if grown.is_null() {
            sys_munmap(exe_path, cap);
            ORIGIN_LEN = 0;
            return;
        }
        if !ORIGIN_DIR.is_null() {
            sys_munmap(ORIGIN_DIR, ORIGIN_CAP);
        }
        ORIGIN_DIR = grown;
        ORIGIN_CAP = slash;
    }
    if slash > 0 {
        core::ptr::copy_nonoverlapping(exe_path, ORIGIN_DIR, slash);
    }
    sys_munmap(exe_path, cap);
    // Only mark the result usable once every step succeeded, so a transient
    // failure can be retried by a later lookup.
    ORIGIN_READY = true;
}

unsafe fn try_open_expanded_origin(
    dir: *const u8,
    dir_len: usize,
    lib_name: *const u8,
    lib_name_len: usize,
    origin: *const u8,
    origin_len: usize,
) -> i64 {
    if dir_len >= 7 {
        let pat = b"$ORIGIN";
        let mut matches = true;
        let mut i = 0;
        while i < 7 {
            if *dir.add(i) != pat[i] {
                matches = false;
                break;
            }
            i += 1;
        }
        if matches {
            let rem_len = dir_len - 7;
            let expanded_len = match origin_len.checked_add(rem_len) {
                Some(n) => n,
                None => return -1,
            };
            let expanded = map_zeroed(expanded_len);
            if expanded.is_null() {
                return -1;
            }
            if origin_len > 0 {
                core::ptr::copy_nonoverlapping(origin, expanded, origin_len);
            }
            if rem_len > 0 {
                core::ptr::copy_nonoverlapping(dir.add(7), expanded.add(origin_len), rem_len);
            }
            let fd = try_open(expanded, expanded_len, lib_name, lib_name_len);
            sys_munmap(expanded, expanded_len);
            return fd;
        }
    }
    try_open(dir, dir_len, lib_name, lib_name_len)
}

unsafe fn try_open_expanded(
    dir: *const u8,
    dir_len: usize,
    lib_name: *const u8,
    lib_name_len: usize,
) -> i64 {
    ensure_origin();
    try_open_expanded_origin(dir, dir_len, lib_name, lib_name_len, ORIGIN_DIR, ORIGIN_LEN)
}

unsafe fn object_origin(idx: usize) -> (*const u8, usize) {
    let obj = &(**LOADED.add(idx));
    let mut slash = 0usize;
    let mut found = false;
    if !obj.name.is_null() {
        let mut i = 0usize;
        while i < obj.name_cap && *obj.name.add(i) != 0 {
            if *obj.name.add(i) == b'/' {
                slash = i;
                found = true;
            }
            i += 1;
        }
    }
    if found {
        (obj.name, slash)
    } else {
        ensure_origin();
        (ORIGIN_DIR, ORIGIN_LEN)
    }
}

/// Split a colon-separated search path and return the first open fd.
unsafe fn find_in_path_list<F>(list: *const u8, list_len: usize, mut try_dir: F) -> i64
where
    F: FnMut(*const u8, usize) -> i64,
{
    let mut start = 0usize;
    while start < list_len {
        let mut end = start;
        while end < list_len && *list.add(end) != b':' {
            end += 1;
        }
        if end > start {
            let fd = try_dir(list.add(start), end - start);
            if fd >= 0 {
                return fd;
            }
        }
        if end >= list_len {
            break;
        }
        start = end + 1;
    }
    -1
}

unsafe fn find_library_fd(
    lib_name: *const u8,
    lib_name_len: usize,
    ld_path: Option<*const u8>,
    needed_by: Option<usize>,
) -> i64 {
    // A name with a slash is a path, not something to search for.
    if lib_name_len > 0 {
        let mut i = 0usize;
        let mut has_slash = false;
        while i < lib_name_len {
            if *lib_name.add(i) == b'/' {
                has_slash = true;
                break;
            }
            i += 1;
        }
        if has_slash {
            let fd = sys_open(lib_name);
            return if fd >= 0 { fd } else { -1 };
        }
    }

    if let Some(ldp) = ld_path {
        let fd = find_in_path_list(ldp, str_len(ldp), |dir, dir_len| unsafe {
            try_open(dir, dir_len, lib_name, lib_name_len)
        });
        if fd >= 0 {
            return fd;
        }
    }

    // Walk the requesting object's RUNPATH/RPATH, then its loader chain.
    let mut cur = needed_by;
    let mut guard = 0usize;
    while let Some(idx) = cur {
        if idx >= LOADED_COUNT || guard >= LOADED_COUNT {
            break;
        }
        guard += 1;
        let (rp, rp_len) = ((**LOADED.add(idx)).rpath, (**LOADED.add(idx)).rpath_len);
        if !rp.is_null() && rp_len > 0 {
            let (origin, origin_len) = object_origin(idx);
            // In a setuid/setgid process the executable's pathname (and thus
            // $ORIGIN) is chosen by the caller of execve, so musl refuses to
            // expand $ORIGIN from the main program.  Libraries are safe: their
            // path came from a trusted search or dlopen().
            let allow_origin = !(SECURE_MODE && idx == 0);
            let fd = find_in_path_list(rp, rp_len, |dir, dir_len| unsafe {
                if !allow_origin && dir_len >= 7 {
                    let mut is_origin = true;
                    let pat = b"$ORIGIN";
                    let mut k = 0usize;
                    while k < 7 {
                        if *dir.add(k) != pat[k] {
                            is_origin = false;
                            break;
                        }
                        k += 1;
                    }
                    if is_origin {
                        return -1;
                    }
                }
                try_open_expanded_origin(dir, dir_len, lib_name, lib_name_len, origin, origin_len)
            });
            if fd >= 0 {
                return fd;
            }
        }
        let parent = (**LOADED.add(idx)).needed_by;
        cur = if parent == NO_IDX {
            None
        } else {
            Some(parent as usize)
        };
    }

    let defaults: &[&[u8]] = &[b"/lib", b"/usr/lib", b"/usr/local/lib"];
    for dir in defaults {
        let fd = try_open(dir.as_ptr(), dir.len(), lib_name, lib_name_len);
        if fd >= 0 {
            return fd;
        }
    }

    -1
}

// ============================================================
// DSO loading
// ============================================================

/// Load a shared object from an already-open fd at the given base address.
/// Registers it in the LOADED array. Returns true on success.
fn sys_munmap(addr: *mut u8, length: usize) -> i64 {
    unsafe { <Arch as Syscalls>::syscall2(SYS_MUNMAP, addr as i64, length as i64) }
}

fn sys_mprotect(addr: *mut u8, length: usize, prot: i32) -> i64 {
    unsafe { <Arch as Syscalls>::syscall3(SYS_MPROTECT, addr as i64, length as i64, prot as i64) }
}

/// Make a loaded object's PT_GNU_RELRO range read-only after relocations have
/// been applied.  Without this the GOT/.data.rel.ro stay writable for the
/// lifetime of the process.
unsafe fn apply_relro(idx: usize) {
    if idx >= LOADED_COUNT {
        return;
    }
    let obj = &**LOADED.add(idx);
    if obj.relro_size == 0 || obj.relro_start == 0 {
        return;
    }
    let relro_end = match obj.relro_start.checked_add(obj.relro_size) {
        Some(v) => v,
        None => return,
    };
    // A malformed RELRO range must not mprotect arbitrary pages.
    if obj.relro_start < obj.map_start || relro_end > obj.map_end {
        return;
    }
    let page = PAGE_SIZE;
    let start = (obj.relro_start as usize) & !(page - 1);
    let end = match (obj.relro_start as usize)
        .checked_add(obj.relro_size as usize)
        .and_then(|e| e.checked_add(page - 1))
    {
        Some(e) => e & !(page - 1),
        None => return,
    };
    if end > start {
        let _ = sys_mprotect(start as *mut u8, end - start, PROT_READ);
    }
}

unsafe fn apply_all_relro() {
    for i in 0..LOADED_COUNT {
        apply_relro(i);
    }
}

unsafe fn fd_identity(fd: i64) -> (u64, u64) {
    // st_dev and st_ino are the first two 64-bit words of struct stat on all
    // supported architectures.
    let mut st = [0u64; 32];
    let r = <Arch as Syscalls>::syscall2(SYS_FSTAT, fd, st.as_mut_ptr() as i64);
    if r < 0 {
        (0, 0)
    } else {
        (st[0], st[1])
    }
}

/// True when `[addr, addr+len)` lies inside one of the segments that were
/// actually mapped.  `total_size` alone is not enough: a malformed PT_LOAD
/// can leave holes between segments, and a dynamic-table pointer into such a
/// hole faults when walked.
unsafe fn segs_range_ok(segs: &[LoadSeg], count: usize, base: u64, addr: u64, len: u64) -> bool {
    let end = match addr.checked_add(len) {
        Some(v) => v,
        None => return false,
    };
    for i in 0..count {
        let seg = segs[i];
        let adj = seg.p_vaddr & (PAGE_SIZE as u64 - 1);
        let start = match base.checked_add(seg.p_vaddr - adj) {
            Some(v) => v,
            None => continue,
        };
        let mem_len = match seg
            .p_memsz
            .checked_add(adj)
            .and_then(|v| v.checked_add(PAGE_SIZE as u64 - 1))
        {
            Some(v) => v & !(PAGE_SIZE as u64 - 1),
            None => continue,
        };
        if mem_len == 0 {
            continue;
        }
        let seg_end = match start.checked_add(mem_len) {
            Some(v) => v,
            None => continue,
        };
        if addr >= start && end <= seg_end {
            return true;
        }
    }
    false
}

/// End of the mapped segment containing `addr`, or 0 when it is in a hole.
/// Used to bound linear scans such as the GNU hash chain walk.
unsafe fn seg_limit(segs: &[LoadSeg], count: usize, base: u64, addr: u64) -> u64 {
    for i in 0..count {
        let seg = segs[i];
        let adj = seg.p_vaddr & (PAGE_SIZE as u64 - 1);
        let start = match base.checked_add(seg.p_vaddr - adj) {
            Some(v) => v,
            None => continue,
        };
        let mem_len = match seg
            .p_memsz
            .checked_add(adj)
            .and_then(|v| v.checked_add(PAGE_SIZE as u64 - 1))
        {
            Some(v) => v & !(PAGE_SIZE as u64 - 1),
            None => continue,
        };
        if mem_len == 0 {
            continue;
        }
        let seg_end = match start.checked_add(mem_len) {
            Some(v) => v,
            None => continue,
        };
        if addr >= start && addr < seg_end {
            return seg_end;
        }
    }
    0
}

unsafe fn fd_file_size(fd: i64) -> u64 {
    // st_size is the seventh 64-bit word in both the x86_64 and the generic
    // 64-bit struct stat layouts.
    let mut st = [0u64; 32];
    let r = <Arch as Syscalls>::syscall2(SYS_FSTAT, fd, st.as_mut_ptr() as i64);
    if r < 0 {
        0
    } else {
        st[6]
    }
}

unsafe fn loaded_object_by_identity(dev: u64, ino: u64) -> Option<usize> {
    if dev == 0 && ino == 0 {
        return None;
    }
    for i in 1..LOADED_COUNT {
        if (**LOADED.add(i)).dev == dev && (**LOADED.add(i)).ino == ino {
            return Some(i);
        }
    }
    None
}

unsafe fn resolve_fd_path(fd: i64) -> usize {
    // Keep the /proc path in its own buffer: readlinkat reads the path while
    // writing the result, so aliasing the two would be undefined.
    let mut proc_path = [0u8; 64];
    let prefix = b"/proc/self/fd/";
    let mut pos = 0usize;
    for &b in prefix {
        if pos + 1 >= proc_path.len() {
            return 0;
        }
        proc_path[pos] = b;
        pos += 1;
    }
    let mut n = fd as u64;
    let mut digits = [0u8; 20];
    let mut d = 0usize;
    loop {
        digits[d] = b'0' + (n % 10) as u8;
        d += 1;
        n /= 10;
        if n == 0 {
            break;
        }
    }
    while d > 0 {
        d -= 1;
        if pos + 1 >= proc_path.len() {
            return 0;
        }
        proc_path[pos] = digits[d];
        pos += 1;
    }
    proc_path[pos] = 0;
    let mut cap = if LOADED_PATH_CAP == 0 {
        256
    } else {
        LOADED_PATH_CAP
    };
    loop {
        if cap > LOADED_PATH_CAP {
            let next = map_zeroed(cap);
            if next.is_null() {
                return 0;
            }
            if !LOADED_PATH.is_null() {
                sys_munmap(LOADED_PATH, LOADED_PATH_CAP);
            }
            LOADED_PATH = next;
            LOADED_PATH_CAP = cap;
        }
        let r = sys_readlink(proc_path.as_ptr(), LOADED_PATH, LOADED_PATH_CAP);
        if r <= 0 {
            return 0;
        }
        if (r as usize) < LOADED_PATH_CAP {
            return r as usize;
        }
        cap = match cap.checked_mul(2) {
            Some(n) => n,
            None => return 0,
        };
    }
}

unsafe fn load_dso_from_fd(fd: i64, desired_base: u64) -> Option<u64> {
    LOADED_PATH_LEN = resolve_fd_path(fd);
    let object_dev_ino = fd_identity(fd);
    let object_dev = object_dev_ino.0;
    let object_ino = object_dev_ino.1;
    let mut buf = [0u8; PAGE_SIZE];
    let n = sys_read(fd, buf.as_mut_ptr(), buf.len());
    if n < 64 {
        return None;
    }
    if !is_elf_magic(buf.as_ptr()) {
        return None;
    }

    let e_phoff = u64::from_le_bytes(buf[32..40].try_into().unwrap());
    let e_phnum = u16::from_le_bytes(buf[56..58].try_into().unwrap()) as usize;
    let phdr_bytes = match e_phnum.checked_mul(PHDR_SIZE) {
        Some(v) => v,
        None => return None,
    };
    let phdr_end = match (e_phoff as usize).checked_add(phdr_bytes) {
        Some(v) => v,
        None => return None,
    };
    if phdr_end > n as usize {
        return None;
    }

    let mut segs: [LoadSeg; 8] = [LoadSeg {
        p_offset: 0,
        p_vaddr: 0,
        p_filesz: 0,
        p_memsz: 0,
        p_flags: 0,
    }; 8];
    let mut seg_count: usize = 0;
    let mut min_vaddr = u64::MAX;
    let mut max_vaddr_end = 0u64;

    let mut tls_vaddr: u64 = 0;
    let mut tls_filesz: u64 = 0;
    let mut tls_memsz: u64 = 0;
    let mut tls_align: u64 = 0;
    let mut relro_vaddr: u64 = 0;
    let mut relro_memsz: u64 = 0;
    let mut text_vstart = u64::MAX;
    let mut text_vend = 0u64;
    let file_size = fd_file_size(fd);
    if file_size == 0 {
        return None;
    }

    for i in 0..e_phnum {
        let ph = buf.as_ptr().add(e_phoff as usize + i * PHDR_SIZE);
        let p_type = phdr_type(ph);
        if p_type == PT_TLS {
            tls_vaddr = phdr_u64(ph, PH_VADDR);
            tls_filesz = phdr_u64(ph, PH_FILESZ);
            tls_memsz = phdr_u64(ph, PH_MEMSZ);
            tls_align = phdr_u64(ph, PH_ALIGN);
            continue;
        }
        if p_type == PT_GNU_RELRO {
            relro_vaddr = phdr_u64(ph, PH_VADDR);
            relro_memsz = phdr_u64(ph, PH_MEMSZ);
            continue;
        }
        if p_type != PT_LOAD {
            continue;
        }
        if seg_count >= segs.len() {
            return None;
        }
        let p_flags = phdr_u32(ph, PH_FLAGS);
        let p_offset = phdr_u64(ph, PH_OFFSET);
        let p_vaddr = phdr_u64(ph, PH_VADDR);
        let p_filesz = phdr_u64(ph, PH_FILESZ);
        let p_memsz = phdr_u64(ph, PH_MEMSZ);
        // A segment may not be larger in the file than in memory, may not
        // extend past EOF (mmap would succeed but touching the page SIGBUSes),
        // and its file and virtual addresses must be page-congruent.
        if p_filesz > p_memsz
            || p_offset
                .checked_add(p_filesz)
                .is_none_or(|end| end > file_size)
            || (p_offset & (PAGE_SIZE as u64 - 1)) != (p_vaddr & (PAGE_SIZE as u64 - 1))
        {
            return None;
        }
        segs[seg_count] = LoadSeg {
            p_offset,
            p_vaddr,
            p_filesz,
            p_memsz,
            p_flags,
        };
        seg_count += 1;
        if p_vaddr < min_vaddr {
            min_vaddr = p_vaddr;
        }
        let end = match p_vaddr.checked_add(p_memsz) {
            Some(v) => v,
            None => return None,
        };
        if end > max_vaddr_end {
            max_vaddr_end = end;
        }
        if p_flags & PF_X != 0 {
            if p_vaddr < text_vstart {
                text_vstart = p_vaddr;
            }
            if end > text_vend {
                text_vend = end;
            }
        }
    }

    if seg_count == 0 || min_vaddr == u64::MAX {
        return None;
    }

    let total_size = match max_vaddr_end.checked_add(PAGE_SIZE as u64 - 1) {
        Some(v) => (v & !(PAGE_SIZE as u64 - 1)) as usize,
        None => return None,
    };
    if total_size == 0 || total_size > isize::MAX as usize {
        return None;
    }
    if tls_memsz != 0
        && (tls_filesz > tls_memsz
            || tls_vaddr
                .checked_add(tls_memsz)
                .is_none_or(|end| end > total_size as u64))
    {
        return None;
    }

    // ASLR may place our own stack or the executable at the
    // desired base. Probe for a free span before committing with MAP_FIXED.
    let mut base = desired_base;
    let actual_base = loop {
        let probe = sys_mmap(
            base as *mut u8,
            total_size,
            PROT_NONE,
            MAP_PRIVATE | MAP_ANONYMOUS,
            -1,
            0,
        );
        if probe as usize == base as usize {
            sys_munmap(probe, total_size);
            break base;
        }
        if probe as usize != MAP_FAILED {
            sys_munmap(probe, total_size);
        }
        base += DSO_BASE_STRIDE;
        if base > desired_base + DSO_BASE_STRIDE * 16 {
            return None;
        }
    };

    let tls_image = (actual_base + tls_vaddr) as *const u8;
    let map_ranges = map_zeroed(seg_count * core::mem::size_of::<MapRange>()) as *mut MapRange;
    if map_ranges.is_null() {
        return None;
    }

    for i in 0..seg_count {
        let seg = segs[i];
        let adj = seg.p_vaddr & (PAGE_SIZE as u64 - 1);
        let map_addr = match actual_base.checked_add(seg.p_vaddr - adj) {
            Some(v) => v,
            None => return None,
        };
        let map_off = match seg.p_offset.checked_sub(adj) {
            Some(v) => v,
            None => return None,
        };
        let mem_len_u64 = match seg
            .p_memsz
            .checked_add(adj)
            .and_then(|v| v.checked_add(PAGE_SIZE as u64 - 1))
        {
            Some(v) => v & !(PAGE_SIZE as u64 - 1),
            None => return None,
        };
        let file_len_u64 = match seg
            .p_filesz
            .checked_add(adj)
            .and_then(|v| v.checked_add(PAGE_SIZE as u64 - 1))
        {
            Some(v) => v & !(PAGE_SIZE as u64 - 1),
            None => return None,
        };
        if mem_len_u64 > isize::MAX as u64 || file_len_u64 > isize::MAX as u64 {
            return None;
        }
        let mem_len = mem_len_u64 as usize;
        let file_len = file_len_u64 as usize;
        let prot = prot_from_flags(seg.p_flags);
        let range_end = match map_addr.checked_add(mem_len_u64) {
            Some(v) => v,
            None => return None,
        };
        *map_ranges.add(i) = MapRange {
            start: map_addr,
            end: range_end,
            prot,
        };
        let has_bss = seg.p_memsz > seg.p_filesz;
        // Zeroing the tail of the last file page requires write access even
        // when the segment is read-only/executable (a valid, if unusual,
        // ELF can put zero-filled data after an R-X file page).
        let map_prot = if has_bss { prot | PROT_WRITE } else { prot };

        if file_len > 0 {
            let fp = sys_mmap(
                map_addr as *mut u8,
                file_len,
                map_prot,
                MAP_PRIVATE | MAP_FIXED,
                fd as i32,
                map_off as i64,
            );
            if fp as usize == MAP_FAILED {
                return None;
            }
        }

        if has_bss {
            let vseg = match actual_base.checked_add(seg.p_vaddr) {
                Some(v) => v,
                None => return None,
            };
            // The last file page can contain bytes beyond p_filesz; zero just
            // that part. The remaining BSS is fresh anonymous zero pages.
            let bss_start = match vseg.checked_add(seg.p_filesz) {
                Some(v) => v,
                None => return None,
            };
            let bss_end = match vseg.checked_add(seg.p_memsz) {
                Some(v) => v,
                None => return None,
            };
            let file_end = match map_addr.checked_add(file_len_u64) {
                Some(v) => v,
                None => return None,
            };
            let zero_end = if file_end < bss_end {
                file_end
            } else {
                bss_end
            };
            if zero_end > bss_start {
                core::ptr::write_bytes(bss_start as *mut u8, 0, (zero_end - bss_start) as usize);
            }
            if map_prot != prot
                && file_len > 0
                && sys_mprotect(map_addr as *mut u8, file_len, prot) < 0
            {
                return None;
            }
            if mem_len > file_len {
                let tail = match map_addr.checked_add(file_len_u64) {
                    Some(v) => v,
                    None => return None,
                };
                let tp = sys_mmap(
                    tail as *mut u8,
                    mem_len - file_len,
                    prot,
                    MAP_PRIVATE | MAP_FIXED | MAP_ANONYMOUS,
                    -1,
                    0,
                );
                if tp as usize == MAP_FAILED {
                    return None;
                }
            }
        }
    }

    // Find PT_DYNAMIC
    let mut dyn_vaddr: u64 = 0;
    let mut dyn_memsz: u64 = 0;
    for i in 0..e_phnum {
        let ph = buf.as_ptr().add(e_phoff as usize + i * PHDR_SIZE);
        let p_type = phdr_type(ph);
        if p_type == PT_DYNAMIC {
            dyn_vaddr = phdr_u64(ph, PH_VADDR);
            dyn_memsz = phdr_u64(ph, PH_MEMSZ);
            break;
        }
    }
    if dyn_vaddr == 0 || dyn_memsz == 0 {
        return None;
    }
    let dyn_addr = match actual_base.checked_add(dyn_vaddr) {
        Some(v) => v,
        None => return None,
    };
    if !segs_range_ok(&segs, seg_count, actual_base, dyn_addr, dyn_memsz) {
        return None;
    }

    // Parse DT_SYMTAB, DT_STRTAB, DT_STRSZ
    let mut dt_symtab: u64 = 0;
    let mut dt_strtab: u64 = 0;
    let mut dt_strsz: u64 = 0;
    let mut dt_init: u64 = 0;
    let mut dt_init_array: u64 = 0;
    let mut dt_init_array_sz: u64 = 0;
    let mut dt_init_present = false;
    let mut dt_init_array_present = false;
    let mut dt_gnu_hash: u64 = 0;
    let mut dt_hash: u64 = 0;
    let mut dt_versym: u64 = 0;
    let mut dt_rpath_off: u64 = 0;
    let mut dt_rpath_present = false;
    let mut dt_runpath_off: u64 = 0;
    let mut dt_runpath_present = false;
    let mut dyns = DynRange::new(dyn_addr as usize, dyn_memsz as usize);
    while let Some((d_tag, d_val)) = dyns.next() {
        match d_tag {
            DT_SYMTAB => dt_symtab = d_val,
            DT_STRTAB => dt_strtab = d_val,
            DT_STRSZ => dt_strsz = d_val,
            DT_GNU_HASH => dt_gnu_hash = d_val,
            DT_HASH => dt_hash = d_val,
            DT_VERSYM => dt_versym = d_val,
            DT_RUNPATH => {
                dt_runpath_off = d_val;
                dt_runpath_present = true;
            }
            DT_RPATH => {
                dt_rpath_off = d_val;
                dt_rpath_present = true;
            }
            DT_INIT => {
                dt_init = d_val;
                dt_init_present = true;
            }
            DT_INIT_ARRAY => {
                dt_init_array = d_val;
                dt_init_array_present = true;
            }
            DT_INIT_ARRAYSZ => dt_init_array_sz = d_val,
            _ => {}
        }
    }

    let image_end = actual_base + total_size as u64;
    let in_image = |v: u64| v != 0 && v < total_size as u64;
    let seg_ok = |off: u64, len: u64| match actual_base.checked_add(off) {
        Some(addr) => segs_range_ok(&segs, seg_count, actual_base, addr, len),
        None => false,
    };

    let symtab_ptr = if in_image(dt_symtab) && seg_ok(dt_symtab, 0) {
        (actual_base + dt_symtab) as *const u8
    } else {
        core::ptr::null()
    };
    let strsz = if in_image(dt_strtab)
        && dt_strsz <= total_size as u64 - dt_strtab
        && seg_ok(dt_strtab, dt_strsz)
    {
        dt_strsz as usize
    } else {
        0
    };
    let strtab_ptr = if strsz > 0 {
        (actual_base + dt_strtab) as *const u8
    } else {
        core::ptr::null()
    };
    let (rpath, rpath_len) = if strsz > 0 && dt_runpath_present && dt_runpath_off < dt_strsz {
        let off = dt_runpath_off as usize;
        let p = strtab_ptr.add(off);
        (p, strn_len(p, strsz - off))
    } else if strsz > 0 && dt_rpath_present && dt_rpath_off < dt_strsz {
        let off = dt_rpath_off as usize;
        let p = strtab_ptr.add(off);
        (p, strn_len(p, strsz - off))
    } else {
        (core::ptr::null(), 0)
    };

    // Reject out-of-image dynamic tables outright; a malformed DSO must not
    // leave dangling pointers in the loaded-object table.
    for table in [dt_gnu_hash, dt_hash, dt_versym, dt_init_array] {
        if table != 0 && (table >= total_size as u64 || !seg_ok(table, 0)) {
            return None;
        }
    }
    if dt_init != 0 && (dt_init >= total_size as u64 || !seg_ok(dt_init, 0)) {
        return None;
    }
    if dt_init_array != 0
        && (dt_init_array_sz > total_size as u64
            || dt_init_array > total_size as u64 - dt_init_array_sz
            || !seg_ok(dt_init_array, dt_init_array_sz))
    {
        return None;
    }

    let mut sym_count: usize = 0;
    if dt_gnu_hash != 0 && seg_ok(dt_gnu_hash, 16) {
        let start = (actual_base + dt_gnu_hash) as usize;
        let limit = seg_limit(&segs, seg_count, actual_base, start as u64);
        let end = if limit != 0 && limit < image_end {
            limit as usize
        } else {
            image_end as usize
        };
        sym_count = sym_count_from_gnu_hash(start, end);
    } else if dt_hash != 0 && seg_ok(dt_hash, 8) {
        let start = (actual_base + dt_hash) as usize;
        let limit = seg_limit(&segs, seg_count, actual_base, start as u64);
        let end = if limit != 0 && limit < image_end {
            limit as usize
        } else {
            image_end as usize
        };
        sym_count = sym_count_from_hash(start, end);
    } else if dt_strtab > dt_symtab && dt_strtab - dt_symtab >= SYMTAB_ENT_SIZE as u64 {
        sym_count = ((dt_strtab - dt_symtab) / SYMTAB_ENT_SIZE as u64) as usize;
    }

    {
        let value = LoadedObject {
            base: actual_base,
            symtab: symtab_ptr,
            sym_count,
            strtab: strtab_ptr,
            strsz,
            gnu_hash: if dt_gnu_hash != 0 {
                (actual_base + dt_gnu_hash) as usize
            } else {
                0
            },
            hash: if dt_hash != 0 {
                (actual_base + dt_hash) as usize
            } else {
                0
            },
            versym: if dt_versym != 0 {
                (actual_base + dt_versym) as usize
            } else {
                0
            },
            dyn_addr: dyn_addr as usize,
            dyn_memsz: dyn_memsz as usize,
            tls_image,
            tls_filesz,
            tls_memsz,
            tls_align,
            init: actual_base + dt_init,
            init_array: actual_base + dt_init_array,
            init_array_sz: dt_init_array_sz,
            init_present: dt_init_present,
            init_array_present: dt_init_array_present,
            text_start: if text_vend > text_vstart {
                actual_base + text_vstart
            } else {
                0
            },
            text_end: actual_base + text_vend,
            global: false,
            is_self: false,
            dev: object_dev,
            ino: object_ino,
            map_start: actual_base + min_vaddr,
            map_end: actual_base + max_vaddr_end,
            map_ranges,
            map_range_count: seg_count,
            relro_start: if relro_memsz != 0 {
                actual_base + relro_vaddr
            } else {
                0
            },
            relro_size: relro_memsz,
            needed_by: NO_IDX,
            dep_count: 0,
            dep_cap: 0,
            deps: core::ptr::null_mut(),
            deps_inline: [0; 4],
            rpath,
            rpath_len,
            nodelete: false,
            name: core::ptr::null_mut(),
            name_cap: 0,
            name_inline: [0; 64],
        };
        // Every table the loader will dereference must live in one of the
        // mapped PT_LOAD ranges; a pointer into a gap between segments would
        // otherwise fault when the table is walked.
        {
            let obj = &value;
            if !obj_range_ok(obj, dyn_addr as u64, dyn_memsz as u64, false) {
                return None;
            }
            if !symtab_ptr.is_null() {
                let sz = match sym_count.checked_mul(SYMTAB_ENT_SIZE) {
                    Some(v) => v as u64,
                    None => return None,
                };
                if !obj_range_ok(obj, symtab_ptr as u64, sz, false) {
                    return None;
                }
            }
            if !strtab_ptr.is_null()
                && strsz > 0
                && !obj_range_ok(obj, strtab_ptr as u64, strsz as u64, false)
            {
                return None;
            }
            if dt_gnu_hash != 0 && !obj_range_ok(obj, actual_base + dt_gnu_hash, 16, false) {
                return None;
            }
            if dt_hash != 0 && !obj_range_ok(obj, actual_base + dt_hash, 8, false) {
                return None;
            }
            if dt_versym != 0 {
                let sz = match sym_count.checked_mul(2) {
                    Some(v) => v as u64,
                    None => return None,
                };
                if !obj_range_ok(obj, actual_base + dt_versym, sz, false) {
                    return None;
                }
            }
            if dt_init_array_present
                && dt_init_array_sz > 0
                && !obj_range_ok(obj, value.init_array, dt_init_array_sz, false)
            {
                return None;
            }
            if dt_init_present
                && value.init != 0
                && value.init != value.base
                && !(value.text_end > value.text_start
                    && value.init >= value.text_start
                    && value.init < value.text_end)
            {
                return None;
            }
            if tls_filesz > 0 && !obj_range_ok(obj, tls_image as u64, tls_filesz, false) {
                return None;
            }
        }
        if push_object(value).is_none() {
            return None;
        }
    }

    Some(actual_base)
}

// ============================================================
// Symbol resolution
// ============================================================

/// Look up symbol name from object's own symtab, then search all loaded objects.
unsafe fn resolve_symbol_from_index(obj_idx: usize, sym_idx: usize) -> u64 {
    let obj = &(**LOADED.add(obj_idx));
    if sym_idx == 0 || obj.symtab.is_null() || obj.strtab.is_null() {
        return 0;
    }
    let sym_entry = obj.symtab.add(sym_idx * SYMTAB_ENT_SIZE);
    let st_name =
        u32::from_le_bytes(core::ptr::read_unaligned(sym_entry as *const [u8; 4])) as usize;
    if st_name >= obj.strsz {
        return 0;
    }
    let name = obj.strtab.add(st_name);
    resolve_symbol(name)
}

/// Read a little-endian 32-bit word from an unaligned address.
#[inline]
unsafe fn ld_u32(p: *const u8) -> u32 {
    u32::from_le(core::ptr::read_unaligned(p as *const u32))
}

/// Read a little-endian 64-bit word from an unaligned address.
#[inline]
unsafe fn ld_u64(p: *const u8) -> u64 {
    u64::from_le(core::ptr::read_unaligned(p as *const u64))
}

#[inline]
unsafe fn hash_gnu(name: *const u8, len: usize) -> u32 {
    let mut h: u32 = 5381;
    let mut i = 0usize;
    while i < len {
        h = h.wrapping_mul(33).wrapping_add(*name.add(i) as u32);
        i += 1;
    }
    h
}

#[inline]
unsafe fn hash_sysv(name: *const u8, len: usize) -> u32 {
    let mut h: u32 = 0;
    let mut i = 0usize;
    while i < len {
        h = h.wrapping_shl(4).wrapping_add(*name.add(i) as u32);
        let g = h & 0xf000_0000;
        if g != 0 {
            h ^= g >> 24;
            h &= !g;
        }
        i += 1;
    }
    h
}

/// Return the symbol at `idx` if it is a defined global/weak symbol named
/// `name`, preserving the filtering the linear scan used to do.
unsafe fn match_sym(
    obj: &LoadedObject,
    idx: usize,
    name: *const u8,
    name_len: usize,
) -> Option<(u64, usize)> {
    if idx == 0 || idx >= obj.sym_count {
        return None;
    }
    let sym = obj.symtab.add(idx * SYMTAB_ENT_SIZE);
    let st_name = ld_u32(sym) as usize;
    let info = *sym.add(4);
    if info >> 4 == 0 {
        return None;
    }
    let shndx = u16::from_le_bytes(core::ptr::read_unaligned(sym.add(6) as *const [u8; 2]));
    let value = ld_u64(sym.add(8));
    // An undefined symbol must not satisfy a lookup.  ET_EXEC objects can
    // carry a non-zero st_value (the PLT stub) for an undefined function;
    // returning it makes the PLT jump to itself forever.
    if shndx == 0 || value == 0 || st_name >= obj.strsz {
        return None;
    }
    if !str_eq(name, name_len, obj.strtab.add(st_name)) {
        return None;
    }
    Some((obj.base + value, ld_u64(sym.add(16)) as usize))
}

/// A symbol is "default" when its .gnu.version entry does not have the hidden
/// bit set (i.e. it is exported as `foo@@VER`, not `foo@VER`). Symbol lookup
/// must prefer the default version; libnuma, for example, exports an old 1.1
/// ABI and a 1.2 ABI under the same name.
unsafe fn sym_is_default(obj: &LoadedObject, idx: usize) -> bool {
    if obj.versym == 0 || idx >= obj.sym_count {
        return true;
    }
    let v = u16::from_le_bytes(core::ptr::read_unaligned(
        (obj.versym as *const u8).add(idx * 2) as *const [u8; 2],
    ));
    v & 0x8000 == 0
}

unsafe fn lookup_gnu(obj: &LoadedObject, name: *const u8, name_len: usize) -> Option<(u64, usize)> {
    let gh = obj.gnu_hash as *const u8;
    let nbuckets = ld_u32(gh) as usize;
    let symoffset = ld_u32(gh.add(4)) as usize;
    let bloom_size = ld_u32(gh.add(8)) as usize;
    let bloom_shift = ld_u32(gh.add(12));
    if nbuckets == 0 || bloom_size == 0 || symoffset >= obj.sym_count {
        return None;
    }
    let bloom = (gh as usize + 16) as *const u8;
    let buckets = bloom.add(bloom_size * 8);
    let chain = buckets.add(nbuckets * 4);
    let h = hash_gnu(name, name_len);
    let word = ld_u64(bloom.add(((h as usize) / 64) % bloom_size * 8));
    let mask = (1u64 << (h % 64)) | (1u64 << ((h >> bloom_shift) % 64));
    if word & mask != mask {
        return None;
    }
    let mut idx = ld_u32(buckets.add((h as usize % nbuckets) * 4)) as usize;
    if idx < symoffset || idx >= obj.sym_count {
        return None;
    }
    let mut fallback = None;
    loop {
        let c = ld_u32(chain.add((idx - symoffset) * 4));
        if (c | 1) == (h | 1) {
            if let Some(r) = match_sym(obj, idx, name, name_len) {
                if sym_is_default(obj, idx) {
                    return Some(r);
                }
                if fallback.is_none() {
                    fallback = Some(r);
                }
            }
        }
        if c & 1 != 0 {
            break;
        }
        idx += 1;
        if idx >= obj.sym_count {
            break;
        }
    }
    fallback
}

unsafe fn lookup_sysv(
    obj: &LoadedObject,
    name: *const u8,
    name_len: usize,
) -> Option<(u64, usize)> {
    let h = obj.hash as *const u8;
    let nbucket = ld_u32(h) as usize;
    let nchain = ld_u32(h.add(4)) as usize;
    if nbucket == 0 || nchain == 0 {
        return None;
    }
    let buckets = h.add(8);
    let chains = buckets.add(nbucket * 4);
    let mut idx = ld_u32(buckets.add((hash_sysv(name, name_len) as usize % nbucket) * 4)) as usize;
    let mut fallback = None;
    while idx != 0 && idx < nchain {
        if let Some(r) = match_sym(obj, idx, name, name_len) {
            if sym_is_default(obj, idx) {
                return Some(r);
            }
            if fallback.is_none() {
                fallback = Some(r);
            }
        }
        idx = ld_u32(chains.add(idx * 4)) as usize;
    }
    fallback
}

unsafe fn lookup_linear(
    obj: &LoadedObject,
    name: *const u8,
    name_len: usize,
) -> Option<(u64, usize)> {
    let mut j = 0usize;
    let mut fallback = None;
    while j < obj.sym_count {
        if let Some(r) = match_sym(obj, j, name, name_len) {
            if sym_is_default(obj, j) {
                return Some(r);
            }
            if fallback.is_none() {
                fallback = Some(r);
            }
        }
        j += 1;
    }
    fallback
}

/// Search all loaded objects for a symbol with the given null-terminated name.
/// Returns the resolved address (base + st_value) or 0 if not found.
unsafe fn resolve_symbol(name: *const u8) -> u64 {
    resolve_symbol_with_size(name, usize::MAX).0
}

/// Same as resolve_symbol but also returns the defining symbol's st_size.
/// `exclude` is an object index to skip (use usize::MAX to skip nothing).
unsafe fn resolve_symbol_with_size(name: *const u8, exclude: usize) -> (u64, usize) {
    let name_len = str_len(name);
    if name_len == 0 {
        return (0, 0);
    }
    if str_eq(name, name_len, b"__tls_get_addr\0".as_ptr()) {
        return ((crate::__tls_get_addr as *const () as usize) as u64, 0);
    }
    if str_eq(name, name_len, b"__keel_create_thread_tls\0".as_ptr()) {
        return ((ldso_create_thread_tls as *const () as usize) as u64, 0);
    }
    if str_eq(name, name_len, b"__keel_tls_block_size\0".as_ptr()) {
        return ((ldso_tls_block_size as *const () as usize) as u64, 0);
    }
    if str_eq(name, name_len, b"__keel_init_thread_tls_at\0".as_ptr()) {
        return ((ldso_init_thread_tls_at as *const () as usize) as u64, 0);
    }

    for i in 0..LOADED_COUNT {
        if i == exclude {
            continue;
        }
        let obj = &(**LOADED.add(i));
        if obj.symtab.is_null() || obj.strtab.is_null() {
            continue;
        }
        // Use the object's own hash table; only objects without one need
        // the linear walk.
        if obj.gnu_hash != 0 {
            if let Some(r) = lookup_gnu(obj, name, name_len) {
                return r;
            }
        } else if obj.hash != 0 {
            if let Some(r) = lookup_sysv(obj, name, name_len) {
                return r;
            }
        } else if let Some(r) = lookup_linear(obj, name, name_len) {
            return r;
        }
    }
    (0, 0)
}

unsafe fn resolve_copy_source(obj_idx: usize, sym_idx: usize) -> (u64, usize) {
    let obj = &(**LOADED.add(obj_idx));
    if sym_idx == 0 || obj.symtab.is_null() || obj.strtab.is_null() {
        return (0, 0);
    }
    if sym_idx * SYMTAB_ENT_SIZE >= obj.sym_count * SYMTAB_ENT_SIZE {
        return (0, 0);
    }
    let sym_entry = obj.symtab.add(sym_idx * SYMTAB_ENT_SIZE);
    let st_name =
        u32::from_le_bytes(core::ptr::read_unaligned(sym_entry as *const [u8; 4])) as usize;
    if st_name >= obj.strsz {
        return (0, 0);
    }
    let name = obj.strtab.add(st_name);
    resolve_symbol_with_size(name, obj_idx)
}

/// Resolve a (possibly undefined) TLS symbol to the module that defines it
/// and that module's TLS offset. Undefined TLS symbols have `st_value == 0`
/// in the referencing object; the real offset lives in the defining DSO.
unsafe fn resolve_tls_symbol(obj_idx: usize, sym_idx: usize) -> (usize, u64) {
    let obj = &(**LOADED.add(obj_idx));
    if sym_idx == 0 || obj.symtab.is_null() || obj.strtab.is_null() {
        return (obj_idx, 0);
    }
    if sym_idx * SYMTAB_ENT_SIZE >= obj.sym_count * SYMTAB_ENT_SIZE {
        return (obj_idx, 0);
    }
    let sym_entry = obj.symtab.add(sym_idx * SYMTAB_ENT_SIZE);
    let st_name =
        u32::from_le_bytes(core::ptr::read_unaligned(sym_entry as *const [u8; 4])) as usize;
    let st_shndx =
        u16::from_le_bytes(core::ptr::read_unaligned(sym_entry.add(6) as *const [u8; 2]));
    let st_value =
        u64::from_le_bytes(core::ptr::read_unaligned(sym_entry.add(8) as *const [u8; 8]));
    if st_shndx != 0 || st_name == 0 || st_name >= obj.strsz {
        // Defined here (or anonymous): use the local symbol.
        return (obj_idx, st_value);
    }
    let name = obj.strtab.add(st_name);
    let name_len = str_len(name);
    for i in 0..LOADED_COUNT {
        let o = &(**LOADED.add(i));
        if o.symtab.is_null() || o.strtab.is_null() {
            continue;
        }
        for j in 0..o.sym_count {
            let se = o.symtab.add(j * SYMTAB_ENT_SIZE);
            let s_name =
                u32::from_le_bytes(core::ptr::read_unaligned(se as *const [u8; 4])) as usize;
            let s_shndx =
                u16::from_le_bytes(core::ptr::read_unaligned(se.add(6) as *const [u8; 2]));
            if s_shndx == 0 || s_name >= o.strsz {
                continue;
            }
            let sym_name = o.strtab.add(s_name);
            if str_eq(name, name_len, sym_name) {
                let value =
                    u64::from_le_bytes(core::ptr::read_unaligned(se.add(8) as *const [u8; 8]));
                return (i, value);
            }
        }
    }
    (obj_idx, st_value)
}

unsafe fn resolve_symbol_module(obj_idx: usize, sym_idx: usize) -> usize {
    resolve_tls_symbol(obj_idx, sym_idx).0
}

unsafe fn tls_sym_offset(obj_idx: usize, sym_idx: usize) -> u64 {
    let obj = &(**LOADED.add(obj_idx));
    if sym_idx == 0 || obj.symtab.is_null() {
        return 0;
    }
    if sym_idx * SYMTAB_ENT_SIZE >= obj.sym_count * SYMTAB_ENT_SIZE {
        return 0;
    }
    let sym_entry = obj.symtab.add(sym_idx * SYMTAB_ENT_SIZE);
    u64::from_le_bytes(core::ptr::read_unaligned(sym_entry.add(8) as *const [u8; 8]))
}

/// True when a newly loaded object has a static-TLS (initial-exec) relocation
/// whose definition lives in a post-startup module.  Accepting it is safe only
/// while no other thread exists; older threads cannot use the new offset.
unsafe fn has_dynamic_initial_exec(first_new: usize) -> bool {
    for i in first_new..LOADED_COUNT {
        let (base, rela_off, rela_sz, jmprel_off, jmprel_sz, _, _) = relocation_info(i);
        for (off, sz) in [(rela_off, rela_sz), (jmprel_off, jmprel_sz)] {
            if sz == 0 {
                continue;
            }
            let table = (base + off) as *const u8;
            let count = sz as usize / RELA_ENT_SIZE;
            for k in 0..count {
                let rela = read_rela(table.add(k * RELA_ENT_SIZE));
                let r_type = rela.r_info & 0xffffffff;
                let r_sym_idx = (rela.r_info >> 32) as usize;
                let is_tprel = r_type == R_TPREL64;
                #[cfg(target_arch = "aarch64")]
                let is_tprel = is_tprel
                    || r_type == R_AARCH64_TLSLE_ADD_TPREL_HI12
                    || r_type == R_AARCH64_TLSLE_ADD_TPREL_LO12
                    || r_type == R_AARCH64_TLSLE_ADD_TPREL_LO12_NC;
                if is_tprel {
                    let (module, _) = resolve_tls_symbol(i, r_sym_idx);
                    if module >= STATIC_TLS_COUNT {
                        return true;
                    }
                }
            }
        }
    }
    false
}

unsafe fn tls_tprel_offset(obj_idx: usize, sym_idx: usize, addend: i64) -> i64 {
    let (module, sym_off) = resolve_tls_symbol(obj_idx, sym_idx);
    let off_in_mod = sym_off as i64 + addend;
    (*TLS_LAYOUT_OFFSET.add(module) as i64) + off_in_mod - (tls_var_area_offset_from_tp() as i64)
}

unsafe fn tls_var_area_offset_from_block() -> usize {
    #[cfg(target_arch = "x86_64")]
    {
        0
    }
    #[cfg(target_arch = "aarch64")]
    {
        TCB_SIZE
    }
    #[cfg(target_arch = "riscv64")]
    {
        TCB_SIZE
    }
    #[cfg(any(target_arch = "powerpc64", target_arch = "loongarch64"))]
    {
        TCB_SIZE
    }
}

unsafe fn tls_tcb_offset_from_block() -> usize {
    #[cfg(target_arch = "x86_64")]
    {
        TLS_TOTAL_SIZE
    }
    #[cfg(target_arch = "aarch64")]
    {
        0
    }
    #[cfg(target_arch = "riscv64")]
    {
        0
    }
    #[cfg(any(target_arch = "powerpc64", target_arch = "loongarch64"))]
    {
        0
    }
}

unsafe fn tls_tp_offset_from_block() -> usize {
    #[cfg(target_arch = "x86_64")]
    {
        TLS_TOTAL_SIZE
    }
    #[cfg(target_arch = "aarch64")]
    {
        TCB_SIZE
    }
    #[cfg(target_arch = "riscv64")]
    {
        TCB_SIZE
    }
    #[cfg(target_arch = "powerpc64")]
    {
        TCB_SIZE + 0x7000
    }
    #[cfg(target_arch = "loongarch64")]
    {
        TCB_SIZE
    }
}

unsafe fn tls_var_area_offset_from_tp() -> usize {
    #[cfg(target_arch = "x86_64")]
    {
        TLS_TOTAL_SIZE
    }
    #[cfg(target_arch = "aarch64")]
    {
        0
    }
    #[cfg(target_arch = "riscv64")]
    {
        0
    }
    #[cfg(target_arch = "powerpc64")]
    {
        0x7000
    }
    #[cfg(target_arch = "loongarch64")]
    {
        0
    }
}

unsafe fn tls_tcb_offset_from_tp() -> isize {
    #[cfg(target_arch = "x86_64")]
    {
        0
    }
    #[cfg(target_arch = "aarch64")]
    {
        -(TCB_SIZE as isize)
    }
    #[cfg(target_arch = "riscv64")]
    {
        -(TCB_SIZE as isize)
    }
    #[cfg(target_arch = "powerpc64")]
    {
        -((TCB_SIZE + 0x7000) as isize)
    }
    #[cfg(target_arch = "loongarch64")]
    {
        -(TCB_SIZE as isize)
    }
}

// ============================================================
// Relocation processing
// ============================================================

/// Process all relocations for every loaded object.
unsafe fn process_all_relocations() {
    process_relocations_range(0);
}

/// Relocate the objects in `start..LOADED_COUNT`.
///
/// DT_RELR entries are applied as `*slot += base`, so re-running them over
/// objects that were already relocated adds the base twice and corrupts
/// every pointer. dlopen therefore relocates only the objects it just added.
unsafe fn process_relocations_range(start: usize) {
    // First pass: non-COPY relocations so source symbols have final values.
    for i in start..LOADED_COUNT {
        let (base, rela_off, rela_sz, jmprel_off, jmprel_sz, relr_off, relr_sz) =
            relocation_info(i);
        apply_relr_with(base, relr_off, relr_sz, |off| {
            // RELR entries are link-time virtual addresses; the mapped range
            // table stores absolute addresses.
            base.checked_add(off)
                .is_some_and(|addr| obj_range_ok(&**LOADED.add(i), addr, 8, true))
        });
        apply_rela_table(i, base, rela_off, rela_sz, false);
        apply_rela_table(i, base, jmprel_off, jmprel_sz, false);
    }
    // Second pass: COPY relocations copy initialized data into the executable.
    for i in start..LOADED_COUNT {
        let (base, rela_off, rela_sz, _, _, _, _) = relocation_info(i);
        apply_rela_table(i, base, rela_off, rela_sz, true);
    }
}

unsafe fn relocation_info(i: usize) -> (u64, u64, u64, u64, u64, u64, u64) {
    let obj = &(**LOADED.add(i));
    let base = obj.base;
    let dp = obj.dyn_addr;

    let mut rela_off: u64 = 0;
    let mut rela_sz: u64 = 0;
    let mut jmprel_off: u64 = 0;
    let mut jmprel_sz: u64 = 0;
    let mut relr_off: u64 = 0;
    let mut relr_sz: u64 = 0;

    let mut dyns = DynRange::new(dp, obj.dyn_memsz);
    while let Some((d_tag, d_val)) = dyns.next() {
        match d_tag {
            DT_RELA => rela_off = d_val,
            DT_RELASZ => rela_sz = d_val,
            DT_JMPREL => jmprel_off = d_val,
            DT_PLTRELSZ => jmprel_sz = d_val,
            DT_RELR => relr_off = d_val,
            DT_RELRSZ => relr_sz = d_val,
            _ => {}
        }
    }
    // A malformed dynamic section must not point a relocation table outside
    // the object's mapped segments.
    let table_ok = |off: u64, sz: u64| {
        if sz == 0 {
            return true;
        }
        match base.checked_add(off) {
            Some(addr) => obj_range_ok(obj, addr, sz, false),
            None => false,
        }
    };
    if !table_ok(rela_off, rela_sz) {
        rela_off = 0;
        rela_sz = 0;
    }
    if !table_ok(jmprel_off, jmprel_sz) {
        jmprel_off = 0;
        jmprel_sz = 0;
    }
    if !table_ok(relr_off, relr_sz) {
        relr_off = 0;
        relr_sz = 0;
    }
    (
        base, rela_off, rela_sz, jmprel_off, jmprel_sz, relr_off, relr_sz,
    )
}

/// Apply entries from one relocation table.
unsafe fn apply_rela_table(
    obj_idx: usize,
    base: u64,
    table_off: u64,
    table_sz: u64,
    copy_only: bool,
) {
    if table_sz == 0 {
        return;
    }
    let table = (base + table_off) as *const u8;
    let count = table_sz as usize / RELA_ENT_SIZE;

    for i in 0..count {
        let rela = read_rela(table.add(i * RELA_ENT_SIZE));
        let r_offset = rela.r_offset;
        let r_info = rela.r_info;
        let r_addend = rela.r_addend;

        let r_type = r_info & 0xffffffff;
        let r_sym_idx = (r_info >> 32) as usize;
        let slot_addr = match base.checked_add(r_offset) {
            Some(v) => v,
            None => continue,
        };
        if !obj_range_ok(&**LOADED.add(obj_idx), slot_addr, 8, true) {
            continue;
        }
        let slot = slot_addr as *mut u64;

        // _start already applied the interpreter's RELATIVE relocations.
        if (**LOADED.add(obj_idx)).is_self && r_type == R_RELATIVE {
            continue;
        }

        if r_type == R_COPY {
            if !copy_only {
                continue;
            }
            let (src, sym_size) = resolve_copy_source(obj_idx, r_sym_idx);
            if src != 0 && sym_size != 0 {
                let dst_addr = match base.checked_add(r_offset) {
                    Some(v) => v,
                    None => continue,
                };
                if !obj_range_ok(&**LOADED.add(obj_idx), dst_addr, sym_size as u64, true) {
                    continue;
                }
                let dst = dst_addr as *mut u8;
                core::ptr::copy_nonoverlapping(src as *const u8, dst, sym_size);
            }
            continue;
        }
        if copy_only {
            continue;
        }

        match r_type {
            R_RELATIVE => {
                apply_relative(base, r_offset, r_addend);
            }
            R_ABS64 => {
                let sym_value = resolve_symbol_from_index(obj_idx, r_sym_idx);
                *slot = (sym_value as i64 + r_addend) as u64;
            }
            #[cfg(target_arch = "x86_64")]
            R_X86_64_PC32 => {
                // TEXTREL-style PC-relative relocations (musl's REL_OFFSET32).
                let sym_value = resolve_symbol_from_index(obj_idx, r_sym_idx);
                let v = (sym_value as i64 + r_addend - slot as usize as i64) as u32;
                core::ptr::write_unaligned(slot as *mut u32, v);
            }
            #[cfg(target_arch = "powerpc64")]
            R_PPC64_UADDR64 => {
                // Unaligned 64-bit data relocation (musl's REL_USYMBOLIC).
                let sym_value = resolve_symbol_from_index(obj_idx, r_sym_idx);
                core::ptr::write_unaligned(slot as *mut u64, (sym_value as i64 + r_addend) as u64);
            }
            #[cfg(not(any(target_arch = "riscv64", target_arch = "loongarch64")))]
            R_GLOB_DAT => {
                let sym_value = resolve_symbol_from_index(obj_idx, r_sym_idx);
                *slot = sym_value;
            }
            R_JUMP_SLOT => {
                let sym_value = resolve_symbol_from_index(obj_idx, r_sym_idx);
                *slot = sym_value;
            }
            R_DTPMOD64 => {
                let (module, _) = resolve_tls_symbol(obj_idx, r_sym_idx);
                *slot = module as u64;
            }
            R_DTPREL64 => {
                let (_, sym_off) = resolve_tls_symbol(obj_idx, r_sym_idx);
                #[cfg(target_arch = "powerpc64")]
                {
                    // ELFv2 DTP pointers are biased by DTP_OFFSET.
                    *slot = (sym_off as i64 + r_addend - 0x8000) as u64;
                }
                #[cfg(not(target_arch = "powerpc64"))]
                {
                    *slot = (sym_off as i64 + r_addend) as u64;
                }
            }
            R_TPREL64 => {
                let fs_off = tls_tprel_offset(obj_idx, r_sym_idx, r_addend);
                *slot = fs_off as u64;
            }
            _ => {}
        }
        if r_type == R_AARCH64_TLSLE_ADD_TPREL_HI12 {
            let fs_off = tls_tprel_offset(obj_idx, r_sym_idx, r_addend);
            let insn = core::ptr::read_unaligned(slot as *const u32);
            let imm = ((fs_off >> 12) & 0xFFF) as u32;
            let new_insn = (insn & !(0xFFFu32 << 10)) | (imm << 10);
            core::ptr::write_unaligned(slot as *mut u32, new_insn);
        } else if r_type == R_AARCH64_TLSLE_ADD_TPREL_LO12
            || r_type == R_AARCH64_TLSLE_ADD_TPREL_LO12_NC
        {
            let fs_off = tls_tprel_offset(obj_idx, r_sym_idx, r_addend);
            let insn = core::ptr::read_unaligned(slot as *const u32);
            let imm = (fs_off & 0xFFF) as u32;
            let new_insn = (insn & !(0xFFFu32 << 10)) | (imm << 10);
            core::ptr::write_unaligned(slot as *mut u32, new_insn);
        } else if r_type == R_AARCH64_TLSDESC
            || r_type == R_RISCV_TLSDESC
            || r_type == R_LARCH_TLS_DESC64
            || r_type == R_X86_64_TLSDESC
        {
            let (module, sym_off) = resolve_tls_symbol(obj_idx, r_sym_idx);
            let off_in_mod = sym_off as i64 + r_addend;
            let desc = slot as *mut [u64; 2];
            if module >= STATIC_TLS_COUNT
                && off_in_mod >= 0
                && (off_in_mod as u64) <= 0xffff_ffff
                && module <= 0xffff_ffff
            {
                // [module:32][offset:32]; the resolver maps this thread's
                // copy lazily, so a thread created before the dlopen still
                // sees the module's initial .tdata and its own writes.
                (*desc)[0] = __tlsdesc_dynamic as *const () as u64;
                (*desc)[1] = ((module as u64) << 32) | off_in_mod as u64;
            } else {
                let fs_off = tls_tprel_offset(obj_idx, r_sym_idx, r_addend);
                (*desc)[0] = __tlsdesc_static as *const () as u64;
                (*desc)[1] = fs_off as u64;
            }
            if cfg!(debug_assertions) {
                write_stderr(b"ldso: TLSDESC slot=");
                write_hex_stderr(slot as usize);
                write_stderr(b" resolver=");
                write_hex_stderr((*desc)[0] as usize);
                write_stderr(b" arg=");
                write_hex_stderr((*desc)[1] as usize);
                write_stderr(b"\n");
            }
        }
    }
}

unsafe fn run_constructors() {
    // Dependencies must be initialized before their dependents, and the
    // executable last; the load list is breadth-first, so walk it backwards.
    let mut i = LOADED_COUNT;
    while i > 0 {
        i -= 1;
        run_constructors_for(i);
    }
}

unsafe fn run_constructors_for(idx: usize) {
    let obj = &(**LOADED.add(idx));
    if obj.init_present && obj.init != 0 && obj.init != obj.base && obj_exec_ok(obj, obj.init) {
        let f: extern "C" fn() = core::mem::transmute(obj.init);
        f();
    }
    if obj.init_array_present && obj.init_array != 0 && obj.init_array_sz >= 8 {
        let count = (obj.init_array_sz / 8) as usize;
        for j in 0..count {
            let entry = (obj.init_array as *const u8).add(j * 8);
            let fp = u64::from_le_bytes(core::ptr::read_unaligned(entry as *const [u8; 8]));
            if fp != 0 && obj_exec_ok(obj, fp) {
                let f: extern "C" fn() = core::mem::transmute(fp);
                f();
            }
        }
    }
}

// TLS descriptor resolver for modules whose layout is fixed at startup.
// The descriptor is a two-word structure: [0] = resolver, [1] = precomputed
// TP offset.  The AArch64/RISC-V TLS descriptor ABI requires the resolver to
// preserve every register except the return register and the condition flags:
// the caller keeps TP in a caller-saved register across the call.  A normal
// Rust function clobbers those registers (the generated aarch64 sequence keeps
// TP in x2), so implement it in assembly exactly like musl.
extern "C" {
    fn __tlsdesc_static(desc: *const u64) -> u64;
}

// x86_64 TLSDESC resolvers receive the descriptor in %rax and return the
// TP-relative offset in %rax.  They must preserve every other register, so
// the dynamic path saves the caller-saved GPRs and all XMM registers before
// calling the Rust helper.
#[cfg(target_arch = "x86_64")]
core::arch::global_asm!(
    ".globl __tlsdesc_static",
    ".hidden __tlsdesc_static",
    ".type __tlsdesc_static,@function",
    "__tlsdesc_static:",
    "mov rax, qword ptr [rax + 8]",
    "ret",
);

#[cfg(target_arch = "x86_64")]
core::arch::global_asm!(
    ".globl __tlsdesc_dynamic",
    ".hidden __tlsdesc_dynamic",
    ".type __tlsdesc_dynamic,@function",
    "__tlsdesc_dynamic:",
    "push rdi",
    "push rsi",
    "push rdx",
    "push rcx",
    "push r8",
    "push r9",
    "push r10",
    "push r11",
    "sub rsp, 264",
    "movaps xmmword ptr [rsp], xmm0",
    "movaps xmmword ptr [rsp + 16], xmm1",
    "movaps xmmword ptr [rsp + 32], xmm2",
    "movaps xmmword ptr [rsp + 48], xmm3",
    "movaps xmmword ptr [rsp + 64], xmm4",
    "movaps xmmword ptr [rsp + 80], xmm5",
    "movaps xmmword ptr [rsp + 96], xmm6",
    "movaps xmmword ptr [rsp + 112], xmm7",
    "movaps xmmword ptr [rsp + 128], xmm8",
    "movaps xmmword ptr [rsp + 144], xmm9",
    "movaps xmmword ptr [rsp + 160], xmm10",
    "movaps xmmword ptr [rsp + 176], xmm11",
    "movaps xmmword ptr [rsp + 192], xmm12",
    "movaps xmmword ptr [rsp + 208], xmm13",
    "movaps xmmword ptr [rsp + 224], xmm14",
    "movaps xmmword ptr [rsp + 240], xmm15",
    "mov rdi, rax",
    "call __keel_tlsdesc_dynamic",
    "movaps xmm0, xmmword ptr [rsp]",
    "movaps xmm1, xmmword ptr [rsp + 16]",
    "movaps xmm2, xmmword ptr [rsp + 32]",
    "movaps xmm3, xmmword ptr [rsp + 48]",
    "movaps xmm4, xmmword ptr [rsp + 64]",
    "movaps xmm5, xmmword ptr [rsp + 80]",
    "movaps xmm6, xmmword ptr [rsp + 96]",
    "movaps xmm7, xmmword ptr [rsp + 112]",
    "movaps xmm8, xmmword ptr [rsp + 128]",
    "movaps xmm9, xmmword ptr [rsp + 144]",
    "movaps xmm10, xmmword ptr [rsp + 160]",
    "movaps xmm11, xmmword ptr [rsp + 176]",
    "movaps xmm12, xmmword ptr [rsp + 192]",
    "movaps xmm13, xmmword ptr [rsp + 208]",
    "movaps xmm14, xmmword ptr [rsp + 224]",
    "movaps xmm15, xmmword ptr [rsp + 240]",
    "add rsp, 264",
    "pop r11",
    "pop r10",
    "pop r9",
    "pop r8",
    "pop rcx",
    "pop rdx",
    "pop rsi",
    "pop rdi",
    "ret",
);

#[cfg(target_arch = "aarch64")]
core::arch::global_asm!(
    ".globl __tlsdesc_static",
    ".hidden __tlsdesc_static",
    ".type __tlsdesc_static,%function",
    "__tlsdesc_static:",
    "ldr x0, [x0, #8]",
    "ret",
);

#[cfg(target_arch = "riscv64")]
core::arch::global_asm!(
    ".globl __tlsdesc_static",
    ".hidden __tlsdesc_static",
    ".type __tlsdesc_static,%function",
    "__tlsdesc_static:",
    "ld a0, 8(a0)",
    "ret",
);

// Dynamic descriptor: descriptor[1] packs (module << 32) | offset.  The
// resolver must preserve every register except the result, so a small
// assembly shim saves the caller-saved set and calls the Rust helper.
extern "C" {
    fn __tlsdesc_dynamic(desc: *const u64) -> u64;
}

#[cfg(target_arch = "aarch64")]
core::arch::global_asm!(
    ".globl __tlsdesc_dynamic",
    ".hidden __tlsdesc_dynamic",
    ".type __tlsdesc_dynamic,%function",
    "__tlsdesc_dynamic:",
    "stp x1, x2, [sp, #-288]!",
    "stp x3, x4, [sp, #16]",
    "stp x5, x6, [sp, #32]",
    "stp x7, x8, [sp, #48]",
    "stp x9, x10, [sp, #64]",
    "stp x11, x12, [sp, #80]",
    "stp x13, x14, [sp, #96]",
    "stp x15, x16, [sp, #112]",
    "stp x17, x18, [sp, #128]",
    "str x30, [sp, #144]",
    "stp q0, q1, [sp, #160]",
    "stp q2, q3, [sp, #192]",
    "stp q4, q5, [sp, #224]",
    "stp q6, q7, [sp, #256]",
    "bl __keel_tlsdesc_dynamic",
    "ldp q6, q7, [sp, #256]",
    "ldp q4, q5, [sp, #224]",
    "ldp q2, q3, [sp, #192]",
    "ldp q0, q1, [sp, #160]",
    "ldr x30, [sp, #144]",
    "ldp x17, x18, [sp, #128]",
    "ldp x15, x16, [sp, #112]",
    "ldp x13, x14, [sp, #96]",
    "ldp x11, x12, [sp, #80]",
    "ldp x9, x10, [sp, #64]",
    "ldp x7, x8, [sp, #48]",
    "ldp x5, x6, [sp, #32]",
    "ldp x3, x4, [sp, #16]",
    "ldp x1, x2, [sp], #288",
    "ret",
);

#[cfg(target_arch = "riscv64")]
core::arch::global_asm!(
    ".globl __tlsdesc_dynamic",
    ".hidden __tlsdesc_dynamic",
    ".type __tlsdesc_dynamic,%function",
    "__tlsdesc_dynamic:",
    "addi sp, sp, -128",
    "sd t0, 0(sp)",
    "sd t1, 8(sp)",
    "sd t2, 16(sp)",
    "sd t3, 24(sp)",
    "sd t4, 32(sp)",
    "sd t5, 40(sp)",
    "sd t6, 48(sp)",
    "sd a1, 56(sp)",
    "sd a2, 64(sp)",
    "sd a3, 72(sp)",
    "sd a4, 80(sp)",
    "sd a5, 88(sp)",
    "sd a6, 96(sp)",
    "sd a7, 104(sp)",
    "sd ra, 112(sp)",
    "call __keel_tlsdesc_dynamic",
    "ld ra, 112(sp)",
    "ld a7, 104(sp)",
    "ld a6, 96(sp)",
    "ld a5, 88(sp)",
    "ld a4, 80(sp)",
    "ld a3, 72(sp)",
    "ld a2, 64(sp)",
    "ld a1, 56(sp)",
    "ld t6, 48(sp)",
    "ld t5, 40(sp)",
    "ld t4, 32(sp)",
    "ld t3, 24(sp)",
    "ld t2, 16(sp)",
    "ld t1, 8(sp)",
    "ld t0, 0(sp)",
    "addi sp, sp, 128",
    "ret",
);

#[repr(C)]
struct TlsdescExt {
    next: *mut TlsdescExt,
    addr: *mut u8,
    module: usize,
}

/// Return this thread's address for `off` inside a module loaded after
/// startup, allocating the private copy on first use.  Returns null when the
/// address space is exhausted.
///
/// Each thread keeps its own extension list at TCB+0x20 (the reserved slot).
/// The list is per-thread, so no lock is needed; a signal handler that races
/// with itself can only create a second, already initialized copy.
unsafe fn dynamic_tls_addr(module: usize, off: usize) -> *mut u8 {
    let tp = read_tp();
    let tcb = (tp as isize + tls_tcb_offset_from_tp()) as *mut u64;
    let mut node = core::ptr::read_unaligned(tcb.add(4)) as *mut TlsdescExt;
    while !node.is_null() {
        if (*node).module == module {
            return (*node).addr.add(off);
        }
        node = (*node).next;
    }
    let memsz = *TLS_MEMSZ.add(module) as usize;
    let filesz = *TLS_FILESZ.add(module) as usize;
    let mut align = (**LOADED.add(module)).tls_align as usize;
    if align == 0 {
        align = 1;
    }
    if align > 1 << 20 {
        align = 1 << 20;
    }
    // TLS offsets are relative to a module base aligned to tls_align, so the
    // private copy must keep that alignment too.
    let bytes = memsz.max(1).checked_add(align).unwrap_or(memsz.max(1));
    let raw = map_zeroed(bytes);
    let data = if raw.is_null() {
        core::ptr::null_mut()
    } else if align > 1 {
        ((raw as usize + align - 1) & !(align - 1)) as *mut u8
    } else {
        raw
    };
    let node_ptr = map_zeroed(core::mem::size_of::<TlsdescExt>()) as *mut TlsdescExt;
    if data.is_null() || node_ptr.is_null() {
        return core::ptr::null_mut();
    }
    if filesz != 0 {
        let copy = if filesz < memsz { filesz } else { memsz };
        core::ptr::copy_nonoverlapping(*TLS_IMAGE.add(module), data, copy);
    }
    (*node_ptr).addr = data;
    (*node_ptr).module = module;
    (*node_ptr).next = core::ptr::read_unaligned(tcb.add(4)) as *mut TlsdescExt;
    core::ptr::write_unaligned(tcb.add(4), node_ptr as u64);
    data.add(off)
}

/// Resolve a TLSDESC access for a module that was loaded after startup.
#[no_mangle]
pub unsafe extern "C" fn __keel_tlsdesc_dynamic(desc: *const u64) -> usize {
    let encoded = core::ptr::read_unaligned(desc.add(1));
    let module = (encoded >> 32) as usize;
    let off = (encoded & 0xffff_ffff) as usize;
    let addr = dynamic_tls_addr(module, off);
    if !addr.is_null() {
        return (addr as usize).wrapping_sub(read_tp());
    }
    // Out of address space: fall back to the layout-based offset.
    (*TLS_LAYOUT_OFFSET.add(module))
        .wrapping_add(off)
        .wrapping_sub(tls_var_area_offset_from_tp())
}

unsafe fn tls_lock() {
    while TLS_LOCK.swap(true, Ordering::Acquire) {}
}

unsafe fn tls_unlock() {
    TLS_LOCK.store(false, Ordering::Release);
}

unsafe fn expand_thread_tls(old_total: usize, old_module_count: usize) {
    let total = TLS_TOTAL_SIZE + TCB_SIZE;
    let block = sys_mmap(
        core::ptr::null_mut(),
        total,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1,
        0,
    );
    if block as usize == MAP_FAILED {
        return;
    }
    let old_fs = read_tp();
    // The old block was laid out with `old_total`, which may be smaller than
    // the current TLS_TOTAL_SIZE. Using the new size here shifts the source
    // and silently corrupts every thread-local variable during dlopen.
    let old_var_base = if cfg!(target_arch = "x86_64") {
        (old_fs as isize - old_total as isize) as *mut u8
    } else {
        old_fs as *mut u8
    };
    let old_tcb = (old_fs as isize + tls_tcb_offset_from_tp()) as *const u64;
    let old_tlsdesc = core::ptr::read_unaligned(old_tcb.add(TCB_TLSDESC));
    let old_canary = core::ptr::read_unaligned(old_tcb.add(TCB_CANARY));
    let old_errno = core::ptr::read_unaligned(old_tcb.add(TCB_ERRNO));
    let old_getrandom = core::ptr::read_unaligned(old_tcb.add(TCB_GETRANDOM));
    let old_thread = core::ptr::read_unaligned(old_tcb.add(TCB_THREAD));
    if old_total > 0 {
        core::ptr::copy_nonoverlapping(
            old_var_base,
            block.add(tls_var_area_offset_from_block()),
            old_total,
        );
    }
    for i in old_module_count..TLS_MODULE_COUNT {
        if *TLS_MEMSZ.add(i) == 0 {
            continue;
        }
        let dst = block
            .add(tls_var_area_offset_from_block())
            .add(*TLS_LAYOUT_OFFSET.add(i));
        let src = *TLS_IMAGE.add(i);
        let filesz = *TLS_FILESZ.add(i) as usize;
        let memsz = *TLS_MEMSZ.add(i) as usize;
        if filesz > 0 {
            core::ptr::copy_nonoverlapping(src, dst, filesz);
        }
        if memsz > filesz {
            core::ptr::write_bytes(dst.add(filesz), 0, memsz - filesz);
        }
    }
    let tcb = block.add(tls_tcb_offset_from_block());
    core::ptr::write_unaligned(tcb as *mut u64, tcb as u64);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_GENERATION), TLS_GENERATION);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_TLS_SIZE), TLS_TOTAL_SIZE as u64);
    core::ptr::write_unaligned(
        (tcb as *mut u64).add(TCB_MODULE_COUNT),
        TLS_MODULE_COUNT as u64,
    );
    // 0x38 is libc's per-thread vDSO getrandom state pointer.  Keep the
    // state this thread already allocated when growing its block; dropping
    // it would leak the page and force a fresh kernel reseed.  0x40 is the
    // pointer to the thread's Thread record and moves with the block.
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_TLSDESC), old_tlsdesc);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_CANARY), old_canary);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_ERRNO), old_errno);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_GETRANDOM), old_getrandom);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_THREAD), old_thread);
    write_tp(block.add(tls_tp_offset_from_block()) as usize);
}

unsafe fn assign_tls_for_new_modules(first_new: usize) -> bool {
    if first_new >= LOADED_COUNT {
        return false;
    }
    let mut base_end = TLS_TOTAL_SIZE;
    let mut placed = false;
    for i in first_new..LOADED_COUNT {
        let obj = &(**LOADED.add(i));
        if obj.tls_memsz == 0 {
            *TLS_LAYOUT_OFFSET.add(i) = 0;
            *TLS_FILESZ.add(i) = 0;
            *TLS_MEMSZ.add(i) = 0;
            *TLS_IMAGE.add(i) = core::ptr::null();
            continue;
        }
        let align = if obj.tls_align > 0 {
            obj.tls_align as usize
        } else {
            1
        };
        let new_offset = (base_end + align - 1) & !(align - 1);
        *TLS_LAYOUT_OFFSET.add(i) = new_offset;
        *TLS_FILESZ.add(i) = obj.tls_filesz;
        *TLS_MEMSZ.add(i) = obj.tls_memsz;
        *TLS_IMAGE.add(i) = obj.tls_image;
        base_end = new_offset + obj.tls_memsz as usize;
        placed = true;
    }
    TLS_MODULE_COUNT = LOADED_COUNT;
    if placed {
        TLS_TOTAL_SIZE = base_end;
    }
    placed
}

unsafe fn install_new_tls(old_total: usize, old_module_count: usize) {
    TLS_GENERATION = TLS_GENERATION.wrapping_add(1);
    if TLS_GENERATION == 0 {
        TLS_GENERATION = 1;
    }
    tls_lock();
    expand_thread_tls(old_total, old_module_count);
    tls_unlock();
}

unsafe fn lookup_symbol_in_object(obj_idx: usize, name: *const u8, name_len: usize) -> u64 {
    let obj = &(**LOADED.add(obj_idx));
    if obj.symtab.is_null() || obj.strtab.is_null() {
        return 0;
    }
    let mut fallback = 0u64;
    for j in 0..obj.sym_count {
        let sym_entry = obj.symtab.add(j * SYMTAB_ENT_SIZE);
        let st_name_off =
            u32::from_le_bytes(core::ptr::read_unaligned(sym_entry as *const [u8; 4])) as usize;
        let st_value =
            u64::from_le_bytes(core::ptr::read_unaligned(sym_entry.add(8) as *const [u8; 8]));
        if st_value == 0 {
            continue;
        }
        if st_name_off >= obj.strsz {
            continue;
        }
        let sym_name = obj.strtab.add(st_name_off);
        if str_eq(name, name_len, sym_name) {
            if sym_is_default(obj, j) {
                return obj.base + st_value;
            }
            if fallback == 0 {
                fallback = obj.base + st_value;
            }
        }
    }
    fallback
}

static mut DLERROR_BUF: [u8; PAGE_SIZE] = [0; PAGE_SIZE];
static mut DLERROR_SET: bool = false;
const DLERROR_BUF_SIZE: usize = PAGE_SIZE;

unsafe fn set_dlerror(msg: &[u8]) {
    let len = if msg.len() >= DLERROR_BUF_SIZE {
        DLERROR_BUF_SIZE - 1
    } else {
        msg.len()
    };
    core::ptr::copy_nonoverlapping(
        msg.as_ptr(),
        core::ptr::addr_of_mut!(DLERROR_BUF).cast::<u8>(),
        len,
    );
    DLERROR_BUF[len] = 0;
    DLERROR_SET = true;
}

const DL_GLOBAL_SENTINEL: *mut u8 = 1usize as *mut u8;

type LdsoDlopenFn = unsafe extern "C" fn(*const u8, i32) -> *mut u8;
type LdsoDlsymFn = unsafe extern "C" fn(*mut u8, *const u8, *mut u8) -> *mut u8;
type LdsoDlcloseFn = unsafe extern "C" fn(*mut u8) -> i32;
type LdsoDlerrorFn = unsafe extern "C" fn() -> *const u8;

#[repr(C)]
pub struct DlPhdrInfo {
    addr: u64,
    name: *const u8,
    phdr: *const u8,
    phnum: u16,
    __pad0: u16,
    __pad1: u32,
    adds: u64,
    subs: u64,
    tls_modid: usize,
    tls_data: *mut u8,
}

type LdsoIterateCb = unsafe extern "C" fn(*mut DlPhdrInfo, usize, *mut u8) -> i32;
type LdsoIterateFn = unsafe extern "C" fn(Option<LdsoIterateCb>, *mut u8) -> i32;
type LdsoDlinfoFn = unsafe extern "C" fn(*mut u8, i32, *mut u8) -> i32;

#[repr(C)]
struct LinkMap {
    l_addr: u64,
    l_name: *mut u8,
    l_ld: *mut u8,
    l_next: *mut LinkMap,
    l_prev: *mut LinkMap,
}

const EMPTY_LINK_MAP: LinkMap = LinkMap {
    l_addr: 0,
    l_name: core::ptr::null_mut(),
    l_ld: core::ptr::null_mut(),
    l_next: core::ptr::null_mut(),
    l_prev: core::ptr::null_mut(),
};
static mut LINK_MAPS: *mut LinkMap = core::ptr::null_mut();
static mut LINK_MAPS_CAP: usize = 0;

unsafe fn object_index(handle: *mut u8) -> Option<usize> {
    if handle == DL_GLOBAL_SENTINEL {
        return Some(0);
    }
    handle_index(handle)
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_dl_iterate_phdr(cb: Option<LdsoIterateCb>, data: *mut u8) -> i32 {
    let cb = match cb {
        Some(c) => c,
        None => return 0,
    };
    for i in 0..LOADED_COUNT {
        let base = (**LOADED.add(i)).base;
        let eh = base as *const u8;
        let mut phdr: *const u8 = core::ptr::null();
        let mut phnum: u16 = 0;
        if is_elf_magic(eh) {
            let e_phoff = ehdr_u64(eh, EH_PHOFF);
            let e_phentsize = ehdr_u16(eh, EH_PHENTSIZE);
            let e_phnum = ehdr_u16(eh, EH_PHNUM);
            if e_phentsize as usize == PHDR_SIZE {
                phdr = (base + e_phoff) as *const u8;
                phnum = e_phnum;
            }
        }
        let mut name = (**LOADED.add(i)).name;
        if name.is_null() {
            name = b"\0".as_ptr() as *mut u8;
        }
        let mut info = DlPhdrInfo {
            addr: base,
            name,
            phdr,
            phnum,
            __pad0: 0,
            __pad1: 0,
            adds: 0,
            subs: 0,
            tls_modid: i + 1,
            tls_data: core::ptr::null_mut(),
        };
        let r = cb(
            &mut info as *mut DlPhdrInfo,
            core::mem::size_of::<DlPhdrInfo>(),
            data,
        );
        if r != 0 {
            return r;
        }
    }
    0
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_dlinfo(handle: *mut u8, request: i32, info: *mut u8) -> i32 {
    if info.is_null() {
        return -1;
    }
    let idx = match object_index(handle) {
        Some(i) => i,
        None => {
            set_dlerror(b"dlinfo: invalid handle\0");
            return -1;
        }
    };
    const RTLD_DI_ORIGIN: i32 = 1;
    const RTLD_DI_LINKMAP: i32 = 2;
    match request {
        RTLD_DI_LINKMAP => {
            if LINK_MAPS_CAP < LOADED_COUNT {
                let bytes = LOADED_COUNT * core::mem::size_of::<LinkMap>();
                let maps = map_zeroed(bytes) as *mut LinkMap;
                if maps.is_null() {
                    return -1;
                }
                // Keep old link-map arrays mapped: RTLD_DI_LINKMAP returns
                // pointers into them and callers may retain the pointer.
                LINK_MAPS = maps;
                LINK_MAPS_CAP = LOADED_COUNT;
            }
            for i in 0..LOADED_COUNT {
                let map = LINK_MAPS.add(i);
                (*map) = LinkMap {
                    l_addr: (**LOADED.add(i)).base,
                    l_name: (**LOADED.add(i)).name,
                    l_ld: (**LOADED.add(i)).dyn_addr as *mut u8,
                    l_next: core::ptr::null_mut(),
                    l_prev: core::ptr::null_mut(),
                };
            }
            for i in 0..LOADED_COUNT {
                let map = LINK_MAPS.add(i);
                if i + 1 < LOADED_COUNT {
                    (*map).l_next = LINK_MAPS.add(i + 1);
                }
                if i > 0 {
                    (*map).l_prev = LINK_MAPS.add(i - 1);
                }
            }
            *(info as *mut *mut LinkMap) = LINK_MAPS.add(idx);
            0
        }
        RTLD_DI_ORIGIN => {
            let dst = info;
            let name = (**LOADED.add(idx)).name;
            if name.is_null() {
                *dst = b'.' as u8;
                *dst.add(1) = 0;
                return 0;
            }
            let mut end = 0usize;
            while end < (**LOADED.add(idx)).name_cap && *name.add(end) != 0 {
                end += 1;
            }
            let mut slash = end;
            while slash > 0 {
                if *name.add(slash - 1) == b'/' {
                    break;
                }
                slash -= 1;
            }
            if slash == 0 {
                *dst = b'.' as u8;
                *dst.add(1) = 0;
            } else if slash == 1 {
                // A library directly under / has origin "/", not "".
                *dst = b'/' as u8;
                *dst.add(1) = 0;
            } else {
                for i in 0..(slash - 1) {
                    *dst.add(i) = *name.add(i);
                }
                *dst.add(slash - 1) = 0;
            }
            0
        }
        _ => {
            set_dlerror(b"dlinfo: unsupported request\0");
            -1
        }
    }
}

unsafe fn register_dlopen_callbacks() {
    let reg_open = resolve_symbol(b"__ldso_register_dlopen\0".as_ptr());
    if reg_open != 0 {
        let f: extern "C" fn(LdsoDlopenFn) = core::mem::transmute(reg_open);
        f(__ldso_dlopen as LdsoDlopenFn);
    }
    let reg_sym = resolve_symbol(b"__ldso_register_dlsym\0".as_ptr());
    if reg_sym != 0 {
        let f: extern "C" fn(LdsoDlsymFn) = core::mem::transmute(reg_sym);
        f(__ldso_dlsym as LdsoDlsymFn);
    }
    let reg_close = resolve_symbol(b"__ldso_register_dlclose\0".as_ptr());
    if reg_close != 0 {
        let f: extern "C" fn(LdsoDlcloseFn) = core::mem::transmute(reg_close);
        f(__ldso_dlclose as LdsoDlcloseFn);
    }
    let reg_error = resolve_symbol(b"__ldso_register_dlerror\0".as_ptr());
    if reg_error != 0 {
        let f: extern "C" fn(LdsoDlerrorFn) = core::mem::transmute(reg_error);
        f(__ldso_dlerror as LdsoDlerrorFn);
    }
    let reg_iter = resolve_symbol(b"__ldso_register_dl_iterate\0".as_ptr());
    if reg_iter != 0 {
        let f: extern "C" fn(LdsoIterateFn) = core::mem::transmute(reg_iter);
        f(__ldso_dl_iterate_phdr as LdsoIterateFn);
    }
    let reg_info = resolve_symbol(b"__ldso_register_dlinfo\0".as_ptr());
    if reg_info != 0 {
        let f: extern "C" fn(LdsoDlinfoFn) = core::mem::transmute(reg_info);
        f(__ldso_dlinfo as LdsoDlinfoFn);
    }
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_dlopen(filename: *const u8, flags: i32) -> *mut u8 {
    DLERROR_SET = false;
    if filename.is_null() {
        return DL_GLOBAL_SENTINEL;
    }
    let noload = (flags & RTLD_NOLOAD) != 0;
    let make_global = (flags & RTLD_GLOBAL) != 0;
    let nodelete = (flags & RTLD_NODELETE) != 0;
    let name_len = str_len(filename);
    if let Some(idx) = loaded_object_by_name(filename, name_len) {
        if make_global {
            promote_global(idx);
        }
        if nodelete {
            (**LOADED.add(idx)).nodelete = true;
        }
        return &mut (**LOADED.add(idx)) as *mut LoadedObject as *mut u8;
    }
    let ld = if LD_LIBRARY_PATH.is_null() {
        None
    } else {
        Some(LD_LIBRARY_PATH)
    };
    let fd = find_library_fd(filename, name_len, ld, Some(0));
    if fd < 0 {
        if noload {
            set_dlerror(b"dlopen: library is not already loaded\0");
        } else {
            set_dlerror(b"dlopen: cannot open file\0");
        }
        return core::ptr::null_mut();
    }
    let (dev, ino) = fd_identity(fd);
    if let Some(idx) = loaded_object_by_identity(dev, ino) {
        sys_close(fd);
        if make_global {
            promote_global(idx);
        }
        if nodelete {
            (**LOADED.add(idx)).nodelete = true;
        }
        return &mut (**LOADED.add(idx)) as *mut LoadedObject as *mut u8;
    }
    if noload {
        sys_close(fd);
        set_dlerror(b"dlopen: library is not already loaded\0");
        return core::ptr::null_mut();
    }
    let first_new = LOADED_COUNT;
    let desired = DSO_BASE_START + (LOADED_COUNT as u64) * DSO_BASE_STRIDE;
    let _base = match load_dso_from_fd(fd, desired) {
        Some(b) => b,
        None => {
            sys_close(fd);
            set_dlerror(b"dlopen: failed to load\0");
            return core::ptr::null_mut();
        }
    };
    sys_close(fd);
    let idx = LOADED_COUNT - 1;
    if LOADED_PATH_LEN > 0 {
        set_loaded_name(idx, LOADED_PATH, LOADED_PATH_LEN);
        LOADED_PATH_LEN = 0;
    } else {
        set_loaded_name(idx, filename, name_len);
    }
    (**LOADED.add(idx)).needed_by = 0;
    (**LOADED.add(idx)).global = make_global;
    (**LOADED.add(idx)).nodelete = nodelete;

    // Pull in the module's own DT_NEEDED closure before relocating it.
    // On failure undo the objects loaded by this dlopen instead of exiting.
    let mut scan = first_new;
    let mut deps_ok = true;
    while scan < LOADED_COUNT {
        if !load_object_needed(scan, ld, false) {
            deps_ok = false;
            break;
        }
        scan += 1;
    }
    if !deps_ok {
        rollback_loaded(first_new);
        set_dlerror(b"dlopen: failed to load dependency\0");
        return core::ptr::null_mut();
    }
    if make_global {
        promote_global(idx);
    }

    // If other threads already exist, an initial-exec relocation that
    // resolves to a post-startup module has no valid static offset in them;
    // reject before assigning TLS or relocating anything.  With no other
    // thread, the forking/main thread can be extended and all later threads
    // are created from the new layout, so keep supporting the module.
    if crate::ACTIVE_THREADS.load(Ordering::Acquire) > 1 && has_dynamic_initial_exec(first_new) {
        rollback_loaded(first_new);
        set_dlerror(b"dlopen: initial-exec TLS resolves to dynamic definition\0");
        return core::ptr::null_mut();
    }

    // TLS layout must be installed before relocations: aarch64/riscv TPOFF
    // and TLSDESC relocations embed layout-dependent offsets. The TLS image
    // itself is copied only after relocations, because .tdata may contain
    // pointers that need relocation first.
    let old_tls_total = TLS_TOTAL_SIZE;
    let old_tls_count = TLS_MODULE_COUNT;
    let placed_tls = assign_tls_for_new_modules(first_new);
    process_relocations_range(first_new);
    // The new objects' GOT/.data.rel.ro can be read-only from here on.
    for i in first_new..LOADED_COUNT {
        apply_relro(i);
    }
    if placed_tls {
        install_new_tls(old_tls_total, old_tls_count);
    }
    // Dependencies first, then the module that requested them.
    let mut i = LOADED_COUNT;
    while i > first_new {
        i -= 1;
        run_constructors_for(i);
    }
    &mut (**LOADED.add(idx)) as *mut LoadedObject as *mut u8
}

unsafe fn handle_index(handle: *mut u8) -> Option<usize> {
    if handle.is_null() || handle == DL_GLOBAL_SENTINEL {
        return None;
    }
    for i in 0..LOADED_COUNT {
        if *LOADED.add(i) as *mut u8 == handle {
            return Some(i);
        }
    }
    None
}

unsafe fn object_for_addr(addr: usize) -> Option<usize> {
    for i in 0..LOADED_COUNT {
        if addr >= (**LOADED.add(i)).map_start as usize && addr < (**LOADED.add(i)).map_end as usize
        {
            return Some(i);
        }
    }
    None
}

unsafe fn dlsym_object(obj_idx: usize, name: *const u8, name_len: usize) -> Option<(usize, usize)> {
    let obj = &(**LOADED.add(obj_idx));
    if obj.symtab.is_null() || obj.strtab.is_null() {
        return None;
    }
    let mut fallback = None;
    for j in 0..obj.sym_count {
        let ent = obj.symtab.add(j * SYMTAB_ENT_SIZE);
        let st_name = u32::from_le_bytes(core::ptr::read_unaligned(ent as *const [u8; 4])) as usize;
        if st_name >= obj.strsz {
            continue;
        }
        if !str_eq(name, name_len, obj.strtab.add(st_name)) {
            continue;
        }
        let st_value = u64::from_le_bytes(core::ptr::read_unaligned(ent.add(8) as *const [u8; 8]));
        let st_info = *ent.add(4);
        let st_shndx = u16::from_le_bytes(core::ptr::read_unaligned(ent.add(6) as *const [u8; 2]));
        if st_shndx == 0 {
            continue;
        }
        let st_type = st_info & 0xf;
        let st_bind = st_info >> 4;
        if !(st_type == 0 || st_type == 1 || st_type == 2 || st_type == 5 || st_type == 6) {
            continue;
        }
        if !(st_bind == 1 || st_bind == 2 || st_bind == 10) {
            continue;
        }
        if st_value == 0 && st_type != 6 {
            continue;
        }
        if sym_is_default(obj, j) {
            return Some((obj_idx, j));
        }
        if fallback.is_none() {
            fallback = Some((obj_idx, j));
        }
    }
    fallback
}

/// Breadth-first search of an object and its DT_NEEDED closure.
/// Breadth-first walk of the dependency closure rooted at `root`.  `visit`
/// returns false to stop early.  The queue and visited set are anonymous
/// mappings so the closure is not capped by a fixed object count.
unsafe fn walk_closure<F: FnMut(usize) -> bool>(root: usize, mut visit: F) {
    let count = LOADED_COUNT;
    if root >= count || count == 0 {
        return;
    }
    // Almost every process has far fewer than 256 objects; keep the common
    // dlsym() path syscall-free.  Larger closures (dlopen_many) still use
    // mmap so there is no fixed cap.
    const INLINE: usize = 256;
    let mut q_inline = [0usize; INLINE];
    let mut s_inline = [0u8; INLINE];
    let (queue, seen, heap) = if count <= INLINE {
        (q_inline.as_mut_ptr(), s_inline.as_mut_ptr(), false)
    } else {
        let qbytes = count * core::mem::size_of::<usize>();
        let q = map_zeroed(qbytes) as *mut usize;
        let s = map_zeroed(count);
        if q.is_null() || s.is_null() {
            if !q.is_null() {
                sys_munmap(q as *mut u8, qbytes);
            }
            if !s.is_null() {
                sys_munmap(s, count);
            }
            return;
        }
        (q, s, true)
    };
    let mut head = 0usize;
    let mut tail = 0usize;
    *seen.add(root) = 1;
    *queue.add(tail) = root;
    tail += 1;
    while head < tail {
        let i = *queue.add(head);
        head += 1;
        if i >= count {
            continue;
        }
        if !visit(i) {
            break;
        }
        for d in 0..(**LOADED.add(i)).dep_count {
            let dep = *(**LOADED.add(i)).deps.add(d);
            if dep < count && *seen.add(dep) == 0 && tail < count {
                *seen.add(dep) = 1;
                *queue.add(tail) = dep;
                tail += 1;
            }
        }
    }
    if heap {
        sys_munmap(queue as *mut u8, count * core::mem::size_of::<usize>());
        sys_munmap(seen, count);
    }
}

unsafe fn dlsym_scope(idx: usize, name: *const u8, name_len: usize) -> Option<(usize, usize)> {
    let mut result = None;
    walk_closure(idx, |i| {
        result = dlsym_object(i, name, name_len);
        result.is_none()
    });
    result
}

unsafe fn symbol_value(obj_idx: usize, sym_idx: usize) -> *mut u8 {
    let obj = &(**LOADED.add(obj_idx));
    let ent = obj.symtab.add(sym_idx * SYMTAB_ENT_SIZE);
    let st_value = u64::from_le_bytes(core::ptr::read_unaligned(ent.add(8) as *const [u8; 8]));
    let st_info = *ent.add(4);
    if (st_info & 0xf) == 6 {
        #[cfg(target_arch = "powerpc64")]
        let tls_bias = 0x8000usize;
        #[cfg(not(target_arch = "powerpc64"))]
        let tls_bias = 0usize;
        let ti = TlsIndex {
            ti_module: obj_idx,
            ti_offset: (st_value as usize).wrapping_sub(tls_bias),
        };
        return __ldso_tls_get_addr(&ti);
    }
    (obj.base + st_value) as *mut u8
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_dlsym(handle: *mut u8, symbol: *const u8, ra: *mut u8) -> *mut u8 {
    DLERROR_SET = false;
    if symbol.is_null() {
        set_dlerror(b"dlsym: null symbol\0");
        return core::ptr::null_mut();
    }
    let name_len = str_len(symbol);
    let mut found: Option<(usize, usize)> = None;

    if handle.is_null() || handle == DL_GLOBAL_SENTINEL {
        for i in 0..LOADED_COUNT {
            if i == 0 || (**LOADED.add(i)).global {
                if let Some(r) = dlsym_object(i, symbol, name_len) {
                    found = Some(r);
                    break;
                }
            }
        }
    } else if handle as usize == usize::MAX {
        // RTLD_NEXT: start after the object that called dlsym.
        let start = match object_for_addr(ra as usize) {
            Some(i) => i + 1,
            None => 1,
        };
        for i in start..LOADED_COUNT {
            if i == 0 || (**LOADED.add(i)).global {
                if let Some(r) = dlsym_object(i, symbol, name_len) {
                    found = Some(r);
                    break;
                }
            }
        }
    } else if let Some(idx) = handle_index(handle) {
        found = dlsym_scope(idx, symbol, name_len);
    } else {
        set_dlerror(b"dlsym: invalid handle\0");
        return core::ptr::null_mut();
    }

    match found {
        Some((obj_idx, sym_idx)) => symbol_value(obj_idx, sym_idx),
        None => {
            set_dlerror(b"dlsym: symbol not found\0");
            core::ptr::null_mut()
        }
    }
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_dlclose(handle: *mut u8) -> i32 {
    DLERROR_SET = false;
    // musl never unloads libraries or runs destructors from dlclose(); it
    // only validates the handle. Keep the same semantics so that repeated
    // dlopen/dlclose cycles preserve static state and TLS pointers.
    if handle == DL_GLOBAL_SENTINEL || handle_index(handle).is_some() {
        0
    } else {
        set_dlerror(b"dlclose: invalid library handle\0");
        1
    }
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_dlerror() -> *const u8 {
    if DLERROR_SET {
        DLERROR_SET = false;
        core::ptr::addr_of_mut!(DLERROR_BUF).cast::<u8>()
    } else {
        core::ptr::null()
    }
}

unsafe fn compute_tls_layout() {
    let mut total: usize = 0;
    for i in 0..LOADED_COUNT {
        let obj = &(**LOADED.add(i));
        let align = if obj.tls_align > 0 {
            obj.tls_align as usize
        } else {
            1
        };
        let block_size = ((obj.tls_memsz as usize + align - 1) / align) * align;
        total += block_size;
    }
    // Keep at least one page and double the sum: each module is aligned
    // independently, so the plain sum understates the laid-out variable area
    // once TCB and alignment padding are included.
    if total < PAGE_SIZE {
        total = PAGE_SIZE;
    }
    total += total;
    TLS_TOTAL_SIZE = (total + PAGE_SIZE - 1) & !(PAGE_SIZE - 1);

    #[cfg(any(
        target_arch = "aarch64",
        target_arch = "riscv64",
        target_arch = "powerpc64",
        target_arch = "loongarch64"
    ))]
    {
        // These use the TLS_ABOVE_TP layout: the variable area is at positive
        // offsets from TP. AArch64 reserves a 16-byte gap above TP; the others
        // do not. Module offsets keep the same alignment congruence as the
        // image address so every TLS symbol stays aligned.
        #[cfg(target_arch = "aarch64")]
        const GAP_ABOVE_TP: usize = 16;
        #[cfg(any(
            target_arch = "riscv64",
            target_arch = "powerpc64",
            target_arch = "loongarch64"
        ))]
        const GAP_ABOVE_TP: usize = 0;
        let mut offset = GAP_ABOVE_TP;
        for i in 0..LOADED_COUNT {
            let obj = &(**LOADED.add(i));
            if obj.tls_memsz == 0 {
                *TLS_LAYOUT_OFFSET.add(i) = 0;
                *TLS_FILESZ.add(i) = 0;
                *TLS_MEMSZ.add(i) = 0;
                *TLS_IMAGE.add(i) = core::ptr::null();
                continue;
            }
            let align = if obj.tls_align > 0 {
                obj.tls_align as usize
            } else {
                1
            };
            let image = obj.tls_image as usize;
            // The variable area base is block + TCB_SIZE. Since the block is
            // page-aligned, its residue modulo align is TCB_SIZE % align.
            let var_base_mod = TCB_SIZE % align;
            let desired = image.wrapping_sub(var_base_mod).wrapping_sub(offset) & (align - 1);
            offset += desired;
            *TLS_LAYOUT_OFFSET.add(i) = offset;
            if cfg!(debug_assertions) {
                write_stderr(b"ldso: TLS module ");
                write_hex_stderr(i);
                write_stderr(b" offset=");
                write_hex_stderr(offset);
                write_stderr(b"\n");
            }
            *TLS_FILESZ.add(i) = obj.tls_filesz;
            *TLS_MEMSZ.add(i) = obj.tls_memsz;
            *TLS_IMAGE.add(i) = obj.tls_image;
            let block_size = ((obj.tls_memsz as usize + align - 1) / align) * align;
            offset += block_size;
        }
    }

    #[cfg(target_arch = "x86_64")]
    {
        // x86_64 places the variable area below TP; modules are laid out from the
        // end of the variable area (closest to TP) backwards.
        let mut end = TLS_TOTAL_SIZE;
        for i in 0..LOADED_COUNT {
            let obj = &(**LOADED.add(i));
            if obj.tls_memsz == 0 {
                *TLS_LAYOUT_OFFSET.add(i) = 0;
                *TLS_FILESZ.add(i) = 0;
                *TLS_MEMSZ.add(i) = 0;
                *TLS_IMAGE.add(i) = core::ptr::null();
                continue;
            }
            let align = if obj.tls_align > 0 {
                obj.tls_align as usize
            } else {
                1
            };
            let block_size = ((obj.tls_memsz as usize + align - 1) / align) * align;
            end -= block_size;
            end &= !(align - 1);
            *TLS_LAYOUT_OFFSET.add(i) = end;
            *TLS_FILESZ.add(i) = obj.tls_filesz;
            *TLS_MEMSZ.add(i) = obj.tls_memsz;
            *TLS_IMAGE.add(i) = obj.tls_image;
        }
    }

    TLS_MODULE_COUNT = LOADED_COUNT;
}

unsafe fn init_tls_block(block: *mut u8) -> *mut u8 {
    let var_base = block.add(tls_var_area_offset_from_block());
    for i in 0..TLS_MODULE_COUNT {
        if *TLS_MEMSZ.add(i) == 0 {
            continue;
        }
        let dst = var_base.add(*TLS_LAYOUT_OFFSET.add(i));
        let src = *TLS_IMAGE.add(i);
        let filesz = *TLS_FILESZ.add(i) as usize;
        let memsz = *TLS_MEMSZ.add(i) as usize;
        if filesz > 0 {
            core::ptr::copy_nonoverlapping(src, dst, filesz);
        }
        if memsz > filesz {
            core::ptr::write_bytes(dst.add(filesz), 0, memsz - filesz);
        }
    }
    let tcb = block.add(tls_tcb_offset_from_block());
    core::ptr::write_unaligned(tcb as *mut u64, tcb as u64);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_GENERATION), TLS_GENERATION);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_TLS_SIZE), TLS_TOTAL_SIZE as u64);
    core::ptr::write_unaligned(
        (tcb as *mut u64).add(TCB_MODULE_COUNT),
        TLS_MODULE_COUNT as u64,
    );
    // 0x20 is the per-thread dynamic TLSDESC list.  0x38 is libc's per-thread
    // vDSO getrandom state pointer; 0x40 is the Thread record pointer.  A
    // block carved out of an application stack is not zero-filled, so clear
    // all three.
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_TLSDESC), 0u64);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_CANARY), MAIN_CANARY);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_ERRNO), 0u64);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_GETRANDOM), 0u64);
    core::ptr::write_unaligned((tcb as *mut u64).add(TCB_THREAD), 0u64);
    block.add(tls_tp_offset_from_block())
}

#[repr(C)]
pub struct TlsIndex {
    ti_module: usize,
    ti_offset: usize,
}

#[no_mangle]
pub unsafe extern "C" fn __ldso_tls_get_addr(ti: *const TlsIndex) -> *mut u8 {
    let module = (*ti).ti_module;
    let offset = (*ti).ti_offset;
    // Modules loaded after startup can live in a per-thread private copy:
    // old threads cannot have their static blocks resized in place, and a
    // thread created before dlopen must still see the module's initial
    // .tdata.  TLSDESC, the traditional TLS model and dlsym() all resolve
    // through dynamic_tls_addr() so writes through one are visible through
    // the others.
    if module >= STATIC_TLS_COUNT {
        #[cfg(target_arch = "powerpc64")]
        let dynamic_offset = offset.wrapping_add(0x8000);
        #[cfg(not(target_arch = "powerpc64"))]
        let dynamic_offset = offset;
        let addr = dynamic_tls_addr(module, dynamic_offset);
        if !addr.is_null() {
            return addr;
        }
    }
    let fs_base = read_tp();
    let tcb = (fs_base as isize + tls_tcb_offset_from_tp()) as *mut u8;
    let thread_gen = core::ptr::read_unaligned((tcb as *const u64).add(1));
    if thread_gen != TLS_GENERATION {
        // Use this thread's own block size/module count: it may have missed
        // more than one dlopen and the global "old" values would be wrong.
        let thread_total = core::ptr::read_unaligned((tcb as *const u64).add(2)) as usize;
        let thread_modules = core::ptr::read_unaligned((tcb as *const u64).add(3)) as usize;
        tls_lock();
        let thread_gen2 = core::ptr::read_unaligned((tcb as *const u64).add(1));
        if thread_gen2 != TLS_GENERATION {
            expand_thread_tls(thread_total, thread_modules);
        }
        tls_unlock();
    }
    let fs_base2 = read_tp();
    let tls_base = fs_base2 - tls_var_area_offset_from_tp();
    #[cfg(target_arch = "powerpc64")]
    let dtp_bias = 0x8000usize;
    #[cfg(not(target_arch = "powerpc64"))]
    let dtp_bias = 0usize;
    (tls_base as *mut u8)
        .add(*TLS_LAYOUT_OFFSET.add(module))
        .add(offset)
        .add(dtp_bias) as *mut u8
}

#[no_mangle]
unsafe fn ldso_create_thread_tls() -> *mut u8 {
    let total = TLS_TOTAL_SIZE + TCB_SIZE;
    if total == 0 {
        return core::ptr::null_mut();
    }
    let block = sys_mmap(
        core::ptr::null_mut(),
        total,
        PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS,
        -1,
        0,
    );
    if block as usize == MAP_FAILED {
        return core::ptr::null_mut();
    }
    init_tls_block(block)
}

#[no_mangle]
unsafe fn ldso_init_thread_tls_at(block: *mut u8) -> *mut u8 {
    // Lay out the TLS block inside an application-provided thread stack.
    // musl does the same: keeping the loader's separate mmap away from the
    // stack leaves MAP_GROWSDOWN free to grow into the pages below it.
    init_tls_block(block)
}

#[no_mangle]
unsafe fn ldso_tls_block_size() -> usize {
    TLS_TOTAL_SIZE + TCB_SIZE
}

#[no_mangle]
unsafe fn ldso_tls_base_offset() -> usize {
    tls_var_area_offset_from_tp() + tls_var_area_offset_from_block()
}

unsafe fn register_self(ldso_base: u64) {
    let ehdr = ldso_base as *const u8;
    if !is_elf_magic(ehdr) {
        return;
    }
    let e_phoff = ehdr_u64(ehdr, EH_PHOFF);
    let e_phnum = ehdr_u16(ehdr, EH_PHNUM) as usize;
    let dyn_ph = find_phdr(ehdr.add(e_phoff as usize), PHDR_SIZE, e_phnum, PT_DYNAMIC);
    if dyn_ph.is_null() {
        return;
    }
    let dyn_vaddr = phdr_u64(dyn_ph, PH_VADDR);
    let dyn_memsz = phdr_u64(dyn_ph, PH_MEMSZ);
    if dyn_vaddr == 0 {
        return;
    }
    let dyn_addr = (ldso_base + dyn_vaddr) as usize;
    let mut dt_symtab: u64 = 0;
    let mut dt_strtab: u64 = 0;
    let mut dt_strsz: u64 = 0;
    let mut dt_gnu_hash: u64 = 0;
    let mut dt_hash: u64 = 0;
    // The interpreter's own constructors normally do not run.  The coverage
    // build needs them so compiler-rt's profile runtime registers its atexit
    // writer; keep the fields zero in normal builds to avoid changing order.
    let mut dt_init: u64 = 0;
    let mut dt_init_array: u64 = 0;
    let mut dt_init_array_sz: u64 = 0;
    let mut dt_init_present = false;
    let mut dt_init_array_present = false;
    let mut dyns = DynRange::new(dyn_addr, dyn_memsz as usize);
    while let Some((d_tag, d_val)) = dyns.next() {
        match d_tag {
            DT_SYMTAB => dt_symtab = d_val,
            DT_STRTAB => dt_strtab = d_val,
            DT_STRSZ => dt_strsz = d_val,
            DT_GNU_HASH => dt_gnu_hash = d_val,
            DT_HASH => dt_hash = d_val,
            DT_INIT => {
                dt_init = d_val;
                dt_init_present = true;
            }
            DT_INIT_ARRAY => {
                dt_init_array = d_val;
                dt_init_array_present = true;
            }
            DT_INIT_ARRAYSZ => dt_init_array_sz = d_val,
            _ => {}
        }
    }
    if dt_symtab == 0 || dt_strtab == 0 {
        return;
    }
    let symtab_ptr = (ldso_base + dt_symtab) as *const u8;
    let strtab_ptr = (ldso_base + dt_strtab) as *const u8;
    let sym_count = ((dt_strtab - dt_symtab) / SYMTAB_ENT_SIZE as u64) as usize;
    let mut self_map_start = u64::MAX;
    let mut self_map_end = 0u64;
    let mut self_relro_start = 0u64;
    let mut self_relro_size = 0u64;
    let mut self_text_vstart = u64::MAX;
    let mut self_text_vend = 0u64;
    for i in 0..e_phnum {
        let ph = ehdr.add(e_phoff as usize + i * PHDR_SIZE);
        let p_type = phdr_type(ph);
        if p_type == PT_GNU_RELRO {
            self_relro_start = phdr_u64(ph, PH_VADDR);
            self_relro_size = phdr_u64(ph, PH_MEMSZ);
            continue;
        }
        if p_type != PT_LOAD {
            continue;
        }
        let p_vaddr = phdr_u64(ph, PH_VADDR);
        let p_memsz = phdr_u64(ph, PH_MEMSZ);
        let p_flags = phdr_u32(ph, PH_FLAGS);
        if p_vaddr < self_map_start {
            self_map_start = p_vaddr;
        }
        let end = match p_vaddr.checked_add(p_memsz) {
            Some(v) => v,
            None => continue,
        };
        if end > self_map_end {
            self_map_end = end;
        }
        if p_flags & PF_X != 0 {
            if p_vaddr < self_text_vstart {
                self_text_vstart = p_vaddr;
            }
            if end > self_text_vend {
                self_text_vend = end;
            }
        }
    }
    if self_map_start == u64::MAX {
        self_map_start = 0;
    }
    {
        let value = LoadedObject {
            base: ldso_base,
            symtab: symtab_ptr,
            sym_count,
            strtab: strtab_ptr,
            strsz: dt_strsz as usize,
            gnu_hash: if dt_gnu_hash != 0 {
                (ldso_base + dt_gnu_hash) as usize
            } else {
                0
            },
            hash: if dt_hash != 0 {
                (ldso_base + dt_hash) as usize
            } else {
                0
            },
            versym: 0,
            is_self: true,
            dyn_addr,
            dyn_memsz: dyn_memsz as usize,
            tls_image: core::ptr::null(),
            tls_filesz: 0,
            tls_memsz: 0,
            tls_align: 0,
            init: if cfg!(feature = "coverage") && dt_init != 0 {
                ldso_base + dt_init
            } else {
                0
            },
            init_array: if cfg!(feature = "coverage") && dt_init_array != 0 {
                ldso_base + dt_init_array
            } else {
                0
            },
            init_array_sz: if cfg!(feature = "coverage") {
                dt_init_array_sz
            } else {
                0
            },
            init_present: cfg!(feature = "coverage") && dt_init_present,
            init_array_present: cfg!(feature = "coverage") && dt_init_array_present,
            global: false,
            dev: 0,
            ino: 0,
            map_start: ldso_base + self_map_start,
            map_end: ldso_base + self_map_end,
            map_ranges: core::ptr::null_mut(),
            map_range_count: 0,
            text_start: if self_text_vend > self_text_vstart {
                ldso_base + self_text_vstart
            } else {
                0
            },
            text_end: ldso_base + self_text_vend,
            relro_start: if self_relro_size != 0 {
                ldso_base + self_relro_start
            } else {
                0
            },
            relro_size: self_relro_size,
            needed_by: NO_IDX,
            dep_count: 0,
            dep_cap: 0,
            deps: core::ptr::null_mut(),
            deps_inline: [0; 4],
            rpath: core::ptr::null(),
            rpath_len: 0,
            nodelete: false,
            name: core::ptr::null_mut(),
            name_cap: 0,
            name_inline: [0; 64],
        };
        if push_object(value).is_none() {
            die(99, b"loaded_mmap", 0);
        }
    }
}

unsafe fn set_loaded_name(idx: usize, name: *const u8, name_len: usize) {
    if idx >= LOADED_COUNT {
        return;
    }
    let obj = *LOADED.add(idx);
    if !ensure_name_capacity(obj, name_len + 1) {
        return;
    }
    core::ptr::copy_nonoverlapping(name, (*obj).name, name_len);
    *(*obj).name.add(name_len) = 0;
}

unsafe fn loaded_object_by_name(name: *const u8, name_len: usize) -> Option<usize> {
    if name_len == 0 {
        return None;
    }
    for i in 0..LOADED_COUNT {
        let obj_name = (**LOADED.add(i)).name;
        if obj_name.is_null() || *obj_name == 0 {
            continue;
        }
        if str_eq(name, name_len, obj_name) {
            return Some(i);
        }
    }
    // A library loaded by path is also found by its basename, as musl's
    // shortname matching does.
    let mut has_slash = false;
    for i in 0..name_len {
        if *name.add(i) == b'/' {
            has_slash = true;
            break;
        }
    }
    if has_slash {
        return None;
    }
    for i in 0..LOADED_COUNT {
        let obj_name = (**LOADED.add(i)).name;
        if obj_name.is_null() {
            continue;
        }
        let mut base = obj_name;
        let mut p = obj_name;
        while *p != 0 {
            if *p == b'/' {
                base = p.add(1);
            }
            p = p.add(1);
        }
        if base != obj_name && str_eq(name, name_len, base) {
            return Some(i);
        }
    }
    None
}

// ============================================================
// Dependency loading
// ============================================================

/// Load one DT_NEEDED entry if it is not already in the object list.
unsafe fn load_needed_dso(
    name: *const u8,
    name_len: usize,
    ld_path: Option<*const u8>,
    make_global: bool,
    needed_by: usize,
) -> Option<usize> {
    if let Some(i) = loaded_object_by_name(name, name_len) {
        if make_global {
            (**LOADED.add(i)).global = true;
        }
        return Some(i);
    }
    if !ensure_loaded_capacity(LOADED_COUNT + 1) {
        return None;
    }
    let fd = find_library_fd(name, name_len, ld_path, Some(needed_by));
    if fd < 0 {
        return None;
    }
    let (dev, ino) = fd_identity(fd);
    if let Some(idx) = loaded_object_by_identity(dev, ino) {
        sys_close(fd);
        if make_global {
            (**LOADED.add(idx)).global = true;
        }
        return Some(idx);
    }
    let desired_base = DSO_BASE_START + (LOADED_COUNT as u64) * DSO_BASE_STRIDE;
    if load_dso_from_fd(fd, desired_base).is_none() {
        sys_close(fd);
        return None;
    }
    sys_close(fd);
    let idx = LOADED_COUNT - 1;
    if LOADED_PATH_LEN > 0 {
        set_loaded_name(idx, LOADED_PATH, LOADED_PATH_LEN);
        LOADED_PATH_LEN = 0;
    } else {
        set_loaded_name(idx, name, name_len);
    }
    (**LOADED.add(idx)).needed_by = needed_by;
    if make_global {
        (**LOADED.add(idx)).global = true;
    }
    Some(idx)
}

/// Undo a partially completed dlopen: unmap and free every object registered
/// at or after `first_new`, and drop any staged fd-path from the failed load.
unsafe fn rollback_loaded(first_new: usize) {
    let mut i = first_new;
    while i < LOADED_COUNT {
        let obj = *LOADED.add(i);
        if !obj.is_null() {
            let start = (*obj).map_start & !4095u64;
            let end = ((*obj).map_end + 4095) & !4095u64;
            if end > start {
                sys_munmap(start as *mut u8, (end - start) as usize);
            }
            free_object(obj);
            *LOADED.add(i) = core::ptr::null_mut();
        }
        i += 1;
    }
    if first_new < LOADED_COUNT {
        LOADED_COUNT = first_new;
    }
    LOADED_PATH_LEN = 0;
}

unsafe fn add_dependency(obj_idx: usize, dep_idx: usize) {
    if obj_idx >= LOADED_COUNT || dep_idx >= LOADED_COUNT {
        return;
    }
    let obj = *LOADED.add(obj_idx);
    for i in 0..(*obj).dep_count {
        if *(*obj).deps.add(i) == dep_idx {
            return;
        }
    }
    if !ensure_dep_capacity(obj, (*obj).dep_count + 1) {
        return;
    }
    *(*obj).deps.add((*obj).dep_count) = dep_idx;
    (*obj).dep_count += 1;
}

/// Mark an object and its reachable DT_NEEDED closure as global.
unsafe fn promote_global(idx: usize) {
    walk_closure(idx, |i| {
        (**LOADED.add(i)).global = true;
        true
    });
}

/// Walk one loaded object's dynamic section and load its DT_NEEDED entries.
unsafe fn load_object_needed(
    obj_idx: usize,
    ld_path: Option<*const u8>,
    make_global: bool,
) -> bool {
    let (dyn_addr, dyn_memsz, strtab, strsz) = {
        let obj = &(**LOADED.add(obj_idx));
        (obj.dyn_addr, obj.dyn_memsz, obj.strtab, obj.strsz)
    };
    let mut dyns = DynRange::new(dyn_addr, dyn_memsz);
    while let Some((tag, val)) = dyns.next() {
        if tag == DT_NEEDED {
            let off = val as usize;
            if off < strsz {
                let name = strtab.add(off);
                let len = str_len(name);
                if len > 0 {
                    let dep = match load_needed_dso(name, len, ld_path, make_global, obj_idx) {
                        Some(d) => d,
                        None => return false,
                    };
                    add_dependency(obj_idx, dep);
                }
            }
        }
    }
    true
}

// ============================================================
// Main flow: load executable + dependencies, relocate, jump
// ============================================================

struct AuxvInfo {
    phdr: u64,
    phent: usize,
    phnum: usize,
    entry: u64,
    auxv: *const u64,
    at_secure: u64,
    at_uid: u64,
    at_euid: u64,
    at_gid: u64,
    at_egid: u64,
    at_random: *const u8,
}

/// Decode the kernel-provided initial stack: argv/envp lengths and the auxv
/// entries the loader needs.
unsafe fn parse_auxv(sp: usize) -> AuxvInfo {
    let argc = *(sp as *const u64) as usize;
    let envp = (sp + 8 + (argc + 1) * 8) as *const u64;
    let mut envc = 0usize;
    while *envp.add(envc) != 0 {
        envc += 1;
    }
    let auxv = envp.add(envc + 1);
    let mut phdr = 0u64;
    let mut phent = PHDR_SIZE;
    let mut phnum = 0usize;
    let mut entry = 0u64;
    let mut at_secure = 0u64;
    let mut at_uid = 0u64;
    let mut at_euid = 0u64;
    let mut at_gid = 0u64;
    let mut at_egid = 0u64;
    let mut at_random: *const u8 = core::ptr::null();
    let mut i = 0usize;
    loop {
        let tag = *auxv.add(i * 2);
        let val = *auxv.add(i * 2 + 1);
        if tag == AT_NULL {
            break;
        }
        match tag {
            AT_PHDR => phdr = val,
            AT_PHENT => phent = val as usize,
            AT_PHNUM => phnum = val as usize,
            AT_ENTRY => entry = val,
            AT_SECURE => at_secure = val,
            AT_UID => at_uid = val,
            AT_EUID => at_euid = val,
            AT_GID => at_gid = val,
            AT_EGID => at_egid = val,
            AT_RANDOM => at_random = val as *const u8,
            _ => {}
        }
        i += 1;
    }
    AuxvInfo {
        phdr,
        phent,
        phnum,
        entry,
        auxv,
        at_secure,
        at_uid,
        at_euid,
        at_gid,
        at_egid,
        at_random,
    }
}

unsafe fn find_phdr(phdr: *const u8, phent: usize, phnum: usize, want: u32) -> *const u8 {
    let mut i = 0usize;
    while i < phnum {
        let ph = phdr.add(i * phent);
        if phdr_type(ph) == want {
            return ph;
        }
        i += 1;
    }
    core::ptr::null()
}

unsafe fn load_and_jump(sp: usize, ldso_base: u64) -> ! {
    // 1. Decode the kernel stack first: AT_SECURE (and the uid/gid fallback
    //    musl uses for old kernels) decides whether the environment and the
    //    executable's RPATH may influence library lookup.
    let info = parse_auxv(sp);
    SECURE_MODE = info.at_secure != 0 || info.at_uid != info.at_euid || info.at_gid != info.at_egid;
    // Build the process-wide stack canary before any TCB (main thread or
    // pthread_create) is constructed.
    MAIN_CANARY = if info.at_random.is_null() {
        0xdefaced_cafebeef
    } else {
        core::ptr::read_unaligned(info.at_random as *const u64)
            ^ core::ptr::read_unaligned(info.at_random.add(8) as *const u64)
    };
    if MAIN_CANARY == 0 {
        MAIN_CANARY = 0xdefaced_cafebeef;
    }

    // 2. A setuid/setgid process must not inherit the caller's library path.
    LD_LIBRARY_PATH = if SECURE_MODE {
        core::ptr::null()
    } else {
        find_env(sp, b"LD_LIBRARY_PATH=").unwrap_or(core::ptr::null())
    };
    let ld_path: Option<*const u8> = if LD_LIBRARY_PATH.is_null() {
        None
    } else {
        Some(LD_LIBRARY_PATH)
    };

    // 3. The kernel has already mapped the executable and placed its program
    //    headers at AT_PHDR. Use that mapping instead of re-reading
    //    /proc/self/exe and remapping every segment: the old path cost a
    //    procfs open+read plus a second set of page faults on every exec.
    if info.phdr == 0 || info.phnum == 0 || info.entry == 0 || info.phent < PHDR_SIZE {
        die(96, b"auxv_phdr", info.phdr as usize);
    }

    let phdr = info.phdr as *const u8;
    let phnum = info.phnum;
    let phent = info.phent;

    // PT_PHDR's p_vaddr is the load bias of the program headers.
    let ph = find_phdr(phdr, phent, phnum, PT_PHDR);
    if ph.is_null() {
        die(95, b"no_pt_phdr", info.phdr as usize);
    }
    let exec_base = info.phdr.wrapping_sub(phdr_u64(ph, PH_VADDR));

    let tls_ph = find_phdr(phdr, phent, phnum, PT_TLS);
    let (exec_tls_image, exec_tls_filesz, exec_tls_memsz, exec_tls_align) = if tls_ph.is_null() {
        (core::ptr::null(), 0, 0, 0)
    } else {
        (
            (exec_base + phdr_u64(tls_ph, PH_VADDR)) as *const u8,
            phdr_u64(tls_ph, PH_FILESZ),
            phdr_u64(tls_ph, PH_MEMSZ),
            phdr_u64(tls_ph, PH_ALIGN),
        )
    };
    let e_entry = info.entry;

    // 4. Parse executable's PT_DYNAMIC (base = 0)
    let mut dyn_vaddr: u64 = 0;
    let mut dyn_memsz: u64 = 0;
    let dyn_ph = find_phdr(phdr, phent, phnum, PT_DYNAMIC);
    if !dyn_ph.is_null() {
        dyn_vaddr = phdr_u64(dyn_ph, PH_VADDR);
        dyn_memsz = phdr_u64(dyn_ph, PH_MEMSZ);
    }

    let mut dt_symtab: u64 = 0;
    let mut dt_strtab: u64 = 0;
    let mut dt_strsz: u64 = 0;
    let mut dt_init: u64 = 0;
    let mut dt_init_array: u64 = 0;
    let mut dt_init_array_sz: u64 = 0;
    let mut dt_init_present = false;
    let mut dt_init_array_present = false;
    let mut dt_runpath_off: u64 = 0;
    let mut dt_runpath_present = false;
    let mut dt_rpath_off: u64 = 0;
    let mut dt_rpath_present = false;
    let mut dt_gnu_hash: u64 = 0;
    let mut dt_hash: u64 = 0;
    let mut dt_versym: u64 = 0;

    let mut needed_count: usize = 0;

    if dyn_vaddr != 0 {
        let dyn_start = (exec_base + dyn_vaddr) as usize;
        let mut dyns = DynRange::new(dyn_start, dyn_memsz as usize);
        while let Some((d_tag, d_val)) = dyns.next() {
            match d_tag {
                DT_NEEDED => needed_count += 1,
                DT_SYMTAB => dt_symtab = d_val,
                DT_STRTAB => dt_strtab = d_val,
                DT_STRSZ => dt_strsz = d_val,
                DT_GNU_HASH => dt_gnu_hash = d_val,
                DT_HASH => dt_hash = d_val,
                DT_VERSYM => dt_versym = d_val,
                DT_INIT => {
                    dt_init = d_val;
                    dt_init_present = true;
                }
                DT_INIT_ARRAY => {
                    dt_init_array = d_val;
                    dt_init_array_present = true;
                }
                DT_INIT_ARRAYSZ => dt_init_array_sz = d_val,
                DT_RUNPATH => {
                    dt_runpath_off = d_val;
                    dt_runpath_present = true;
                }
                DT_RPATH => {
                    dt_rpath_off = d_val;
                    dt_rpath_present = true;
                }
                _ => {}
            }
        }
    }

    // The executable's direct DT_NEEDED list has no fixed cap.  Keep the
    // common short list on the stack; only a large list needs a mapping.
    let mut needed_offsets_inline = [0u64; 16];
    let mut needed_names_inline = [NeededName {
        ptr: core::ptr::null(),
        len: 0,
    }; 16];
    let needed_heap = needed_count > needed_offsets_inline.len();
    let (needed_offsets, needed_names) = if !needed_heap {
        (
            needed_offsets_inline.as_mut_ptr(),
            needed_names_inline.as_mut_ptr(),
        )
    } else {
        (
            map_zeroed(needed_count * core::mem::size_of::<u64>()) as *mut u64,
            map_zeroed(needed_count * core::mem::size_of::<NeededName>()) as *mut NeededName,
        )
    };
    if needed_count != 0 && (needed_offsets.is_null() || needed_names.is_null()) {
        die(95, b"needed_mmap", needed_count);
    }
    if dyn_vaddr != 0 && needed_count != 0 {
        let dyn_start = (exec_base + dyn_vaddr) as usize;
        let mut dyns = DynRange::new(dyn_start, dyn_memsz as usize);
        let mut i = 0usize;
        while i < needed_count {
            let d_val = match dyns.next() {
                Some((DT_NEEDED, v)) => v,
                Some(_) => continue,
                None => break,
            };
            *needed_offsets.add(i) = d_val;
            i += 1;
        }
        for i in 0..needed_count {
            let name_ptr = (exec_base + dt_strtab + *needed_offsets.add(i)) as *const u8;
            let name_len = str_len(name_ptr);
            *needed_names.add(i) = NeededName {
                ptr: name_ptr,
                len: name_len,
            };
        }
    }

    if dt_runpath_present {
        RUNPATH = (exec_base + dt_strtab + dt_runpath_off) as *const u8;
        RUNPATH_LEN = str_len(RUNPATH);
    } else if dt_rpath_present {
        RUNPATH = (exec_base + dt_strtab + dt_rpath_off) as *const u8;
        RUNPATH_LEN = str_len(RUNPATH);
    }

    // Register executable as (**LOADED.add(0))
    let mut exec_map_start = u64::MAX;
    let mut exec_map_end = 0u64;
    let mut exec_relro_start = 0u64;
    let mut exec_relro_size = 0u64;
    let mut exec_text_vstart = u64::MAX;
    let mut exec_text_vend = 0u64;
    for i in 0..phnum {
        let ph = phdr.add(i * phent);
        let p_type = phdr_type(ph);
        if p_type == PT_GNU_RELRO {
            exec_relro_start = phdr_u64(ph, PH_VADDR);
            exec_relro_size = phdr_u64(ph, PH_MEMSZ);
            continue;
        }
        if p_type != PT_LOAD {
            continue;
        }
        let p_vaddr = phdr_u64(ph, PH_VADDR);
        let p_memsz = phdr_u64(ph, PH_MEMSZ);
        let p_flags = phdr_u32(ph, PH_FLAGS);
        if p_vaddr < exec_map_start {
            exec_map_start = p_vaddr;
        }
        let end = match p_vaddr.checked_add(p_memsz) {
            Some(v) => v,
            None => continue,
        };
        if end > exec_map_end {
            exec_map_end = end;
        }
        if p_flags & PF_X != 0 {
            if p_vaddr < exec_text_vstart {
                exec_text_vstart = p_vaddr;
            }
            if end > exec_text_vend {
                exec_text_vend = end;
            }
        }
    }
    if exec_map_start == u64::MAX {
        exec_map_start = 0;
    }
    let mut exec_sym_count: usize = 0;
    let exec_image_end = (exec_base + exec_map_end) as usize;
    if dt_gnu_hash != 0 {
        exec_sym_count =
            sym_count_from_gnu_hash((exec_base + dt_gnu_hash) as usize, exec_image_end);
    } else if dt_hash != 0 {
        exec_sym_count = sym_count_from_hash((exec_base + dt_hash) as usize, exec_image_end);
    } else if dt_strtab > dt_symtab && dt_strtab - dt_symtab >= SYMTAB_ENT_SIZE as u64 {
        exec_sym_count = ((dt_strtab - dt_symtab) / SYMTAB_ENT_SIZE as u64) as usize;
    }
    {
        let value = LoadedObject {
            base: exec_base,
            symtab: (exec_base + dt_symtab) as *const u8,
            sym_count: exec_sym_count,
            strtab: (exec_base + dt_strtab) as *const u8,
            strsz: dt_strsz as usize,
            gnu_hash: if dt_gnu_hash != 0 {
                (exec_base + dt_gnu_hash) as usize
            } else {
                0
            },
            hash: if dt_hash != 0 {
                (exec_base + dt_hash) as usize
            } else {
                0
            },
            versym: if dt_versym != 0 {
                (exec_base + dt_versym) as usize
            } else {
                0
            },
            is_self: false,
            dyn_addr: (exec_base + dyn_vaddr) as usize,
            dyn_memsz: dyn_memsz as usize,
            tls_image: exec_tls_image,
            tls_filesz: exec_tls_filesz,
            tls_memsz: exec_tls_memsz,
            tls_align: exec_tls_align,
            init: exec_base + dt_init,
            init_array: exec_base + dt_init_array,
            init_array_sz: dt_init_array_sz,
            init_present: dt_init_present,
            init_array_present: dt_init_array_present,
            text_start: if exec_text_vend > exec_text_vstart {
                exec_base + exec_text_vstart
            } else {
                0
            },
            text_end: exec_base + exec_text_vend,
            global: true,
            dev: 0,
            ino: 0,
            map_start: exec_base + exec_map_start,
            map_end: exec_base + exec_map_end,
            map_ranges: core::ptr::null_mut(),
            map_range_count: 0,
            relro_start: if exec_relro_size != 0 {
                exec_base + exec_relro_start
            } else {
                0
            },
            relro_size: exec_relro_size,
            needed_by: NO_IDX,
            dep_count: 0,
            dep_cap: 0,
            deps: core::ptr::null_mut(),
            deps_inline: [0; 4],
            rpath: RUNPATH,
            rpath_len: RUNPATH_LEN,
            nodelete: false,
            name: core::ptr::null_mut(),
            name_cap: 0,
            name_inline: [0; 64],
        };
        if push_object(value).is_none() {
            die(99, b"loaded_mmap", 0);
        }
    }

    // The interpreter is also libc in this build.  Register it before
    // dependencies so DT_NEEDED libc.so resolves to the existing mapping
    // instead of mapping the file a second time.
    register_self(ldso_base);
    if LOADED_COUNT > 0 {
        let idx = LOADED_COUNT - 1;
        set_loaded_name(idx, b"libc.so\0".as_ptr(), 7);
        (**LOADED.add(idx)).global = true;
    }

    // 5. Load the executable's DT_NEEDED entries, then every loaded
    // object's dependencies, breadth-first. DSO dependencies are not
    // optional: real programs (curl, git, python, ...) rely on them.
    for i in 0..needed_count {
        let name = *needed_names.add(i);
        let dep = match load_needed_dso(name.ptr, name.len, ld_path, true, 0) {
            Some(d) => d,
            None => die(89, b"needed_fd", LOADED_COUNT),
        };
        add_dependency(0, dep);
    }
    if needed_heap && !needed_offsets.is_null() {
        sys_munmap(
            needed_offsets as *mut u8,
            needed_count * core::mem::size_of::<u64>(),
        );
    }
    if needed_heap && !needed_names.is_null() {
        sys_munmap(
            needed_names as *mut u8,
            needed_count * core::mem::size_of::<NeededName>(),
        );
    }
    let mut scan = 1usize;
    while scan < LOADED_COUNT {
        if !load_object_needed(scan, ld_path, true) {
            die(89, b"needed_fd", LOADED_COUNT);
        }
        scan += 1;
    }

    compute_tls_layout();
    STATIC_TLS_COUNT = LOADED_COUNT;

    process_all_relocations();
    apply_all_relro();
    // libc.so exports a link-time `__tls_get_addr` for static C++ runtimes.
    // Point it at the loader's multi-module resolver before constructors or
    // main can call it (including via dlsym).
    crate::__keel_set_thread_tls_hooks(
        ldso_create_thread_tls as *const () as usize,
        ldso_init_thread_tls_at as *const () as usize,
        ldso_tls_block_size as *const () as usize,
        ldso_tls_base_offset as *const () as usize,
    );
    let set_tls_get_addr = resolve_symbol(b"__keel_set_tls_get_addr\0".as_ptr());
    if set_tls_get_addr != 0 {
        let setter: unsafe extern "C" fn(usize) = core::mem::transmute(set_tls_get_addr);
        setter(__ldso_tls_get_addr as *const () as usize);
    }
    register_dlopen_callbacks();

    // Always allocate a TCB so that %fs-relative accesses (e.g. stack canary
    // at %fs:0x28) work even when there is no TLS data in the binary.  The
    // common initial block fits in BSS, avoiding one mmap per exec.
    {
        let alloc_size = TLS_TOTAL_SIZE + TCB_SIZE;
        // ppc64le's TP sits 0x7000 bytes above the variable area, and growing
        // the block during dlopen copies through the thread pointer; keep the
        // old mmap path there until that layout is audited.
        let use_boot_tls = alloc_size <= BOOT_TLS_SIZE && !cfg!(target_arch = "powerpc64");
        let tls_block = if use_boot_tls {
            core::ptr::addr_of_mut!(BOOT_TLS.0) as *mut u8
        } else {
            let p = sys_mmap(
                core::ptr::null_mut(),
                alloc_size,
                PROT_READ | PROT_WRITE,
                MAP_PRIVATE | MAP_ANONYMOUS,
                -1,
                0,
            );
            if p as usize == MAP_FAILED {
                die(93, b"tls_mmap", alloc_size);
            }
            p
        };
        let _tcb = init_tls_block(tls_block);
        write_tp(_tcb as usize);
    }

    // Set libc.so's __auxv so constructors (e.g. compiler_builtins CPU feature
    // detection) can call getauxval before __libc_start_main runs.
    let auxv = info.auxv as *const usize;
    let auxv_sym = resolve_symbol(b"__auxv\0".as_ptr());
    if auxv_sym != 0 {
        core::ptr::write(auxv_sym as *mut *const usize, auxv);
    }

    // The coverage runtime reads LLVM_PROFILE_FILE from its constructor, but
    // __libc_start_main() has not initialized __environ yet.  Derive envp
    // from the kernel stack so getenv() works in constructors.
    if cfg!(feature = "coverage") {
        let argc = *(sp as *const usize);
        crate::__environ = (sp + (argc + 2) * 8) as *mut *mut crate::c_char;
    }

    run_constructors();

    // The kernel already gave the executable a valid initial stack with
    // argc/argv/envp/auxv.  Rebuilding it on a fresh 8 MiB mapping doubled
    // startup mappings; jump on the original stack like musl.
    jump_to_entry(e_entry, sp)
}
