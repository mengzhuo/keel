/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <math.h>
#include <stdio.h>
#include <string.h>

extern double scalb(double, double);
extern float scalbf(float, float);
extern void sincos(double, double *, double *);
extern void sincosf(float, float *, float *);
extern double drem(double, double);
extern float dremf(float, float);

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

int main(void)
{
    int q = 0, sign = 0;

    CHECK(fabsf(-2.5f) == 2.5f, "fabsf");
    CHECK(floorf(2.9f) == 2.0f && floorf(-2.1f) == -3.0f, "floorf");
    CHECK(ceilf(2.1f) == 3.0f && ceilf(-2.9f) == -2.0f, "ceilf");
    CHECK(scalbln(1.5, 2) == 6.0 && scalbln(1.5, 100000) > 0.0,
          "scalbln");
    CHECK(scalblnf(1.5f, 2) == 6.0f && scalblnf(1.5f, -100000) == 0.0f,
          "scalblnf");
    CHECK(nearf(log10f(100.0f), 2.0f, 1e-5f), "log10f");

    CHECK(fmax(1.0, 2.0) == 2.0 && fmax(NAN, 3.0) == 3.0, "fmax");
    CHECK(fmin(1.0, 2.0) == 1.0 && fmin(NAN, 3.0) == 3.0, "fmin");
    CHECK(fmaxf(1.0f, 2.0f) == 2.0f && fminf(1.0f, 2.0f) == 1.0f,
          "fmaxf/fminf");
    CHECK(fdim(5.0, 3.0) == 2.0 && fdim(3.0, 5.0) == 0.0, "fdim");
    CHECK(fdimf(5.0f, 3.0f) == 2.0f && fdimf(3.0f, 5.0f) == 0.0f,
          "fdimf");
    CHECK(fma(2.0, 3.0, 4.0) == 10.0 && fmaf(2.0f, 3.0f, 4.0f) == 10.0f,
          "fma/fmaf");

    CHECK(ilogb(8.0) == 3 && ilogb(0.5) == -1 && ilogb(0.0) == FP_ILOGB0,
          "ilogb");
    CHECK(ilogbf(8.0f) == 3 && ilogbf(0.5f) == -1, "ilogbf");
    CHECK(logb(8.0) == 3.0 && logb(0.5) == -1.0, "logb");
    CHECK(logbf(8.0f) == 3.0f && logbf(0.5f) == -1.0f, "logbf");

    CHECK(nearbyint(2.6) == 3.0 && nearbyint(-2.6) == -3.0,
          "nearbyint");
    CHECK(nearbyintf(2.6f) == 3.0f && nearbyintf(-2.6f) == -3.0f,
          "nearbyintf");

    CHECK(remainder(5.5, 2.0) == -0.5, "remainder");
    CHECK(remainderf(5.5f, 2.0f) == -0.5f, "remainderf");
    q = 0;
    CHECK(remquo(7.0, 4.0, &q) == -1.0 && q == 2, "remquo");
    q = 0;
    CHECK(remquof(7.0f, 4.0f, &q) == -1.0f && q == 2, "remquof");

    CHECK(exp2(10.0) == 1024.0 && exp2f(10.0f) == 1024.0f, "exp2");
    CHECK(near(expm1(1.0), 1.718281828459045, 1e-12) &&
          nearf(expm1f(1.0f), 1.7182817f, 1e-5f), "expm1");
    CHECK(near(log1p(1.0), 0.6931471805599453, 1e-12) &&
          nearf(log1pf(1.0f), 0.6931472f, 1e-5f), "log1p");

    CHECK(near(acosh(2.0), 1.3169578969248166, 1e-12) &&
          nearf(acoshf(2.0f), 1.3169579f, 1e-5f), "acosh");
    CHECK(near(asinh(1.0), 0.881373587019543, 1e-12) &&
          nearf(asinhf(1.0f), 0.8813736f, 1e-5f), "asinh");
    CHECK(near(atanh(0.5), 0.5493061443340549, 1e-12) &&
          nearf(atanhf(0.5f), 0.54930615f, 1e-5f), "atanh");
    CHECK(cbrt(27.0) == 3.0 && cbrtf(27.0f) == 3.0f, "cbrt");
    CHECK(near(erf(0.5), 0.5204998778130465, 1e-12) &&
          nearf(erff(0.5f), 0.5204999f, 1e-5f), "erf");
    CHECK(near(erfc(0.5), 0.4795001221869535, 1e-12) &&
          nearf(erfcf(0.5f), 0.4795001f, 1e-5f), "erfc");
    CHECK(near(tgamma(5.0), 24.0, 1e-10) &&
          nearf(tgammaf(5.0f), 24.0f, 1e-4f), "tgamma");
    CHECK(lround(2.5) == 3 && lround(-2.5) == -3 && llround(4.5) == 5,
          "lround");
    CHECK(lroundf(2.5f) == 3 && llroundf(-4.5f) == -5, "lroundf");

    CHECK(near(exp10(2.0), 100.0, 1e-12) &&
          nearf(exp10f(2.0f), 100.0f, 1e-4f), "exp10");

    CHECK(j0(0.0) == 1.0 && j0f(0.0f) == 1.0f, "j0");
    CHECK(j1(0.0) == 0.0 && j1f(0.0f) == 0.0f, "j1");
    CHECK(jn(0, 0.0) == 1.0 && jnf(0, 0.0f) == 1.0f, "jn");
    CHECK(near(y0(1.0), 0.08825696421567696, 1e-12) &&
          nearf(y0f(1.0f), 0.08825696f, 1e-5f), "y0");
    CHECK(near(y1(1.0), -0.7812128213002887, 1e-12) &&
          nearf(y1f(1.0f), -0.7812128f, 1e-5f), "y1");
    CHECK(near(yn(1, 1.0), -0.7812128213002887, 1e-12) &&
          nearf(ynf(1, 1.0f), -0.7812128f, 1e-5f), "yn");
    CHECK(drem(5.5, 2.0) == -0.5 && dremf(5.5f, 2.0f) == -0.5f, "drem");
    CHECK(near(lgammaf_r(3.0f, &sign), 0.6931471805599453, 1e-6) &&
          sign == 1, "lgammaf_r");
    CHECK(scalb(1.5, 2.0) == 6.0 && scalbf(1.5f, 2.0f) == 6.0f, "scalb");

    double s = 0.0, c = 0.0;
    sincos(0.5, &s, &c);
    CHECK(near(s, 0.479425538604203, 1e-12) &&
          near(c, 0.8775825618903728, 1e-12), "sincos");
    float sf = 0.0f, cf = 0.0f;
    sincosf(0.5f, &sf, &cf);
    CHECK(nearf(sf, 0.47942555f, 1e-5f) &&
          nearf(cf, 0.87758255f, 1e-5f), "sincosf");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("math coverage ok");
    return 0;
}
