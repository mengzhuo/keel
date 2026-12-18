/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sendfile.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/uio.h>
#include <sys/xattr.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

int main(void)
{
    char root[] = "/tmp/keel-file-XXXXXX";
    CHECK(mkdtemp(root) != NULL, "mkdtemp");
    int cwd_fd = open(".", O_RDONLY | O_DIRECTORY);
    CHECK(cwd_fd >= 0, "open cwd");
    char origcwd[PATH_MAX];
    CHECK(getcwd(origcwd, sizeof origcwd) == origcwd && origcwd[0] == '/',
          "getcwd");
    char *alloc_cwd = getcwd(NULL, 0);
    CHECK(alloc_cwd != NULL && strcmp(alloc_cwd, origcwd) == 0, "getcwd alloc");
    free(alloc_cwd);
    char *dir_name = get_current_dir_name();
    CHECK(dir_name != NULL && strcmp(dir_name, origcwd) == 0,
          "get_current_dir_name");
    CHECK(chdir(root) == 0, "chdir root");
    char cwd[PATH_MAX];
    CHECK(getcwd(cwd, sizeof cwd) == cwd && strcmp(cwd, root) == 0,
          "getcwd after chdir");
    CHECK(fchdir(cwd_fd) == 0 && getcwd(cwd, sizeof cwd) == cwd &&
          strcmp(cwd, origcwd) == 0, "fchdir");
    CHECK(chdir(root) == 0, "chdir root again");

    char host[256];
    CHECK(gethostname(host, sizeof host) == 0 && host[0] != '\0', "gethostname");
    memset(host, 0, sizeof host);
    CHECK(getdomainname(host, sizeof host) == 0, "getdomainname");
    CHECK(getpagesize() > 0, "getpagesize");
    int ng = getgroups(0, NULL);
    CHECK(ng >= 0, "getgroups count");
    if (ng > 0) {
        gid_t *groups = calloc((size_t)ng, sizeof(gid_t));
        CHECK(groups != NULL && getgroups(ng, groups) == ng, "getgroups list");
        free(groups);
    }
    uid_t ruid = 0, euid = 0, suid = 0;
    gid_t rgid = 0, egid = 0, sgid = 0;
    CHECK(getresuid(&ruid, &euid, &suid) == 0 && ruid == getuid() &&
          euid == geteuid(), "getresuid");
    CHECK(getresgid(&rgid, &egid, &sgid) == 0 && rgid == getgid() &&
          egid == getegid(), "getresgid");
    (void)getlogin();
    char login[64];
    errno = 0;
    int lr = getlogin_r(login, sizeof login);
    CHECK(lr == 0 || lr == ENXIO || lr == ENOENT, "getlogin_r");
    char ubuf[64];
    char *cu = cuserid(ubuf);
    CHECK(cu == NULL || cu == ubuf, "cuserid");
    CHECK(strcmp(ctermid(NULL), "/dev/tty") == 0, "ctermid");
    char ctbuf[32];
    CHECK(ctermid(ctbuf) == ctbuf && strcmp(ctbuf, "/dev/tty") == 0,
          "ctermid buf");
    char *tn = tempnam("/tmp", "keel");
    CHECK(tn != NULL && strstr(tn, "keel") != NULL, "tempnam");
    free(tn);

    /* Basic file operations and the *at family */
    int fd = creat("f1", 0644);
    CHECK(fd >= 0, "creat");
    if (fd >= 0) {
        CHECK(write(fd, "hello", 5) == 5, "write f1");
        CHECK(fsync(fd) == 0, "fsync");
        CHECK(fdatasync(fd) == 0, "fdatasync");
        CHECK(ftruncate(fd, 3) == 0, "ftruncate");
        CHECK(fchmod(fd, 0600) == 0, "fchmod");
        CHECK(fchown(fd, (uid_t)-1, (gid_t)-1) == 0, "fchown");
        CHECK(fchownat(AT_FDCWD, "f1", (uid_t)-1, (gid_t)-1, 0) == 0,
              "fchownat");
        close(fd);
    }
    struct stat st;
    CHECK(fstatat(AT_FDCWD, "f1", &st, 0) == 0 && st.st_size == 3,
          "fstatat");
    CHECK(truncate("f1", 5) == 0, "truncate");
    CHECK(stat("f1", &st) == 0 && st.st_size == 5, "stat after truncate");
    CHECK(access("f1", F_OK) == 0 && access("f1", R_OK) == 0, "access");
    CHECK(euidaccess("f1", F_OK) == 0 && eaccess("f1", F_OK) == 0,
          "euidaccess/eaccess");
    errno = 0;
    CHECK(access("no-such-keel-file", F_OK) == -1 && errno == ENOENT,
          "access missing");
    CHECK(faccessat(AT_FDCWD, "f1", F_OK, 0) == 0, "faccessat");
    CHECK(chmod("f1", 0644) == 0, "chmod");
    CHECK(chown("f1", (uid_t)-1, (gid_t)-1) == 0 && lchown("f1", (uid_t)-1,
          (gid_t)-1) == 0, "chown/lchown");
    CHECK(fchmodat(AT_FDCWD, "f1", 0600, 0) == 0, "fchmodat");
    CHECK(mkdirat(AT_FDCWD, "d1", 0755) == 0, "mkdirat");
    CHECK(mkdir("d2", 0755) == 0, "mkdir");
    CHECK(mkdirat(AT_FDCWD, "d3", 0755) == 0, "mkdirat unlink");
    CHECK(unlinkat(AT_FDCWD, "d3", AT_REMOVEDIR) == 0, "unlinkat dir");
    CHECK(mkfifo("fifo", 0600) == 0, "mkfifo");
    CHECK(mkfifoat(AT_FDCWD, "fifo2", 0600) == 0, "mkfifoat");
    CHECK(mknod("node", S_IFREG | 0600, 0) == 0, "mknod");
    CHECK(mknodat(AT_FDCWD, "node2", S_IFREG | 0600, 0) == 0, "mknodat");

    CHECK(symlink("f1", "sym") == 0, "symlink");
    CHECK(symlinkat("f1", AT_FDCWD, "sym2") == 0, "symlinkat");
    CHECK(lchown("sym", (uid_t)-1, (gid_t)-1) == 0, "lchown symlink");
    struct timeval tvl[2] = {{7777777, 123456}, {8888888, 654321}};
    CHECK(lutimes("sym", tvl) == 0, "lutimes");
    CHECK(futimesat(AT_FDCWD, "f1", tvl) == 0, "futimesat");
    CHECK(stat("f1", &st) == 0 && st.st_atim.tv_sec == 7777777 &&
          st.st_atim.tv_nsec == 123456000, "futimesat values");
    char linkbuf[32];
    ssize_t ln = readlink("sym", linkbuf, sizeof linkbuf);
    CHECK(ln == 2 && memcmp(linkbuf, "f1", 2) == 0, "readlink");
    memset(linkbuf, 0, sizeof linkbuf);
    ln = readlinkat(AT_FDCWD, "sym2", linkbuf, sizeof linkbuf);
    CHECK(ln == 2 && memcmp(linkbuf, "f1", 2) == 0, "readlinkat");
    CHECK(unlinkat(AT_FDCWD, "sym2", 0) == 0, "unlinkat");
    CHECK(link("f1", "hard") == 0, "link");
    CHECK(linkat(AT_FDCWD, "f1", AT_FDCWD, "hard2", 0) == 0, "linkat");
    struct stat st1, st2;
    CHECK(stat("f1", &st1) == 0 && stat("hard", &st2) == 0 &&
          st1.st_ino == st2.st_ino, "hardlink inode");
    CHECK(renameat(AT_FDCWD, "hard", AT_FDCWD, "hard_moved") == 0, "renameat");
    CHECK(renameat2(AT_FDCWD, "hard2", AT_FDCWD, "hard2_moved",
                    RENAME_NOREPLACE) == 0, "renameat2");
    errno = 0;
    CHECK(renameat2(AT_FDCWD, "f1", AT_FDCWD, "hard2_moved",
                    RENAME_NOREPLACE) == -1 && errno == EEXIST,
          "renameat2 noreplace");

    struct timespec uts[2] = {{1111111, 0}, {2222222, 0}};
    CHECK(utimensat(AT_FDCWD, "f1", uts, 0) == 0, "utimensat");
    CHECK(stat("f1", &st) == 0 && st.st_atim.tv_sec == 1111111 &&
          st.st_mtim.tv_sec == 2222222, "utimensat values");
    struct timeval tv[2] = {{3333333, 123456}, {4444444, 654321}};
    CHECK(utimes("f1", tv) == 0, "utimes");
    CHECK(stat("f1", &st) == 0 && st.st_atim.tv_sec == 3333333 && st.st_atim.tv_nsec == 123456000 &&
          st.st_mtim.tv_sec == 4444444 && st.st_mtim.tv_nsec == 654321000,
          "utimes values");
    int ffd = open("f1", O_RDONLY);
    CHECK(ffd >= 0, "open f1 readonly");
    if (ffd >= 0) {
        struct timeval tv2[2] = {{5555555, 111111}, {6666666, 222222}};
        CHECK(futimes(ffd, tv2) == 0, "futimes");
        CHECK(fstat(ffd, &st) == 0 && st.st_atim.tv_sec == 5555555 && st.st_atim.tv_nsec == 111111000 &&
              st.st_mtim.tv_sec == 6666666 && st.st_mtim.tv_nsec == 222222000,
              "futimes values");
        CHECK(syncfs(ffd) == 0, "syncfs");
        close(ffd);
    }

    int dfd = open(".", O_RDONLY | O_DIRECTORY);
    CHECK(dfd >= 0, "open dir");
    if (dfd >= 0) {
        DIR *d = fdopendir(dfd);
        CHECK(d != NULL, "fdopendir");
        if (d != NULL)
            closedir(d);
        else
            close(dfd);
    }

    /* xattrs: exercise all path/fd/symlink variants */
    const char *xname = "user.keel_test";
    const char *xval = "value";
    char xbuf[32];
    errno = 0;
    int xr = setxattr("f1", xname, xval, 5, 0);
    if (xr == 0) {
        memset(xbuf, 0, sizeof xbuf);
        CHECK(getxattr("f1", xname, xbuf, sizeof xbuf) == 5 &&
              memcmp(xbuf, xval, 5) == 0, "getxattr");
        CHECK(removexattr("f1", xname) == 0, "removexattr");
    } else {
        CHECK(errno == ENOTSUP || errno == EOPNOTSUPP || errno == EPERM,
              "setxattr unsupported");
    }
    int xfd = open("f1", O_RDONLY);
    if (xfd >= 0) {
        int fr = fsetxattr(xfd, xname, xval, 5, 0);
        if (xr == 0)
            CHECK(fr == 0, "fsetxattr");
        memset(xbuf, 0, sizeof xbuf);
        ssize_t gr = fgetxattr(xfd, xname, xbuf, sizeof xbuf);
        if (xr == 0)
            CHECK(gr == 5 && memcmp(xbuf, xval, 5) == 0, "fgetxattr");
        ssize_t lr2 = flistxattr(xfd, NULL, 0);
        CHECK(lr2 >= 0 || (lr2 == -1 &&
              (errno == ENOTSUP || errno == EOPNOTSUPP || errno == EPERM)),
              "flistxattr");
        int rr = fremovexattr(xfd, xname);
        if (xr == 0)
            CHECK(rr == 0, "fremovexattr");
        close(xfd);
    }
    ssize_t lxr = lsetxattr("sym", xname, xval, 5, 0);
    if (lxr == 0)
        CHECK(lremovexattr("sym", xname) == 0, "lremovexattr");
    else
        CHECK(errno == EPERM || errno == ENOTSUP || errno == EOPNOTSUPP,
              "lsetxattr symlink error");
    (void)lgetxattr("f1", xname, xbuf, sizeof xbuf);
    (void)lremovexattr("sym", xname);
    ssize_t lx = listxattr("f1", NULL, 0);
    ssize_t llx = llistxattr("f1", NULL, 0);
    CHECK(lx >= 0 && llx >= 0, "listxattr/llistxattr");

    /* statx */
    struct statx sx;
    memset(&sx, 0, sizeof sx);
    errno = 0;
    int sxr = statx(AT_FDCWD, "f1", 0, STATX_BASIC_STATS, &sx);
    if (sxr == 0)
        CHECK((sx.stx_mask & STATX_SIZE) != 0 && sx.stx_size == 5, "statx");
    else
        CHECK(errno == ENOSYS || errno == EINVAL, "statx unsupported");

    /* readv/writev variants, sendfile, copy_file_range, splice/tee */
    int iofd = open("iofile", O_RDWR | O_CREAT | O_TRUNC, 0600);
    CHECK(iofd >= 0, "open iofile");
    if (iofd >= 0) {
        char a[] = "abc", b[] = "def";
        struct iovec wv[2] = {{a, 3}, {b, 3}};
        CHECK(pwritev(iofd, wv, 2, 0) == 6, "pwritev");
        char r1[4] = {0}, r2[4] = {0};
        struct iovec rv[2] = {{r1, 3}, {r2, 3}};
        CHECK(preadv(iofd, rv, 2, 0) == 6 && memcmp(r1, "abc", 3) == 0 &&
              memcmp(r2, "def", 3) == 0, "preadv");
        memset(r1, 0, sizeof r1);
        memset(r2, 0, sizeof r2);
        CHECK(preadv2(iofd, rv, 2, 1, 0) == 5 && memcmp(r1, "bcd", 3) == 0 &&
              memcmp(r2, "ef", 2) == 0, "preadv2");
        char c[] = "XYZ";
        struct iovec wv2 = {c, 3};
        CHECK(pwritev2(iofd, &wv2, 1, 2, 0) == 3, "pwritev2");
        char chk[8] = {0};
        CHECK(pread(iofd, chk, 6, 0) == 6 && memcmp(chk, "abXYZf", 6) == 0,
              "pwritev2 content");
        int shp[2];
        CHECK(pipe(shp) == 0, "pipe sendfile");
        off_t soff = 0;
        CHECK(sendfile(shp[1], iofd, &soff, 3) == 3 && soff == 3, "sendfile");
        char sbuf[8] = {0};
        CHECK(read(shp[0], sbuf, 3) == 3 && memcmp(sbuf, "abX", 3) == 0,
              "sendfile content");
        close(shp[0]);
        close(shp[1]);
        close(iofd);
    }

    int csrc = open("cfr_src", O_RDWR | O_CREAT | O_TRUNC, 0600);
    int cdst = open("cfr_dst", O_RDWR | O_CREAT | O_TRUNC, 0600);
    CHECK(csrc >= 0 && cdst >= 0, "copy_file_range open");
    if (csrc >= 0 && cdst >= 0) {
        CHECK(write(csrc, "abcdef", 6) == 6, "cfr write");
        int64_t off_in = 1, off_out = 0;
        errno = 0;
        ssize_t cr = copy_file_range(csrc, &off_in, cdst, &off_out, 3, 0);
        if (cr == 3) {
            char out[4] = {0};
            CHECK(pread(cdst, out, 3, 0) == 3 && memcmp(out, "bcd", 3) == 0,
                  "copy_file_range content");
        } else {
            CHECK(cr == -1 && (errno == EXDEV || errno == EOPNOTSUPP ||
                  errno == ENOSYS || errno == EINVAL),
                  "copy_file_range unsupported");
        }
    }
    if (csrc >= 0) close(csrc);
    if (cdst >= 0) close(cdst);

    int pa[2], pb[2];
    CHECK(pipe(pa) == 0 && pipe(pb) == 0, "pipes splice");
    if (pa[0] >= 0 && pb[0] >= 0) {
        CHECK(write(pa[1], "hello", 5) == 5, "write splice pipe");
        ssize_t tr = tee(pa[0], pb[1], 5, SPLICE_F_NONBLOCK);
        CHECK(tr == 5, "tee");
        char sb[8] = {0};
        CHECK(read(pb[0], sb, 5) == 5 && memcmp(sb, "hello", 5) == 0,
              "tee content");
        ssize_t spr = splice(pa[0], NULL, pb[1], NULL, 5, 0);
        CHECK(spr == 5, "splice");
        memset(sb, 0, sizeof sb);
        CHECK(read(pb[0], sb, 5) == 5 && memcmp(sb, "hello", 5) == 0,
              "splice content");
        close(pa[0]);
        close(pa[1]);
        close(pb[0]);
        close(pb[1]);
    }

    /* memfd, mmap and memory hints */
    int mfd = memfd_create("keel-test", MFD_CLOEXEC);
    CHECK(mfd >= 0, "memfd_create");
    if (mfd >= 0) {
        CHECK((fcntl(mfd, F_GETFD) & FD_CLOEXEC) != 0, "memfd cloexec");
        CHECK(write(mfd, "memfd", 5) == 5, "memfd write");
        char mbuf[8] = {0};
        CHECK(pread(mfd, mbuf, 5, 0) == 5 && memcmp(mbuf, "memfd", 5) == 0,
              "memfd read");
        close(mfd);
    }
    void *mem = mmap(NULL, 8192, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(mem != MAP_FAILED, "mmap");
    if (mem != MAP_FAILED) {
        memset(mem, 0x5a, 8192);
        CHECK(msync(mem, 4096, MS_ASYNC) == 0, "msync");
        unsigned char vec[2] = {0, 0};
        CHECK(mincore(mem, 4096, vec) == 0 && (vec[0] & 1) != 0, "mincore");
        CHECK(madvise(mem, 4096, MADV_DONTNEED) == 0, "madvise");
        CHECK(posix_madvise(mem, 4096, POSIX_MADV_SEQUENTIAL) == 0,
              "posix_madvise");
        errno = 0;
        int ml = mlock(mem, 4096);
        if (ml == 0)
            CHECK(munlock(mem, 4096) == 0, "munlock");
        else
            CHECK(errno == EPERM || errno == ENOMEM || errno == EAGAIN,
                  "mlock denied");
        errno = 0;
        int ml2 = mlock2(mem, 4096, 0);
        if (ml2 == 0)
            CHECK(munlock(mem, 4096) == 0, "munlock2");
        else
            CHECK(errno == EPERM || errno == ENOMEM || errno == EAGAIN ||
                  errno == EINVAL, "mlock2 denied");
        errno = 0;
        int mla = mlockall(MCL_CURRENT);
        CHECK(mla == 0 || (mla == -1 && errno == EPERM), "mlockall");
        CHECK(munlockall() == 0, "munlockall");
        CHECK(munmap(mem, 8192) == 0, "munmap");
    }

    sync();

    /* clean up the temporary tree */
    unlink("f1");
    unlink("sym");
    unlink("sym2");
    unlink("hard_moved");
    unlink("hard2_moved");
    unlink("fifo");
    unlink("fifo2");
    unlink("node");
    unlink("node2");
    unlink("iofile");
    unlink("cfr_src");
    unlink("cfr_dst");
    rmdir("d1");
    rmdir("d2");
    fchdir(cwd_fd);
    close(cwd_fd);
    rmdir(root);

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("file extra ok");
    return 0;
}
