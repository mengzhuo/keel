/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <stdlib.h>
#include <errno.h>
#include <pthread.h>
#include <sys/statfs.h>
#include <sys/sysinfo.h>
#include <sys/io.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/cachectl.h>
#include <resolv.h>
#include <utmp.h>
#include <netdb.h>
#include <pwd.h>
#include <grp.h>
#include <glob.h>
#include <ftw.h>
#include <wordexp.h>
#include <fts.h>
#include <monetary.h>
#include <wchar.h>
#include <wctype.h>
#include <time.h>
#include <dlfcn.h>
#include <crypt.h>
#include <limits.h>
#include <aio.h>
#include <getopt.h>
#include <poll.h>
#include <regex.h>
#include <nl_types.h>
#include <semaphore.h>
#include <fenv.h>
#include <math.h>
#include <strings.h>
#include <fnmatch.h>
#include <iconv.h>

struct memcookie { char data[64]; size_t len, pos; };
static ssize_t mc_read(void *c, char *b, size_t n) {
    struct memcookie *m = c;
    size_t left = m->len - m->pos;
    if (n > left) n = left;
    memcpy(b, m->data + m->pos, n);
    m->pos += n;
    return n;
}
static ssize_t mc_write(void *c, const char *b, size_t n) {
    struct memcookie *m = c;
    if (m->pos + n > sizeof(m->data)) return -1;
    memcpy(m->data + m->pos, b, n);
    m->pos += n;
    if (m->pos > m->len) m->len = m->pos;
    return n;
}
static int mc_seek(void *c, off_t *o, int w) {
    struct memcookie *m = c;
    off_t base = w == SEEK_SET ? 0 : w == SEEK_CUR ? (off_t)m->pos : (off_t)m->len;
    if (base + *o < 0) return -1;
    m->pos = base + *o;
    *o = m->pos;
    return 0;
}
static int mc_close(void *c) { (void)c; return 0; }

static int fts_name_cmp(const FTSENT **a, const FTSENT **b)
{
    return strcmp((*a)->fts_name, (*b)->fts_name);
}

static int nftw_visits;
static int nftw_cb(const char *path, const struct stat *st, int type, struct FTW *ftw) {
    (void)path; (void)st; (void)type; (void)ftw;
    nftw_visits++;
    return 0;
}

static int phdr_objects;
static int phdr_cb(struct dl_phdr_info *info, size_t sz, void *data) {
    (void)info; (void)sz; (void)data;
    phdr_objects++;
    return 0;
}

static void *worker(void *arg) {
    (void)arg;
    return (void *)42;
}

static int failures;

#define CHECK(cond, msg) do { if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } } while (0)

/* Non-mem/str primitives must also stop at a mapping edge.  Put the input
   (or output) flush against a PROT_NONE page and check the result. */
static void guard_page_checks(void) {
    long ps = sysconf(_SC_PAGESIZE);
    char *area = mmap(NULL, 4 * ps, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (area == MAP_FAILED) { CHECK(0, "guard mmap"); return; }
    if (mprotect(area + 3 * ps, ps, PROT_NONE) != 0) {
        CHECK(0, "guard mprotect");
        munmap(area, 4 * ps);
        return;
    }
    char *guard = area + 3 * ps;
    char *low = area + 64;

    /* Wide strings ending at the guard. */
    size_t wn = 17;
    wchar_t *ws = (wchar_t *)(guard - (wn + 1) * sizeof(wchar_t));
    for (size_t i = 0; i < wn; i++) ws[i] = L'a';
    ws[wn] = 0;
    CHECK(wcslen(ws) == wn, "wcslen guard");
    CHECK(wcschr(ws, L'#') == NULL && wcschr(ws, 0) == ws + wn, "wcschr guard");
    CHECK(wcsrchr(ws, L'a') == ws + wn - 1 && wcsrchr(ws, 0) == ws + wn,
          "wcsrchr guard");
    CHECK(wcsstr(ws, L"aaa") == ws && wcsstr(ws, L"###") == NULL,
          "wcsstr guard");
    CHECK(wmemchr(ws, L'a', wn) == ws, "wmemchr guard");
    wchar_t *wd = (wchar_t *)low;
    CHECK(wmemcpy(wd, ws, wn + 1) == wd && wd[wn] == 0, "wmemcpy guard");
    CHECK(wmemset(wd, L'b', wn) == wd && wd[wn - 1] == L'b', "wmemset guard");

    /* Byte-string helpers whose inputs end at the guard. */
    size_t n = 15;
    char *s = guard - (n + 1);
    memset(s, 'a', n);
    s[n] = 0;
    memset(low, 'a', n);
    low[n] = 0;
    CHECK(strcasecmp(s, low) == 0 && strcasecmp(low, s) == 0,
          "strcasecmp guard");
    CHECK(strncasecmp(s, low, n) == 0, "strncasecmp guard");
    CHECK(strverscmp(s, low) == 0, "strverscmp guard");
    CHECK(strlcpy(low, s, n + 1) == n && low[n] == 0, "strlcpy guard");
    CHECK(memccpy(low, s, 'a', n) == low + 1, "memccpy guard");
    CHECK(strxfrm(low, s, n + 1) == n, "strxfrm guard");

    /* Tokenizer on a buffer that ends at the guard. */
    char *t = guard - 6;
    memcpy(t, "a,b,c", 6);
    CHECK(strtok(t, ",") != NULL && strtok(NULL, ",") != NULL &&
          strtok(NULL, ",") != NULL, "strtok guard");

    /* Parsers with the input flush against the guard. */
    char *num = guard - 6;
    memcpy(num, "12345", 6);
    int x = 0;
    CHECK(sscanf(num, "%d", &x) == 1 && x == 12345, "sscanf guard");
    CHECK(strtol(num, NULL, 10) == 12345, "strtol guard");
    CHECK(strtoul(num, NULL, 10) == 12345, "strtoul guard");
    char *dbl = guard - 4;
    memcpy(dbl, "1.5", 4);
    CHECK(strtod(dbl, NULL) == 1.5, "strtod guard");
    char *date = guard - 11;
    memcpy(date, "2012-03-11", 11);
    struct tm tm;
    memset(&tm, 0, sizeof tm);
    CHECK(strptime(date, "%Y-%m-%d", &tm) != NULL && tm.tm_mday == 11,
          "strptime guard");
    char *key = guard - 4;
    memcpy(key, "abc", 4);
    CHECK(crypt(key, "ab") != NULL, "crypt guard");

    /* A format string that ends at the guard, including a trailing '%'. */
    char *pf = guard - 2;
    pf[0] = '%';
    pf[1] = 0;
    char obuf[32];
    memset(&tm, 0, sizeof tm);
    CHECK(snprintf(obuf, sizeof obuf, pf) >= 0, "snprintf guard");
    (void)sscanf("1", pf, &x);
    (void)strftime(obuf, sizeof obuf, pf, &tm);
    (void)strptime("1", pf, &tm);

    /* iconv with a non-NUL-terminated input at the guard. */
    iconv_t cd = iconv_open("UTF-16LE", "UTF-8");
    if (cd != (iconv_t)-1) {
        char *in = guard - 3;
        memcpy(in, "abc", 3);
        char out[16];
        char *ip = in, *op = out;
        size_t il = 3, ol = sizeof out;
        CHECK(iconv(cd, &ip, &il, &op, &ol) == 0 && ip == in + 3 && ol == 10,
              "iconv guard");
        iconv_close(cd);
    }

    /* fmemopen + getline over a buffer ending at the guard. */
    char *m = guard - 12;
    memcpy(m, "line1\nline2\n", 12);
    FILE *f = fmemopen(m, 12, "r");
    if (f) {
        char *line = NULL;
        size_t cap = 0;
        ssize_t r1 = getline(&line, &cap, f);
        ssize_t r2 = getline(&line, &cap, f);
        CHECK(r1 == 6 && r2 == 6 && strcmp(line, "line2\n") == 0,
              "fmemopen getline guard");
        free(line);
        fclose(f);
    }

    /* Pattern compile/match with the pattern at the guard. */
    char *pat = guard - 6;
    memcpy(pat, "*.txt", 6);
    CHECK(fnmatch(pat, "a.txt", 0) == 0, "fnmatch guard");
    char *rp = guard - 7;
    memcpy(rp, "[0-9]+", 7);
    regex_t re;
    if (regcomp(&re, rp, REG_EXTENDED) == 0) {
        char *txt = guard - 4;
        memcpy(txt, "123", 4);
        CHECK(regexec(&re, txt, 0, NULL, 0) == 0, "regexec guard");
        regfree(&re);
    } else {
        CHECK(0, "regcomp guard");
    }

    munmap(area, 4 * ps);
}

int main(void) {
    struct statfs s;
    CHECK(statfs("/", &s) == 0, "statfs");
    int dfd = open("/", O_RDONLY | O_DIRECTORY);
    CHECK(dfd >= 0, "open /");
    if (dfd >= 0) {
        CHECK(fstatfs(dfd, &s) == 0, "fstatfs");
        char dbuf[1024];
        CHECK(posix_getdents(dfd, dbuf, sizeof(dbuf), 0) > 0, "posix_getdents");
        close(dfd);
    }

    struct sysinfo si;
    CHECK(sysinfo(&si) == 0, "sysinfo");

    char *p = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(p != MAP_FAILED, "mmap");
    if (p != MAP_FAILED) {
        char *q = mremap(p, 4096, 8192, 1);
        if (q == MAP_FAILED) {
            munmap(p, 4096);
        } else {
            munmap(q, 8192);
        }
        CHECK(q != MAP_FAILED, "mremap");
    }

    pthread_t t;
    if (pthread_create(&t, 0, worker, 0) == 0) {
        void *r = 0;
        int rc = pthread_timedjoin_np(t, &r, 0);
        CHECK(rc == 0 && r == (void *)42, "pthread_timedjoin_np");
    } else {
        puts("FAIL: pthread_create");
        failures++;
    }

    int pty = open("/dev/ptmx", O_RDWR);
    if (pty >= 0) {
        char name[64];
        CHECK(ptsname_r(pty, name, sizeof(name)) == 0, "ptsname_r");
        /* TIOCGPTN, not TIOCGWINSZ: the name must be /dev/pts/<n>, not the
           window size interpreted as a pty number. */
        CHECK(strncmp(name, "/dev/pts/", 9) == 0 && name[9] != 0, "ptsname_r name");
        close(pty);
    }

    char tmpl[] = "/tmp/keel-compat-XXXXXX";
    int fd = mkostemps(tmpl, 0, O_CLOEXEC);
    CHECK(fd >= 0, "mkostemps");
    if (fd >= 0) {
        CHECK((fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0, "mkostemps O_CLOEXEC");
        close(fd);
        unlink(tmpl);
    }

    /* mkostemp must honour its flags too. */
    char otmpl[] = "/tmp/keel-ostemp-XXXXXX";
    fd = mkostemp(otmpl, O_CLOEXEC);
    CHECK(fd >= 0, "mkostemp");
    if (fd >= 0) {
        CHECK((fcntl(fd, F_GETFD) & FD_CLOEXEC) != 0, "mkostemp O_CLOEXEC");
        close(fd);
        unlink(otmpl);
    }

    /* lockf maps F_LOCK/F_ULOCK onto fcntl record locks. */
    char lpath[] = "/tmp/keel-lockf-XXXXXX";
    fd = mkstemp(lpath);
    CHECK(fd >= 0, "lockf mkstemp");
    if (fd >= 0) {
        CHECK(lockf(fd, F_LOCK, 0) == 0, "lockf F_LOCK");
        CHECK(lockf(fd, F_ULOCK, 0) == 0, "lockf F_ULOCK");
        errno = 0;
        CHECK(lockf(fd, 99, 0) == -1 && errno == EINVAL, "lockf bad cmd");
        close(fd);
        unlink(lpath);
    }

    /* lchmod must not pass an unknown flag straight to the kernel. */
    char mpath[] = "/tmp/keel-lchmod-XXXXXX";
    fd = mkstemp(mpath);
    CHECK(fd >= 0, "lchmod mkstemp");
    if (fd >= 0) {
        close(fd);
        errno = 0;
        int lr = lchmod(mpath, 0600);
        if (lr != 0) printf("lchmod errno=%d\n", errno);
        CHECK(lr == 0, "lchmod regular file");
        unlink(mpath);
    }

    CHECK(strstr(strerror(-1), "18446744073709551615") == NULL, "strerror negative");
    CHECK(iswalpha(WEOF) == 0, "iswalpha WEOF");
    CHECK(iswprint(WEOF) == 0, "iswprint WEOF");
    CHECK(iswalpha(0xE9) != 0, "iswalpha latin-1");
    CHECK(iswprint(0xE9) != 0, "iswprint latin-1");
    CHECK(iswpunct(0xA6) != 0, "iswpunct broken bar");
    CHECK(iswspace(0x2028) != 0 && iswspace(0x3000) != 0, "iswspace unicode");
    CHECK(wcwidth(L'A') == 1 && wcwidth(0x300) == 0, "wcwidth basic");
    CHECK(wcwidth(0x4E00) == 2 && wcwidth(0x1F600) == 2, "wcwidth wide");
    CHECK(wcwidth(0x7F) == -1, "wcwidth control");
    CHECK(towupper(0xE9) == 0xC9 && towlower(0xC9) == 0xE9, "towupper latin-1");
    CHECK(towupper(0x3B1) == 0x391 && towlower(0x410) == 0x430, "towupper greek/cyrillic");
    CHECK(iswlower(0xE9) != 0 && iswupper(0x3B1) == 0 && iswupper(0x391) != 0, "iswlower/upper unicode");

    /* vfwprintf must not fail when the output exceeds 4096 wide chars. */
    {
        static wchar_t wbig[6000];
        for (int i = 0; i < 5999; i++) wbig[i] = L'x';
        wbig[5999] = 0;
        FILE *wf = tmpfile();
        CHECK(wf != NULL, "fwprintf tmpfile");
        if (wf) {
            CHECK(fwprintf(wf, L"%ls", wbig) == 5999, "fwprintf long output");
            fclose(wf);
        }
    }

    struct timeval tv[2] = {{1111111, 0}, {2222222, 0}};
    char path[] = "/tmp/keel-futimes-XXXXXX";
    fd = mkstemp(path);
    CHECK(fd >= 0, "mkstemp");
    if (fd >= 0) {
        close(fd);
        CHECK(futimesat(AT_FDCWD, path, tv) == 0, "futimesat");
        struct stat st;
        CHECK(stat(path, &st) == 0 && st.st_atim.tv_sec == 1111111, "futimesat value");
        unlink(path);
    }

    CHECK(riscv_flush_icache(0, 0, 0) == 0, "riscv_flush_icache");
    unsigned char dnsq[280];
    CHECK(res_mkquery(0, "example.com", 1, 1, 0, 0, 0, dnsq, sizeof(dnsq)) > 12, "res_mkquery");
    CHECK(res_init() == 0, "res_init");

    struct addrinfo hints, *ai = 0;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    CHECK(getaddrinfo("127.0.0.1", "80", &hints, &ai) == 0 && ai != 0, "getaddrinfo");
    if (ai) freeaddrinfo(ai);
    struct hostent *he = gethostbyname("127.0.0.1");
    CHECK(he != 0 && he->h_length == 4, "gethostbyname");
    struct passwd *pw = getpwnam("root");
    CHECK(pw != 0 && pw->pw_uid == 0, "getpwnam");
    struct group *gr = getgrnam("root");
    CHECK(gr != 0 && gr->gr_gid == 0, "getgrnam");

    char utmp_path[] = "/tmp/keel-utmp-XXXXXX";
    fd = mkstemp(utmp_path);
    CHECK(fd >= 0, "utmp temp");
    if (fd >= 0) {
        close(fd);
        CHECK(utmpname(utmp_path) == 0, "utmpname");
        setutent();
        CHECK(getutent() == 0, "empty utmp");
        struct utmpx u;
        memset(&u, 0, sizeof(u));
        u.ut_type = USER_PROCESS;
        u.ut_pid = getpid();
        strcpy(u.ut_line, "pts/0");
        strcpy(u.ut_id, "ts0");
        strcpy(u.ut_user, "tester");
        CHECK(pututline(&u) != 0, "pututline");
        setutent();
        struct utmpx *up = getutent();
        CHECK(up && strcmp(up->ut_user, "tester") == 0, "getutent");
        setutent();
        CHECK(getutline(&u) != 0, "getutline");
        setutent();
        CHECK(getutid(&u) != 0, "getutid");
        endutent();
        unlink(utmp_path);
    }

    /* path resolution */
    char rp[PATH_MAX];
    CHECK(realpath("/tmp/../tmp", rp) != 0 && strcmp(rp, "/tmp") == 0, "realpath");

    /* glob */
    glob_t gl;
    memset(&gl, 0, sizeof(gl));
    CHECK(glob("/tmp/*", 0, 0, &gl) == 0 && gl.gl_pathc > 0, "glob");
    globfree(&gl);

    /* GLOB_DOOFFS must not overflow the result vector. */
    memset(&gl, 0, sizeof(gl));
    gl.gl_offs = (size_t)-1;
    CHECK(glob("/tmp/*", GLOB_DOOFFS, 0, &gl) == GLOB_NOSPACE, "glob dooffs overflow");

    /* fts over a tree, with and without a comparator. */
    {
        char *paths[] = {(char *)"/tmp", NULL};
        FTS *ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
        CHECK(ft != NULL, "fts_open");
        if (ft) {
            int count = 0;
            FTSENT *e;
            while ((e = fts_read(ft)) != NULL) count++;
            CHECK(count > 0, "fts_read count");
            CHECK(fts_close(ft) == 0, "fts_close");
        }
        ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, fts_name_cmp);
        CHECK(ft != NULL, "fts_open comparator");
        if (ft) {
            int count = 0;
            while (fts_read(ft) != NULL) count++;
            CHECK(count > 0, "fts_read comparator count");
            fts_close(ft);
        }
    }

    /* nftw over a small tree */
    char tree[] = "/tmp/keel-ftw-XXXXXX";
    if (mkdtemp(tree)) {
        char fp[128];
        snprintf(fp, sizeof(fp), "%s/a", tree);
        FILE *ff = fopen(fp, "w");
        if (ff) fclose(ff);
        nftw_visits = 0;
        CHECK(nftw(tree, nftw_cb, 8, FTW_PHYS) == 0 && nftw_visits >= 2, "nftw");
        unlink(fp);
        rmdir(tree);
    }

    /* wcsftime and %ls */
    wchar_t wbuf[16];
    struct tm tmv;
    memset(&tmv, 0, sizeof(tmv));
    tmv.tm_year = 70; tmv.tm_mday = 1;
    CHECK(wcsftime(wbuf, 16, L"%Y-%m-%d", &tmv) == 10 && wcscmp(wbuf, L"1970-01-01") == 0, "wcsftime");
    /* GCC's -Wformat-truncation assumes up to 6 output bytes per byte of the
       wide buffer (6 * sizeof wbuf); keep the destination above that bound. */
    char mbuf[512];
    snprintf(mbuf, sizeof(mbuf), "%ls", wbuf);
    CHECK(strcmp(mbuf, "1970-01-01") == 0, "printf %ls");

    /* strfmon */
    char money[64];
    CHECK(strfmon(money, sizeof(money), "%n", 1234.5) > 0 && strcmp(money, "1234.50") == 0, "strfmon");

    /* traditional DES crypt */
    CHECK(strcmp(crypt("password", "ab"), "abJnggxhB/yWI") == 0, "crypt DES");
    CHECK(strcmp(crypt("password", "_J9..rasm"), "_J9..rasmEedsvB6g8/6") == 0, "crypt extended DES");

    /* wordexp */
    wordexp_t we;
    memset(&we, 0, sizeof(we));
    setenv("KEEL_WE", "value", 1);
    CHECK(wordexp("a 'b c' \"d $KEEL_WE\"", &we, 0) == 0 && we.we_wordc == 3, "wordexp");
    if (we.we_wordc == 3) {
        CHECK(strcmp(we.we_wordv[1], "b c") == 0 && strcmp(we.we_wordv[2], "d value") == 0, "wordexp values");
    }
    wordfree(&we);

    /* WRDE_DOOFFS must not overflow the result vector either. */
    memset(&we, 0, sizeof(we));
    we.we_offs = (size_t)-1;
    CHECK(wordexp("a", &we, WRDE_DOOFFS) == WRDE_NOSPACE, "wordexp dooffs overflow");

    /* Small offsets are placed at the front of we_wordv. */
    memset(&we, 0, sizeof(we));
    we.we_offs = 2;
    CHECK(wordexp("a", &we, WRDE_DOOFFS) == 0 && we.we_wordc == 1 &&
          we.we_wordv[0] == NULL && we.we_wordv[1] == NULL &&
          strcmp(we.we_wordv[2], "a") == 0, "wordexp dooffs");
    wordfree(&we);

    /* WRDE_APPEND appends to the existing vector. */
    memset(&we, 0, sizeof(we));
    CHECK(wordexp("a", &we, 0) == 0 && we.we_wordc == 1, "wordexp append base");
    CHECK(wordexp("b", &we, WRDE_APPEND) == 0 && we.we_wordc == 2 &&
          strcmp(we.we_wordv[1], "b") == 0, "wordexp append");
    wordfree(&we);

    /* catgets must reject the invalid catalog descriptor. */
    errno = 0;
    CHECK(catgets((nl_catd)-1, 1, 1, "default") != NULL && errno == EBADF, "catgets EBADF");

    /* hstrerror messages */
    CHECK(strcmp(hstrerror(2), "Try again") == 0, "hstrerror");

    /* fopencookie over a memory buffer */
    {
        struct memcookie mc;
        memset(&mc, 0, sizeof(mc));
        cookie_io_functions_t io = { mc_read, mc_write, mc_seek, mc_close };
        FILE *cf = fopencookie(&mc, "w+", io);
        CHECK(cf != 0, "fopencookie");
        if (cf) {
            CHECK(fwrite("cookie", 1, 6, cf) == 6, "cookie write");
            CHECK(fseek(cf, 0, SEEK_SET) == 0, "cookie seek");
            char cb[8] = {0};
            CHECK(fread(cb, 1, 6, cf) == 6 && strcmp(cb, "cookie") == 0, "cookie read");
            fclose(cf);
        }
    }

    /* open_wmemstream */
    {
        wchar_t *ws = 0;
        size_t wl = 0;
        FILE *wf = open_wmemstream(&ws, &wl);
        CHECK(wf != 0, "open_wmemstream");
        if (wf) {
            fputws(L"h\u00e9llo", wf);
            fclose(wf);
            CHECK(wl == 5 && ws && ws[1] == 0xe9, "wmemstream contents");
            free(ws);
        }
    }

    /* AIO */
    {
        char apath[] = "/tmp/keel-aio-XXXXXX";
        int afd = mkstemp(apath);
        CHECK(afd >= 0, "aio temp");
        if (afd >= 0) {
            struct aiocb cb;
            memset(&cb, 0, sizeof(cb));
            cb.aio_fildes = afd;
            cb.aio_buf = (void *)"aio!";
            cb.aio_nbytes = 4;
            CHECK(aio_write(&cb) == 0 && aio_error(&cb) == 0 && aio_return(&cb) == 4, "aio_write");
            char rbuf[8] = {0};
            memset(&cb, 0, sizeof(cb));
            cb.aio_fildes = afd;
            cb.aio_buf = rbuf;
            cb.aio_nbytes = 4;
            CHECK(aio_read(&cb) == 0 && aio_error(&cb) == 0 && aio_return(&cb) == 4 && strcmp(rbuf, "aio!") == 0, "aio_read");
            close(afd);
            unlink(apath);
        }
    }

    /* pthread_getattr_np */
    {
        pthread_attr_t pa;
        CHECK(pthread_getattr_np(pthread_self(), &pa) == 0, "pthread_getattr_np");
        size_t ssz = 0;
        CHECK(pthread_attr_getstacksize(&pa, &ssz) == 0 && ssz > 0, "pthread_attr_getstacksize");
    }

    /* dladdr / dl_iterate_phdr */
    {
        Dl_info di;
        CHECK(dladdr((void *)main, &di) != 0 && di.dli_fname != 0, "dladdr");
        phdr_objects = 0;
        CHECK(dl_iterate_phdr(phdr_cb, 0) == 0 && phdr_objects > 0, "dl_iterate_phdr");
    }

    /* getopt_long */
    {
        static struct option opts[] = {
            {"alpha", no_argument, 0, 'a'},
            {"beta", required_argument, 0, 'b'},
            {0, 0, 0, 0}
        };
        char *av[] = { (char *)"p", (char *)"-abVAL", (char *)"--alpha", 0 };
        int ac = 3;
        int got_a = 0, got_b = 0;
        const char *bval = 0;
        int oc;
        optind = 1; opterr = 0;
        while ((oc = getopt_long(ac, av, "ab:", opts, 0)) != -1) {
            if (oc == 'a') got_a++;
            else if (oc == 'b') { got_b++; bval = optarg; }
        }
        CHECK(got_a == 2 && got_b == 1 && bval && strcmp(bval, "VAL") == 0, "getopt_long");
    }

    /* Small unaligned memset must not recurse into itself.  LLVM can
     * otherwise recognise the byte loop as a memset idiom on aarch64. */
    {
        unsigned char b[64];
        memset(b, 0, sizeof b);
        memset(b + 1, 0x5a, 3);
        CHECK(b[0] == 0 && b[1] == 0x5a && b[2] == 0x5a &&
              b[3] == 0x5a && b[4] == 0, "memset unaligned small");
    }

    /* poll(2) must convert a millisecond timeout to ppoll's timespec on
     * architectures without the poll syscall.  A zero timeout must return
     * immediately. */
    {
        struct pollfd pfd = { .fd = -1, .events = 0, .revents = 0 };
        CHECK(poll(&pfd, 1, 0) == 0, "poll zero timeout");
    }

    /* mktime/localtime must handle negative tm_year: musl's year fast
     * path is limited to 1902..2038 by an unsigned comparison. */
    {
        struct tm in;
        struct tm out;
        memset(&in, 0, sizeof in);
        in.tm_year = -1800; /* year 100 */
        in.tm_mday = 10;
        in.tm_isdst = -1;
        time_t v = mktime(&in);
        CHECK(v != (time_t)-1, "mktime early year");
        CHECK(localtime_r(&v, &out) != NULL, "localtime early year");
        CHECK(out.tm_year == -1800 && out.tm_mday == 10, "early year roundtrip");
    }

    /* regmatch_t must use musl's regoff_t (long), not int: BusyBox and
     * other prebuilt binaries are compiled against musl's headers. */
    {
        regex_t re;
        regmatch_t m;
        CHECK(sizeof(regmatch_t) == 2 * sizeof(long), "regmatch_t ABI");
        CHECK(regcomp(&re, "b+", REG_EXTENDED) == 0, "regcomp");
        CHECK(regexec(&re, "abbc", 1, &m, 0) == 0, "regexec");
        CHECK(m.rm_so == 1 && m.rm_eo == 3, "regexec offsets");
        regfree(&re);
        CHECK(regcomp(&re, "a.c", REG_EXTENDED) == 0, "regcomp dot");
        CHECK(regexec(&re, "xxabcxx", 1, &m, 0) == 0 &&
              m.rm_so == 2 && m.rm_eo == 5, "regexec dot");
        regfree(&re);
    }

    /* membarrier may be restricted by the kernel; just exercise the ABI. */
    membarrier(0, 0, 0);

    /* Out-of-range pthread keys must be rejected, not index the TSD array. */
    CHECK(pthread_key_delete((pthread_key_t)999) == EINVAL, "pthread_key_delete range");
    CHECK(pthread_setspecific((pthread_key_t)999, (void *)1) == EINVAL, "pthread_setspecific range");
    CHECK(pthread_getspecific((pthread_key_t)999) == NULL, "pthread_getspecific range");

    /* sem_close on a pointer that is not an open semaphore fails. */
    {
        long dummy[8] = {0};
        errno = 0;
        CHECK(sem_close((sem_t *)dummy) == -1 && errno == EINVAL, "sem_close invalid");
    }

    /* lrint overflow must raise FE_INVALID. */
    {
        feclearexcept(FE_ALL_EXCEPT);
        (void)lrint(INFINITY);
        CHECK(fetestexcept(FE_INVALID) != 0, "lrint overflow FE_INVALID");
        feclearexcept(FE_ALL_EXCEPT);
        (void)llrintf(-INFINITY);
        CHECK(fetestexcept(FE_INVALID) != 0, "llrintf overflow FE_INVALID");
    }

    /* fflush(NULL) must flush every open stream, not only stdio. */
    {
        FILE *a = tmpfile();
        FILE *b = tmpfile();
        CHECK(a && b, "fflush NULL tmpfile");
        if (a && b) {
            CHECK(fputs("alpha", a) >= 0, "fflush NULL write a");
            CHECK(fputs("beta", b) >= 0, "fflush NULL write b");
            CHECK(fflush(NULL) == 0, "fflush NULL");
            char buf[16];
            rewind(a); rewind(b);
            CHECK(fgets(buf, sizeof buf, a) && strcmp(buf, "alpha") == 0, "fflush NULL read a");
            CHECK(fgets(buf, sizeof buf, b) && strcmp(buf, "beta") == 0, "fflush NULL read b");
            fclose(a); fclose(b);
        }
    }

    /* setvbuf allocates a buffer when passed NULL. */
    {
        FILE *f = tmpfile();
        CHECK(f != NULL, "setvbuf tmpfile");
        if (f) {
            CHECK(setvbuf(f, NULL, _IOFBF, 0) == 0, "setvbuf alloc");
            CHECK(fputs("buffered", f) >= 0, "setvbuf write");
            CHECK(fclose(f) == 0, "setvbuf close");
        }
    }

    /* pathconf names outside the supported table set EINVAL. */
    errno = 0;
    CHECK(pathconf("/", 9999) == -1 && errno == EINVAL, "pathconf bad name");

    /* musl's CPU_SET family must be fully available from <sched.h>. */
    {
        cpu_set_t a, b, c, *d;
        CPU_ZERO(&a);
        CPU_ZERO(&b);
        CPU_SET(3, &a);
        CPU_SET(5, &b);
        CHECK(!!CPU_ISSET(3, &a), "CPU_SET/CPU_ISSET");
        CHECK(!CPU_ISSET(4, &a), "CPU_ISSET clear");
        CHECK(CPU_COUNT(&a) == 1, "CPU_COUNT");
        CPU_OR(&c, &a, &b);
        CHECK(CPU_COUNT(&c) == 2, "CPU_OR");
        CPU_AND(&c, &a, &b);
        CHECK(CPU_COUNT(&c) == 0, "CPU_AND");
        CPU_XOR(&c, &a, &b);
        CHECK(CPU_COUNT(&c) == 2, "CPU_XOR");
        CPU_CLR(3, &c);
        CHECK(!CPU_ISSET(3, &c) && CPU_COUNT(&c) == 1, "CPU_CLR");
        CHECK(CPU_EQUAL(&a, &a), "CPU_EQUAL");
        d = CPU_ALLOC(1024);
        CHECK(d != NULL, "CPU_ALLOC");
        if (d) {
            size_t sz = CPU_ALLOC_SIZE(1024);
            CPU_ZERO_S(sz, d);
            CPU_SET_S(100, sz, d);
            CHECK(!!CPU_ISSET_S(100, sz, d), "CPU_SET_S/CPU_ISSET_S");
            CPU_FREE(d);
        }
        CHECK(sched_getaffinity(0, sizeof a, &a) == 0, "sched_getaffinity");
        CHECK(CPU_COUNT(&a) >= 1, "sched_getaffinity count");
    }

#if defined(__x86_64__) || defined(__i386__)
    /* Port I/O is privileged; only verify the inline definitions compile. */
    if (0) {
        outb(0, 0); outw(0, 0); outl(0, 0);
        (void)inb(0); (void)inw(0); (void)inl(0);
        outsb(0, (const void *)0, 0);
        outsw(0, (const void *)0, 0);
        outsl(0, (const void *)0, 0);
        insb(0, (void *)0, 0);
        insw(0, (void *)0, 0);
        insl(0, (void *)0, 0);
    }
#endif

    /* A memory stream is on the open-file list, so closing it must not drop
       the other streams from fflush(NULL). */
    {
        char mbuf[8];
        FILE *m = fmemopen(mbuf, sizeof mbuf, "w");
        CHECK(m != NULL, "fmemopen for OFL");
        if (m) CHECK(fclose(m) == 0, "fclose fmemopen");
        FILE *t = tmpfile();
        CHECK(t != NULL, "tmpfile for fflush(NULL)");
        if (t) {
            CHECK(fputs("x", t) >= 0, "fputs before fflush(NULL)");
            CHECK(fflush(NULL) == 0, "fflush(NULL)");
            CHECK(lseek(fileno(t), 0, SEEK_END) == 1, "fflush(NULL) reached tmpfile");
            fclose(t);
        }
    }

    guard_page_checks();

    if (failures == 0) puts("compat ok");
    return failures != 0;
}
