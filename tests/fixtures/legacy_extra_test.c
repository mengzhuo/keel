/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <langinfo.h>
#include <libgen.h>
#include <libintl.h>
#include <locale.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/resource.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/times.h>
#include <sys/time.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <utime.h>

extern char *__xpg_basename(char *);
extern int __xpg_strerror_r(int, char *, size_t);
extern void (*__sysv_signal(int, void (*)(int)))(int);
extern locale_t __newlocale(int, const char *, locale_t);
extern locale_t __duplocale(locale_t);
extern void __freelocale(locale_t);
extern locale_t __uselocale(locale_t);
extern char *__nl_langinfo(int);
extern char *__nl_langinfo_l(int, locale_t);
extern int __strcasecmp_l(const char *, const char *, locale_t);
extern int __strncasecmp_l(const char *, const char *, size_t, locale_t);
extern int __strcoll_l(const char *, const char *, locale_t);
extern size_t __strxfrm_l(char *, const char *, size_t, locale_t);
extern int __tolower_l(int, locale_t);
extern int __toupper_l(int, locale_t);
extern long __strtol_internal(const char *, char **, int);
extern unsigned long __strtoul_internal(const char *, char **, int);
extern long long __strtoll_internal(const char *, char **, int);
extern unsigned long long __strtoull_internal(const char *, char **, int);
extern int64_t __strtoimax_internal(const char *, char **, int);
extern uint64_t __strtoumax_internal(const char *, char **, int);
extern double strtod_l(const char *, char **, locale_t);
extern float strtof_l(const char *, char **, locale_t);
extern long double strtold_l(const char *, char **, locale_t);
extern double __strtod_l(const char *, char **, locale_t);
extern float __strtof_l(const char *, char **, locale_t);
extern long double __strtold_l(const char *, char **, locale_t);
extern const char *__strerror_l(int, locale_t);
extern int __posix_getopt(int, char *const[], const char *);

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static void sig_usr1(int sig)
{
    (void)sig;
}

int main(void)
{
    /* Strings and conversion helpers */
    char buf[128];
    CHECK(stpcpy(buf, "abc") == buf + 3 && strcmp(buf, "abc") == 0, "stpcpy");
    memset(buf, '?', 8);
    char *endp = stpncpy(buf, "xy", 5);
    CHECK(endp == buf + 2 && memcmp(buf, "xy\0\0\0", 5) == 0, "stpncpy");
    char *mp = mempcpy(buf, "hello", 3);
    CHECK(mp == buf + 3 && memcmp(buf, "hel", 3) == 0, "mempcpy");
    char sws[4] = "abcd", swd[4] = {0};
    swab(sws, swd, 4);
    CHECK(memcmp(swd, "badc", 4) == 0, "swab");
    char tokstr[] = "a,b;c";
    char *save = NULL;
    CHECK(strcmp(strtok_r(tokstr, ",;", &save), "a") == 0, "strtok_r 1");
    CHECK(strcmp(strtok_r(NULL, ",;", &save), "b") == 0, "strtok_r 2");
    CHECK(strcmp(strtok_r(NULL, ",;", &save), "c") == 0, "strtok_r 3");
    CHECK(strtok_r(NULL, ",;", &save) == NULL, "strtok_r end");
    CHECK(index("hello", 'l') != NULL && *index("hello", 'l') == 'l', "index");
    CHECK(rindex("hello", 'l') != NULL && *rindex("hello", 'l') == 'l', "rindex");
    char *nd = strndup("abcdef", 3);
    CHECK(nd != NULL && strcmp(nd, "abc") == 0, "strndup");
    free(nd);
    CHECK(strtoimax("-123", NULL, 10) == -123, "strtoimax");
    CHECK(strtoumax("456", NULL, 10) == 456, "strtoumax");
    CHECK(imaxabs(-7) == 7, "imaxabs");
    imaxdiv_t idv = imaxdiv(17, 5);
    CHECK(idv.quot == 3 && idv.rem == 2, "imaxdiv");

    /* Locale variants and aliases */
    locale_t loc = newlocale(LC_ALL_MASK, "C", (locale_t)0);
    CHECK(loc != (locale_t)0, "newlocale");
    CHECK(strcasecmp_l("AbC", "aBc", loc) == 0, "strcasecmp_l");
    CHECK(strncasecmp_l("AbC", "aBd", 2, loc) == 0, "strncasecmp_l");
    CHECK(strcoll_l("a", "b", loc) < 0, "strcoll_l");
    CHECK(strxfrm_l(buf, "xyz", sizeof buf, loc) == 3 &&
          strcmp(buf, "xyz") == 0, "strxfrm_l");
    CHECK(strerror_l(EINVAL, loc) != NULL &&
          strerror_l(EINVAL, loc)[0] != '\0', "strerror_l");
    CHECK(__strerror_l(EINVAL, loc) != NULL &&
          __strerror_l(EINVAL, loc)[0] != '\0', "__strerror_l");
    char *gargv[] = {"prog", "-a", NULL};
    optind = 1;
    CHECK(__posix_getopt(2, gargv, "a") == 'a', "__posix_getopt");
    CHECK(strerror_r(EINVAL, buf, sizeof buf) == 0 && buf[0] != '\0',
          "strerror_r");
    memset(buf, 0, sizeof buf);
    CHECK(__xpg_strerror_r(EINVAL, buf, sizeof buf) == 0 &&
          buf[0] != '\0', "__xpg_strerror_r");
    char path[] = "/a/b/c";
    CHECK(strcmp(__xpg_basename(path), "c") == 0, "__xpg_basename");
    CHECK(nl_langinfo_l(RADIXCHAR, loc) != NULL &&
          strcmp(nl_langinfo_l(RADIXCHAR, loc), ".") == 0, "nl_langinfo_l");
    CHECK(__strcasecmp_l("AbC", "aBc", loc) == 0, "__strcasecmp_l");
    CHECK(__strncasecmp_l("AbC", "aBd", 2, loc) == 0, "__strncasecmp_l");
    CHECK(__strcoll_l("a", "b", loc) < 0, "__strcoll_l");
    CHECK(__strxfrm_l(buf, "abc", sizeof buf, loc) == 3 &&
          strcmp(buf, "abc") == 0, "__strxfrm_l");
    CHECK(__tolower_l('A', loc) == 'a' && __toupper_l('a', loc) == 'A',
          "__tolower_l/__toupper_l");
    CHECK(strtod_l("2.5", NULL, loc) == 2.5, "strtod_l");
    CHECK(strtof_l("3.5", NULL, loc) == 3.5f, "strtof_l");
    CHECK((double)strtold_l("4.5", NULL, loc) == 4.5, "strtold_l");
    CHECK(__strtod_l("5.5", NULL, loc) == 5.5, "__strtod_l");
    CHECK(__strtof_l("6.5", NULL, loc) == 6.5f, "__strtof_l");
    CHECK((double)__strtold_l("7.5", NULL, loc) == 7.5, "__strtold_l");
    CHECK(__strtol_internal("-10", NULL, 10) == -10 &&
          __strtoul_internal("11", NULL, 10) == 11 &&
          __strtoll_internal("-12", NULL, 10) == -12 &&
          __strtoull_internal("13", NULL, 10) == 13 &&
          __strtoimax_internal("-14", NULL, 10) == -14 &&
          __strtoumax_internal("15", NULL, 10) == 15, "strto*_internal");

    struct tm tm;
    memset(&tm, 0, sizeof tm);
    tm.tm_year = 100;
    tm.tm_mon = 0;
    tm.tm_mday = 1;
    CHECK(strftime_l(buf, sizeof buf, "%Y-%m-%d", &tm, loc) > 0 &&
          strstr(buf, "2000-01-01") != NULL, "strftime_l");

    locale_t al = __newlocale(LC_ALL_MASK, "C", (locale_t)0);
    CHECK(al != (locale_t)0, "__newlocale");
    locale_t ad = __duplocale(al);
    CHECK(ad != (locale_t)0, "__duplocale");
    CHECK(__nl_langinfo_l(RADIXCHAR, ad) != NULL &&
          strcmp(__nl_langinfo_l(RADIXCHAR, ad), ".") == 0,
          "__nl_langinfo_l");
    CHECK(__nl_langinfo(DAY_1) != NULL &&
          strcmp(__nl_langinfo(DAY_1), "Sunday") == 0, "__nl_langinfo");
    locale_t prev_loc = __uselocale(ad);
    CHECK(prev_loc != (locale_t)0, "__uselocale");
    __uselocale(prev_loc);
    __freelocale(ad);
    __freelocale(al);
    freelocale(loc);
    (void)duplocale((locale_t)0);

    /* Gettext stubs */
    CHECK(strcmp(gettext("hello"), "hello") == 0, "gettext");
    CHECK(strcmp(dgettext("dom", "hello"), "hello") == 0, "dgettext");
    CHECK(strcmp(dcgettext("dom", "hello", LC_MESSAGES), "hello") == 0,
          "dcgettext");
    CHECK(strcmp(ngettext("one", "many", 1), "one") == 0, "ngettext 1");
    CHECK(strcmp(ngettext("one", "many", 2), "many") == 0, "ngettext 2");
    CHECK(strcmp(dngettext("dom", "one", "many", 2), "many") == 0,
          "dngettext");
    CHECK(strcmp(dcngettext("dom", "one", "many", 1, LC_MESSAGES), "one") == 0,
          "dcngettext");
    CHECK(strcmp(textdomain("keeldom"), "keeldom") == 0, "textdomain");
    CHECK(strcmp(bindtextdomain("dom", "/tmp"), "/tmp") == 0, "bindtextdomain");
    CHECK(strcmp(bind_textdomain_codeset("dom", "UTF-8"), "UTF-8") == 0,
          "bind_textdomain_codeset");

    /* Utility functions */
    char *l64 = l64a(123);
    CHECK(l64 != NULL && a64l(l64) == 123, "l64a/a64l");
    CHECK(a64l(l64a(0)) == 0, "l64a zero");
    CHECK(ffs(0) == 0 && ffs(1) == 1 && ffs(0x100) == 9, "ffs");
    CHECK(ffsl(1L << 40) == 41, "ffsl");
    CHECK(ffsll(1LL << 50) == 51, "ffsll");
    char subopt[] = "foo=bar,baz";
    char *opt = subopt;
    char *val = (char *)1;
    char *tokens[] = {"foo", "baz", NULL};
    CHECK(getsubopt(&opt, tokens, &val) == 0 && val != NULL &&
          strcmp(val, "bar") == 0, "getsubopt 1");
    CHECK(getsubopt(&opt, tokens, &val) == 1 && val == NULL, "getsubopt 2");
    CHECK(opt != NULL && *opt == '\0', "getsubopt end");
    uint32_t seed = 123;
    int r1 = rand_r(&seed), r2 = rand_r(&seed);
    CHECK(r1 >= 0 && r2 >= 0 && r1 != r2, "rand_r");
    int *arr = reallocarray(NULL, 4, sizeof(int));
    CHECK(arr != NULL, "reallocarray");
    free(arr);
    errno = 0;
    CHECK(reallocarray(NULL, (size_t)-1, 2) == NULL && errno == ENOMEM,
          "reallocarray overflow");
    CHECK(significand(6.0) == 1.5 && significandf(6.0f) == 1.5f,
          "significand");
    CHECK(getusershell() != NULL, "getusershell");
    setusershell();
    int shells = 0;
    while (getusershell() != NULL)
        shells++;
    endusershell();
    CHECK(shells > 0, "getusershell list");

    /* DNS wire helpers */
    unsigned char wire[4] = {0};
    ns_put16(0x1234, wire);
    CHECK(ns_get16(wire) == 0x1234, "ns_get16/ns_put16");
    ns_put32(0x12345678UL, wire);
    CHECK((unsigned long)ns_get32(wire) == 0x12345678UL, "ns_get32/ns_put32");
    CHECK(inet_network("127.0.0.1") == 0x7f000001u, "inet_network");
    unsigned char dn[64];
    int clen = dn_comp("www.example.com", dn, sizeof dn, NULL, NULL);
    CHECK(clen > 0, "dn_comp");
    char dnbuf[64];
    CHECK(dn_expand(dn, dn + clen, dn, dnbuf, sizeof dnbuf) == clen &&
          strcmp(dnbuf, "www.example.com") == 0, "dn_comp/dn_expand");

    /* System identification/configuration */
    struct utsname un;
    memset(&un, 0, sizeof un);
    CHECK(uname(&un) == 0 && un.sysname[0] != '\0' && un.machine[0] != '\0',
          "uname");
    (void)gethostid();
    (void)issetugid();
    CHECK(confstr(_CS_PATH, buf, sizeof buf) > 0 &&
          strstr(buf, "/bin") != NULL, "confstr");
    CHECK(pathconf("/", _PC_NAME_MAX) > 0 &&
          fpathconf(0, _PC_PATH_MAX) > 0, "pathconf");

    /* Signal compatibility helpers */
    sigset_t s1, s2, sd;
    sigemptyset(&s1);
    sigaddset(&s1, SIGUSR1);
    sigemptyset(&s2);
    sigaddset(&s2, SIGTERM);
    CHECK(sigorset(&sd, &s1, &s2) == 0 && sigismember(&sd, SIGUSR1) &&
          sigismember(&sd, SIGTERM), "sigorset");
    CHECK(sigandset(&sd, &s1, &s2) == 0 && sigisemptyset(&sd), "sigandset");
    CHECK(sigisemptyset(&sd), "sigisemptyset");
    CHECK(kill(getpid(), 0) == 0, "kill");
    CHECK(killpg(getpgrp(), 0) == 0, "killpg");
    void (*oldh)(int) = bsd_signal(SIGUSR1, sig_usr1);
    CHECK(oldh != SIG_ERR, "bsd_signal");
    bsd_signal(SIGUSR1, SIG_DFL);
    oldh = sigset(SIGUSR1, SIG_IGN);
    CHECK(oldh != SIG_ERR, "sigset");
    sigset(SIGUSR1, SIG_DFL);
    CHECK(sigignore(SIGUSR1) == 0, "sigignore");
    signal(SIGUSR1, SIG_DFL);
    CHECK(sighold(SIGUSR1) == 0 && sigrelse(SIGUSR1) == 0, "sighold/relse");
    CHECK(siginterrupt(SIGUSR1, 1) == 0, "siginterrupt");
    oldh = __sysv_signal(SIGUSR2, SIG_IGN);
    CHECK(oldh != SIG_ERR, "__sysv_signal");
    __sysv_signal(SIGUSR2, SIG_DFL);
    CHECK(strstr(strsignal(SIGUSR1), "User") != NULL, "strsignal");
    sigset_t qm, oldm;
    sigemptyset(&qm);
    sigaddset(&qm, SIGUSR1);
    CHECK(sigprocmask(SIG_BLOCK, &qm, &oldm) == 0, "block sigqueue");
    union sigval sv;
    sv.sival_int = 123;
    CHECK(sigqueue(getpid(), SIGUSR1, sv) == 0, "sigqueue");
    siginfo_t qsi;
    memset(&qsi, 0, sizeof qsi);
    CHECK(sigtimedwait(&qm, &qsi, NULL) == SIGUSR1 &&
          qsi.si_value.sival_int == 123, "sigqueue value");
    sigprocmask(SIG_SETMASK, &oldm, NULL);

    /* select and wait variants */
    int pfd[2];
    CHECK(pipe(pfd) == 0, "pipe select");
    if (pfd[0] >= 0) {
        fd_set rfds;
        struct timeval tv = {0, 0};
        FD_ZERO(&rfds);
        FD_SET(pfd[0], &rfds);
        CHECK(select(pfd[0] + 1, &rfds, NULL, NULL, &tv) == 0, "select empty");
        write(pfd[1], "x", 1);
        FD_ZERO(&rfds);
        FD_SET(pfd[0], &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = 0;
        CHECK(select(pfd[0] + 1, &rfds, NULL, NULL, &tv) == 1 &&
              FD_ISSET(pfd[0], &rfds), "select ready");
        close(pfd[0]);
        close(pfd[1]);
    }

    pid_t pid = fork();
    if (pid == 0)
        _exit(7);
    if (pid > 0) {
        int st = 0;
        struct rusage ru;
        memset(&ru, 0, sizeof ru);
        CHECK(wait3(&st, 0, &ru) == pid && WIFEXITED(st) &&
              WEXITSTATUS(st) == 7, "wait3");
    }
    pid = fork();
    if (pid == 0)
        _exit(8);
    if (pid > 0) {
        int st = 0;
        struct rusage ru;
        memset(&ru, 0, sizeof ru);
        CHECK(wait4(pid, &st, 0, &ru) == pid && WIFEXITED(st) &&
              WEXITSTATUS(st) == 8, "wait4");
    }
    pid = fork();
    if (pid == 0)
        _exit(9);
    if (pid > 0) {
        siginfo_t si;
        memset(&si, 0, sizeof si);
        CHECK(waitid(P_PID, (id_t)pid, &si, WEXITED) == 0 &&
              si.si_pid == pid && si.si_status == 9, "waitid");
    }

    /* Time compatibility functions */
    CHECK(difftime(10, 4) == 6.0, "difftime");
    CHECK(clock() >= 0, "clock");
    struct timespec res;
    CHECK(clock_getres(CLOCK_REALTIME, &res) == 0, "clock_getres");
    struct timespec now;
    memset(&now, 0, sizeof now);
    errno = 0;
    CHECK(clock_settime((clockid_t)-1, &now) == -1 &&
          (errno == EINVAL || errno == EPERM), "clock_settime invalid");
    struct timespec sleep_req = {0, 1000000};
    CHECK(clock_nanosleep(CLOCK_MONOTONIC, 0, &sleep_req, NULL) == 0,
          "clock_nanosleep");
    struct tms tms;
    CHECK(times(&tms) > 0, "times");
    time_t zero = 0;
    struct tm *gt = gmtime(&zero);
    CHECK(gt != NULL, "gmtime for asctime");
    if (gt != NULL) {
        char *as = asctime(gt);
        CHECK(as != NULL && strstr(as, "1970") != NULL, "asctime");
        char abuf[32];
        CHECK(asctime_r(gt, abuf) == abuf && strstr(abuf, "1970") != NULL,
              "asctime_r");
    }
    CHECK(ctime(&zero) != NULL, "ctime");
    CHECK(ctime_r(&zero, buf) == buf && strstr(buf, "1970") != NULL,
          "ctime_r");

    char tpath[] = "/tmp/keel-legacy-XXXXXX";
    int tfd = mkstemp(tpath);
    if (tfd >= 0) {
        close(tfd);
        struct utimbuf ub;
        ub.actime = 12345;
        ub.modtime = 23456;
        CHECK(utime(tpath, &ub) == 0, "utime");
        struct stat st;
        CHECK(stat(tpath, &st) == 0 && st.st_atim.tv_sec == 12345 &&
              st.st_mtim.tv_sec == 23456, "utime values");
        unlink(tpath);
    }

    /* posix_close */
    CHECK(pipe(pfd) == 0, "pipe posix_close");
    if (pfd[0] >= 0) {
        CHECK(posix_close(pfd[0], 0) == 0, "posix_close");
        close(pfd[1]);
    }

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("legacy extra ok");
    return 0;
}
