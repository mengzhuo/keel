/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/mman.h>
#include <sys/msg.h>
#include <sys/sem.h>
#include <sys/shm.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

union semun {
    int val;
    struct semid_ds *buf;
    unsigned short *array;
};

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

static int cleanup_total;
static int cancel_cleanup_total;

static void cleanup_cb(void *arg)
{
    cleanup_total += *(int *)arg;
}

static void cancel_cleanup_cb(void *arg)
{
    cancel_cleanup_total += *(int *)arg;
}

static void *cancel_worker(void *arg)
{
    (void)arg;
    int one = 1;
    pthread_cleanup_push(cancel_cleanup_cb, &one);
    for (;;) {
        pthread_testcancel();
        usleep(1000);
    }
    pthread_cleanup_pop(0);
    return NULL;
}

int main(void)
{
    /* ftok on an existing file */
    char ftpath[] = "/tmp/keel-ftok-XXXXXX";
    int ffd = mkstemp(ftpath);
    CHECK(ffd >= 0, "mkstemp ftok");
    if (ffd >= 0) {
        close(ffd);
        key_t key = ftok(ftpath, 'k');
        CHECK(key != (key_t)-1, "ftok");
        unlink(ftpath);
    }

    /* SysV message queues */
    int qid = msgget(IPC_PRIVATE, 0600 | IPC_CREAT);
    CHECK(qid >= 0, "msgget");
    if (qid >= 0) {
        struct {
            long mtype;
            char mtext[32];
        } msg, rmsg;
        memset(&msg, 0, sizeof msg);
        msg.mtype = 7;
        memcpy(msg.mtext, "hello", 5);
        CHECK(msgsnd(qid, &msg, 5, 0) == 0, "msgsnd");
        memset(&rmsg, 0, sizeof rmsg);
        ssize_t rn = msgrcv(qid, &rmsg, sizeof rmsg.mtext, 0, 0);
        CHECK(rn == 5 && rmsg.mtype == 7 &&
              memcmp(rmsg.mtext, "hello", 5) == 0, "msgrcv");
        struct msqid_ds qds;
        memset(&qds, 0, sizeof qds);
        CHECK(msgctl(qid, IPC_STAT, &qds) == 0 && qds.msg_qnum == 0,
              "msgctl stat");
        CHECK(msgctl(qid, IPC_RMID, NULL) == 0, "msgctl rmid");
    }

    /* SysV semaphores */
    int semid = semget(IPC_PRIVATE, 1, 0600 | IPC_CREAT);
    CHECK(semid >= 0, "semget");
    if (semid >= 0) {
        union semun su;
        memset(&su, 0, sizeof su);
        su.val = 2;
        CHECK(semctl(semid, 0, SETVAL, su) == 0, "semctl SETVAL");
        struct sembuf sop;
        sop.sem_num = 0;
        sop.sem_op = -1;
        sop.sem_flg = 0;
        CHECK(semop(semid, &sop, 1) == 0, "semop");
        CHECK(semctl(semid, 0, GETVAL) == 1, "semctl GETVAL");
        sop.sem_op = 1;
        CHECK(semop(semid, &sop, 1) == 0, "semop post");
        CHECK(semctl(semid, 0, IPC_RMID) == 0, "semctl rmid");
    }

    /* SysV shared memory */
    int shmid = shmget(IPC_PRIVATE, 4096, 0600 | IPC_CREAT);
    CHECK(shmid >= 0, "shmget");
    if (shmid >= 0) {
        void *sp = shmat(shmid, NULL, 0);
        CHECK(sp != (void *)-1, "shmat");
        if (sp != (void *)-1) {
            memcpy(sp, "shared", 7);
            CHECK(memcmp(sp, "shared", 7) == 0, "shm content");
            struct shmid_ds sds;
            memset(&sds, 0, sizeof sds);
            CHECK(shmctl(shmid, IPC_STAT, &sds) == 0 &&
                  sds.shm_segsz == 4096, "shmctl stat");
            CHECK(shmdt(sp) == 0, "shmdt");
        }
        CHECK(shmctl(shmid, IPC_RMID, NULL) == 0, "shmctl rmid");
    }

    /* POSIX shared memory */
    char shmname[64];
    snprintf(shmname, sizeof shmname, "/keel-shm-%d", (int)getpid());
    int sfd = shm_open(shmname, O_CREAT | O_RDWR | O_EXCL, 0600);
    CHECK(sfd >= 0, "shm_open");
    if (sfd >= 0) {
        CHECK(ftruncate(sfd, 4096) == 0, "shm ftruncate");
        CHECK(write(sfd, "posix", 5) == 5, "shm write");
        CHECK(lseek(sfd, 0, SEEK_SET) == 0, "shm lseek");
        char b[8] = {0};
        ssize_t got = read(sfd, b, sizeof b - 1);
        CHECK(got >= 5 && memcmp(b, "posix", 5) == 0, "shm read");
        close(sfd);
    }
    CHECK(shm_unlink(shmname) == 0, "shm_unlink");

    /* POSIX named semaphore */
    char semname[64];
    snprintf(semname, sizeof semname, "/keel-sem-%d", (int)getpid());
    sem_t *sem = sem_open(semname, O_CREAT | O_EXCL, 0600, 1);
    CHECK(sem != SEM_FAILED, "sem_open");
    if (sem != SEM_FAILED) {
        int val = -1;
        CHECK(sem_getvalue(sem, &val) == 0 && val == 1, "sem_getvalue");
        CHECK(sem_wait(sem) == 0, "sem_wait");
        CHECK(sem_post(sem) == 0, "sem_post");
        CHECK(sem_close(sem) == 0, "sem_close");
    }
    CHECK(sem_unlink(semname) == 0, "sem_unlink");

    /* recvfrom on a local datagram socketpair */
    int sv[2];
    CHECK(socketpair(AF_UNIX, SOCK_DGRAM, 0, sv) == 0, "socketpair");
    if (sv[0] >= 0 && sv[1] >= 0) {
        CHECK(send(sv[0], "recv", 4, 0) == 4, "send");
        char rb[8] = {0};
        ssize_t rn = recvfrom(sv[1], rb, sizeof rb - 1, 0, NULL, NULL);
        CHECK(rn == 4 && memcmp(rb, "recv", 4) == 0, "recvfrom");
        close(sv[0]);
        close(sv[1]);
    }

    /* pthread cleanup push/pop */
    int one = 1;
    pthread_cleanup_push(cleanup_cb, &one);
    pthread_cleanup_pop(1);
    CHECK(cleanup_total == 1, "pthread_cleanup_pop runs");

    /* pthread_mutexattr_setprotocol */
    pthread_mutexattr_t mattr;
    CHECK(pthread_mutexattr_init(&mattr) == 0, "mutexattr_init");
    CHECK(pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_NONE) == 0,
          "setprotocol none");
    CHECK(pthread_mutexattr_setprotocol(&mattr, PTHREAD_PRIO_INHERIT) == 0,
          "setprotocol inherit");
    int proto = -1;
    CHECK(pthread_mutexattr_getprotocol(&mattr, &proto) == 0 &&
          proto == PTHREAD_PRIO_INHERIT, "getprotocol");
    CHECK(pthread_mutexattr_setprotocol(&mattr, 2) == ENOTSUP,
          "setprotocol protect unsupported");
    CHECK(pthread_mutexattr_setprotocol(&mattr, 99) == EINVAL,
          "setprotocol invalid");

    /* Robust mutex consistent check (normal owner is not pending) */
    pthread_mutexattr_t rattr;
    CHECK(pthread_mutexattr_init(&rattr) == 0, "robust attr init");
    CHECK(pthread_mutexattr_setrobust(&rattr, PTHREAD_MUTEX_ROBUST) == 0,
          "setrobust");
    pthread_mutex_t rmtx;
    CHECK(pthread_mutex_init(&rmtx, &rattr) == 0, "robust mutex init");
    CHECK(pthread_mutex_lock(&rmtx) == 0, "robust lock");
    CHECK(pthread_mutex_consistent(&rmtx) == EINVAL,
          "consistent on healthy robust mutex");
    CHECK(pthread_mutex_unlock(&rmtx) == 0, "robust unlock");
    pthread_mutex_destroy(&rmtx);
    pthread_mutexattr_destroy(&rattr);
    pthread_mutexattr_destroy(&mattr);

    /* pthread_kill and pthread_cancel */
    pthread_t th;
    CHECK(pthread_create(&th, NULL, cancel_worker, NULL) == 0,
          "pthread_create cancel worker");
    if (th) {
        usleep(20000);
        CHECK(pthread_kill(th, 0) == 0, "pthread_kill sig0");
        CHECK(pthread_cancel(th) == 0, "pthread_cancel");
        void *ret = NULL;
        CHECK(pthread_join(th, &ret) == 0 && ret == PTHREAD_CANCELED,
              "cancelled thread joins with PTHREAD_CANCELED");
        CHECK(cancel_cleanup_total == 1,
              "cancel ran cleanup handler");
    }

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("ipc coverage ok");
    return 0;
}
