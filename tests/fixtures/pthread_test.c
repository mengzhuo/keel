/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

static int counter = 0;
static pthread_mutex_t mutex;
static int self_join_result;

static void *self_joiner(void *arg) {
    (void)arg;
    self_join_result = pthread_join(pthread_self(), NULL);
    return NULL;
}

static void *worker(void *arg) {
    (void)arg;
    for (int i = 0; i < 10000; i++) {
        pthread_mutex_lock(&mutex);
        counter++;
        pthread_mutex_unlock(&mutex);
    }
    return NULL;
}

#define RAND_EACH 20000
static long rand_out[2][RAND_EACH];
static long rand_expected[2 * RAND_EACH];
static long rand_merged[2 * RAND_EACH];

static void *random_worker(void *arg) {
    long *out = arg;
    for (int i = 0; i < RAND_EACH; i++) out[i] = random();
    return NULL;
}

static int cmp_long(const void *a, const void *b) {
    long x = *(const long *)a, y = *(const long *)b;
    return (x > y) - (x < y);
}

int main(void) {
    pthread_t t1, t2;

    pthread_mutex_init(&mutex, NULL);
    pthread_create(&t1, NULL, worker, NULL);
    pthread_create(&t2, NULL, worker, NULL);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    /* A thread joining itself must fail with EDEADLK, not hang. */
    pthread_t t3;
    if (pthread_create(&t3, NULL, self_joiner, NULL) != 0) return 1;
    pthread_join(t3, NULL);
    if (self_join_result != EDEADLK) return 1;

    /* random() shares process-global state and must serialize it: the
       merged output of two threads is exactly the first 2*RAND_EACH values
       of one seeded sequence, in some interleaving. */
    srandom(12345);
    for (int i = 0; i < 2 * RAND_EACH; i++) rand_expected[i] = random();
    srandom(12345);
    pthread_t r1, r2;
    if (pthread_create(&r1, NULL, random_worker, rand_out[0]) != 0) return 2;
    if (pthread_create(&r2, NULL, random_worker, rand_out[1]) != 0) return 3;
    pthread_join(r1, NULL);
    pthread_join(r2, NULL);
    memcpy(rand_merged, rand_out[0], sizeof rand_out[0]);
    memcpy(rand_merged + RAND_EACH, rand_out[1], sizeof rand_out[1]);
    qsort(rand_expected, 2 * RAND_EACH, sizeof(long), cmp_long);
    qsort(rand_merged, 2 * RAND_EACH, sizeof(long), cmp_long);
    if (memcmp(rand_expected, rand_merged, sizeof rand_merged) != 0) {
        puts("random race");
        return 4;
    }

    if (counter == 20000) {
        printf("pthread ok\n");
        return 0;
    }
    printf("counter=%d\n", counter);
    return 1;
}
