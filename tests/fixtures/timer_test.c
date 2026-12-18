/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <errno.h>
#include <semaphore.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

static sem_t done;
static volatile int calls;
static volatile int last_value;

static void notify(union sigval v)
{
    calls++;
    last_value = v.sival_int;
    sem_post(&done);
}

int main(void)
{
    if (sem_init(&done, 0, 0) != 0) return 1;

    struct sigevent sev;
    memset(&sev, 0, sizeof sev);
    sev.sigev_notify = SIGEV_THREAD;
    sev.sigev_notify_function = notify;
    sev.sigev_value.sival_int = 1234;

    timer_t t;
    if (timer_create(CLOCK_REALTIME, &sev, &t) != 0) {
        perror("timer_create");
        return 2;
    }

    struct itimerspec its;
    memset(&its, 0, sizeof its);
    its.it_value.tv_nsec = 10 * 1000 * 1000;
    if (timer_settime(t, 0, &its, NULL) != 0) {
        perror("timer_settime");
        return 3;
    }

    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += 2;
    if (sem_timedwait(&done, &deadline) != 0) {
        printf("timeout errno=%d calls=%d\n", errno, calls);
        return 4;
    }
    if (calls < 1 || last_value != 1234) {
        printf("bad callback calls=%d value=%d\n", calls, last_value);
        return 5;
    }

    if (timer_delete(t) != 0) {
        perror("timer_delete");
        return 6;
    }

    /* A normal SIGEV_SIGNAL timer must still work through the pointer-sized
       timer_t ABI. */
    sigset_t set, old;
    sigemptyset(&set);
    sigaddset(&set, SIGUSR1);
    if (sigprocmask(SIG_BLOCK, &set, &old) != 0) return 7;
    struct sigevent sev2;
    memset(&sev2, 0, sizeof sev2);
    sev2.sigev_notify = SIGEV_SIGNAL;
    sev2.sigev_signo = SIGUSR1;
    timer_t t2;
    if (timer_create(CLOCK_REALTIME, &sev2, &t2) != 0) return 8;
    memset(&its, 0, sizeof its);
    its.it_value.tv_nsec = 10 * 1000 * 1000;
    if (timer_settime(t2, 0, &its, NULL) != 0) return 9;
    siginfo_t si;
    if (sigwaitinfo(&set, &si) != SIGUSR1 || si.si_code != SI_TIMER) return 10;
    if (timer_gettime(t2, &its) != 0) return 11;
    if (timer_getoverrun(t2) < 0) return 13;
    if (timer_delete(t2) != 0) return 12;
    sigprocmask(SIG_SETMASK, &old, NULL);
    puts("timer ok");
    return 0;
}
