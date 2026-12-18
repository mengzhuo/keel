/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <aio.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <spawn.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

int main(void)
{
    pthread_t self = pthread_self();

    /* pthread default attributes and concurrency */
    pthread_attr_t attr, check_attr;
    memset(&attr, 0, sizeof attr);
    memset(&check_attr, 0, sizeof check_attr);
    CHECK(pthread_getattr_default_np(&attr) == 0, "getattr_default_np");
    size_t old_stack = 0;
    CHECK(pthread_attr_getstacksize(&attr, &old_stack) == 0 && old_stack > 0,
          "default stack size");
    CHECK(pthread_attr_setstacksize(&attr, 256 * 1024) == 0,
          "setstacksize default");
    CHECK(pthread_setattr_default_np(&attr) == 0, "setattr_default_np");
    CHECK(pthread_getattr_default_np(&check_attr) == 0 &&
          pthread_attr_getstacksize(&check_attr, &old_stack) == 0 &&
          old_stack == 256 * 1024, "default attr roundtrip");
    CHECK(pthread_getattr_default_np(&attr) == 0 &&
          pthread_setattr_default_np(&attr) == 0, "restore default attr");
    pthread_attr_destroy(&attr);
    pthread_attr_destroy(&check_attr);

    int old_conc = pthread_getconcurrency();
    CHECK(pthread_setconcurrency(4) == 0, "setconcurrency");
    CHECK(pthread_getconcurrency() == 4, "getconcurrency");
    CHECK(pthread_setconcurrency(-1) == EINVAL, "setconcurrency invalid");
    CHECK(pthread_setconcurrency(old_conc) == 0, "restore concurrency");

    char oldname[32] = {0}, newname[32] = {0};
    CHECK(pthread_getname_np(self, oldname, sizeof oldname) == 0,
          "getname_np initial");
    CHECK(pthread_setname_np(self, "keelapi") == 0, "setname_np");
    CHECK(pthread_getname_np(self, newname, sizeof newname) == 0 &&
          strcmp(newname, "keelapi") == 0, "getname_np");
    CHECK(pthread_setname_np(self, "this-name-is-way-too-long") == 34,
          "setname_np too long");
    if (oldname[0] != '\0')
        (void)pthread_setname_np(self, oldname);

    int policy = -1;
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    CHECK(pthread_getschedparam(self, &policy, &sp) == 0, "getschedparam");
    int sr = pthread_setschedparam(self, policy, &sp);
    CHECK(sr == 0 || sr == EPERM || sr == EINVAL, "setschedparam");
    sr = pthread_setschedprio(self, sp.sched_priority);
    CHECK(sr == 0 || sr == EPERM || sr == EINVAL, "setschedprio");
    CHECK(pthread_setschedparam(self, 9999, &sp) == EINVAL,
          "setschedparam invalid policy");

    pthread_mutex_t pm;
    CHECK(pthread_mutex_init(&pm, NULL) == 0, "mutex_init prio");
    int ceil = -1, oldceil = -1;
    CHECK(pthread_mutex_getprioceiling(&pm, &ceil) == 0, "getprioceiling");
    CHECK(pthread_mutex_setprioceiling(&pm, 0, &oldceil) == 0,
          "setprioceiling");
    pthread_mutex_destroy(&pm);

    /* posix_spawnattr accessors */
    posix_spawnattr_t sattr;
    memset(&sattr, 0, sizeof sattr);
    CHECK(posix_spawnattr_init(&sattr) == 0, "spawnattr_init");
    short flags = -1;
    CHECK(posix_spawnattr_getflags(&sattr, &flags) == 0 && flags == 0,
          "spawnattr_getflags");
    CHECK(posix_spawnattr_setflags(&sattr, POSIX_SPAWN_SETPGROUP |
          POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF |
          POSIX_SPAWN_SETSCHEDPARAM | POSIX_SPAWN_SETSCHEDULER) == 0,
          "spawnattr_setflags");
    CHECK(posix_spawnattr_getflags(&sattr, &flags) == 0 &&
          (flags & POSIX_SPAWN_SETPGROUP) != 0, "spawnattr_getflags set");
    CHECK(posix_spawnattr_setflags(&sattr, 0x100) == EINVAL,
          "spawnattr_setflags invalid");
    pid_t pgrp = 1234;
    CHECK(posix_spawnattr_setpgroup(&sattr, 1234) == 0 &&
          posix_spawnattr_getpgroup(&sattr, &pgrp) == 0 && pgrp == 1234,
          "spawnattr_pgroup");
    struct sched_param sparam = {.sched_priority = 0};
    struct sched_param gsparam;
    CHECK(posix_spawnattr_setschedparam(&sattr, &sparam) == 0 &&
          posix_spawnattr_getschedparam(&sattr, &gsparam) == 0 &&
          gsparam.sched_priority == 0, "spawnattr_schedparam");
    CHECK(posix_spawnattr_setschedpolicy(&sattr, SCHED_OTHER) == 0,
          "spawnattr_setschedpolicy");
    int gp = -1;
    CHECK(posix_spawnattr_getschedpolicy(&sattr, &gp) == 0 &&
          gp == SCHED_OTHER, "spawnattr_getschedpolicy");
    sigset_t mask, gmask, def, gdef;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR1);
    sigemptyset(&def);
    sigaddset(&def, SIGUSR2);
    CHECK(posix_spawnattr_setsigmask(&sattr, &mask) == 0 &&
          posix_spawnattr_getsigmask(&sattr, &gmask) == 0 &&
          sigismember(&gmask, SIGUSR1), "spawnattr_sigmask");
    CHECK(posix_spawnattr_setsigdefault(&sattr, &def) == 0 &&
          posix_spawnattr_getsigdefault(&sattr, &gdef) == 0 &&
          sigismember(&gdef, SIGUSR2), "spawnattr_sigdefault");
    CHECK(posix_spawnattr_destroy(&sattr) == 0, "spawnattr_destroy");

    /* posix_spawn file actions with addopen/addchdir/addfchdir */
    char outpath[128], outpath2[128];
    snprintf(outpath, sizeof outpath, "/tmp/keel-spawn-a-%d", (int)getpid());
    snprintf(outpath2, sizeof outpath2, "/tmp/keel-spawn-b-%d", (int)getpid());
    unlink(outpath);
    unlink(outpath2);
    posix_spawn_file_actions_t fa;
    CHECK(posix_spawn_file_actions_init(&fa) == 0, "file_actions_init");
    CHECK(posix_spawn_file_actions_addopen(&fa, 1, outpath,
          O_WRONLY | O_CREAT | O_TRUNC, 0600) == 0, "addopen");
    CHECK(posix_spawn_file_actions_addchdir_np(&fa, "/tmp") == 0,
          "addchdir_np");
    char *argv[] = {"sh", "-c", "pwd", NULL};
    pid_t child = 0;
    int pr = posix_spawn(&child, "/bin/sh", &fa, NULL, argv, environ);
    CHECK(pr == 0 && child > 0, "posix_spawn addopen");
    if (pr == 0) {
        int st = 0;
        CHECK(waitpid(child, &st, 0) == child && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "spawn addopen status");
        int ofd = open(outpath, O_RDONLY);
        char obuf[64] = {0};
        if (ofd >= 0) {
            int n = read(ofd, obuf, sizeof obuf - 1);
            close(ofd);
            CHECK(n > 0 && strstr(obuf, "/tmp") != NULL,
                  "spawn addopen/addchdir output");
        } else {
            CHECK(0, "open spawn output");
        }
    }
    CHECK(posix_spawn_file_actions_destroy(&fa) == 0,
          "file_actions_destroy");

    int dirfd = open("/tmp", O_RDONLY | O_DIRECTORY);
    CHECK(dirfd >= 0, "open /tmp for spawn");
    CHECK(posix_spawn_file_actions_init(&fa) == 0, "file_actions_init 2");
    CHECK(posix_spawn_file_actions_addopen(&fa, 1, outpath2,
          O_WRONLY | O_CREAT | O_TRUNC, 0600) == 0, "addopen 2");
    if (dirfd >= 0)
        CHECK(posix_spawn_file_actions_addfchdir_np(&fa, dirfd) == 0,
              "addfchdir_np");
    child = 0;
    pr = posix_spawn(&child, "/bin/sh", &fa, NULL, argv, environ);
    CHECK(pr == 0 && child > 0, "posix_spawn addfchdir");
    if (pr == 0) {
        int st = 0;
        CHECK(waitpid(child, &st, 0) == child && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "spawn addfchdir status");
        int ofd = open(outpath2, O_RDONLY);
        char obuf[64] = {0};
        if (ofd >= 0) {
            int n = read(ofd, obuf, sizeof obuf - 1);
            close(ofd);
            CHECK(n > 0 && strstr(obuf, "/tmp") != NULL,
                  "spawn addfchdir output");
        }
    }
    if (dirfd >= 0)
        close(dirfd);
    posix_spawn_file_actions_destroy(&fa);
    unlink(outpath);
    unlink(outpath2);

    /* AIO operations */
    char aiopath[128];
    snprintf(aiopath, sizeof aiopath, "/tmp/keel-aio-%d", (int)getpid());
    int afd = open(aiopath, O_RDWR | O_CREAT | O_TRUNC, 0600);
    CHECK(afd >= 0, "open aio file");
    if (afd >= 0) {
        CHECK(write(afd, "abcdef", 6) == 6, "write aio seed");
        struct aiocb cb;
        char rbuf[16] = {0};
        memset(&cb, 0, sizeof cb);
        cb.aio_fildes = afd;
        cb.aio_buf = rbuf;
        cb.aio_nbytes = 3;
        cb.aio_offset = 0;
        CHECK(aio_read(&cb) == 0, "aio_read");
        CHECK(aio_error(&cb) == 0, "aio_error read");
        CHECK(aio_return(&cb) == 3 && memcmp(rbuf, "abc", 3) == 0,
              "aio_return read");
        CHECK(aio_cancel(afd, &cb) == AIO_ALLDONE, "aio_cancel");

        memset(&cb, 0, sizeof cb);
        cb.aio_fildes = afd;
        cb.aio_buf = "XYZ";
        cb.aio_nbytes = 3;
        cb.aio_offset = 1;
        CHECK(aio_write(&cb) == 0, "aio_write");
        CHECK(aio_error(&cb) == 0 && aio_return(&cb) == 3,
              "aio_return write");
        char chk[8] = {0};
        CHECK(pread(afd, chk, 6, 0) == 6 && memcmp(chk, "aXYZef", 6) == 0,
              "aio_write content");

        memset(&cb, 0, sizeof cb);
        cb.aio_fildes = afd;
        CHECK(aio_fsync(O_SYNC, &cb) == 0 && aio_error(&cb) == 0 &&
              aio_return(&cb) == 0, "aio_fsync");
        memset(&cb, 0, sizeof cb);
        cb.aio_fildes = afd;
        CHECK(aio_fsync(O_DSYNC, &cb) == 0 && aio_error(&cb) == 0 &&
              aio_return(&cb) == 0, "aio_fsync dsync");

        memset(&cb, 0, sizeof cb);
        memcpy(rbuf, "\0\0\0", 3);
        cb.aio_fildes = afd;
        cb.aio_buf = rbuf;
        cb.aio_nbytes = 3;
        cb.aio_offset = 0;
        CHECK(aio_read(&cb) == 0, "aio_read suspend");
        const struct aiocb *list[1] = {&cb};
        CHECK(aio_suspend(list, 1, NULL) == 0, "aio_suspend");
        CHECK(aio_error(&cb) == 0 && aio_return(&cb) == 3,
              "aio_suspend return");

        struct aiocb cbw, cbr;
        char wbuf[] = "HI", lbuf[4] = {0};
        memset(&cbw, 0, sizeof cbw);
        memset(&cbr, 0, sizeof cbr);
        cbw.aio_fildes = afd;
        cbw.aio_lio_opcode = LIO_WRITE;
        cbw.aio_buf = wbuf;
        cbw.aio_nbytes = 2;
        cbw.aio_offset = 0;
        cbr.aio_fildes = afd;
        cbr.aio_lio_opcode = LIO_READ;
        cbr.aio_buf = lbuf;
        cbr.aio_nbytes = 2;
        cbr.aio_offset = 0;
        struct aiocb *lio[2] = {&cbw, &cbr};
        CHECK(lio_listio(LIO_WAIT, lio, 2, NULL) == 0, "lio_listio");
        CHECK(aio_error(&cbw) == 0 && aio_return(&cbw) == 2,
              "lio_listio write");
        CHECK(aio_error(&cbr) == 0 && aio_return(&cbr) == 2 &&
              memcmp(lbuf, "HI", 2) == 0, "lio_listio read");
        close(afd);
        unlink(aiopath);
    }

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("api extra ok");
    return 0;
}
