/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <errno.h>
#include <fcntl.h>
#include <locale.h>
#include <monetary.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdio_ext.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wchar.h>

extern int fpurge(FILE *);
extern int __fputwc_unlocked(wint_t, FILE *);
extern int __fgetwc_unlocked(FILE *);
extern FILE *fopen64(const char *, const char *);
extern void setlinebuf(FILE *);
extern int _IO_getc(FILE *);
extern int _IO_putc(int, FILE *);
extern int _IO_getc_unlocked(FILE *);
extern int _IO_putc_unlocked(int, FILE *);
extern int _IO_feof_unlocked(FILE *);
extern int _IO_ferror_unlocked(FILE *);
extern int __uflow(FILE *);
extern int __getdelim(char **, size_t *, int, FILE *);
extern int __isoc99_vsscanf(const char *, const char *, va_list);
extern int __isoc99_vswscanf(const wchar_t *, const wchar_t *, va_list);
extern int __isoc99_vfscanf(FILE *, const char *, va_list);
extern int __isoc99_vfwscanf(FILE *, const wchar_t *, va_list);
extern int __isoc99_sscanf(const char *, const char *, ...);
extern int __isoc99_swscanf(const wchar_t *, const wchar_t *, ...);
extern int __isoc99_fscanf(FILE *, const char *, ...);
extern int __isoc99_fwscanf(FILE *, const wchar_t *, ...);
extern int __isoc99_scanf(const char *, ...);
extern int __isoc99_wscanf(const wchar_t *, ...);
extern int __isoc99_vscanf(const char *, va_list);
extern int __isoc99_vwscanf(const wchar_t *, va_list);

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int call_vsscanf(const char *s, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = __isoc99_vsscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vswscanf(const wchar_t *s, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = __isoc99_vswscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vwprintf(const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vwprintf(fmt, ap);
    va_end(ap);
    return r;
}

static int call_vwscanf(const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vwscanf(fmt, ap);
    va_end(ap);
    return r;
}

static int call_vfscanf(FILE *f, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = __isoc99_vfscanf(f, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vfwscanf(FILE *f, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = __isoc99_vfwscanf(f, fmt, ap);
    va_end(ap);
    return r;
}

static int call_vfwscanf_stdin(const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vfwscanf(stdin, fmt, ap);
    va_end(ap);
    return r;
}

static int call_isoc_vscanf(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = __isoc99_vscanf(fmt, ap);
    va_end(ap);
    return r;
}

static int call_isoc_vwscanf(const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = __isoc99_vwscanf(fmt, ap);
    va_end(ap);
    return r;
}

static char scan_getwc[64];
static char scan_scanf[64];
static char scan_vscanf[64];
static char scan_vfscanf[64];

static void write_file(const char *path, const char *data)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        write(fd, data, strlen(data));
        close(fd);
    }
}

static int child_wide_stdin_stdout(void)
{
    FILE *f = freopen("/dev/null", "w", stdout);
    if (!f)
        return 1;
    if (putwchar(L'X') != L'X')
        return 2;
    if (putwchar_unlocked(L'Y') != L'Y')
        return 20;
    if (call_vwprintf(L"%d", 42) != 2)
        return 3;
    if (wprintf(L"%ls", L"ok") != 2)
        return 4;
    fflush(stdout);

    if (!freopen(scan_getwc, "r", stdin))
        return 5;
    if (getwchar() != L'A')
        return 6;
    if (getwchar_unlocked() != L'B')
        return 21;
    if (!freopen(scan_scanf, "r", stdin))
        return 7;
    int v = 0;
    if (wscanf(L"%d", &v) != 1 || v != 123)
        return 8;
    if (!freopen(scan_vscanf, "r", stdin))
        return 9;
    v = 0;
    if (call_vwscanf(L"%d", &v) != 1 || v != 456)
        return 10;
    if (!freopen(scan_vfscanf, "r", stdin))
        return 11;
    v = 0;
    if (fwscanf(stdin, L"%d", &v) != 1 || v != 789)
        return 12;
    if (!freopen(scan_vfscanf, "r", stdin))
        return 13;
    v = 0;
    if (call_vfwscanf_stdin(L"%d", &v) != 1 || v != 789)
        return 14;
    if (!freopen(scan_vfscanf, "r", stdin))
        return 15;
    v = 0;
    if (__isoc99_scanf("%d", &v) != 1 || v != 789)
        return 16;
    if (!freopen(scan_vfscanf, "r", stdin))
        return 17;
    v = 0;
    if (call_isoc_vscanf("%d", &v) != 1 || v != 789)
        return 18;
    if (!freopen(scan_vfscanf, "r", stdin))
        return 19;
    v = 0;
    if (__isoc99_wscanf(L"%d", &v) != 1 || v != 789)
        return 22;
    if (!freopen(scan_vfscanf, "r", stdin))
        return 23;
    v = 0;
    if (call_isoc_vwscanf(L"%d", &v) != 1 || v != 789)
        return 24;
    return 0;
}

int main(void)
{
    char path[] = "/tmp/keel-stdio-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0, "mkstemp");
    if (fd >= 0)
        close(fd);

    /* Unlocked narrow stdio */
    FILE *f = tmpfile();
    CHECK(f != NULL, "tmpfile unlocked");
    if (f) {
        CHECK(fputc_unlocked('A', f) == 'A', "fputc_unlocked");
        CHECK(fputs_unlocked("BC", f) >= 0, "fputs_unlocked");
        CHECK(fflush_unlocked(f) == 0, "fflush_unlocked");
        rewind(f);
        CHECK(fgetc_unlocked(f) == 'A', "fgetc_unlocked");
        char buf[16] = {0};
        CHECK(fgets_unlocked(buf, sizeof buf, f) == buf &&
              strcmp(buf, "BC") == 0, "fgets_unlocked");
        CHECK(feof_unlocked(f) != 0, "feof_unlocked after eof");
        clearerr_unlocked(f);
        CHECK(feof_unlocked(f) == 0, "clearerr_unlocked");
        CHECK(ferror_unlocked(f) == 0, "ferror_unlocked");
        CHECK(fileno_unlocked(f) >= 0, "fileno_unlocked");
        rewind(f);
        CHECK(fread_unlocked(buf, 1, 2, f) == 2 && memcmp(buf, "AB", 2) == 0,
              "fread_unlocked");
        CHECK(fwrite_unlocked("XY", 1, 2, f) == 2, "fwrite_unlocked");
        fclose(f);
    }

    /* fgetln and getdelim */
    f = tmpfile();
    CHECK(f != NULL, "tmpfile fgetln");
    if (f) {
        fputs("line1\nline2\n", f);
        rewind(f);
        size_t len = 0;
        char *line = fgetln(f, &len);
        CHECK(line != NULL && len == 6 && memcmp(line, "line1\n", 6) == 0,
              "fgetln line1");
        line = fgetln(f, &len);
        CHECK(line != NULL && len == 6 && memcmp(line, "line2\n", 6) == 0,
              "fgetln line2");
        CHECK(fgetln(f, &len) == NULL && len == 0, "fgetln eof");
        rewind(f);
        char *dl = NULL;
        size_t dcap = 0;
        ssize_t dn = __getdelim(&dl, &dcap, '\n', f);
        CHECK(dn == 6 && dl != NULL && memcmp(dl, "line1\n", 6) == 0,
              "__getdelim");
        free(dl);
        fclose(f);
    }

    /* getw/putw and byte-wide getwc/putwc/__uflow/fpurge */
    f = tmpfile();
    CHECK(f != NULL, "tmpfile getw");
    if (f) {
        CHECK(putw(0x12345678, f) == 0, "putw");
        rewind(f);
        CHECK(getw(f) == 0x12345678, "getw");
        fclose(f);
    }
    f = tmpfile();
    if (f) {
        CHECK(putwc(L'Q', f) == (wint_t)L'Q', "putwc");
        rewind(f);
        CHECK(getwc(f) == (wint_t)L'Q', "getwc");
        fclose(f);
    }
    f = tmpfile();
    if (f) {
        fputc('Z', f);
        rewind(f);
        CHECK(__uflow(f) == 'Z', "__uflow");
        fpurge(f);
        fclose(f);
    }

    /* Wide unlocked stdio */
    f = tmpfile();
    CHECK(f != NULL, "tmpfile wide unlocked");
    if (f) {
        CHECK(fputwc_unlocked(L'A', f) == L'A', "fputwc_unlocked");
        CHECK(fputws_unlocked(L"BC", f) >= 0, "fputws_unlocked");
        CHECK(putwc_unlocked(L'D', f) == (wint_t)L'D', "putwc_unlocked");
        CHECK(__fputwc_unlocked(L'E', f) == L'E', "__fputwc_unlocked");
        CHECK(fflush_unlocked(f) == 0, "fflush wide unlocked");
        rewind(f);
        CHECK(fgetwc_unlocked(f) == L'A', "fgetwc_unlocked");
        CHECK(getwc_unlocked(f) == L'B', "getwc_unlocked");
        CHECK(__fgetwc_unlocked(f) == L'C', "__fgetwc_unlocked");
        wchar_t wline[8];
        CHECK(fgetws_unlocked(wline, 8, f) == wline &&
              wcscmp(wline, L"DE") == 0, "fgetws_unlocked");
        fclose(f);
    }

    /* setbuf/setbuffer/freopen/fopen64/fwide */
    FILE *fp = fopen64(path, "w+");
    CHECK(fp != NULL, "fopen64");
    if (fp) {
        setbuf(fp, NULL);
        fputs("buffered", fp);
        fclose(fp);
    }
    fp = fopen(path, "r");
    CHECK(fp != NULL, "fopen after setbuf");
    if (fp) {
        char sbuf[16];
        char line[32] = {0};
        setbuffer(fp, sbuf, sizeof sbuf);
        CHECK(fgets(line, sizeof line, fp) == line &&
              strcmp(line, "buffered") == 0, "setbuffer");
        fclose(fp);
    }
    fp = fopen("/dev/null", "w");
    CHECK(fp != NULL, "fopen for freopen");
    if (fp) {
        FILE *nf = freopen(path, "r", fp);
        CHECK(nf == fp, "freopen path");
        char line[32] = {0};
        CHECK(fgets(line, sizeof line, nf) == line &&
              strcmp(line, "buffered") == 0, "freopen content");
        CHECK(freopen(NULL, "r+", nf) == nf, "freopen null switch");
        CHECK(fputc('X', nf) == 'X', "freopen null write");
        fflush(nf);
        fclose(nf);
    }
    fp = tmpfile();
    if (fp) {
        (void)fwide(fp, 0);
        (void)fwide(fp, 1);
        fclose(fp);
    }
    fp = tmpfile();
    if (fp) {
        (void)fwide(fp, -1);
        fclose(fp);
    }

    /* IO aliases and line buffering */
    f = tmpfile();
    CHECK(f != NULL, "tmpfile IO aliases");
    if (f) {
        CHECK(_IO_putc('a', f) == 'a' && _IO_putc_unlocked('b', f) == 'b',
              "_IO_putc");
        fflush(f);
        rewind(f);
        CHECK(_IO_getc(f) == 'a' && _IO_getc_unlocked(f) == 'b',
              "_IO_getc");
        CHECK(_IO_getc(f) == EOF && _IO_feof_unlocked(f) != 0 &&
              _IO_ferror_unlocked(f) == 0, "_IO_feof_unlocked");
        setlinebuf(f);
        fclose(f);
    }

    /* stdio_ext queries */
    f = tmpfile();
    CHECK(f != NULL, "tmpfile stdio_ext");
    if (f) {
        fputs("abc", f);
        CHECK(__fbufsize(f) > 0, "__fbufsize");
        (void)__flbf(f);
        (void)__fpending(f);
        CHECK(__freadable(f) == 1, "__freadable");
        CHECK(__fwritable(f) == 1, "__fwritable");
        (void)__freading(f);
        CHECK(__fwriting(f) == 1, "__fwriting");
        __fpurge(f);
        CHECK(__fsetlocking(f, FSETLOCKING_QUERY) >= 0, "__fsetlocking");
        __fseterr(f);
        CHECK(ferror(f) != 0, "__fseterr");
        clearerr(f);
        _flushlbf();
        fclose(f);
    }
    f = tmpfile();
    if (f) {
        char big[2048];
        memset(big, 'A', sizeof big);
        CHECK(fwrite(big, 1, sizeof big, f) == sizeof big, "write readptr");
        rewind(f);
        CHECK(fgetc(f) == 'A', "seed read buffer");
        size_t ahead = __freadahead(f);
        size_t psz = 0;
        const char *rp = __freadptr(f, &psz);
        CHECK(ahead > 0 && rp != NULL && psz > 0, "__freadptr");
        if (rp != NULL && psz > 0)
            __freadptrinc(f, 1);
        CHECK(fgetc(f) == 'A', "read after ptrinc");
        fclose(f);
    }

    /* gets with stdin redirected */
    fp = fopen(path, "w");
    if (fp) {
        fputs("hello\n", fp);
        fclose(fp);
    }
    if (freopen(path, "r", stdin)) {
        char line[32] = {0};
        CHECK(gets(line) == line && strcmp(line, "hello") == 0, "gets");
        freopen(path, "r", stdin);
        CHECK(getchar_unlocked() == 'h', "getchar_unlocked");
        freopen("/dev/null", "r", stdin);
    }

    /* __isoc99_* scanf aliases */
    int a = 0;
    CHECK(__isoc99_sscanf("42", "%d", &a) == 1 && a == 42,
          "__isoc99_sscanf");
    a = 0;
    CHECK(call_vsscanf("43", "%d", &a) == 1 && a == 43, "__isoc99_vsscanf");
    a = 0;
    CHECK(__isoc99_swscanf(L"44", L"%d", &a) == 1 && a == 44,
          "__isoc99_swscanf");
    a = 0;
    CHECK(call_vswscanf(L"45", L"%d", &a) == 1 && a == 45,
          "__isoc99_vswscanf");
    f = tmpfile();
    if (f) {
        fputs("46", f);
        rewind(f);
        a = 0;
        CHECK(__isoc99_fscanf(f, "%d", &a) == 1 && a == 46,
              "__isoc99_fscanf");
        rewind(f);
        a = 0;
        CHECK(call_vfscanf(f, "%d", &a) == 1 && a == 46,
              "__isoc99_vfscanf");
        fclose(f);
    }
    f = tmpfile();
    if (f) {
        fputws(L"47", f);
        rewind(f);
        a = 0;
        CHECK(__isoc99_fwscanf(f, L"%d", &a) == 1 && a == 47,
              "__isoc99_fwscanf");
        rewind(f);
        a = 0;
        CHECK(call_vfwscanf(f, L"%d", &a) == 1 && a == 47,
              "__isoc99_vfwscanf");
        fclose(f);
    }

    /* strfmon_l and getdate */
    char money[64];
    ssize_t sm = strfmon_l(money, sizeof money, (locale_t)0, "%n", 1234.5);
    CHECK(sm > 0 && strcmp(money, "1234.50") == 0, "strfmon_l");

    char datepath[] = "/tmp/keel-date-XXXXXX";
    int dfd = mkstemp(datepath);
    if (dfd >= 0) {
        close(dfd);
        write_file(datepath, "%Y-%m-%d\n");
        setenv("DATEMSK", datepath, 1);
        struct tm *gt = getdate("2001-02-03");
        CHECK(gt != NULL && gt->tm_year == 101 && gt->tm_mon == 1 &&
              gt->tm_mday == 3 && getdate_err == 0, "getdate");
        CHECK(getdate("not-a-date") == NULL && getdate_err != 0,
              "getdate invalid");
        CHECK(getdate(NULL) == NULL && getdate_err == 1, "getdate null");
        unsetenv("DATEMSK");
        unlink(datepath);
    }

    /* putwchar/wprintf/vwprintf/getwchar/wscanf/vwscanf in a child */
    snprintf(scan_getwc, sizeof scan_getwc, "/tmp/keel-getwc-%d", (int)getpid());
    snprintf(scan_scanf, sizeof scan_scanf, "/tmp/keel-wscanf-%d", (int)getpid());
    snprintf(scan_vscanf, sizeof scan_vscanf, "/tmp/keel-vwscanf-%d", (int)getpid());
    snprintf(scan_vfscanf, sizeof scan_vfscanf, "/tmp/keel-fwscanf-%d", (int)getpid());
    write_file(scan_getwc, "AB");
    write_file(scan_scanf, "123");
    write_file(scan_vscanf, "456");
    write_file(scan_vfscanf, "789");
    fflush(stdout);
    pid_t pid = fork();
    if (pid == 0)
        exit(child_wide_stdin_stdout());
    if (pid > 0) {
        int status = 0;
        int wr = waitpid(pid, &status, 0);
        if (!(wr == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0)) {
            printf("wide child status=%d exited=%d code=%d\n", wr,
                   WIFEXITED(status), WEXITSTATUS(status));
        }
        CHECK(wr == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0,
              "wide stdio child");
    } else {
        CHECK(0, "fork wide stdio child");
    }
    unlink(scan_getwc);
    unlink(scan_scanf);
    unlink(scan_vscanf);
    unlink(scan_vfscanf);
    unlink(path);

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("stdio extra ok");
    return 0;
}
