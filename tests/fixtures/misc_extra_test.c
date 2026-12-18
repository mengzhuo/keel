/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <dirent.h>
#include <err.h>
#include <fmtmsg.h>
#include <netdb.h>
#include <errno.h>
#include <fcntl.h>
#include <fts.h>
#include <ftw.h>
#include <mntent.h>
#include <mqueue.h>
#include <poll.h>
#include <pwd.h>
#include <grp.h>
#include <sys/file.h>
#include <sys/klog.h>
#include <sys/swap.h>
#include <sys/sysmacros.h>
#include <regex.h>
#include <search.h>
#include <setjmp.h>
#include <shadow.h>
#include <signal.h>
#include <stdarg.h>
#include <sys/ptrace.h>
#include <pty.h>
#include <sys/statvfs.h>
#include <sys/syslog.h>
#include <sys/sem.h>
#include <sys/quota.h>
#include <sys/mman.h>
#include <sys/uio.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stropts.h>
#include <sys/auxv.h>
#include <sys/inotify.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/personality.h>
#include <sys/reboot.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/timeb.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include <utmp.h>
#include <utmpx.h>

extern int __setjmp(jmp_buf) __attribute__((__returns_twice__));
extern void __longjmp(jmp_buf, int) __attribute__((__noreturn__));
extern unsigned long __getauxval(unsigned long);
extern int capget(void *, void *);
extern int capset(const void *, const void *);
extern int __libc_current_sigrtmax(void);
extern int nice(int);
extern int fanotify_init(unsigned int, unsigned int);
extern int fanotify_mark(int, unsigned int, uint64_t, int, const char *);
extern int clock_adjtime(int, void *);
extern int adjtimex(void *);
extern int setfsuid(unsigned int);
extern int setfsgid(unsigned int);
extern int __xmknod(int, const char *, unsigned int, uint64_t);
extern int __xmknodat(int, int, const char *, unsigned int, uint64_t);
extern int name_to_handle_at(int, const char *, void *, int *, int);
extern int open_by_handle_at(int, void *, int);
static void c_vsyslog(int prio, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsyslog(prio, fmt, ap);
    va_end(ap);
}
extern char **environ;
extern int __xstat(int, const char *, struct stat *);
extern int __lxstat(int, const char *, struct stat *);
extern int __fxstat(int, int, struct stat *);
extern int __fxstatat(int, int, const char *, struct stat *, int);
static void c_vwarn(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vwarn(fmt, ap);
    va_end(ap);
}
static void c_vwarnx(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vwarnx(fmt, ap);
    va_end(ap);
}
static void c_verr(int eval, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    verr(eval, fmt, ap);
    va_end(ap);
}
static void c_verrx(int eval, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    verrx(eval, fmt, ap);
    va_end(ap);
}

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int ftw_count;
static int quick_fd = -1;
static void quick_cb(void)
{
    char c = 'Q';
    if (quick_fd >= 0)
        (void)write(quick_fd, &c, 1);
}
static int ftw_cb(const char *path, const struct stat *st, int type)
{
    (void)path;
    (void)st;
    (void)type;
    ftw_count++;
    return 0;
}

int main(void)
{
    char root[] = "/tmp/keel-misc-XXXXXX";
    CHECK(mkdtemp(root) != NULL, "mkdtemp");
    char sub[256], file[256], fstab[256], after[256];
    snprintf(sub, sizeof sub, "%s/sub", root);
    snprintf(file, sizeof file, "%s/file", root);
    snprintf(fstab, sizeof fstab, "%s/fstab", root);
    snprintf(after, sizeof after, "%s/after", root);
    CHECK(mkdir(sub, 0755) == 0, "mkdir sub");
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    CHECK(fd >= 0, "create file");
    if (fd >= 0) {
        write(fd, "abc", 3);
        close(fd);
    }

    /* ftw and the remaining fts entry points */
    ftw_count = 0;
    CHECK(ftw(root, ftw_cb, 4) == 0 && ftw_count >= 3, "ftw");
    char *paths[] = {root, NULL};
    FTS *ft = fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR, NULL);
    CHECK(ft != NULL, "fts_open");
    if (ft) {
        FTSENT *ent = fts_read(ft);
        CHECK(ent != NULL && ent->fts_info == FTS_D, "fts root");
        FTSENT *child = fts_children(ft, 0);
        CHECK(child != NULL, "fts_children");
        if (child)
            CHECK(fts_set(ft, child, FTS_SKIP) == 0, "fts_set skip");
        CHECK(fts_set(ft, child, 99) == -1 && errno == EINVAL,
              "fts_set bad instr");
        int count = 1;
        while (fts_read(ft) != NULL)
            count++;
        CHECK(count >= 1, "fts walk after children");
        CHECK(fts_set(NULL, NULL, FTS_SKIP) == -1, "fts_set null");
        CHECK(fts_close(ft) == 0, "fts_close");
    }

    struct stat xst;
    CHECK(__xstat(0, file, &xst) == 0 &&
          xst.st_size > 0, "__xstat");
    CHECK(__lxstat(0, file, &xst) == 0, "__lxstat");
    int xfd = open(file, O_RDONLY);
    if (xfd >= 0) {
        CHECK(__fxstat(0, xfd, &xst) == 0, "__fxstat");
        CHECK(__fxstatat(0, AT_FDCWD, file, &xst, 0) == 0, "__fxstatat");
        close(xfd);
    }

    /* mntent writing */
    FILE *mf = setmntent(fstab, "w+");
    CHECK(mf != NULL, "setmntent");
    if (mf) {
        struct mntent m;
        memset(&m, 0, sizeof m);
        m.mnt_fsname = "/dev/test";
        m.mnt_dir = "/mnt";
        m.mnt_type = "ext4";
        m.mnt_opts = "rw,noatime";
        m.mnt_freq = 0;
        m.mnt_passno = 2;
        CHECK(addmntent(mf, &m) == 0, "addmntent");
        rewind(mf);
        struct mntent *got = getmntent(mf);
        CHECK(got != NULL && strcmp(got->mnt_fsname, "/dev/test") == 0 &&
              strcmp(got->mnt_dir, "/mnt") == 0 &&
              strcmp(got->mnt_type, "ext4") == 0 &&
              strcmp(got->mnt_opts, "rw,noatime") == 0 &&
              got->mnt_passno == 2, "mntent roundtrip");
        CHECK(endmntent(mf) == 1, "endmntent");
    }

    /* regerror */
    char errbuf[64];
    size_t rn = regerror(REG_NOMATCH, NULL, errbuf, sizeof errbuf);
    CHECK(rn > 0 && errbuf[0] != '\0', "regerror");
    char tiny[4];
    rn = regerror(REG_NOMATCH, NULL, tiny, sizeof tiny);
    CHECK(rn > sizeof tiny && tiny[3] == '\0', "regerror truncate");
    CHECK(regerror(0, NULL, NULL, 0) > 0, "regerror size");

    /* reentrant hsearch */
    struct hsearch_data ht;
    memset(&ht, 0, sizeof ht);
    CHECK(hcreate_r(16, &ht) == 1, "hcreate_r");
    ENTRY item;
    item.key = "key";
    item.data = (void *)(long)42;
    ENTRY *out = NULL;
    CHECK(hsearch_r(item, FIND, &out, &ht) == 0 && out == NULL,
          "hsearch_r find missing");
    CHECK(hsearch_r(item, ENTER, &out, &ht) == 1 && out != NULL &&
          out->data == (void *)(long)42, "hsearch_r enter");
    out = NULL;
    CHECK(hsearch_r(item, FIND, &out, &ht) == 1 && out != NULL &&
          strcmp(out->key, "key") == 0, "hsearch_r find");
    hdestroy_r(&ht);

    /* shadow putspent */
    FILE *sf = tmpfile();
    CHECK(sf != NULL, "tmpfile shadow");
    if (sf) {
        struct spwd sp;
        memset(&sp, 0, sizeof sp);
        sp.sp_namp = "root";
        sp.sp_pwdp = "x";
        sp.sp_lstchg = 1;
        sp.sp_min = 2;
        sp.sp_max = 3;
        sp.sp_warn = 4;
        sp.sp_inact = 5;
        sp.sp_expire = 6;
        sp.sp_flag = 7;
        CHECK(putspent(&sp, sf) == 0, "putspent");
        rewind(sf);
        char line[128] = {0};
        CHECK(fgets(line, sizeof line, sf) == line &&
              strcmp(line, "root:x:1:2:3:4:5:6:7\n") == 0, "putspent line");
        fclose(sf);
    }

    FILE *pwf = tmpfile();
    CHECK(pwf != NULL, "tmpfile passwd");
    if (pwf) {
        struct passwd p;
        memset(&p, 0, sizeof p);
        p.pw_name = "user";
        p.pw_passwd = "x";
        p.pw_uid = 1000;
        p.pw_gid = 1000;
        p.pw_gecos = "gecos";
        p.pw_dir = "/home/user";
        p.pw_shell = "/bin/sh";
        CHECK(putpwent(&p, pwf) == 0, "putpwent");
        rewind(pwf);
        char pline[128] = {0};
        CHECK(fgets(pline, sizeof pline, pwf) == pline &&
              strcmp(pline, "user:x:1000:1000:gecos:/home/user:/bin/sh\n") == 0,
              "putpwent line");
        fclose(pwf);
    }
    FILE *grf = tmpfile();
    CHECK(grf != NULL, "tmpfile group");
    if (grf) {
        char *members[] = {"a", "b", NULL};
        struct group g;
        memset(&g, 0, sizeof g);
        g.gr_name = "grp";
        g.gr_passwd = "x";
        g.gr_gid = 1001;
        g.gr_mem = members;
        CHECK(putgrent(&g, grf) == 0, "putgrent");
        rewind(grf);
        char gline[128] = {0};
        CHECK(fgets(gline, sizeof gline, grf) == gline &&
              strcmp(gline, "grp:x:1001:a,b\n") == 0, "putgrent line");
        fclose(grf);
    }

    /* inotify */
    int ifd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
    CHECK(ifd >= 0, "inotify_init1");
    if (ifd >= 0) {
        int wd = inotify_add_watch(ifd, file, IN_MODIFY);
        CHECK(wd >= 0, "inotify_add_watch");
        int wfd = open(file, O_WRONLY | O_APPEND);
        if (wfd >= 0) {
            write(wfd, "d", 1);
            close(wfd);
        }
        char ibuf[512];
        ssize_t n = read(ifd, ibuf, sizeof ibuf);
        CHECK(n >= (ssize_t)sizeof(struct inotify_event), "inotify read");
        if (n >= (ssize_t)sizeof(struct inotify_event)) {
            struct inotify_event *ev = (struct inotify_event *)ibuf;
            CHECK(ev->mask & IN_MODIFY, "inotify event mask");
        }
        if (wd >= 0)
            CHECK(inotify_rm_watch(ifd, wd) == 0, "inotify_rm_watch");
        close(ifd);
    }
    int ifd0 = inotify_init();
    if (ifd0 >= 0)
        close(ifd0);

    /* ppoll, explicit_bzero, memalign, getdtablesize */
    int pp[2];
    CHECK(pipe(pp) == 0, "pipe ppoll");
    if (pp[0] >= 0) {
        struct pollfd pfd = {pp[0], POLLIN, 0};
        struct timespec ts = {0, 0};
        sigset_t empty;
        sigemptyset(&empty);
        CHECK(ppoll(&pfd, 1, &ts, &empty) == 0, "ppoll timeout");
        CHECK(write(pp[1], "p", 1) == 1, "write ppoll");
        pfd.revents = 0;
        CHECK(ppoll(&pfd, 1, &ts, &empty) == 1 && (pfd.revents & POLLIN),
              "ppoll ready");
        char vch = 0;
        CHECK(read(pp[0], &vch, 1) == 1 && vch == 'p', "drain ppoll");
        struct iovec vio = {"vm", 2};
        ssize_t vn = vmsplice(pp[1], &vio, 1, 0);
        CHECK(vn == 2 || (vn == -1 && (errno == EPERM || errno == ENOSYS ||
                                      errno == EINVAL)), "vmsplice");
        if (vn == 2) {
            char vbuf[2] = {0, 0};
            CHECK(read(pp[0], vbuf, 2) == 2 && memcmp(vbuf, "vm", 2) == 0,
                  "vmsplice read");
        }
        close(pp[0]);
        close(pp[1]);
    }
    char secret[16];
    memset(secret, 'x', sizeof secret);
    explicit_bzero(secret, sizeof secret);
    int allzero = 1;
    for (size_t i = 0; i < sizeof secret; i++)
        if (secret[i] != 0) allzero = 0;
    CHECK(allzero, "explicit_bzero");
    void *mp = memalign(64, 128);
    CHECK(mp != NULL && ((uintptr_t)mp & 63) == 0, "memalign");
    free(mp);
    CHECK(getdtablesize() > 0, "getdtablesize");
    mode_t oldmask = umask(022);
    umask(oldmask);
    CHECK((oldmask & ~0777) == 0, "umask");
    CHECK(setuid(getuid()) == 0 && setgid(getgid()) == 0 &&
          seteuid(geteuid()) == 0 && setegid(getegid()) == 0 &&
          setreuid(getuid(), geteuid()) == 0, "setuid/gid variants");
    char mkpath[] = "/tmp/keel-mkstemps-XXXXXX.dat";
    int mkfd = mkstemps(mkpath, 4);
    CHECK(mkfd >= 0 && strstr(mkpath, ".dat") != NULL, "mkstemps");
    if (mkfd >= 0) {
        CHECK(flock(mkfd, LOCK_EX | LOCK_NB) == 0, "flock ex");
        CHECK(flock(mkfd, LOCK_UN) == 0, "flock un");
        close(mkfd);
        unlink(mkpath);
    }
    (void)ualarm(0, 0);
    CHECK(gettid() > 0, "gettid");
    CHECK(__libc_current_sigrtmax() == 64, "__libc_current_sigrtmax");
    errno = 0;
    CHECK(nice(0) >= -20, "nice");
    CHECK(sbrk(0) != (void *)-1, "sbrk query");
    errno = 0;
    CHECK(sbrk(4096) == (void *)-1 && errno == ENOMEM, "sbrk grow denied");
    CHECK(capget(NULL, NULL) == -1 && capset(NULL, NULL) == -1,
          "capget/capset invalid");
    errno = 0;
    int ur = unshare(0);
    CHECK(ur == 0 || (ur == -1 && (errno == EPERM || errno == ENOSYS)),
          "unshare");
    errno = 0;
    CHECK(sethostname("keel-too-long-hostname", 65) == -1 &&
          (errno == EINVAL || errno == EPERM), "sethostname invalid len");
    errno = 0;
    CHECK(setdomainname("keel-too-long-domain", 65) == -1 &&
          (errno == EINVAL || errno == EPERM), "setdomainname invalid len");
    errno = 0;
    int fai = fanotify_init(0, 0);
    if (fai >= 0)
        close(fai);
    else
        CHECK(errno == EPERM || errno == EINVAL || errno == ENOSYS,
              "fanotify_init unprivileged");
    CHECK(fanotify_mark(-1, 0, 0, AT_FDCWD, ".") == -1, "fanotify_mark invalid");
    CHECK(setresuid((uid_t)-1, (uid_t)-1, (uid_t)-1) == 0,
          "setresuid nochange");
    CHECK(setresgid((gid_t)-1, (gid_t)-1, (gid_t)-1) == 0,
          "setresgid nochange");

    /* termios / pty */
    int pty = posix_openpt(O_RDWR | O_NOCTTY);
    CHECK(pty >= 0, "posix_openpt termios");
    if (pty >= 0) {
        CHECK(grantpt(pty) == 0 && unlockpt(pty) == 0, "grant/unlock pty");
        char *pname = ptsname(pty);
        int slave = pname ? open(pname, O_RDWR | O_NOCTTY) : -1;
        CHECK(slave >= 0, "open pty slave");
        if (slave >= 0) {
            struct termios tio;
            memset(&tio, 0, sizeof tio);
            CHECK(tcgetattr(slave, &tio) == 0, "tcgetattr");
            (void)cfgetospeed(&tio);
            (void)cfgetispeed(&tio);
            CHECK(cfsetospeed(&tio, B38400) == 0 &&
                  cfgetospeed(&tio) == B38400, "cfsetospeed/cfgetospeed");
            CHECK(cfsetispeed(&tio, B9600) == 0 &&
                  cfgetispeed(&tio) == B9600, "cfsetispeed/cfgetispeed");
            CHECK(cfsetspeed(&tio, B19200) == 0 &&
                  cfgetospeed(&tio) == B19200 && cfgetispeed(&tio) == B19200,
                  "cfsetspeed");
            errno = 0;
            CHECK(cfsetospeed(&tio, 0xffff) == -1 && errno == EINVAL,
                  "cfsetospeed invalid");
            cfmakeraw(&tio);
            CHECK((tio.c_iflag & (IGNBRK | ICRNL | IXON)) == 0 &&
                  (tio.c_oflag & OPOST) == 0 &&
                  (tio.c_lflag & (ECHO | ICANON | ISIG | IEXTEN)) == 0 &&
                  (tio.c_cflag & CSIZE) == CS8 &&
                  tio.c_cc[VMIN] == 1 && tio.c_cc[VTIME] == 0,
                  "cfmakeraw");
            CHECK(tcsetattr(slave, TCSANOW, &tio) == 0, "tcsetattr");
            CHECK(tcflush(slave, TCIOFLUSH) == 0, "tcflush");
            CHECK(tcdrain(slave) == 0, "tcdrain");
            CHECK(tcflow(slave, TCOON) == 0, "tcflow");
            errno = 0;
            int br = tcsendbreak(slave, 0);
            CHECK(br == 0 || br == -1, "tcsendbreak");
            struct winsize ws, ws2;
            memset(&ws, 0, sizeof ws);
            ws.ws_row = 24;
            ws.ws_col = 80;
            CHECK(tcsetwinsize(slave, &ws) == 0, "tcsetwinsize");
            memset(&ws2, 0, sizeof ws2);
            CHECK(tcgetwinsize(slave, &ws2) == 0 && ws2.ws_row == 24 &&
                  ws2.ws_col == 80, "tcgetwinsize");
            (void)tcgetsid(slave);
            (void)tcgetpgrp(slave);
            (void)tcsetpgrp(slave, getpgrp());
            CHECK(isastream(slave) == 1, "isastream tty");
            close(slave);
        }
        close(pty);
    }
    int nullfd = open("/dev/null", O_RDONLY);
    if (nullfd >= 0) {
        CHECK(isastream(nullfd) == 0, "isastream non-tty");
        close(nullfd);
    }

    /* socket helpers */
    int sv[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0, "socketpair misc");
    if (sv[0] >= 0) {
        int opt = 0;
        socklen_t olen = sizeof opt;
        CHECK(getsockopt(sv[0], SOL_SOCKET, SO_TYPE, &opt, &olen) == 0 &&
              opt == SOCK_STREAM, "getsockopt SO_TYPE");
        struct sockaddr_un {
            unsigned short sun_family;
            char sun_path[108];
        } sun;
        socklen_t slen = sizeof sun;
        memset(&sun, 0, sizeof sun);
        CHECK(getpeername(sv[0], (struct sockaddr *)&sun, &slen) == 0,
              "getpeername");
        (void)sockatmark(sv[0]);
        char a[] = "ab", b[] = "cd";
        struct iovec iov[2] = {{a, 2}, {b, 2}};
        CHECK(writev(sv[0], iov, 2) == 4, "writev");
        char r1[2] = {0}, r2[2] = {0};
        struct iovec riov[2] = {{r1, 2}, {r2, 2}};
        CHECK(readv(sv[1], riov, 2) == 4 && memcmp(r1, "ab", 2) == 0 &&
              memcmp(r2, "cd", 2) == 0, "readv");
        struct msghdr sm;
        memset(&sm, 0, sizeof sm);
        struct iovec siov = {"hello", 5};
        sm.msg_iov = &siov;
        sm.msg_iovlen = 1;
        CHECK(sendmsg(sv[0], &sm, 0) == 5, "sendmsg");
        struct msghdr rm;
        memset(&rm, 0, sizeof rm);
        char rbuf[8] = {0};
        struct iovec riov2 = {rbuf, 5};
        rm.msg_iov = &riov2;
        rm.msg_iovlen = 1;
        CHECK(recvmsg(sv[1], &rm, 0) == 5 && memcmp(rbuf, "hello", 5) == 0,
              "recvmsg");
        struct mmsghdr mm[2];
        memset(mm, 0, sizeof mm);
        char m1[] = "one", m2[] = "two";
        struct iovec mi1 = {m1, 3}, mi2 = {m2, 3};
        mm[0].msg_hdr.msg_iov = &mi1;
        mm[0].msg_hdr.msg_iovlen = 1;
        mm[1].msg_hdr.msg_iov = &mi2;
        mm[1].msg_hdr.msg_iovlen = 1;
        CHECK(sendmmsg(sv[0], mm, 1, 0) == 1, "sendmmsg");
        struct mmsghdr rmm[2];
        memset(rmm, 0, sizeof rmm);
        char mr1[4] = {0}, mr2[4] = {0};
        struct iovec mri1 = {mr1, 3}, mri2 = {mr2, 3};
        rmm[0].msg_hdr.msg_iov = &mri1;
        rmm[0].msg_hdr.msg_iovlen = 1;
        rmm[1].msg_hdr.msg_iov = &mri2;
        rmm[1].msg_hdr.msg_iovlen = 1;
        struct timespec mt = {1, 0};
        CHECK(recvmmsg(sv[1], rmm, 1, 0, &mt) == 1 &&
              memcmp(mr1, "one", 3) == 0, "recvmmsg");
        close(sv[0]);
        close(sv[1]);
    }

    /* directory iteration helpers */
    DIR *dir = opendir(root);
    CHECK(dir != NULL, "opendir misc");
    if (dir) {
        CHECK(dirfd(dir) >= 0, "dirfd");
        struct dirent de;
        struct dirent *res = NULL;
        CHECK(readdir_r(dir, &de, &res) == 0 && res == &de, "readdir_r");
        long pos = telldir(dir);
        (void)pos;
        rewinddir(dir);
        seekdir(dir, 0);
        closedir(dir);
    }
    int dfd = open(root, O_RDONLY | O_DIRECTORY);
    if (dfd >= 0) {
        char dbuf[1024];
        CHECK(getdents(dfd, (struct dirent *)dbuf, sizeof dbuf) > 0,
              "getdents");
        close(dfd);
    }

    /* time, conversion and auxv helpers */
    struct timeb tb;
    memset(&tb, 0, sizeof tb);
    CHECK(ftime(&tb) == 0 && tb.time > 0, "ftime");
    int decpt = 0, sign = 0;
    char *ev = ecvt(123.456, 4, &decpt, &sign);
    CHECK(ev != NULL && strlen(ev) == 4 && strcmp(ev, "1234") == 0 &&
          decpt == 3 && sign == 0, "ecvt");
    char *fv = fcvt(-123.456, 2, &decpt, &sign);
    CHECK(fv != NULL && fv[0] != '\0' && sign == 1, "fcvt");
    char gbuf[64];
    CHECK(gcvt(1.25, 4, gbuf) == gbuf && strcmp(gbuf, "1.25") == 0, "gcvt");
    CHECK(getauxval(AT_PAGESZ) == 4096, "getauxval");
    CHECK(__getauxval(AT_PAGESZ) == 4096, "__getauxval");
    setenv("KEEL_MISC_ENV", "value", 1);
    CHECK(secure_getenv("KEEL_MISC_ENV") != NULL &&
          strcmp(secure_getenv("KEEL_MISC_ENV"), "value") == 0,
          "secure_getenv");
    unsetenv("KEEL_MISC_ENV");

    /* setjmp aliases */
    jmp_buf jb;
    volatile int jr = _setjmp(jb);
    if (jr == 0)
        _longjmp(jb, 7);
    CHECK(jr == 7, "_setjmp/_longjmp");
    jmp_buf jb2;
    volatile int jr2 = __setjmp(jb2);
    if (jr2 == 0)
        __longjmp(jb2, 9);
    CHECK(jr2 == 9, "__setjmp/__longjmp");

    /* utmpx wrappers and updwtmp */
    char utmp_path[256];
    snprintf(utmp_path, sizeof utmp_path, "%s/utmp", root);
    CHECK(utmpxname(utmp_path) == 0, "utmpxname");
    setutxent();
    CHECK(getutxent() == NULL, "getutxent empty");
    struct utmpx ux;
    memset(&ux, 0, sizeof ux);
    ux.ut_type = USER_PROCESS;
    ux.ut_pid = getpid();
    strcpy(ux.ut_line, "pts/9");
    strcpy(ux.ut_id, "ts9");
    strcpy(ux.ut_user, "misc");
    strcpy(ux.ut_host, "host");
    CHECK(pututxline(&ux) != NULL, "pututxline");
    setutxent();
    struct utmpx *gx = getutxent();
    CHECK(gx != NULL && gx->ut_pid == getpid() &&
          strcmp(gx->ut_user, "misc") == 0, "getutxent");
    setutxent();
    CHECK(getutxid(&ux) != NULL, "getutxid");
    setutxent();
    CHECK(getutxline(&ux) != NULL, "getutxline");
    endutxent();
    char wtmp_path[256];
    snprintf(wtmp_path, sizeof wtmp_path, "%s/wtmp", root);
    updwtmpx(wtmp_path, &ux);
    updwtmp(wtmp_path, (const struct utmp *)&ux);
    struct stat ust;
    CHECK(stat(wtmp_path, &ust) == 0 && ust.st_size == 800,
          "updwtmp/updwtmpx");

    /* process group/session helpers in child processes */
    fflush(stdout);
    pid_t p1 = fork();
    if (p1 == 0) {
        if (setpgid(0, 0) != 0 || setpgrp() != 0)
            exit(2);
        if (getpgid(0) <= 0 || getsid(0) <= 0)
            exit(3);
        exit(0);
    }
    if (p1 > 0) {
        int st = 0;
        CHECK(waitpid(p1, &st, 0) == p1 && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "setpgid/setpgrp");
    }
    pid_t p2 = fork();
    if (p2 == 0) {
        if (setsid() < 0)
            exit(2);
        if (getpgid(0) <= 0 || getsid(0) != getpid())
            exit(3);
        exit(0);
    }
    if (p2 > 0) {
        int st = 0;
        CHECK(waitpid(p2, &st, 0) == p2 && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "setsid");
    }

    /* execv/execvp/execlp/fexecve */
    char *shargv[] = {"sh", "-c", "exit 0", NULL};
    pid_t ep;
    ep = fork();
    if (ep == 0) {
        execv("/bin/sh", shargv);
        _exit(127);
    }
    if (ep > 0) {
        int st = 0;
        CHECK(waitpid(ep, &st, 0) == ep && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "execv");
    }
    ep = fork();
    if (ep == 0) {
        execvp("sh", shargv);
        _exit(127);
    }
    if (ep > 0) {
        int st = 0;
        CHECK(waitpid(ep, &st, 0) == ep && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "execvp");
    }
    ep = fork();
    if (ep == 0) {
        execlp("sh", "sh", "-c", "exit 0", (char *)NULL);
        _exit(127);
    }
    if (ep > 0) {
        int st = 0;
        CHECK(waitpid(ep, &st, 0) == ep && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "execlp");
    }
    int shfd = open("/bin/sh", O_RDONLY);
    if (shfd >= 0) {
        ep = fork();
        if (ep == 0) {
            fexecve(shfd, shargv, environ);
            _exit(127);
        }
        close(shfd);
        if (ep > 0) {
            int st = 0;
            CHECK(waitpid(ep, &st, 0) == ep && WIFEXITED(st) &&
                  WEXITSTATUS(st) == 0, "fexecve");
        }
    }

    {
        char *badargv[] = {"no-such-program", NULL};
        errno = 0;
        CHECK(execv("/no/such/keel-program", badargv) == -1 &&
              errno == ENOENT, "execv failure");
        errno = 0;
        CHECK(execvpe("keel-no-such-program", badargv, environ) == -1 &&
              (errno == ENOENT || errno == EACCES), "execvpe failure");
        errno = 0;
        CHECK(execvp("keel-no-such-program", badargv) == -1 &&
              (errno == ENOENT || errno == EACCES), "execvp failure");
        errno = 0;
        CHECK(execlp("keel-no-such-program", "keel-no-such-program",
              (char *)NULL) == -1 &&
              (errno == ENOENT || errno == EACCES), "execlp failure");
        errno = 0;
        CHECK(fexecve(-1, badargv, environ) == -1 && errno == EBADF,
              "fexecve failure");
    }

    /* _Fork and forkpty/login_tty */
    fflush(stdout);
    pid_t fp = _Fork();
    if (fp == 0)
        exit(0);
    if (fp > 0) {
        int st = 0;
        CHECK(waitpid(fp, &st, 0) == fp && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "_Fork");
    }
    int master = -1;
    char ptyname[64];
    struct winsize pws = {24, 80, 0, 0};
    pid_t fpid = forkpty(&master, ptyname, NULL, &pws);
    if (fpid == 0) {
        (void)write(1, "pty", 3);
        exit(0);
    }
    if (fpid > 0) {
        char pbuf[8] = {0};
        ssize_t prn = read(master, pbuf, 3);
        int st = 0;
        CHECK(prn == 3 && memcmp(pbuf, "pty", 3) == 0, "forkpty output");
        CHECK(waitpid(fpid, &st, 0) == fpid && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "forkpty child");
        close(master);
    }

    /* privileged/error-only syscall wrappers */
    errno = 0;
    CHECK(chroot("/no/such/keel-root") == -1 && errno == ENOENT,
          "chroot missing");
    errno = 0;
    CHECK(umount("/no/such/keel-mount") == -1, "umount missing");
    errno = 0;
    CHECK(remap_file_pages(NULL, 4096, 0, 0, 0) == -1, "remap_file_pages invalid");
    errno = 0;
    CHECK(stime(NULL) == -1 && errno == EINVAL, "stime null");
    (void)setfsuid(getuid());
    (void)setfsgid(getgid());
    errno = 0;
    int rg = setregid(getgid(), getegid());
    CHECK(rg == 0 || (rg == -1 && errno == EPERM), "setregid");
    (void)process_vm_readv(-1, NULL, 0, NULL, 0, 0);
    (void)process_vm_writev(-1, NULL, 0, NULL, 0, 0);
    errno = 0;
    CHECK(semtimedop(-1, NULL, 0, NULL) == -1 &&
          (errno == EINVAL || errno == EFAULT), "semtimedop invalid");
    char xnodepath[256], xnodepath2[256];
    snprintf(xnodepath, sizeof xnodepath, "%s/xnode", root);
    snprintf(xnodepath2, sizeof xnodepath2, "%s/xnode2", root);
    CHECK(__xmknod(0, xnodepath, S_IFREG | 0600, 0) == 0, "__xmknod");
    CHECK(__xmknodat(0, AT_FDCWD, xnodepath2, S_IFREG | 0600, 0) == 0,
          "__xmknodat");
    unlink(xnodepath);
    unlink(xnodepath2);
    char hbuf[256];
    int mountid = 0;
    (void)name_to_handle_at(AT_FDCWD, file, hbuf, &mountid, 0);
    errno = 0;
    CHECK(open_by_handle_at(-1, hbuf, 0) == -1, "open_by_handle_at invalid");
    char kbuf[64];
    errno = 0;
    int kr = klogctl(3, kbuf, sizeof kbuf);
    CHECK(kr >= 0 || kr == -1, "klogctl");
    errno = 0;
    CHECK(quotactl(0, "/no/such", 0, NULL) == -1, "quotactl invalid");
    errno = 0;
    int acctr = acct(NULL);
    CHECK(acctr == 0 || (acctr == -1 && errno == EPERM), "acct null");
    errno = 0;
    CHECK(swapon("/no/such/swap", 0) == -1, "swapon missing");
    errno = 0;
    CHECK(swapoff("/no/such/swap") == -1, "swapoff missing");
    errno = 0;
    (void)adjtime(NULL, NULL);
    (void)clock_adjtime(0, NULL);
    (void)adjtimex(NULL);
    struct timeval badtv = {0, -1};
    errno = 0;
    CHECK(settimeofday(&badtv, NULL) == -1 &&
          (errno == EINVAL || errno == EPERM), "settimeofday invalid");
    errno = 0;
    CHECK(mount(NULL, NULL, NULL, 0, NULL) == -1, "mount invalid");
    errno = 0;
    CHECK(umount2(NULL, 0) == -1, "umount2 invalid");
    (void)reboot(0x7fffffff);
    (void)personality(0xffffffffUL);

    /* warn/err family in a child with stderr discarded */
    fflush(stdout);
    pid_t wp = fork();
    if (wp == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 1);
            dup2(dn, 2);
            close(dn);
        }
        errno = ENOENT;
        warn("warn %d", 1);
        warnx("warnx %d", 2);
        c_vwarn("vwarn %d", 3);
        c_vwarnx("vwarnx %d", 4);
        psignal(SIGUSR1, "psig");
        siginfo_t psi;
        memset(&psi, 0, sizeof psi);
        psi.si_signo = SIGUSR1;
        psiginfo(&psi, "psiginfo");
        herror("herror");
        fmtmsg(0, "label", 0, "text", NULL, NULL);
        openlog("keel-misc", LOG_PID, LOG_USER);
        (void)setlogmask(LOG_UPTO(LOG_DEBUG));
        syslog(LOG_INFO, "syslog %d", 1);
        c_vsyslog(LOG_INFO, "vsyslog %d", 2);
        closelog();
        exit(0);
    }
    if (wp > 0) {
        int st = 0;
        CHECK(waitpid(wp, &st, 0) == wp && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "warn family");
    }
    pid_t ep2 = fork();
    if (ep2 == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 2);
            close(dn);
        }
        errno = ENOENT;
        c_verr(5, "verr %d", 1);
        exit(99);
    }
    if (ep2 > 0) {
        int st = 0;
        CHECK(waitpid(ep2, &st, 0) == ep2 && WIFEXITED(st) &&
              WEXITSTATUS(st) == 5, "verr exit");
    }
    pid_t ep3 = fork();
    if (ep3 == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 2);
            close(dn);
        }
        c_verrx(6, "verrx %d", 1);
        exit(99);
    }
    if (ep3 > 0) {
        int st = 0;
        CHECK(waitpid(ep3, &st, 0) == ep3 && WIFEXITED(st) &&
              WEXITSTATUS(st) == 6, "verrx exit");
    }
    pid_t ep_err = fork();
    if (ep_err == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 2);
            close(dn);
        }
        errno = ENOENT;
        err(7, "err %d", 1);
        exit(99);
    }
    if (ep_err > 0) {
        int st = 0;
        CHECK(waitpid(ep_err, &st, 0) == ep_err && WIFEXITED(st) &&
              WEXITSTATUS(st) == 7, "err exit");
    }
    pid_t ep4 = fork();
    if (ep4 == 0) {
        int dn = open("/dev/null", O_WRONLY);
        if (dn >= 0) {
            dup2(dn, 2);
            close(dn);
        }
        errx(8, "errx %d", 1);
        exit(99);
    }
    if (ep4 > 0) {
        int st = 0;
        CHECK(waitpid(ep4, &st, 0) == ep4 && WIFEXITED(st) &&
              WEXITSTATUS(st) == 8, "errx exit");
    }

    /* POSIX message queues when /dev/mqueue is available */
    char mqname[64];
    snprintf(mqname, sizeof mqname, "/keel-misc-%d", (int)getpid());
    struct mq_attr mqa;
    memset(&mqa, 0, sizeof mqa);
    mqa.mq_maxmsg = 4;
    mqa.mq_msgsize = 64;
    int mqd = mq_open(mqname, O_CREAT | O_EXCL | O_RDWR, 0600, &mqa);
    if (mqd >= 0) {
        struct mq_attr got;
        memset(&got, 0, sizeof got);
        CHECK(mq_getattr(mqd, &got) == 0 && got.mq_maxmsg == 4 &&
              got.mq_msgsize == 64, "mq_getattr");
        struct mq_attr set;
        memset(&set, 0, sizeof set);
        set.mq_flags = O_NONBLOCK;
        CHECK(mq_setattr(mqd, &set, &got) == 0, "mq_setattr");
        CHECK(mq_send(mqd, "hi", 3, 2) == 0, "mq_send");
        CHECK(mq_timedsend(mqd, "yo", 3, 1, NULL) == 0, "mq_timedsend");
        char mbuf[64] = {0};
        unsigned prio = 0;
        struct timespec mts = {0, 0};
        CHECK(mq_receive(mqd, mbuf, sizeof mbuf, &prio) == 3 &&
              memcmp(mbuf, "hi", 3) == 0 && prio == 2, "mq_receive");
        memset(mbuf, 0, sizeof mbuf);
        prio = 0;
        CHECK(mq_timedreceive(mqd, mbuf, sizeof mbuf, &prio, &mts) == 3 &&
              memcmp(mbuf, "yo", 3) == 0 && prio == 1, "mq_timedreceive");
        (void)mq_notify(mqd, NULL);
        CHECK(mq_close(mqd) == 0, "mq_close");
        CHECK(mq_unlink(mqname) == 0, "mq_unlink");
    } else {
        CHECK(errno == ENOENT || errno == ENOSYS || errno == EACCES ||
              errno == EPERM, "mq_open unavailable");
        CHECK(mq_open(NULL, 0) == -1, "mq_open null");
        CHECK(mq_unlink(NULL) == -1, "mq_unlink null");
        CHECK(mq_close(-1) == -1, "mq_close invalid");
    }

    /* lckpwdf/ulckpwdf error path when /etc is not writable.  Skip as root
       so the test never creates /etc/.pwd.lock on a developer machine. */
    if (geteuid() != 0) {
        int lr = lckpwdf();
        if (lr == 0)
            CHECK(ulckpwdf() == 0, "ulckpwdf");
        else
            CHECK(lr == -1 && (errno == EACCES || errno == EPERM ||
                  errno == EROFS), "lckpwdf restricted");
        if (lr != 0)
            (void)ulckpwdf();
    }

    /* quick_exit runs handlers */
    CHECK(at_quick_exit(quick_cb) == 0, "at_quick_exit register");
    int qp[2];
    CHECK(pipe(qp) == 0, "pipe quick_exit");
    if (qp[0] >= 0) {
        fflush(stdout);
        pid_t qpid = fork();
        if (qpid == 0) {
            int dn = open("/dev/null", O_WRONLY);
            if (dn >= 0) {
                dup2(dn, 1);
                dup2(dn, 2);
                close(dn);
            }
            quick_fd = qp[1];
            if (at_quick_exit(quick_cb) != 0)
                _exit(2);
            quick_exit(0);
        }
        close(qp[1]);
        int st = 0;
        char qc = 0;
        CHECK(waitpid(qpid, &st, 0) == qpid && WIFEXITED(st) &&
              WEXITSTATUS(st) == 0, "quick_exit");
        CHECK(read(qp[0], &qc, 1) == 1 && qc == 'Q', "quick_exit handler");
        close(qp[0]);
    }

    /* cleanup */
    unlink(file);
    unlink(fstab);
    unlink(wtmp_path);
    unlink(utmp_path);
    rmdir(sub);
    rmdir(root);

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("misc extra ok");
    return 0;
}
