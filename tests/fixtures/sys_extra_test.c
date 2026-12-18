/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/resource.h>
#include <sys/signalfd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <sys/types.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifdef pthread_equal
#undef pthread_equal
#endif

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static void add_ms(struct timespec *ts, long ms)
{
    ts->tv_nsec += ms * 1000 * 1000;
    while (ts->tv_nsec >= 1000 * 1000 * 1000) {
        ts->tv_sec++;
        ts->tv_nsec -= 1000 * 1000 * 1000;
    }
}

int main(void)
{
    /* epoll */
    int ep = epoll_create1(EPOLL_CLOEXEC);
    CHECK(ep >= 0, "epoll_create1");
    if (ep >= 0) {
        int p[2];
        CHECK(pipe(p) == 0, "pipe for epoll");
        struct epoll_event ev;
        memset(&ev, 0, sizeof ev);
        ev.events = EPOLLIN;
        ev.data.fd = p[0];
        CHECK(epoll_ctl(ep, EPOLL_CTL_ADD, p[0], &ev) == 0, "epoll_ctl add");
        CHECK(write(p[1], "x", 1) == 1, "write pipe");
        struct epoll_event out;
        memset(&out, 0, sizeof out);
        CHECK(epoll_wait(ep, &out, 1, 1000) == 1 && out.data.fd == p[0],
              "epoll_wait ready");
        CHECK(epoll_ctl(ep, EPOLL_CTL_DEL, p[0], NULL) == 0, "epoll_ctl del");
        sigset_t empty;
        sigemptyset(&empty);
        CHECK(epoll_pwait(ep, &out, 1, 0, &empty) == 0, "epoll_pwait timeout");
        close(p[0]);
        close(p[1]);
        close(ep);
    }
    int ep_old = epoll_create(8);
    CHECK(ep_old >= 0, "epoll_create");
    if (ep_old >= 0)
        close(ep_old);

    /* eventfd */
    int evfd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    CHECK(evfd >= 0, "eventfd");
    if (evfd >= 0) {
        eventfd_t val = 0;
        errno = 0;
        CHECK(eventfd_read(evfd, &val) == -1 && errno == EAGAIN,
              "eventfd empty");
        CHECK(eventfd_write(evfd, 7) == 0, "eventfd_write");
        CHECK(eventfd_read(evfd, &val) == 0 && val == 7, "eventfd_read");
        close(evfd);
    }

    /* signalfd */
    sigset_t mask, oldmask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    CHECK(sigprocmask(SIG_BLOCK, &mask, &oldmask) == 0, "block SIGUSR1");
    int sfd = signalfd(-1, &mask, SFD_NONBLOCK | SFD_CLOEXEC);
    CHECK(sfd >= 0, "signalfd");
    if (sfd >= 0) {
        CHECK(raise(SIGUSR1) == 0, "raise SIGUSR1");
        struct signalfd_siginfo si;
        memset(&si, 0, sizeof si);
        CHECK(read(sfd, &si, sizeof si) == (ssize_t)sizeof si &&
              si.ssi_signo == SIGUSR1, "signalfd read");
        close(sfd);
    }
    sigprocmask(SIG_SETMASK, &oldmask, NULL);

    /* timerfd */
    int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
    CHECK(tfd >= 0, "timerfd_create");
    if (tfd >= 0) {
        struct itimerspec its, cur;
        memset(&its, 0, sizeof its);
        memset(&cur, 0, sizeof cur);
        its.it_value.tv_nsec = 20 * 1000 * 1000;
        CHECK(timerfd_settime(tfd, 0, &its, NULL) == 0, "timerfd_settime");
        CHECK(timerfd_gettime(tfd, &cur) == 0 &&
              (cur.it_value.tv_sec > 0 || cur.it_value.tv_nsec > 0),
              "timerfd_gettime");
        struct pollfd pfd = {tfd, POLLIN, 0};
        CHECK(poll(&pfd, 1, 1000) == 1 && (pfd.revents & POLLIN) != 0,
              "poll timerfd");
        uint64_t ticks = 0;
        CHECK(read(tfd, &ticks, sizeof ticks) == (ssize_t)sizeof ticks && ticks >= 1,
              "timerfd read");
        memset(&its, 0, sizeof its);
        CHECK(timerfd_settime(tfd, 0, &its, NULL) == 0, "timerfd disarm");
        close(tfd);
    }

    /* accept4 over an abstract Unix socket */
    int lfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    CHECK(lfd >= 0, "unix socket");
    if (lfd >= 0) {
        struct sockaddr_un sun;
        memset(&sun, 0, sizeof sun);
        sun.sun_family = AF_UNIX;
        sun.sun_path[0] = 0;
        const char *aname = "keel-accept4-socket";
        memcpy(sun.sun_path + 1, aname, strlen(aname));
        socklen_t slen = (socklen_t)(offsetof(struct sockaddr_un, sun_path) + 1 + strlen(aname));
        CHECK(bind(lfd, (struct sockaddr *)&sun, slen) == 0, "unix bind");
        CHECK(listen(lfd, 4) == 0, "unix listen");
        int cfd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        CHECK(cfd >= 0 && connect(cfd, (struct sockaddr *)&sun, slen) == 0,
              "unix connect");
        int afd = accept4(lfd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        CHECK(afd >= 0, "accept4");
        if (afd >= 0) {
            CHECK((fcntl(afd, F_GETFD) & FD_CLOEXEC) != 0, "accept4 cloexec");
            CHECK((fcntl(afd, F_GETFL) & O_NONBLOCK) != 0, "accept4 nonblock");
            CHECK(shutdown(cfd, SHUT_WR) == 0, "shutdown peer write");
            char ch;
            CHECK(read(afd, &ch, 1) == 0, "read after shutdown");
            CHECK(shutdown(afd, SHUT_RDWR) == 0, "shutdown accepted");
            close(afd);
        }
        if (cfd >= 0)
            close(cfd);
        close(lfd);
    }

    /* socketpair/shutdown and byte order */
    int sv[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair");
    if (sv[0] >= 0) {
        CHECK(shutdown(sv[0], SHUT_WR) == 0, "shutdown socketpair");
        char ch;
        CHECK(read(sv[1], &ch, 1) == 0, "socketpair EOF");
        close(sv[0]);
        close(sv[1]);
    }
    CHECK(htons(0x1234) == 0x3412 && ntohs(0x3412) == 0x1234, "htons/ntohs");
    CHECK(htonl(0x12345678u) == 0x78563412u &&
          ntohl(0x78563412u) == 0x12345678u, "htonl/ntohl");

    /* pipe2 and dup3 */
    int pp[2];
    CHECK(pipe2(pp, O_CLOEXEC | O_NONBLOCK) == 0, "pipe2");
    if (pp[0] >= 0) {
        CHECK((fcntl(pp[0], F_GETFD) & FD_CLOEXEC) != 0, "pipe2 cloexec");
        CHECK((fcntl(pp[0], F_GETFL) & O_NONBLOCK) != 0, "pipe2 nonblock");
        char ch = 0;
        errno = 0;
        CHECK(read(pp[0], &ch, 1) == -1 && (errno == EAGAIN || errno == EWOULDBLOCK),
              "pipe2 empty read");
        CHECK(write(pp[1], "z", 1) == 1 && read(pp[0], &ch, 1) == 1 && ch == 'z',
              "pipe2 roundtrip");
        int d = dup3(pp[1], 197, O_CLOEXEC);
        CHECK(d == 197 && (fcntl(d, F_GETFD) & FD_CLOEXEC) != 0, "dup3 flags");
        if (d >= 0)
            close(d);
        errno = 0;
        CHECK(dup3(pp[0], pp[0], 0) == -1 && errno == EINVAL, "dup3 same fd");
        close(pp[0]);
        close(pp[1]);
    }

    /* file allocation and advisory calls */
    char tmpl[] = "/tmp/keel-sys-extra-XXXXXX";
    int fd = mkstemp(tmpl);
    CHECK(fd >= 0, "mkstemp");
    if (fd >= 0) {
        CHECK(posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL) == 0, "posix_fadvise");
        CHECK(posix_fallocate(fd, 0, 4096) == 0, "posix_fallocate");
        struct stat st;
        CHECK(fstat(fd, &st) == 0 && st.st_size >= 4096, "fallocate size");
        errno = 0;
        int fr = fallocate(fd, 0, 4096, 4096);
        CHECK(fr == 0 || (fr == -1 && (errno == EOPNOTSUPP || errno == ENOSYS)),
              "fallocate");
        CHECK(sync_file_range(fd, 0, 4096, 0) == 0, "sync_file_range");
        CHECK(readahead(fd, 0, 4096) == 0, "readahead");
        close(fd);
        unlink(tmpl);
    }

    /* scheduler and CPU affinity */
    CHECK(sched_yield() == 0, "sched_yield");
    CHECK(sched_get_priority_max(SCHED_OTHER) == 0, "sched_get_priority_max");
    CHECK(sched_get_priority_min(SCHED_OTHER) == 0, "sched_get_priority_min");
    CHECK(sched_get_priority_max(9999) == -1 && errno == EINVAL,
          "sched_get_priority_max invalid");
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    CHECK(sched_getparam(0, &sp) == 0, "sched_getparam");
    int policy = sched_getscheduler(0);
    CHECK(policy >= 0, "sched_getscheduler");
    errno = 0;
    int sr = sched_setparam(0, &sp);
    CHECK(sr == 0 || (sr == -1 && errno == EPERM), "sched_setparam");
    errno = 0;
    sr = sched_setscheduler(0, SCHED_OTHER, &sp);
    CHECK(sr == 0 || (sr == -1 && (errno == EPERM || errno == EINVAL)),
          "sched_setscheduler");
    struct timespec rr;
    memset(&rr, 0, sizeof rr);
    if (policy == SCHED_RR) {
        CHECK(sched_rr_get_interval(0, &rr) == 0, "sched_rr_get_interval");
    } else {
        (void)sched_rr_get_interval(0, &rr);
    }
    cpu_set_t set;
    CPU_ZERO(&set);
    CHECK(sched_getaffinity(0, sizeof set, &set) == 0, "sched_getaffinity");
    CHECK(CPU_COUNT(&set) > 0, "affinity has cpus");
    CHECK(sched_setaffinity(0, sizeof set, &set) == 0, "sched_setaffinity");
    CPU_ZERO(&set);
    CHECK(pthread_getaffinity_np(pthread_self(), sizeof set, &set) == 0,
          "pthread_getaffinity_np");
    CHECK(CPU_COUNT(&set) > 0, "pthread affinity cpus");
    CHECK(pthread_setaffinity_np(pthread_self(), sizeof set, &set) == 0,
          "pthread_setaffinity_np");

    pthread_t self = pthread_self();
    CHECK(pthread_equal(self, pthread_self()) != 0, "pthread_equal self");

    /* pthread attributes and rwlock timed operations */
    pthread_attr_t attr;
    CHECK(pthread_attr_init(&attr) == 0, "pthread_attr_init");
    static unsigned char stackmem[128 * 1024] __attribute__((aligned(16)));
    CHECK(pthread_attr_setstack(&attr, stackmem, sizeof stackmem) == 0,
          "pthread_attr_setstack");
    void *saddr = NULL;
    size_t ssize = 0;
    CHECK(pthread_attr_getstack(&attr, &saddr, &ssize) == 0 &&
          saddr == stackmem && ssize == sizeof stackmem, "pthread_attr_getstack");
    CHECK(pthread_attr_setstack(&attr, stackmem, 16) == EINVAL, "setstack small");
    pthread_attr_destroy(&attr);

    pthread_mutexattr_t mattr;
    CHECK(pthread_mutexattr_init(&mattr) == 0, "pthread_mutexattr_init");
    int proto = -1, robust = -1;
    CHECK(pthread_mutexattr_getprotocol(&mattr, &proto) == 0 && proto == 0,
          "pthread_mutexattr_getprotocol");
    CHECK(pthread_mutexattr_getrobust(&mattr, &robust) == 0 && robust == 0,
          "pthread_mutexattr_getrobust");
    CHECK(pthread_mutexattr_setrobust(&mattr, 1) == 0, "setrobust");
    CHECK(pthread_mutexattr_getrobust(&mattr, &robust) == 0 && robust == 1,
          "getrobust set");
    pthread_mutexattr_destroy(&mattr);

    pthread_rwlock_t rw;
    CHECK(pthread_rwlock_init(&rw, NULL) == 0, "pthread_rwlock_init");
    struct timespec future;
    clock_gettime(CLOCK_REALTIME, &future);
    future.tv_sec += 1;
    CHECK(pthread_rwlock_timedrdlock(&rw, &future) == 0, "timedrdlock");
    CHECK(pthread_rwlock_unlock(&rw) == 0, "rw unlock rd");
    CHECK(pthread_rwlock_timedwrlock(&rw, &future) == 0, "timedwrlock");
    CHECK(pthread_rwlock_unlock(&rw) == 0, "rw unlock wr");
    pthread_rwlock_destroy(&rw);

    clockid_t cid;
    struct timespec cts;
    CHECK(pthread_getcpuclockid(pthread_self(), &cid) == 0 &&
          clock_gettime(cid, &cts) == 0, "pthread_getcpuclockid");
    clockid_t pcid;
    CHECK(clock_getcpuclockid(getpid(), &pcid) == 0 &&
          clock_gettime(pcid, &cts) == 0, "clock_getcpuclockid");

    /* resource and process statistics */
    struct rusage ru;
    memset(&ru, 0, sizeof ru);
    CHECK(getrusage(RUSAGE_SELF, &ru) == 0, "getrusage");
    errno = 0;
    int prio = getpriority(PRIO_PROCESS, 0);
    CHECK(prio != -1 || errno == 0, "getpriority");
    errno = 0;
    int prr = setpriority(PRIO_PROCESS, 0, prio == -1 ? 0 : prio);
    CHECK(prr == 0 || (prr == -1 && errno == EPERM), "setpriority");
    struct rlimit rl;
    memset(&rl, 0, sizeof rl);
    CHECK(prlimit(0, RLIMIT_NOFILE, NULL, &rl) == 0 && rl.rlim_cur > 0,
          "prlimit");
    double load[3] = {0, 0, 0};
    CHECK(getloadavg(load, 3) >= 1, "getloadavg");
    CHECK(get_nprocs() >= 1 && get_nprocs_conf() >= 1, "get_nprocs");
    CHECK(get_phys_pages() >= 1 && get_avphys_pages() >= 1, "pages");

    struct itimerval itv;
    memset(&itv, 0, sizeof itv);
    CHECK(getitimer(ITIMER_REAL, &itv) == 0, "getitimer");
    CHECK(setitimer(ITIMER_REAL, &itv, NULL) == 0, "setitimer");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("sys extra ok");
    return 0;
}
