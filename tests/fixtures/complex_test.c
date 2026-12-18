/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <complex.h>
#include <math.h>
#include <stdio.h>

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int near(double a, double b, double eps)
{
    if (isnan(a) || isnan(b))
        return 0;
    double d = a - b;
    if (d < 0)
        d = -d;
    return d <= eps;
}

static int nearf(float a, float b, float eps)
{
    if (isnan(a) || isnan(b))
        return 0;
    float d = a - b;
    if (d < 0)
        d = -d;
    return d <= eps;
}

static int znear(double complex z, double re, double im)
{
    return near((creal)(z), re, 1e-12) && near((cimag)(z), im, 1e-12);
}

static int znearf(float complex z, float re, float im)
{
    return nearf((crealf)(z), re, 2e-5f) && nearf((cimagf)(z), im, 2e-5f);
}

static double complex cmul(double complex a, double complex b)
{
    double ar = (creal)(a), ai = (cimag)(a);
    double br = (creal)(b), bi = (cimag)(b);
    return (ar * br - ai * bi) + (ar * bi + ai * br) * I;
}

static double complex cdiv(double complex a, double complex b)
{
    double ar = (creal)(a), ai = (cimag)(a);
    double br = (creal)(b), bi = (cimag)(b);
    double d = br * br + bi * bi;
    return ((ar * br + ai * bi) / d) + ((ai * br - ar * bi) / d) * I;
}

int main(void)
{
    const double PI = 3.14159265358979323846264338327950288;
    double complex z = 0.7 + 0.4 * I;
    float complex zf = 0.7f + 0.4f * I;

    CHECK(near((cabs)(z), sqrt(0.7 * 0.7 + 0.4 * 0.4), 1e-12), "cabs");
    CHECK(nearf((cabsf)(zf), sqrtf(0.7f * 0.7f + 0.4f * 0.4f), 2e-5f), "cabsf");
    CHECK(near((carg)(z), atan2(0.4, 0.7), 1e-12), "carg");
    CHECK(nearf((cargf)(zf), atan2f(0.4f, 0.7f), 2e-5f), "cargf");
    CHECK(near((creal)(z), 0.7, 1e-12), "creal function");
    CHECK(nearf((crealf)(zf), 0.7f, 1e-6f), "crealf function");
    CHECK(near((cimag)(z), 0.4, 1e-12), "cimag function");
    CHECK(nearf((cimagf)(zf), 0.4f, 1e-6f), "cimagf function");

    CHECK(znear((conj)(z), 0.7, -0.4), "conj");
    CHECK(znearf((conjf)(zf), 0.7f, -0.4f), "conjf");
    CHECK(znear((cproj)(z), 0.7, 0.4), "cproj finite");
    CHECK(znearf((cprojf)(zf), 0.7f, 0.4f), "cprojf finite");
    double complex pinf = (cproj)(INFINITY + 1.0 * I);
    CHECK(isinf((creal)(pinf)) && (cimag)(pinf) == 0.0 && !signbit((cimag)(pinf)),
          "cproj +inf");
    float complex pinff = (cprojf)(1.0f - INFINITY * I);
    CHECK(isinf((crealf)(pinff)) && (cimagf)(pinff) == 0.0 &&
          signbit((cimagf)(pinff)), "cprojf -inf");

    CHECK(znear((cexp)(0.0 + PI * I), -1.0, 0.0), "cexp");
    CHECK(znearf((cexpf)(0.0f + (float)PI * I), -1.0f, 0.0f), "cexpf");
    CHECK(znear((clog)(2.0 + 0.0 * I), log(2.0), 0.0), "clog");
    CHECK(znearf((clogf)(2.0f + 0.0f * I), logf(2.0f), 0.0f), "clogf");
    CHECK(znear((csqrt)(-4.0 + 0.0 * I), 0.0, 2.0), "csqrt");
    CHECK(znearf((csqrtf)(-4.0f + 0.0f * I), 0.0f, 2.0f), "csqrtf");
    CHECK(znear((cpow)(2.0 + 0.0 * I, 3.0 + 0.0 * I), 8.0, 0.0), "cpow");
    CHECK(znearf((cpowf)(2.0f + 0.0f * I, 3.0f + 0.0f * I), 8.0f, 0.0f), "cpowf");

    CHECK(znear((cexp)((clog)(z)), 0.7, 0.4), "cexp(clog)");
    CHECK(znearf((cexpf)((clogf)(zf)), 0.7f, 0.4f), "cexpf(clogf)");
    CHECK(znear((clog)((cexp)(0.5 + 0.3 * I)), 0.5, 0.3), "clog(cexp)");
    CHECK(znearf((clogf)((cexpf)(0.5f + 0.3f * I)), 0.5f, 0.3f), "clogf(cexpf)");

    double complex sq = (csqrt)(z);
    CHECK(znear(cmul(sq, sq), 0.7, 0.4), "csqrt square");
    float complex sqf = (csqrtf)(zf);
    float complex sqfsq = (crealf(sqf) * crealf(sqf) - cimagf(sqf) * cimagf(sqf)) +
                          (2.0f * crealf(sqf) * cimagf(sqf)) * I;
    CHECK(znearf(sqfsq, 0.7f, 0.4f), "csqrtf square");

    CHECK(znear((cpow)(z, 1.0 + 0.0 * I), 0.7, 0.4), "cpow identity");
    CHECK(znearf((cpowf)(zf, 1.0f + 0.0f * I), 0.7f, 0.4f), "cpowf identity");
    CHECK(znear((cpow)(z, 2.0 + 0.0 * I), 0.33, 0.56), "cpow square");
    CHECK(znearf((cpowf)(zf, 2.0f + 0.0f * I), 0.33f, 0.56f), "cpowf square");

    double complex cc = (ccos)(z), cs = (csin)(z);
    CHECK(znear(cmul(cc, cc) + cmul(cs, cs), 1.0, 0.0), "ccos^2+csin^2");
    CHECK(znear((ctan)(z), (creal)(cdiv(cs, cc)), (cimag)(cdiv(cs, cc))), "ctan");
    CHECK(znear((ccos)(z), cos(0.7) * cosh(0.4), -sin(0.7) * sinh(0.4)), "ccos");
    CHECK(znear((csin)(z), sin(0.7) * cosh(0.4), cos(0.7) * sinh(0.4)), "csin");
    float complex ccf = (ccosf)(zf), csf = (csinf)(zf);
    CHECK(nearf((crealf)(ccf), cosf(0.7f) * coshf(0.4f), 2e-5f) &&
          nearf((cimagf)(ccf), -sinf(0.7f) * sinhf(0.4f), 2e-5f), "ccosf");
    CHECK(nearf((crealf)(csf), sinf(0.7f) * coshf(0.4f), 2e-5f) &&
          nearf((cimagf)(csf), cosf(0.7f) * sinhf(0.4f), 2e-5f), "csinf");
    float complex ctf = (ctanf)(zf);
    float complex cdivf = (crealf(csf) * crealf(ccf) + cimagf(csf) * cimagf(ccf)) /
                              (crealf(ccf) * crealf(ccf) + cimagf(ccf) * cimagf(ccf)) +
                          ((cimagf(csf) * crealf(ccf) - crealf(csf) * cimagf(ccf)) /
                              (crealf(ccf) * crealf(ccf) + cimagf(ccf) * cimagf(ccf))) * I;
    CHECK(nearf((crealf)(ctf), crealf(cdivf), 2e-5f) &&
          nearf((cimagf)(ctf), cimagf(cdivf), 2e-5f), "ctanf");

    double complex ch = (ccosh)(z), sh = (csinh)(z);
    CHECK(znear(cmul(ch, ch) - cmul(sh, sh), 1.0, 0.0), "ccosh^2-csinh^2");
    CHECK(znear((ctanh)(z), (creal)(cdiv(sh, ch)), (cimag)(cdiv(sh, ch))), "ctanh");
    CHECK(znear((ccosh)(z), cosh(0.7) * cos(0.4), sinh(0.7) * sin(0.4)), "ccosh");
    CHECK(znear((csinh)(z), sinh(0.7) * cos(0.4), cosh(0.7) * sin(0.4)), "csinh");
    float complex chf = (ccoshf)(zf), shf = (csinhf)(zf);
    CHECK(nearf((crealf)(chf), coshf(0.7f) * cosf(0.4f), 2e-5f) &&
          nearf((cimagf)(chf), sinhf(0.7f) * sinf(0.4f), 2e-5f), "ccoshf");
    CHECK(nearf((crealf)(shf), sinhf(0.7f) * cosf(0.4f), 2e-5f) &&
          nearf((cimagf)(shf), coshf(0.7f) * sinf(0.4f), 2e-5f), "csinhf");
    float complex cthf = (ctanhf)(zf);
    float complex cdivh = (crealf(shf) * crealf(chf) + cimagf(shf) * cimagf(chf)) /
                              (crealf(chf) * crealf(chf) + cimagf(chf) * cimagf(chf)) +
                          ((cimagf(shf) * crealf(chf) - crealf(shf) * cimagf(chf)) /
                              (crealf(chf) * crealf(chf) + cimagf(chf) * cimagf(chf))) * I;
    CHECK(nearf((crealf)(cthf), crealf(cdivh), 2e-5f) &&
          nearf((cimagf)(cthf), cimagf(cdivh), 2e-5f), "ctanhf");

    CHECK(znear((csin)((casin)(z)), 0.7, 0.4), "csin(casin)");
    CHECK(znear((ccos)((cacos)(z)), 0.7, 0.4), "ccos(cacos)");
    CHECK(znear((ctan)((catan)(z)), 0.7, 0.4), "ctan(catan)");
    CHECK(znear((csinh)((casinh)(z)), 0.7, 0.4), "csinh(casinh)");
    CHECK(znear((ccosh)((cacosh)(z)), 0.7, 0.4), "ccosh(cacosh)");
    CHECK(znear((ctanh)((catanh)(z)), 0.7, 0.4), "ctanh(catanh)");
    CHECK(znear((casin)((csin)(z)), 0.7, 0.4), "casin(csin)");
    CHECK(znear((cacos)((ccos)(z)), 0.7, 0.4), "cacos(ccos)");
    CHECK(znear((catan)((ctan)(z)), 0.7, 0.4), "catan(ctan)");
    CHECK(znear((casinh)((csinh)(z)), 0.7, 0.4), "casinh(csinh)");
    CHECK(znear((cacosh)((ccosh)(z)), 0.7, 0.4), "cacosh(ccosh)");
    CHECK(znear((catanh)((ctanh)(z)), 0.7, 0.4), "catanh(ctanh)");

    CHECK(znearf((csinf)((casinf)(zf)), 0.7f, 0.4f), "csinf(casinf)");
    CHECK(znearf((ccosf)((cacosf)(zf)), 0.7f, 0.4f), "ccosf(cacosf)");
    CHECK(znearf((ctanf)((catanf)(zf)), 0.7f, 0.4f), "ctanf(catanf)");
    CHECK(znearf((csinhf)((casinhf)(zf)), 0.7f, 0.4f), "csinhf(casinhf)");
    CHECK(znearf((ccoshf)((cacoshf)(zf)), 0.7f, 0.4f), "ccoshf(cacoshf)");
    CHECK(znearf((ctanhf)((catanhf)(zf)), 0.7f, 0.4f), "ctanhf(catanhf)");
    CHECK(znearf((casinf)((csinf)(zf)), 0.7f, 0.4f), "casinf(csinf)");
    CHECK(znearf((cacosf)((ccosf)(zf)), 0.7f, 0.4f), "cacosf(ccosf)");
    CHECK(znearf((catanf)((ctanf)(zf)), 0.7f, 0.4f), "catanf(ctanf)");
    CHECK(znearf((casinhf)((csinhf)(zf)), 0.7f, 0.4f), "casinhf(csinhf)");
    CHECK(znearf((cacoshf)((ccoshf)(zf)), 0.7f, 0.4f), "cacoshf(ccoshf)");
    CHECK(znearf((catanhf)((ctanhf)(zf)), 0.7f, 0.4f), "catanhf(ctanhf)");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("complex ok");
    return 0;
}
