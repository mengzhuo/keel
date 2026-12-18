/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int call_vprintf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vprintf(fmt, ap);
    va_end(ap);
    return r;
}

static int call_vfprintf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vsprintf(char *buf, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vsprintf(buf, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vdprintf(int fd, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vdprintf(fd, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vasprintf(char **out, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vasprintf(out, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vscanf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vscanf(fmt, ap);
    va_end(ap);
    return r;
}

int main(void)
{
    char *ap = NULL;
    int n = asprintf(&ap, "value=%d:%s", 42, "ok");
    CHECK(n == 11 && ap != NULL && strcmp(ap, "value=42:ok") == 0,
          "asprintf");
    free(ap);

    ap = NULL;
    n = call_vasprintf(&ap, "%s-%d", "vas", 9);
    CHECK(n == 5 && ap != NULL && strcmp(ap, "vas-9") == 0,
          "vasprintf");
    free(ap);

    char sbuf[32];
    n = call_vsprintf(sbuf, "%s:%d", "vs", 7);
    CHECK(n == 4 && strcmp(sbuf, "vs:7") == 0, "vsprintf");

    FILE *f = tmpfile();
    CHECK(f != NULL, "tmpfile");
    if (f) {
        CHECK(call_vfprintf(f, "%s=%d", "vf", 3) == 4, "vfprintf");
        fflush(f);
        rewind(f);
        char rbuf[16] = {0};
        size_t got = fread(rbuf, 1, sizeof rbuf - 1, f);
        CHECK(got == 4 && strcmp(rbuf, "vf=3") == 0, "vfprintf content");
        fclose(f);
    }

    char path[] = "/tmp/keel-stdio-cov-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0, "mkstemp");
    if (fd >= 0) {
        CHECK(dprintf(fd, "%s", "dprintf") == 7, "dprintf");
        CHECK(call_vdprintf(fd, ":%d", 7) == 2, "vdprintf");
        lseek(fd, 0, SEEK_SET);
        char rbuf[32] = {0};
        ssize_t got = read(fd, rbuf, sizeof rbuf - 1);
        CHECK(got == 9 && strcmp(rbuf, "dprintf:7") == 0,
              "dprintf content");
        close(fd);
        unlink(path);
    }

    f = tmpfile();
    CHECK(f != NULL, "tmpfile unlocked");
    if (f) {
        CHECK(putc_unlocked('A', f) == 'A', "putc_unlocked A");
        CHECK(putc_unlocked('B', f) == 'B', "putc_unlocked B");
        fflush(f);
        rewind(f);
        CHECK(getc_unlocked(f) == 'A', "getc_unlocked A");
        CHECK(getc_unlocked(f) == 'B', "getc_unlocked B");
        CHECK(getc_unlocked(f) == EOF, "getc_unlocked EOF");
        fclose(f);
    }

    char *mbuf = NULL;
    size_t msize = 0;
    FILE *m = open_memstream(&mbuf, &msize);
    CHECK(m != NULL, "open_memstream");
    if (m) {
        CHECK(fwrite("hello", 1, 5, m) == 5, "open_memstream write");
        fflush(m);
        CHECK(mbuf != NULL && msize == 5 && memcmp(mbuf, "hello", 5) == 0,
              "open_memstream flush");
        CHECK(fclose(m) == 0, "open_memstream close");
        CHECK(mbuf != NULL && msize == 5 && memcmp(mbuf, "hello", 5) == 0,
              "open_memstream close content");
        free(mbuf);
    }

    FILE *p = popen("printf popen-ok", "r");
    CHECK(p != NULL, "popen");
    if (p) {
        char pbuf[32] = {0};
        size_t got = fread(pbuf, 1, sizeof pbuf - 1, p);
        int status = pclose(p);
        CHECK(got == 8 && strcmp(pbuf, "popen-ok") == 0, "popen output");
        CHECK(WIFEXITED(status) && WEXITSTATUS(status) == 0, "pclose status");
    }

    char inpath1[] = "/tmp/keel-scan-cov-XXXXXX";
    int ifd1 = mkstemp(inpath1);
    CHECK(ifd1 >= 0, "mkstemp input1");
    if (ifd1 >= 0) {
        CHECK(write(ifd1, "123 alpha\n", 10) == 10, "write input1");
        close(ifd1);
        FILE *in = freopen(inpath1, "r", stdin);
        CHECK(in != NULL, "freopen stdin1");
        int v = 0;
        char w[32] = {0};
        CHECK(scanf("%d %31s", &v, w) == 2 && v == 123 &&
              strcmp(w, "alpha") == 0, "scanf");
        unlink(inpath1);
    }

    char inpath2[] = "/tmp/keel-scan-cov-XXXXXX";
    int ifd2 = mkstemp(inpath2);
    CHECK(ifd2 >= 0, "mkstemp input2");
    if (ifd2 >= 0) {
        CHECK(write(ifd2, "456 beta\n", 9) == 9, "write input2");
        close(ifd2);
        FILE *in = freopen(inpath2, "r", stdin);
        CHECK(in != NULL, "freopen stdin2");
        int v = 0;
        char w[32] = {0};
        CHECK(call_vscanf("%d %31s", &v, w) == 2 && v == 456 &&
              strcmp(w, "beta") == 0, "vscanf");
        unlink(inpath2);
    }

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }

    CHECK(call_vprintf("%s", "stdio coverage ") == 15, "vprintf");
    CHECK(putchar('o') == 'o', "putchar");
    CHECK(putchar_unlocked('k') == 'k', "putchar_unlocked");
    CHECK(putchar('\n') == '\n', "putchar newline");
    return failures ? 1 : 0;
}
