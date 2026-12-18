/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <threads.h>
#include <time.h>

#ifdef thrd_equal
#undef thrd_equal
#endif

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int thread_return(void *arg)
{
    return (int)(long)arg;
}

static int thread_exit_fn(void *arg)
{
    thrd_exit(23 + (int)(long)arg);
    return 0;
}

static volatile int detached_done;

static int detach_fn(void *arg)
{
    (void)arg;
    detached_done = 1;
    return 0;
}

static mtx_t timed_mtx;
static int timedlock_result;

static int timedlock_thread(void *arg)
{
    (void)arg;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_nsec += 40 * 1000 * 1000;
    if (ts.tv_nsec >= 1000 * 1000 * 1000) {
        ts.tv_sec++;
        ts.tv_nsec -= 1000 * 1000 * 1000;
    }
    timedlock_result = mtx_timedlock(&timed_mtx, &ts);
    return 0;
}

struct wait_arg {
    cnd_t *cond;
    mtx_t *mtx;
    int *ready;
    int timed;
    int result;
};

static int cond_waiter(void *arg)
{
    struct wait_arg *w = arg;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    ts.tv_sec += 2;
    mtx_lock(w->mtx);
    while (!*w->ready) {
        w->result = w->timed ? cnd_timedwait(w->cond, w->mtx, &ts)
                             : cnd_wait(w->cond, w->mtx);
        if (w->result != thrd_success)
            break;
    }
    mtx_unlock(w->mtx);
    return 0;
}

static int tss_dtor_calls;
static tss_t tss_key;

static void tss_dtor(void *p)
{
    if (p == (void *)(long)0x1234)
        tss_dtor_calls++;
}

static int tss_thread(void *arg)
{
    (void)arg;
    if (tss_get(tss_key) != NULL)
        return 1;
    if (tss_set(tss_key, (void *)(long)0x1234) != thrd_success)
        return 2;
    if (tss_get(tss_key) != (void *)(long)0x1234)
        return 3;
    return 0;
}

static once_flag once = ONCE_FLAG_INIT;
static int once_calls;

static void once_init(void)
{
    once_calls++;
}

int main(void)
{
    thrd_t t;
    int res = -1;

    struct timespec now;
    CHECK(timespec_get(&now, TIME_UTC) == TIME_UTC, "timespec_get");
    CHECK(now.tv_sec > 0, "timespec_get value");

    thrd_t me = thrd_current();
    CHECK(thrd_equal(me, me) != 0, "thrd_equal self");
    CHECK(thrd_sleep(&(struct timespec){0, 1000000}, NULL) == 0, "thrd_sleep");
    CHECK(thrd_sleep(&(struct timespec){0, -1}, NULL) == -2, "thrd_sleep invalid");
    thrd_yield();

    CHECK(thrd_create(&t, thread_return, (void *)(long)77) == thrd_success,
          "thrd_create");
    CHECK(thrd_join(t, &res) == thrd_success, "thrd_join");
    CHECK(res == 77, "thrd_join result");
    CHECK(thrd_equal(t, me) == 0, "thrd_equal different");

    CHECK(thrd_create(&t, thread_exit_fn, (void *)(long)2) == thrd_success,
          "thrd_create exit");
    res = -1;
    CHECK(thrd_join(t, &res) == thrd_success && res == 25, "thrd_exit result");

    detached_done = 0;
    CHECK(thrd_create(&t, detach_fn, NULL) == thrd_success, "create detached");
    CHECK(thrd_detach(t) == thrd_success, "thrd_detach");
    for (int i = 0; i < 2000 && !detached_done; i++)
        thrd_sleep(&(struct timespec){0, 1000000}, NULL);
    CHECK(detached_done != 0, "detached thread ran");

    mtx_t m;
    CHECK(mtx_init(&m, mtx_plain) == thrd_success, "mtx_init plain");
    CHECK(mtx_lock(&m) == thrd_success, "mtx_lock");
    CHECK(mtx_trylock(&m) == thrd_busy, "mtx_trylock busy");
    CHECK(mtx_unlock(&m) == thrd_success, "mtx_unlock");
    CHECK(mtx_trylock(&m) == thrd_success, "mtx_trylock success");
    CHECK(mtx_unlock(&m) == thrd_success, "mtx_unlock second");
    mtx_destroy(&m);

    mtx_t recursive;
    CHECK(mtx_init(&recursive, mtx_recursive) == thrd_success, "mtx_init recursive");
    CHECK(mtx_lock(&recursive) == thrd_success, "mtx_lock recursive 1");
    CHECK(mtx_lock(&recursive) == thrd_success, "mtx_lock recursive 2");
    CHECK(mtx_trylock(&recursive) == thrd_success, "mtx_trylock recursive");
    CHECK(mtx_unlock(&recursive) == thrd_success, "mtx_unlock recursive 1");
    CHECK(mtx_unlock(&recursive) == thrd_success, "mtx_unlock recursive 2");
    CHECK(mtx_unlock(&recursive) == thrd_success, "mtx_unlock recursive 3");
    mtx_destroy(&recursive);

    CHECK(mtx_init(&timed_mtx, mtx_timed) == thrd_success, "mtx_init timed");
    CHECK(mtx_lock(&timed_mtx) == thrd_success, "mtx_lock timed");
    timedlock_result = -1;
    CHECK(thrd_create(&t, timedlock_thread, NULL) == thrd_success,
          "create timedlock thread");
    CHECK(thrd_join(t, NULL) == thrd_success, "join timedlock thread");
    CHECK(timedlock_result == thrd_timedout, "mtx_timedlock timeout");
    CHECK(mtx_unlock(&timed_mtx) == thrd_success, "mtx_unlock timed");
    struct timespec future;
    clock_gettime(CLOCK_REALTIME, &future);
    future.tv_sec += 1;
    CHECK(mtx_timedlock(&timed_mtx, &future) == thrd_success, "mtx_timedlock success");
    CHECK(mtx_unlock(&timed_mtx) == thrd_success, "mtx_unlock timed 2");
    timed_mtx = (mtx_t){0};
    mtx_destroy(&timed_mtx);

    cnd_t cv;
    mtx_t cm;
    CHECK(cnd_init(&cv) == thrd_success, "cnd_init");
    CHECK(mtx_init(&cm, mtx_plain) == thrd_success, "cond mtx_init");

    int ready = 0;
    struct wait_arg w = {&cv, &cm, &ready, 0, -1};
    CHECK(thrd_create(&t, cond_waiter, &w) == thrd_success, "create waiter");
    thrd_sleep(&(struct timespec){0, 20 * 1000 * 1000}, NULL);
    CHECK(mtx_lock(&cm) == thrd_success, "lock for signal");
    ready = 1;
    CHECK(cnd_signal(&cv) == thrd_success, "cnd_signal");
    CHECK(mtx_unlock(&cm) == thrd_success, "unlock after signal");
    CHECK(thrd_join(t, NULL) == thrd_success, "join waiter");
    CHECK(w.result == thrd_success, "cnd_wait result");

    ready = 0;
    struct wait_arg w1 = {&cv, &cm, &ready, 1, -1};
    struct wait_arg w2 = {&cv, &cm, &ready, 0, -1};
    thrd_t t1, t2;
    CHECK(thrd_create(&t1, cond_waiter, &w1) == thrd_success, "create waiter 1");
    CHECK(thrd_create(&t2, cond_waiter, &w2) == thrd_success, "create waiter 2");
    thrd_sleep(&(struct timespec){0, 20 * 1000 * 1000}, NULL);
    CHECK(mtx_lock(&cm) == thrd_success, "lock for broadcast");
    ready = 1;
    CHECK(cnd_broadcast(&cv) == thrd_success, "cnd_broadcast");
    CHECK(mtx_unlock(&cm) == thrd_success, "unlock after broadcast");
    CHECK(thrd_join(t1, NULL) == thrd_success && thrd_join(t2, NULL) == thrd_success,
          "join broadcast waiters");
    CHECK(w1.result == thrd_success && w2.result == thrd_success,
          "broadcast waiter results");

    CHECK(mtx_lock(&cm) == thrd_success, "lock for timedwait");
    clock_gettime(CLOCK_REALTIME, &future);
    future.tv_sec = 0;
    future.tv_nsec = 0;
    clock_gettime(CLOCK_REALTIME, &future);
    future.tv_nsec += 30 * 1000 * 1000;
    if (future.tv_nsec >= 1000 * 1000 * 1000) {
        future.tv_sec++;
        future.tv_nsec -= 1000 * 1000 * 1000;
    }
    CHECK(cnd_timedwait(&cv, &cm, &future) == thrd_timedout, "cnd_timedwait timeout");
    CHECK(mtx_unlock(&cm) == thrd_success, "unlock timedwait");
    cnd_destroy(&cv);
    mtx_destroy(&cm);

    CHECK(tss_create(&tss_key, tss_dtor) == thrd_success, "tss_create");
    CHECK(tss_get(tss_key) == NULL, "tss_get initial");
    CHECK(thrd_create(&t, tss_thread, NULL) == thrd_success, "create tss thread");
    res = -1;
    CHECK(thrd_join(t, &res) == thrd_success && res == 0, "tss thread");
    CHECK(tss_dtor_calls == 1, "tss destructor ran");
    CHECK(tss_set(tss_key, NULL) == thrd_success, "tss_set main");
    CHECK(tss_get(tss_key) == NULL, "tss_get main");
    tss_delete(tss_key);

    call_once(&once, once_init);
    call_once(&once, once_init);
    CHECK(once_calls == 1, "call_once");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("c11 threads ok");
    return 0;
}
