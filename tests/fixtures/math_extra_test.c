/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <dlfcn.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#undef isless
#undef islessf
#undef islessequal
#undef islessequalf
#undef islessgreater
#undef islessgreaterf
#undef isgreater
#undef isgreaterf
#undef isgreaterequal
#undef isgreaterequalf

extern int isless(double, double);
extern int islessf(float, float);
extern int islessequal(double, double);
extern int islessequalf(float, float);
extern int islessgreater(double, double);
extern int islessgreaterf(float, float);
extern int isgreater(double, double);
extern int isgreaterf(float, float);
extern int isgreaterequal(double, double);
extern int isgreaterequalf(float, float);

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int near(double a, double b, double eps)
{
    double d = a - b;
    if (d < 0)
        d = -d;
    return d <= eps;
}

int main(void)
{
    CHECK(finite(1.0) == 1 && finite(INFINITY) == 0 && finite(NAN) == 0,
          "finite");
    CHECK(finitef(1.0f) == 1 && finitef(INFINITY) == 0 && finitef(NAN) == 0,
          "finitef");
    CHECK(isnan(nan("tag")) && isnan(nanf("tag")), "nan/nanf");
    CHECK(isnan(nanl("tag")), "nanl");

    CHECK(near(pow10(2.0), 100.0, 1e-12), "pow10");
    CHECK(near(pow10f(2.0f), 100.0f, 1e-5f), "pow10f");
    CHECK(near((double)pow10l(2.0L), 100.0, 1e-12), "pow10l");

    CHECK(isless(1.0, 2.0) == 1 && isless(2.0, 1.0) == 0 &&
          isless(NAN, 1.0) == 0, "isless");
    CHECK(islessf(1.0f, 2.0f) == 1 && islessf(NAN, 1.0f) == 0, "islessf");
    CHECK(islessequal(1.0, 1.0) == 1 && islessequal(2.0, 1.0) == 0 &&
          islessequal(NAN, 1.0) == 0, "islessequal");
    CHECK(islessequalf(1.0f, 1.0f) == 1 && islessequalf(2.0f, 1.0f) == 0,
          "islessequalf");
    CHECK(islessgreater(1.0, 2.0) == 1 && islessgreater(2.0, 2.0) == 0 &&
          islessgreater(NAN, 2.0) == 0, "islessgreater");
    CHECK(islessgreaterf(1.0f, 2.0f) == 1 && islessgreaterf(2.0f, 2.0f) == 0,
          "islessgreaterf");
    CHECK(isgreater(2.0, 1.0) == 1 && isgreater(1.0, 2.0) == 0 &&
          isgreater(NAN, 1.0) == 0, "isgreater");
    CHECK(isgreaterf(2.0f, 1.0f) == 1 && isgreaterf(NAN, 1.0f) == 0,
          "isgreaterf");
    CHECK(isgreaterequal(1.0, 1.0) == 1 && isgreaterequal(1.0, 2.0) == 0 &&
          isgreaterequal(NAN, 1.0) == 0, "isgreaterequal");
    CHECK(isgreaterequalf(1.0f, 1.0f) == 1 && isgreaterequalf(1.0f, 2.0f) == 0,
          "isgreaterequalf");

    double nt = nexttoward(1.0, 2.0L);
    CHECK(nt == nextafter(1.0, 2.0) && nt > 1.0, "nexttoward");
    float ntf = nexttowardf(1.0f, 2.0L);
    CHECK(ntf == nextafterf(1.0f, 2.0f) && ntf > 1.0f, "nexttowardf");
    long double ntl = nexttowardl(1.0L, 2.0L);
    CHECK((double)ntl > 1.0 && (double)ntl < 1.01, "nexttowardl");

    int sgn = 0;
    double lr = (double)lgammal_r(3.0L, &sgn);
    CHECK(near(lr, log(2.0), 1e-12) && sgn == 1, "lgammal_r");
    sgn = 0;
    lr = (double)lgammal_r(-0.5L, &sgn);
    CHECK(near(lr, log(2.0 * sqrt(3.14159265358979323846)), 1e-10) &&
          sgn == -1, "lgammal_r negative");

    CHECK(fpclassify(1.0L) == FP_NORMAL && fpclassify(INFINITY) == FP_INFINITE &&
          fpclassify(NAN) == FP_NAN, "fpclassify header");
    CHECK(signbit(-1.0L) != 0 && signbit(1.0L) == 0, "signbit header");
    CHECK(isfinite(1.0L) && !isfinite(INFINITY), "isfinite header");

    /* Call the exported long-double ABI entry points through dlsym so the
       static-inline header helpers do not hide them. */
    void *h = dlopen(NULL, RTLD_NOW);
    CHECK(h != NULL, "dlopen self");
    if (h != NULL) {
        int (*fclass)(long double) = NULL;
        int (*sbit)(long double) = NULL;
        void *sym = dlsym(h, "__fpclassifyl");
        memcpy(&fclass, &sym, sizeof sym);
        sym = dlsym(h, "__signbitl");
        memcpy(&sbit, &sym, sizeof sym);
        CHECK(fclass != NULL && fclass(1.0L) == FP_NORMAL &&
              fclass(INFINITY) == FP_INFINITE &&
              fclass(NAN) == FP_NAN, "__fpclassifyl");
        CHECK(sbit != NULL && sbit(-2.0L) == 1 && sbit(2.0L) == 0,
              "__signbitl");
        int (*fclassf)(float) = NULL;
        int (*sbitf)(float) = NULL;
        sym = dlsym(h, "__fpclassifyf");
        memcpy(&fclassf, &sym, sizeof sym);
        sym = dlsym(h, "__signbitf");
        memcpy(&sbitf, &sym, sizeof sym);
        CHECK(fclassf != NULL && fclassf(1.0f) == FP_NORMAL &&
              fclassf(INFINITY) == FP_INFINITE && fclassf(NAN) == FP_NAN,
              "__fpclassifyf");
        CHECK(sbitf != NULL && sbitf(-2.0f) == 1 && sbitf(2.0f) == 0,
              "__signbitf");
        dlclose(h);
    }

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("math extra ok");
    return 0;
}
