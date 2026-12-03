/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile int stop;

static void *waiter(void *arg) {
    (void)arg;
    while (!stop) usleep(1000);
    return NULL;
}

int main(int argc, char **argv) {
    if (argc < 2) return 2;
    pthread_t t;
    if (pthread_create(&t, NULL, waiter, NULL) != 0) return 4;
    usleep(10000);
    void *h = dlopen(argv[1], RTLD_NOW);
    stop = 1;
    pthread_join(t, NULL);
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
