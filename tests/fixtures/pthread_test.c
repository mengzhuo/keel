/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/wait.h>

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

#define STDIO_EACH 2000
struct stdio_arg {
    FILE *f;
    int id;
};
static struct stdio_arg stdio_args[2];

static void *stdio_worker(void *arg) {
    struct stdio_arg *a = arg;
    for (int i = 0; i < STDIO_EACH; i++) {
        if (fprintf(a->f, "T%d:%d\n", a->id, i) < 0) return (void *)1;
    }
    return NULL;
}

static void *flush_worker(void *arg) {
    (void)arg;
    for (int i = 0; i < 1000; i++) {
        if (fflush(NULL) != 0) return (void *)1;
    }
    return NULL;
}

static volatile int lock_ready, lock_release;
static FILE *lock_file;

static void *lock_holder(void *arg) {
    (void)arg;
    flockfile(lock_file);
    lock_ready = 1;
    while (!lock_release) { }
    funlockfile(lock_file);
    return NULL;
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

    /* Concurrent stdio functions on one stream must serialize whole calls;
       each line below is one fprintf() and must stay intact. */
    FILE *sf = tmpfile();
    if (!sf) { puts("tmpfile failed"); return 5; }
    flockfile(sf);
    if (ftrylockfile(sf) != 0) { puts("stdio recursive lock failed"); return 12; }
    funlockfile(sf);
    funlockfile(sf);

    /* fork() while another thread holds the stream lock: the child must not
       inherit a lock owned by the vanished thread. */
    lock_file = sf;
    lock_ready = lock_release = 0;
    pthread_t lh;
    if (pthread_create(&lh, NULL, lock_holder, NULL) != 0) return 14;
    while (!lock_ready) { }
    pid_t pid = fork();
    if (pid == 0) {
        if (ftrylockfile(sf) != 0) _exit(1);
        funlockfile(sf);
        _exit(0);
    }
    int status = 0;
    if (pid < 0 || waitpid(pid, &status, 0) != pid || !WIFEXITED(status) ||
        WEXITSTATUS(status) != 0) {
        puts("stdio lock after fork failed");
        return 15;
    }
    lock_release = 1;
    pthread_join(lh, NULL);

    stdio_args[0].f = sf; stdio_args[0].id = 0;
    stdio_args[1].f = sf; stdio_args[1].id = 1;
    void *sret1 = NULL, *sret2 = NULL, *fret = NULL;
    if (pthread_create(&r1, NULL, stdio_worker, &stdio_args[0]) != 0) return 6;
    if (pthread_create(&r2, NULL, stdio_worker, &stdio_args[1]) != 0) return 7;
    pthread_t fl;
    if (pthread_create(&fl, NULL, flush_worker, NULL) != 0) return 13;
    pthread_join(r1, &sret1);
    pthread_join(r2, &sret2);
    pthread_join(fl, &fret);
    if (sret1 || sret2 || fret) { puts("stdio write failed"); return 8; }
    if (fflush(sf) != 0) { puts("stdio flush failed"); return 9; }
    rewind(sf);
    char line[64];
    int lines = 0;
    while (fgets(line, sizeof line, sf)) {
        if (line[0] != 'T' || (line[1] != '0' && line[1] != '1') || line[2] != ':') {
            puts("stdio interleaved");
            return 10;
        }
        lines++;
    }
    fclose(sf);
    if (lines != 2 * STDIO_EACH) {
        printf("stdio lines=%d\n", lines);
        return 11;
    }

    if (counter == 20000) {
        printf("pthread ok\n");
        return 0;
    }
    printf("counter=%d\n", counter);
    return 1;
}
