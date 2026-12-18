/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <assert.h>
#include <crypt.h>
#include <ctype.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <float.h>
#include <fenv.h>
#include <getopt.h>
#include <grp.h>
#include <libgen.h>
#include <link.h>
#include <locale.h>
#include <pwd.h>
#include <resolv.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/io.h>
#include <sys/ioctl.h>
#include <sys/ptrace.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <ulimit.h>
#include <unistd.h>
#include <wchar.h>

#undef isascii
#undef isdigit
extern int isascii(int);
extern int isdigit(int);
extern int setns(int, int);
extern int delete_module(const char *, unsigned int);
extern int init_module(void *, unsigned long, const char *);
extern int pivot_root(const char *, const char *);
extern void *__res_state(void);
extern void __stack_chk_fail(void);
extern void __stack_chk_fail_local(void);
extern void __cxa_finalize(void *);
extern void __assert_fail(const char *, const char *, int, const char *);

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static void child_exit(void) { _exit(7); }
static void child_Exit(void) { _Exit(8); }
static void child_abort(void) { abort(); }
static void child_assert(void) { __assert_fail("cond", "file.c", 12, "func"); }
static void child_stack(void) { __stack_chk_fail(); }
static void child_stack_local(void) { __stack_chk_fail_local(); }

static int run_expect_exit(void (*fn)(void), int code)
{
    pid_t pid = fork();
    if (pid == 0) {
        struct rlimit rl = {0, 0};
        setrlimit(RLIMIT_CORE, &rl);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 2);
            if (dn != 2)
                close(dn);
        }
        fn();
        _exit(99);
    }
    if (pid < 0)
        return 0;
    int st = 0;
    if (waitpid(pid, &st, 0) != pid)
        return 0;
    return WIFEXITED(st) && WEXITSTATUS(st) == code;
}

static int run_expect_signal(void (*fn)(void), int sig)
{
    pid_t pid = fork();
    if (pid == 0) {
        struct rlimit rl = {0, 0};
        setrlimit(RLIMIT_CORE, &rl);
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 2);
            if (dn != 2)
                close(dn);
        }
        fn();
        _exit(99);
    }
    if (pid < 0)
        return 0;
    int st = 0;
    if (waitpid(pid, &st, 0) != pid)
        return 0;
    return WIFSIGNALED(st) && WTERMSIG(st) == sig;
}

static void sig_alrm(int sig)
{
    (void)sig;
}

static int quick_pipe = -1;
static void quick_handler(void)
{
    char c = 'Q';
    if (quick_pipe >= 0)
        (void)write(quick_pipe, &c, 1);
}

int main(void)
{
    /* stdlib / string helpers */
    CHECK(abs(-7) == 7 && abs(4) == 4, "abs");
    CHECK(labs(-100000L) == 100000L && labs(2) == 2, "labs");
    CHECK(llabs(-9000000000LL) == 9000000000LL && llabs(3) == 3,
          "llabs");
    CHECK(atof("3.25") == 3.25 && atof("-1.5") == -1.5, "atof");
    CHECK(isascii('A') != 0 && isascii(0x80) == 0, "isascii");
    CHECK(isdigit('5') != 0 && isdigit('x') == 0 && isdigit(-1) == 0,
          "isdigit");

    char bsrc[8] = "abcdefg";
    char bdst[8] = {0};
    bcopy(bsrc, bdst, 5);
    CHECK(memcmp(bdst, "abcde", 5) == 0, "bcopy");
    bzero(bdst, sizeof bdst);
    CHECK(bdst[0] == 0 && bdst[7] == 0, "bzero");

    CHECK(strcspn("abcdef", "dx") == 3, "strcspn");
    CHECK(strspn("aaab", "a") == 3, "strspn");
    CHECK(strpbrk("hello", "lo") == strchr("hello", 'l'), "strpbrk");
    CHECK(strpbrk("hello", "xyz") == NULL, "strpbrk miss");
    char sepstr[] = "one,two;three";
    char *sp = sepstr;
    CHECK(strcmp(strsep(&sp, ",;"), "one") == 0, "strsep 1");
    CHECK(strcmp(strsep(&sp, ",;"), "two") == 0, "strsep 2");
    CHECK(strcmp(strsep(&sp, ",;"), "three") == 0, "strsep 3");
    CHECK(strsep(&sp, ",;") == NULL && sp == NULL, "strsep end");

    char dirp1[] = "/a/b/c";
    CHECK(strcmp(dirname(dirp1), "/a/b") == 0, "dirname path");
    char dirp2[] = "/";
    CHECK(strcmp(dirname(dirp2), "/") == 0, "dirname root");

    char mt[] = "/tmp/keel-mkt-XXXXXX";
    char *mr = mktemp(mt);
    CHECK(mr == mt && strstr(mt, "XXXXXX") == NULL, "mktemp");

    /* wide string copy and conversion */
    wchar_t wdst[8];
    memset(wdst, 0xff, sizeof wdst);
    CHECK(wcscpy(wdst, L"abc") == wdst && wcscmp(wdst, L"abc") == 0,
          "wcscpy");
    CHECK(wcsncpy(wdst, L"xy", 5) == wdst && wdst[0] == L'x' &&
          wdst[1] == L'y' && wdst[2] == 0 && wdst[4] == 0, "wcsncpy");
    wchar_t *wend = NULL;
    CHECK(wcstol(L"-123", &wend, 10) == -123 && *wend == 0, "wcstol");
    CHECK(wcstoul(L"456", NULL, 10) == 456, "wcstoul");

    CHECK(__ctype_get_mb_cur_max() >= 1, "mb_cur_max");
    CHECK(btowc('A') == 'A' && btowc(-1) == WEOF, "btowc");
    CHECK(wctob('A') == 'A' && wctob(0x100) == -1, "wctob");

    /* getpwuid/getgrgid */
    struct passwd *pw = getpwuid(0);
    CHECK(pw == NULL || pw->pw_uid == 0, "getpwuid");
    struct group *gr = getgrgid(0);
    CHECK(gr == NULL || gr->gr_gid == 0, "getgrgid");

    /* rand48 family */
    unsigned short es[3] = {0x330e, 1, 0};
    double e1 = erand48(es);
    double e2 = erand48(es);
    CHECK(e1 >= 0.0 && e1 < 1.0 && e2 >= 0.0 && e2 < 1.0 && e1 != e2,
          "erand48");
    srand48(123);
    double dr1 = drand48();
    double dr2 = drand48();
    CHECK(dr1 >= 0.0 && dr1 < 1.0 && dr2 >= 0.0 && dr2 < 1.0 &&
          dr1 != dr2, "drand48");
    unsigned short lc[7] = {0x330e, 1, 2, 0xe66d, 0xdeec, 0x0005, 0x000b};
    lcong48(lc);
    double l1 = drand48();
    CHECK(l1 >= 0.0 && l1 < 1.0, "lcong48");

    /* crypt_r, DES setkey/encrypt */
    struct crypt_data cdata;
    memset(&cdata, 0, sizeof cdata);
    char *ch = crypt_r("secret", "$1$salt$", &cdata);
    CHECK(ch != NULL && strncmp(ch, "$1$", 3) == 0, "crypt_r");
    char key[65];
    for (int i = 0; i < 64; i++)
        key[i] = (i & 1) ? '1' : '0';
    key[64] = 0;
    setkey(key);
    char block[64];
    char origblock[64];
    for (int i = 0; i < 64; i++)
        block[i] = (i & 2) ? 1 : 0;
    memcpy(origblock, block, 64);
    encrypt(block, 0);
    CHECK(memcmp(block, origblock, 64) != 0, "encrypt changes block");
    encrypt(block, 1);
    CHECK(memcmp(block, origblock, 64) == 0, "encrypt roundtrip");

    /* getopt_long_only */
    static struct option lopts[] = {
        {"alpha", no_argument, NULL, 'a'},
        {"beta", required_argument, NULL, 'b'},
        {NULL, 0, NULL, 0},
    };
    char *gargv[] = {(char *)"prog", (char *)"-alpha",
                     (char *)"-beta=val", NULL};
    optind = 1;
    optreset = 1;
    int lidx = -1;
    CHECK(getopt_long_only(3, gargv, "", lopts, &lidx) == 'a' &&
          lidx == 0, "getopt_long_only alpha");
    lidx = -1;
    CHECK(getopt_long_only(3, gargv, "", lopts, &lidx) == 'b' &&
          lidx == 1 && optarg != NULL && strcmp(optarg, "val") == 0,
          "getopt_long_only beta");

    /* getpass without a prompt is a safe error path */
    CHECK(getpass(NULL) == NULL, "getpass null prompt");

    /* dlopen/dlinfo */
    void *dh = dlopen(NULL, RTLD_NOW);
    CHECK(dh != NULL, "dlopen self");
    if (dh != NULL) {
        struct link_map *lm = NULL;
        CHECK(dlinfo(dh, RTLD_DI_LINKMAP, &lm) == 0 && lm != NULL &&
              lm->l_addr != NULL, "dlinfo linkmap");
        char origin[256] = {0};
        CHECK(dlinfo(dh, RTLD_DI_ORIGIN, origin) == 0, "dlinfo origin");
        CHECK(dlinfo(dh, 999, origin) == -1, "dlinfo unsupported");
        CHECK(dlinfo(dh, RTLD_DI_LINKMAP, NULL) == -1,
              "dlinfo null info");
        dlclose(dh);
    }

    /* resolver error paths and __res_state */
    CHECK(__res_state() != NULL, "__res_state");
    unsigned char ans[512];
    CHECK(res_send(NULL, 0, NULL, 0) == -1, "res_send null");
    CHECK(res_query(NULL, 1, 1, ans, sizeof ans) == -1, "res_query null");
    CHECK(res_querydomain(NULL, "", 1, 1, ans, sizeof ans) == -1,
          "res_querydomain null");
    CHECK(res_search(NULL, 1, 1, ans, sizeof ans) == -1, "res_search null");

    /* dup, pipe ioctl, alarm/sleep */
    int pfd[2];
    CHECK(pipe(pfd) == 0, "pipe");
    if (pfd[0] >= 0) {
        int dfd = dup(pfd[1]);
        CHECK(dfd >= 0 && dfd != pfd[1], "dup");
        if (dfd >= 0) {
            CHECK(write(pfd[1], "z", 1) == 1, "write pipe");
            int avail = 0;
            CHECK(ioctl(pfd[0], FIONREAD, &avail) == 0 && avail == 1,
                  "ioctl FIONREAD");
            close(dfd);
        }
        close(pfd[0]);
        close(pfd[1]);
    }
    CHECK(sleep(0) == 0, "sleep 0");
    CHECK(alarm(0) == 0, "alarm 0 initial");
    unsigned al = alarm(100);
    CHECK(al == 0, "alarm set");
    al = alarm(0);
    CHECK(al > 0 && al <= 100, "alarm cancel");

    /* pause interrupted by SIGALRM in a child */
    pid_t pause_pid = fork();
    if (pause_pid == 0) {
        signal(SIGALRM, sig_alrm);
        struct itimerval it;
        memset(&it, 0, sizeof it);
        it.it_value.tv_usec = 20000;
        if (setitimer(ITIMER_REAL, &it, NULL) != 0)
            _exit(3);
        errno = 0;
        if (pause() != -1 || errno != EINTR)
            _exit(4);
        _exit(0);
    }
    if (pause_pid > 0) {
        int st = 0;
        CHECK(waitpid(pause_pid, &st, 0) == pause_pid &&
              WIFEXITED(st) && WEXITSTATUS(st) == 0, "pause EINTR");
    }

    /* setrlimit / ulimit */
    struct rlimit rl;
    CHECK(getrlimit(RLIMIT_NOFILE, &rl) == 0, "getrlimit");
    if (rl.rlim_cur != RLIM_INFINITY)
        CHECK(setrlimit(RLIMIT_NOFILE, &rl) == 0, "setrlimit");
    CHECK(ulimit(UL_GETFSIZE) >= 0, "ulimit get");

    /* execl / execle */
    pid_t ep = fork();
    if (ep == 0) {
        execl("/bin/sh", "sh", "-c", "exit 0", (char *)NULL);
        _exit(127);
    }
    if (ep > 0) {
        int st = 0;
        CHECK(waitpid(ep, &st, 0) == ep && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "execl");
    }
    ep = fork();
    if (ep == 0) {
        char *envp[] = {(char *)"PATH=/bin:/usr/bin", NULL};
        execle("/bin/sh", "sh", "-c", "exit 0", (char *)NULL, envp);
        _exit(127);
    }
    if (ep > 0) {
        int st = 0;
        CHECK(waitpid(ep, &st, 0) == ep && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "execle");
    }

    /* vfork in this process */
    pid_t vp = vfork();
    CHECK(vp >= 0, "vfork");
    if (vp == 0)
        _exit(0);
    if (vp > 0) {
        int st = 0;
        CHECK(waitpid(vp, &st, 0) == vp && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "vfork child");
    }

    /* process-exit paths in children */
    CHECK(run_expect_exit(child_exit, 7), "_exit");
    CHECK(run_expect_exit(child_Exit, 8), "_Exit");
    CHECK(run_expect_signal(child_abort, SIGABRT), "abort");
    CHECK(run_expect_signal(child_assert, SIGABRT), "__assert_fail");
    CHECK(run_expect_signal(child_stack, SIGABRT), "__stack_chk_fail");
    CHECK(run_expect_signal(child_stack_local, SIGABRT),
          "__stack_chk_fail_local");

    int qp[2];
    CHECK(pipe(qp) == 0, "quick pipe");
    if (qp[0] >= 0) {
        pid_t qpid = fork();
        if (qpid == 0) {
            close(qp[0]);
            quick_pipe = qp[1];
            at_quick_exit(quick_handler);
            quick_exit(9);
        }
        close(qp[1]);
        if (qpid > 0) {
            char qc = 0;
            ssize_t got = read(qp[0], &qc, 1);
            int st = 0;
            pid_t w = waitpid(qpid, &st, 0);
            CHECK(got == 1 && qc == 'Q', "quick_exit handler");
            CHECK(w == qpid && WIFEXITED(st) && WEXITSTATUS(st) == 9,
                  "quick_exit status");
        }
        close(qp[0]);
    }

    /* Linux compatibility syscall wrappers: error/query paths only */
    void *curbrk = sbrk(0);
    (void)brk(curbrk);
    CHECK(ptrace(PTRACE_PEEKDATA, getpid(), 0, 0) == -1, "ptrace peek");
    CHECK(setns(-1, 0) == -1, "setns bad fd");
    (void)delete_module(NULL, 0);
    (void)init_module(NULL, 0, NULL);
    (void)pivot_root(NULL, NULL);
    (void)ioperm(0, 0, 0);
    (void)iopl(0);
    (void)__cxa_finalize(NULL);

    /* clearenv at the very end */
    CHECK(clearenv() == 0, "clearenv");
    CHECK(environ == NULL, "clearenv environ");
    CHECK(setenv("KEEL_COV", "1", 1) == 0 &&
          getenv("KEEL_COV") != NULL &&
          strcmp(getenv("KEEL_COV"), "1") == 0, "setenv after clearenv");
    CHECK(unsetenv("KEEL_COV") == 0, "unsetenv");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("misc coverage ok");
    return 0;
}
