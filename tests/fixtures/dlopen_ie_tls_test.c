/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <dlfcn.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    void *h = dlopen(argv[1], RTLD_NOW);
    if (h) {
        int (*get)(void) = (int (*)(void))dlsym(h, "ie_tls_get");
        printf("unexpected dlopen success: %d\n", get ? get() : -1);
        return 1;
    }
    const char *e = dlerror();
    if (!e || !strstr(e, "initial-exec")) {
        printf("wrong dlerror: %s\n", e ? e : "(null)");
        return 3;
    }
    puts("ie tls rejected");
    return 0;
}
