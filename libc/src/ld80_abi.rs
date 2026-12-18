// Copyright (c) 2026 Meng Zhuo
// SPDX-License-Identifier: BSD-3-Clause

// x86_64 80-bit long-double ABI entry points.  Every stub reads the 80-bit
// argument(s) from the stack, narrows to f64, calls the f64 implementation
// already exported by libc.so, and widens the result back to x87 ST(0).
// Precision beyond f64 is intentionally lost; this is a compatibility layer.
//
// The functions are naked so their machine-level ABI is the C long-double
// ABI, while #[no_mangle] makes the cdylib export them.  The Rust signatures
// are deliberately argument-less; no Rust code calls these symbols.

#[cfg(target_arch = "x86_64")]
mod x86_ld80 {
    #[cfg(target_arch = "x86_64")]
    macro_rules! ld80_unary {
        ($name:ident, $target:ident) => {
            #[unsafe(naked)]
            #[no_mangle]
            pub unsafe extern "C" fn $name() -> ! {
                core::arch::naked_asm!(concat!(
                    "sub rsp, 8\n",
                    "fld tbyte ptr [rsp+16]\n",
                    "fstp qword ptr [rsp]\n",
                    "movsd xmm0, [rsp]\n",
                    "call ",
                    stringify!($target),
                    "\n",
                    "movsd [rsp], xmm0\n",
                    "fld qword ptr [rsp]\n",
                    "add rsp, 8\n",
                    "ret\n",
                ));
            }
        };
    }

    #[cfg(target_arch = "x86_64")]
    macro_rules! ld80_binary {
        ($name:ident, $target:ident) => {
            #[unsafe(naked)]
            #[no_mangle]
            pub unsafe extern "C" fn $name() -> ! {
                core::arch::naked_asm!(concat!(
                    "sub rsp, 24\n",
                    "fld tbyte ptr [rsp+32]\n",
                    "fstp qword ptr [rsp]\n",
                    "fld tbyte ptr [rsp+48]\n",
                    "fstp qword ptr [rsp+8]\n",
                    "movsd xmm0, [rsp]\n",
                    "movsd xmm1, [rsp+8]\n",
                    "call ",
                    stringify!($target),
                    "\n",
                    "movsd [rsp], xmm0\n",
                    "fld qword ptr [rsp]\n",
                    "add rsp, 24\n",
                    "ret\n",
                ));
            }
        };
    }

    #[cfg(target_arch = "x86_64")]
    macro_rules! ld80_int_arg {
        ($name:ident, $target:ident) => {
            #[unsafe(naked)]
            #[no_mangle]
            pub unsafe extern "C" fn $name() -> ! {
                core::arch::naked_asm!(concat!(
                    "sub rsp, 8\n",
                    "fld tbyte ptr [rsp+16]\n",
                    "fstp qword ptr [rsp]\n",
                    "movsd xmm0, [rsp]\n",
                    "call ",
                    stringify!($target),
                    "\n",
                    "movsd [rsp], xmm0\n",
                    "fld qword ptr [rsp]\n",
                    "add rsp, 8\n",
                    "ret\n",
                ));
            }
        };
    }

    #[cfg(target_arch = "x86_64")]
    macro_rules! ld80_int_ret {
        ($name:ident, $target:ident) => {
            #[unsafe(naked)]
            #[no_mangle]
            pub unsafe extern "C" fn $name() -> ! {
                core::arch::naked_asm!(concat!(
                    "sub rsp, 8\n",
                    "fld tbyte ptr [rsp+16]\n",
                    "fstp qword ptr [rsp]\n",
                    "movsd xmm0, [rsp]\n",
                    "call ",
                    stringify!($target),
                    "\n",
                    "add rsp, 8\n",
                    "ret\n",
                ));
            }
        };
    }

    #[cfg(target_arch = "x86_64")]
    ld80_unary!(sinl, sin);
    ld80_unary!(cosl, cos);
    ld80_unary!(tanl, tan);
    ld80_unary!(asinl, asin);
    ld80_unary!(acosl, acos);
    ld80_unary!(atanl, atan);
    ld80_unary!(ceill, ceil);
    ld80_unary!(coshl, cosh);
    ld80_unary!(expl, exp);
    ld80_unary!(fabsl, fabs);
    ld80_unary!(floorl, floor);
    ld80_unary!(logl, log);
    ld80_unary!(log2l, log2);
    ld80_unary!(log10l, log10);
    ld80_unary!(roundl, round);
    ld80_unary!(sinhl, sinh);
    ld80_unary!(sqrtl, sqrt);
    ld80_unary!(tanhl, tanh);
    ld80_unary!(truncl, trunc);
    ld80_unary!(acoshl, acosh);
    ld80_unary!(asinhl, asinh);
    ld80_unary!(atanhl, atanh);
    ld80_unary!(cbrtl, cbrt);
    ld80_unary!(erfl, erf);
    ld80_unary!(erfcl, erfc);
    ld80_unary!(exp2l, exp2);
    ld80_unary!(expm1l, expm1);
    ld80_unary!(lgammal, lgamma);
    ld80_unary!(log1pl, log1p);
    ld80_unary!(logbl, logb);
    ld80_unary!(nearbyintl, nearbyint);
    ld80_unary!(rintl, rint);
    ld80_unary!(tgammal, tgamma);
    ld80_unary!(exp10l, exp10);
    ld80_unary!(pow10l, pow10);

    ld80_binary!(hypotl, hypot);
    ld80_binary!(powl, pow);
    ld80_binary!(atan2l, atan2);
    ld80_binary!(copysignl, copysign);
    ld80_binary!(fmodl, fmod);
    ld80_binary!(fdiml, fdim);
    ld80_binary!(fmaxl, fmax);
    ld80_binary!(fminl, fmin);
    ld80_binary!(nextafterl, nextafter);
    ld80_binary!(nexttowardl, __keel_nexttoward_f64);
    ld80_binary!(remainderl, remainder);

    ld80_int_arg!(ldexpl, ldexp);
    ld80_int_arg!(scalbnl, scalbn);
    ld80_int_arg!(scalblnl, scalbln);

    ld80_int_ret!(ilogbl, ilogb);
    ld80_int_ret!(lroundl, lround);
    ld80_int_ret!(llroundl, llround);
    ld80_int_ret!(lrintl, lrint);
    ld80_int_ret!(llrintl, llrint);

    // double nexttoward(double, long double)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn nexttoward() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "fld tbyte ptr [rsp+16]",
            "fstp qword ptr [rsp]",
            "movsd xmm1, [rsp]",
            "call __keel_nexttoward_f64",
            "add rsp, 8",
            "ret",
        );
    }

    // float nexttowardf(float, long double)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn nexttowardf() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "fld tbyte ptr [rsp+16]",
            "fstp qword ptr [rsp]",
            "movsd xmm1, [rsp]",
            "call __keel_nexttowardf_f64",
            "add rsp, 8",
            "ret",
        );
    }

    // long double fmal(long double, long double, long double)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn fmal() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 40",
            "fld tbyte ptr [rsp+48]",
            "fstp qword ptr [rsp]",
            "fld tbyte ptr [rsp+64]",
            "fstp qword ptr [rsp+8]",
            "fld tbyte ptr [rsp+80]",
            "fstp qword ptr [rsp+16]",
            "movsd xmm0, [rsp]",
            "movsd xmm1, [rsp+8]",
            "movsd xmm2, [rsp+16]",
            "call fma",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 40",
            "ret",
        );
    }

    // long double frexpl(long double, int *)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn frexpl() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "fld tbyte ptr [rsp+16]",
            "fstp qword ptr [rsp]",
            "movsd xmm0, [rsp]",
            "call frexp",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }

    // long double modfl(long double, long double *)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn modfl() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 24",
            "mov [rsp+8], rdi",
            "fld tbyte ptr [rsp+32]",
            "fstp qword ptr [rsp]",
            "movsd xmm0, [rsp]",
            "call modf",
            "mov rdi, [rsp+8]",
            "fld qword ptr [rdi]",
            "fstp tbyte ptr [rdi]",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 24",
            "ret",
        );
    }

    // long double remquol(long double, long double, int *)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn remquol() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 24",
            "mov [rsp+16], rdi",
            "fld tbyte ptr [rsp+32]",
            "fstp qword ptr [rsp]",
            "fld tbyte ptr [rsp+48]",
            "fstp qword ptr [rsp+8]",
            "movsd xmm0, [rsp]",
            "movsd xmm1, [rsp+8]",
            "mov rdi, [rsp+16]",
            "call remquo",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 24",
            "ret",
        );
    }

    // void sincosl(long double, long double *, long double *)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn sincosl() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 40",
            "mov [rsp+8], rdi",
            "mov [rsp+16], rsi",
            "fld tbyte ptr [rsp+48]",
            "fstp qword ptr [rsp]",
            "movsd xmm0, [rsp]",
            "mov rdi, [rsp+8]",
            "mov rsi, [rsp+16]",
            "call sincos",
            "mov rdi, [rsp+8]",
            "mov rsi, [rsp+16]",
            "fld qword ptr [rdi]",
            "fstp tbyte ptr [rdi]",
            "fld qword ptr [rsi]",
            "fstp tbyte ptr [rsi]",
            "add rsp, 40",
            "ret",
        );
    }

    // long double nanl(const char *)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn nanl() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "call nan",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }

    // long double lgammal_r(long double, int *)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn lgammal_r() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "fld tbyte ptr [rsp+16]",
            "fstp qword ptr [rsp]",
            "movsd xmm0, [rsp]",
            "call lgamma_r",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }

    // int __fpclassifyl(long double)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn __fpclassifyl() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "fld tbyte ptr [rsp+16]",
            "fstp qword ptr [rsp]",
            "movsd xmm0, [rsp]",
            "call __fpclassify",
            "add rsp, 8",
            "ret",
        );
    }

    // int __signbitl(long double)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn __signbitl() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "fld tbyte ptr [rsp+16]",
            "fstp qword ptr [rsp]",
            "movsd xmm0, [rsp]",
            "call __signbit",
            "add rsp, 8",
            "ret",
        );
    }

    // long double strtold(const char *, char **)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn strtold() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "call strtod",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }

    // long double strtold_l(const char *, char **, locale_t)
    // Locale is ignored; musl's locale-dependent parsing is not implemented.
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn strtold_l() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "call strtod",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }

    // long double __strtold_l(const char *, char **, locale_t)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn __strtold_l() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "call strtod",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }

    // long double wcstold(const wchar_t *, wchar_t **)
    #[cfg(target_arch = "x86_64")]
    #[unsafe(naked)]
    #[no_mangle]
    pub unsafe extern "C" fn wcstold() -> ! {
        core::arch::naked_asm!(
            "sub rsp, 8",
            "call wcstod",
            "movsd [rsp], xmm0",
            "fld qword ptr [rsp]",
            "add rsp, 8",
            "ret",
        );
    }
}
