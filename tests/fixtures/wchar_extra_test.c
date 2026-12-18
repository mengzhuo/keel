/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <ctype.h>
#include <errno.h>
#include <locale.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <uchar.h>
#include <wchar.h>
#include <wctype.h>

extern int __isalnum_l(int, locale_t);
extern int __isalpha_l(int, locale_t);
extern int __isblank_l(int, locale_t);
extern int __iscntrl_l(int, locale_t);
extern int __isdigit_l(int, locale_t);
extern int __isgraph_l(int, locale_t);
extern int __islower_l(int, locale_t);
extern int __isprint_l(int, locale_t);
extern int __ispunct_l(int, locale_t);
extern int __isspace_l(int, locale_t);
extern int __isupper_l(int, locale_t);
extern int __isxdigit_l(int, locale_t);
extern int __iswalnum_l(wint_t, locale_t);
extern int __iswalpha_l(wint_t, locale_t);
extern int __iswblank_l(wint_t, locale_t);
extern int __iswcntrl_l(wint_t, locale_t);
extern int __iswdigit_l(wint_t, locale_t);
extern int __iswgraph_l(wint_t, locale_t);
extern int __iswlower_l(wint_t, locale_t);
extern int __iswprint_l(wint_t, locale_t);
extern int __iswpunct_l(wint_t, locale_t);
extern int __iswspace_l(wint_t, locale_t);
extern int __iswupper_l(wint_t, locale_t);
extern int __iswxdigit_l(wint_t, locale_t);
extern int __iswctype_l(wint_t, wctype_t, locale_t);
extern wint_t __towlower_l(wint_t, locale_t);
extern wint_t __towupper_l(wint_t, locale_t);
extern wint_t __towctrans_l(wint_t, wctrans_t, locale_t);
extern wctype_t __wctype_l(const char *, locale_t);
extern wctrans_t __wctrans_l(const char *, locale_t);
extern size_t __wcsftime_l(wchar_t *, size_t, const wchar_t *, const struct tm *, locale_t);
extern int __wcscoll_l(const wchar_t *, const wchar_t *, locale_t);
extern size_t __wcsxfrm_l(wchar_t *, const wchar_t *, size_t, locale_t);

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int near(double a, double b, double eps)
{
    double d = a - b;
    if (d < 0)
        d = -d;
    return d <= eps;
}

static int call_vswscanf(const wchar_t *s, const wchar_t *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int r = vswscanf(s, fmt, ap);
    va_end(ap);
    return r;
}

int main(void)
{
    wchar_t buf[128];
    wchar_t src[32] = L"foo";
    CHECK(wcscat(src, L"bar") == src && wcscmp(src, L"foobar") == 0, "wcscat");
    CHECK(wcsncat(src, L"baz", 2) == src && wcscmp(src, L"foobarba") == 0,
          "wcsncat");
    CHECK(wcsncmp(L"abc", L"abd", 3) < 0 && wcsncmp(L"abc", L"abd", 2) == 0,
          "wcsncmp");
    CHECK(wcscasecmp(L"AbC", L"aBc") == 0 && wcscasecmp(L"a", L"B") < 0,
          "wcscasecmp");
    CHECK(wcsncasecmp(L"AbC", L"aBd", 2) == 0 &&
          wcsncasecmp(L"AbC", L"aBd", 3) < 0, "wcsncasecmp");
    CHECK(wcscoll(L"abc", L"abc") == 0 && wcscoll(L"abc", L"abd") < 0,
          "wcscoll");
    locale_t loc = (locale_t)0;
    CHECK(wcscoll_l(L"abc", L"abd", loc) < 0, "wcscoll_l");
    CHECK(wcscasecmp_l(L"ABC", L"abc", loc) == 0, "wcscasecmp_l");
    CHECK(wcsncasecmp_l(L"ABC", L"abd", 2, loc) == 0, "wcsncasecmp_l");

    CHECK(wcscspn(L"abc:def", L":") == 3, "wcscspn");
    CHECK(wcsspn(L"aaabc", L"a") == 3, "wcsspn");
    CHECK(wcspbrk(L"abc:def", L":x") != NULL &&
          *wcspbrk(L"abc:def", L":x") == L':', "wcspbrk");
    CHECK(wcspbrk(L"abcdef", L":x") == NULL, "wcspbrk miss");
    CHECK(wcslen(L"hello") == 5, "wcslen");
    CHECK(wcsnlen(L"hello", 3) == 3 && wcsnlen(L"hello", 9) == 5, "wcsnlen");
    wchar_t *dup = wcsdup(L"duplicate");
    CHECK(dup != NULL && wcscmp(dup, L"duplicate") == 0, "wcsdup");
    free(dup);
    CHECK(wcswcs(L"hello world", L"world") != NULL, "wcswcs");
    wchar_t wm[8] = L"abcd";
    CHECK(wmemmove(wm + 1, wm, 3) == wm + 1 && wcscmp(wm, L"aabc") == 0,
          "wmemmove");
    CHECK(wmemcmp(L"abc", L"abc", 3) == 0 && wmemcmp(L"abc", L"abd", 3) < 0,
          "wmemcmp");
    wchar_t wcpy[8] = L"zzzzzzz";
    CHECK(wcpcpy(wcpy, L"hi") == wcpy + 2 && wcscmp(wcpy, L"hi") == 0,
          "wcpcpy");
    memset(wcpy, 0, sizeof wcpy);
    for (int i = 0; i < 8; i++) wcpy[i] = L'Z';
    CHECK(wcpncpy(wcpy, L"hi", 5) == wcpy + 2 && wcscmp(wcpy, L"hi") == 0 &&
          wcpy[3] == 0 && wcpy[4] == 0 && wcpy[5] == L'Z', "wcpncpy");

    CHECK(wcswidth(L"abc", 3) == 3, "wcswidth ascii");
    CHECK(wcswidth(L"a\u4e00", 2) == 3, "wcswidth wide");
    CHECK(wcswidth(L"a\x01", 2) == -1, "wcswidth control");

    wchar_t toks[] = L"  one two  three ";
    wchar_t *save = NULL;
    CHECK(wcscmp(wcstok(toks, L" ", &save), L"one") == 0, "wcstok 1");
    CHECK(wcscmp(wcstok(NULL, L" ", &save), L"two") == 0, "wcstok 2");
    CHECK(wcscmp(wcstok(NULL, L" ", &save), L"three") == 0, "wcstok 3");
    CHECK(wcstok(NULL, L" ", &save) == NULL, "wcstok end");
    CHECK(wcstok(NULL, L" ", NULL) == NULL, "wcstok null state");

    CHECK(wcsxfrm(NULL, L"abc", 0) == 3, "wcsxfrm size");
    CHECK(wcsxfrm(buf, L"abc", 128) == 3 && wcscmp(buf, L"abc") == 0,
          "wcsxfrm copy");
    CHECK(wcsxfrm_l(buf, L"xyz", 128, loc) == 3 && wcscmp(buf, L"xyz") == 0,
          "wcsxfrm_l");
    CHECK(__wcscoll_l(L"a", L"b", loc) < 0, "__wcscoll_l");
    CHECK(__wcsxfrm_l(buf, L"uvw", 128, loc) == 3 &&
          wcscmp(buf, L"uvw") == 0, "__wcsxfrm_l");

    wchar_t *end = NULL;
    CHECK(near(wcstod(L"1.5xyz", &end), 1.5, 1e-12) && *end == L'x',
          "wcstod");
    end = NULL;
    CHECK(near(wcstof(L"2.25", &end), 2.25, 1e-6) && *end == 0, "wcstof");
    end = NULL;
    CHECK(near((double)wcstold(L"3.5", &end), 3.5, 1e-12) && *end == 0,
          "wcstold");
    CHECK(wcstoimax(L"-42", NULL, 10) == -42, "wcstoimax");
    CHECK(wcstoumax(L"42", NULL, 10) == 42, "wcstoumax");

    CHECK(iswalpha(L'A') != 0 && iswdigit(L'5') != 0, "isw class");
    wctype_t wt = wctype("alpha");
    CHECK(wt != NULL && iswctype(L'A', wt) != 0 && iswctype(L'5', wt) == 0,
          "wctype/iswctype");
    CHECK(wctype("nosuchclass") == NULL && wctype(NULL) == NULL, "wctype null");
    CHECK(iswctype(L'A', NULL) == 0, "iswctype null");
    wctrans_t tr = wctrans("toupper");
    CHECK(tr != NULL && towctrans(L'a', tr) == L'A', "wctrans/towctrans");
    tr = wctrans("tolower");
    CHECK(tr != NULL && towctrans(L'Z', tr) == L'z', "wctrans lower");
    CHECK(wctrans("nosuch") == NULL && wctrans(NULL) == NULL, "wctrans null");
    CHECK(towctrans(L'a', NULL) == L'a', "towctrans null");
    CHECK(wctype_l("digit", loc) != NULL, "wctype_l");
    CHECK(wctrans_l("toupper", loc) != NULL, "wctrans_l");
    wctype_t wt_l = wctype_l("digit", loc);
    CHECK(iswctype_l(L'7', wt_l, loc) != 0, "iswctype_l");
    wctrans_t tr_l = wctrans_l("toupper", loc);
    CHECK(towctrans_l(L'a', tr_l, loc) == L'A', "towctrans_l");
    CHECK(towlower_l(L'B', loc) == L'b' && towupper_l(L'b', loc) == L'B',
          "towlower_l/towupper_l");
    CHECK(__towlower_l(L'B', loc) == L'b' &&
          __towupper_l(L'b', loc) == L'B', "__towlower_l/__towupper_l");
    wctrans_t tr_l2 = __wctrans_l("toupper", loc);
    CHECK(tr_l2 != NULL && __towctrans_l(L'a', tr_l2, loc) == L'A',
          "__towctrans_l");
    wctype_t wt_l2 = __wctype_l("digit", loc);
    CHECK(wt_l2 != NULL && __iswctype_l(L'5', wt_l2, loc) != 0,
          "__iswctype_l");
    CHECK(iswalnum_l(L'a', loc) != 0 && iswalpha_l(L'a', loc) != 0 &&
          iswblank_l(L' ', loc) != 0 && iswcntrl_l(L'\n', loc) != 0 &&
          iswdigit_l(L'9', loc) != 0 && iswgraph_l(L'!', loc) != 0 &&
          iswlower_l(L'a', loc) != 0 && iswprint_l(L' ', loc) != 0 &&
          iswpunct_l(L'!', loc) != 0 && iswspace_l(L' ', loc) != 0 &&
          iswupper_l(L'A', loc) != 0 && iswxdigit_l(L'f', loc) != 0,
          "isw*_l");

    CHECK(__isalnum_l('a', loc) != 0 && __isalpha_l('a', loc) != 0 &&
          __isblank_l(' ', loc) != 0 && __iscntrl_l('\n', loc) != 0 &&
          __isdigit_l('5', loc) != 0 && __isgraph_l('!', loc) != 0 &&
          __islower_l('a', loc) != 0 && __isprint_l(' ', loc) != 0 &&
          __ispunct_l('!', loc) != 0 && __isspace_l(' ', loc) != 0 &&
          __isupper_l('A', loc) != 0 && __isxdigit_l('f', loc) != 0,
          "__is*_l");
    CHECK(__iswalnum_l(L'a', loc) != 0 && __iswalpha_l(L'a', loc) != 0 &&
          __iswblank_l(L' ', loc) != 0 && __iswcntrl_l(L'\n', loc) != 0 &&
          __iswdigit_l(L'5', loc) != 0 && __iswgraph_l(L'!', loc) != 0 &&
          __iswlower_l(L'a', loc) != 0 && __iswprint_l(L' ', loc) != 0 &&
          __iswpunct_l(L'!', loc) != 0 && __iswspace_l(L' ', loc) != 0 &&
          __iswupper_l(L'A', loc) != 0 && __iswxdigit_l(L'f', loc) != 0,
          "__isw*_l");
    CHECK(isalnum_l('a', loc) != 0 && isalpha_l('a', loc) != 0 &&
          isblank_l(' ', loc) != 0 && iscntrl_l('\n', loc) != 0 &&
          isdigit_l('9', loc) != 0 && isgraph_l('!', loc) != 0 &&
          islower_l('a', loc) != 0 && isprint_l(' ', loc) != 0 &&
          ispunct_l('!', loc) != 0 && isspace_l(' ', loc) != 0 &&
          isupper_l('A', loc) != 0 && isxdigit_l('f', loc) != 0,
          "is*_l");
    CHECK(tolower_l('A', loc) == 'a' && toupper_l('a', loc) == 'A',
          "tolower_l/toupper_l");
    CHECK(toascii(0x141) == 0x41, "toascii");

    /* wcsftime and wcsftime_l */
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    tm.tm_year = 100;
    tm.tm_mon = 0;
    tm.tm_mday = 1;
    tm.tm_hour = 12;
    tm.tm_isdst = 0;
    errno = 0;
    size_t fn = wcsftime(buf, 128, L"%Y-%m-%d", &tm);
    CHECK(fn > 0 && wcsstr(buf, L"2000") != NULL, "wcsftime");
    fn = wcsftime_l(buf, 128, L"%Y", &tm, loc);
    CHECK(fn > 0 && wcsstr(buf, L"2000") != NULL, "wcsftime_l");
    fn = __wcsftime_l(buf, 128, L"%Y", &tm, loc);
    CHECK(fn > 0 && wcsstr(buf, L"2000") != NULL, "__wcsftime_l");
    CHECK(wcsftime(buf, 4, L"%Y-%m-%d", &tm) == 0, "wcsftime too small");

    /* Multibyte state conversions */
    mbstate_t st;
    memset(&st, 0, sizeof st);
    CHECK(mbsinit(&st) != 0, "mbsinit");
    CHECK(mblen("A", 1) == 1, "mblen");
    wchar_t wc = 0;
    CHECK(mbtowc(&wc, "A", 1) == 1 && wc == L'A', "mbtowc");
    CHECK(mbtowc(NULL, NULL, 0) == 0, "mbtowc reset");
    CHECK(mbrlen("A", 1, &st) == 1, "mbrlen");
    memset(&st, 0, sizeof st);
    const char *utf8 = "ab\xe2\x82\xacx";
    wchar_t wout[16];
    const char *sp = utf8;
    size_t n = mbsnrtowcs(wout, &sp, 6, 16, &st);
    CHECK(n == 4 && wout[0] == L'a' && wout[1] == L'b' &&
          wout[2] == 0x20ac && wout[3] == L'x', "mbsnrtowcs");
    const char *sp2 = "abc";
    wchar_t wout2[8];
    n = mbsnrtowcs(wout2, &sp2, 3, 8, NULL);
    CHECK(n == 3 && wout2[0] == L'a' && wout2[2] == L'c', "mbsnrtowcs count");
    const wchar_t *wsrc = L"A\x20ac" L"B";
    char mbout[16];
    const wchar_t *wp = wsrc;
    n = wcsnrtombs(mbout, &wp, 2, sizeof mbout, NULL);
    CHECK(n == 4 && memcmp(mbout, "A\xe2\x82\xac", 4) == 0, "wcsnrtombs");

    char16_t c16 = 0;
    char32_t c32 = 0;
    char mb[8];
    memset(&st, 0, sizeof st);
    CHECK(mbrtoc16(&c16, "A", 1, &st) == 1 && c16 == u'A', "mbrtoc16 ascii");
    CHECK(mbrtoc32(&c32, "A", 1, &st) == 1 && c32 == U'A', "mbrtoc32 ascii");
    memset(&st, 0, sizeof st);
    CHECK(c16rtomb(mb, 0x20ac, &st) == 3 &&
          (unsigned char)mb[0] == 0xe2 && (unsigned char)mb[1] == 0x82 &&
          (unsigned char)mb[2] == 0xac, "c16rtomb euro");
    CHECK(c32rtomb(mb, 0x1f600, &st) == 4 && (unsigned char)mb[0] == 0xf0,
          "c32rtomb emoji");
    CHECK(mbrtoc32(&c32, "\xf0\x9f\x98\x80", 4, &st) == 4 &&
          c32 == 0x1f600, "mbrtoc32 emoji");
    /* UTF-16 surrogate pair through c16rtomb */
    memset(&st, 0, sizeof st);
    CHECK(c16rtomb(mb, 0xd83d, &st) == 0, "c16rtomb high surrogate");
    CHECK(c16rtomb(mb, 0xde00, &st) == 4 && (unsigned char)mb[0] == 0xf0 &&
          (unsigned char)mb[3] == 0x80, "c16rtomb low surrogate");

    /* Wide stdio */
    FILE *f = tmpfile();
    CHECK(f != NULL, "tmpfile");
    if (f) {
        CHECK(fputwc(L'A', f) == L'A', "fputwc");
        CHECK(fputws(L"BC\n", f) >= 0, "fputws");
        CHECK(fflush(f) == 0, "fflush wide");
        rewind(f);
        wchar_t line[32];
        CHECK(fgetws(line, 32, f) == line && wcscmp(line, L"ABC\n") == 0,
              "fgetws");
        CHECK(fgetws(line, 32, f) == NULL, "fgetws eof");
        rewind(f);
        CHECK(fgetwc(f) == L'A', "fgetwc");
        CHECK(ungetwc(L'Z', f) == L'Z', "ungetwc");
        CHECK(fgetwc(f) == L'Z', "ungetwc read back");
        CHECK(ungetwc(WEOF, f) == WEOF, "ungetwc WEOF");
        fclose(f);
    }

    {
        wchar_t *wbuf = NULL;
        size_t wlen = 0;
        FILE *wf = open_wmemstream(&wbuf, &wlen);
        CHECK(wf != NULL, "open_wmemstream");
        if (wf) {
            CHECK(fputws(L"hi ", wf) >= 0, "fputws wmem");
            CHECK(fputwc(0x20ac, wf) == (wint_t)0x20ac, "fputwc wmem");
            CHECK(fflush(wf) == 0, "fflush wmem");
            CHECK(wlen == 4 && wbuf != NULL && wbuf[0] == L'h' &&
                  wbuf[2] == L' ' && wbuf[3] == 0x20ac, "wmem content");
            CHECK(fclose(wf) == 0, "fclose wmem");
            free(wbuf);
        }
    }

    CHECK(swprintf(buf, 128, L"%d %ls", 42, L"ok") > 0 &&
          wcscmp(buf, L"42 ok") == 0, "swprintf");
    int a = 0, b = 0;
    CHECK(swscanf(L"12 34", L"%d %d", &a, &b) == 2 && a == 12 && b == 34,
          "swscanf");
    a = 0;
    CHECK(call_vswscanf(L"77", L"%d", &a) == 1 && a == 77, "vswscanf");
    CHECK(swscanf(NULL, L"%d", &a) == -1, "swscanf null");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("wchar extra ok");
    return 0;
}
