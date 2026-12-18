/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <net/ethernet.h>
#include <netdb.h>
#include <netinet/ether.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

int main(void)
{
    /* /etc/services iteration and lookups */
    setservent(1);
    struct servent *se;
    int serv_count = 0;
    char serv_name[128] = "";
    char serv_proto[32] = "";
    int serv_port = 0;
    while ((se = getservent()) != NULL) {
        if (serv_count == 0 && se->s_name != NULL && se->s_proto != NULL) {
            snprintf(serv_name, sizeof serv_name, "%s", se->s_name);
            snprintf(serv_proto, sizeof serv_proto, "%s", se->s_proto);
            serv_port = se->s_port;
        }
        serv_count++;
    }
    endservent();
    if (access("/etc/services", R_OK) == 0)
        CHECK(serv_count > 0, "getservent entries");
    if (serv_count > 0) {
        se = getservbyname(serv_name, serv_proto);
        CHECK(se != NULL && se->s_port == serv_port &&
              strcmp(se->s_name, serv_name) == 0, "getservbyname");
        se = getservbyport(serv_port, serv_proto);
        CHECK(se != NULL && strcmp(se->s_name, serv_name) == 0,
              "getservbyport");
        struct servent out;
        char buf[1024];
        struct servent *res = NULL;
        int rc = getservbyname_r(serv_name, serv_proto, &out, buf, sizeof buf, &res);
        CHECK(rc == 0 && res == &out && res->s_port == serv_port &&
              strcmp(res->s_name, serv_name) == 0, "getservbyname_r");
        res = NULL;
        rc = getservbyport_r(serv_port, serv_proto, &out, buf, sizeof buf, &res);
        CHECK(rc == 0 && res == &out && res->s_port == serv_port,
              "getservbyport_r");
        char tiny[4];
        res = NULL;
        rc = getservbyname_r(serv_name, serv_proto, &out, tiny, sizeof tiny, &res);
        CHECK(rc == ERANGE && res == NULL, "getservbyname_r ERANGE");
        res = NULL;
        rc = getservbyport_r(serv_port, serv_proto, &out, tiny, sizeof tiny, &res);
        CHECK(rc == ERANGE && res == NULL, "getservbyport_r ERANGE");
        CHECK(getservbyname_r(serv_name, serv_proto, &out, buf, sizeof buf, NULL) == EINVAL,
              "getservbyname_r null result");
    }
    CHECK(getservbyname(NULL, "tcp") == NULL, "getservbyname null");
    CHECK(getservbyname("keel-no-such-service", "tcp") == NULL,
          "getservbyname missing");

    /* /etc/protocols (with builtin fallback) */
    setprotoent(1);
    struct protoent *pe;
    int proto_count = 0;
    while ((pe = getprotoent()) != NULL)
        proto_count++;
    endprotoent();
    CHECK(proto_count > 0, "getprotoent entries");
    pe = getprotobyname("tcp");
    CHECK(pe != NULL && pe->p_proto == 6 && strcmp(pe->p_name, "tcp") == 0,
          "getprotobyname tcp");
    pe = getprotobynumber(6);
    CHECK(pe != NULL && strcmp(pe->p_name, "tcp") == 0, "getprotobynumber 6");
    CHECK(getprotobyname(NULL) == NULL, "getprotobyname null");
    CHECK(getprotobyname("keel-no-such-protocol") == NULL, "getprotobyname missing");
    CHECK(getprotobynumber(-1) == NULL, "getprotobynumber invalid");

    /* /etc/networks plus builtin loopback/default fallback */
    setnetent(1);
    struct netent *ne;
    int net_count = 0;
    while ((ne = getnetent()) != NULL)
        net_count++;
    endnetent();
    ne = getnetbyname("loopback");
    CHECK(ne != NULL && ne->n_addrtype == AF_INET &&
          strcmp(ne->n_name, "loopback") == 0, "getnetbyname loopback");
    ne = getnetbyname("default");
    CHECK(ne != NULL && ne->n_addrtype == AF_INET &&
          strcmp(ne->n_name, "default") == 0, "getnetbyname default");
    CHECK(getnetbyname(NULL) == NULL, "getnetbyname null");
    CHECK(getnetbyname("keel-no-such-network") == NULL, "getnetbyname missing");
    CHECK(getnetbyaddr(0, AF_INET6) == NULL, "getnetbyaddr invalid family");
    (void)getnetbyaddr(0x7f000000u, AF_INET);
    if (net_count > 0) {
        /* Iteration already exercises /etc/networks when present. */
    }

    /* /etc/hosts iteration and reentrant lookups */
    sethostent(1);
    struct hostent *he;
    int host_count = 0;
    while ((he = gethostent()) != NULL) {
        CHECK(he->h_name != NULL && he->h_addrtype == AF_INET &&
              he->h_length == 4 && he->h_addr_list != NULL &&
              he->h_addr_list[0] != NULL, "gethostent entry");
        host_count++;
    }
    endhostent();
    CHECK(host_count > 0, "gethostent entries");

    he = gethostbyname("127.0.0.1");
    CHECK(he != NULL && he->h_length == 4 && he->h_addrtype == AF_INET &&
          (unsigned char)he->h_addr_list[0][0] == 127 &&
          (unsigned char)he->h_addr_list[0][3] == 1, "gethostbyname numeric");
    he = gethostbyname2("::1", AF_INET6);
    CHECK(he != NULL && he->h_length == 16 && he->h_addrtype == AF_INET6,
          "gethostbyname2 v6");

    struct hostent hout;
    char hbuf[1024];
    struct hostent *hres = NULL;
    int herr = 0;
    int rc = gethostbyname_r("127.0.0.1", &hout, hbuf, sizeof hbuf, &hres, &herr);
    CHECK(rc == 0 && hres == &hout && hres->h_length == 4, "gethostbyname_r");
    char hsmall[4];
    hres = NULL;
    rc = gethostbyname_r("127.0.0.1", &hout, hsmall, sizeof hsmall, &hres, &herr);
    CHECK(rc == ERANGE && hres == NULL && herr == NO_RECOVERY,
          "gethostbyname_r ERANGE");
    hres = NULL;
    rc = gethostbyname2_r("::1", AF_INET6, &hout, hbuf, sizeof hbuf, &hres, &herr);
    CHECK(rc == 0 && hres == &hout && hres->h_length == 16, "gethostbyname2_r");

    unsigned char loop[4] = {127, 0, 0, 1};
    he = gethostbyaddr(loop, sizeof loop, AF_INET);
    CHECK(he != NULL && he->h_name != NULL && he->h_name[0] != '\0' &&
          he->h_length == 4, "gethostbyaddr");
    hres = NULL;
    rc = gethostbyaddr_r(loop, sizeof loop, AF_INET, &hout, hbuf, sizeof hbuf,
                         &hres, &herr);
    CHECK(rc == 0 && hres == &hout && hres->h_length == 4, "gethostbyaddr_r");
    hres = NULL;
    rc = gethostbyaddr_r(loop, sizeof loop, AF_INET, &hout, hsmall, sizeof hsmall,
                         &hres, &herr);
    CHECK(rc == ERANGE && hres == NULL, "gethostbyaddr_r ERANGE");
    CHECK(gethostbyaddr(loop, 3, AF_INET) == NULL, "gethostbyaddr short len");
    CHECK(gethostbyaddr(loop, sizeof loop, AF_INET6) == NULL,
          "gethostbyaddr bad family");

    /* gai_strerror for known and unknown codes */
    const char *e1 = gai_strerror(EAI_BADFLAGS);
    const char *e2 = gai_strerror(EAI_NONAME);
    const char *e3 = gai_strerror(12345);
    CHECK(e1 != NULL && e2 != NULL && e3 != NULL && strcmp(e1, e2) != 0 &&
          strstr(e3, "Unknown") != NULL, "gai_strerror");
    (void)gai_strerror(EAI_AGAIN);
    (void)gai_strerror(EAI_FAIL);
    (void)gai_strerror(EAI_NODATA);
    (void)gai_strerror(EAI_FAMILY);
    (void)gai_strerror(EAI_SOCKTYPE);
    (void)gai_strerror(EAI_SERVICE);
    (void)gai_strerror(EAI_MEMORY);
    (void)gai_strerror(EAI_SYSTEM);
    (void)gai_strerror(EAI_OVERFLOW);

    /* Ethernet address conversions */
    struct ether_addr ea;
    memset(&ea, 0, sizeof ea);
    struct ether_addr *ep = ether_aton("00:11:22:33:44:55");
    CHECK(ep != NULL && ep->ether_addr_octet[0] == 0x00 &&
          ep->ether_addr_octet[1] == 0x11 &&
          ep->ether_addr_octet[2] == 0x22 &&
          ep->ether_addr_octet[3] == 0x33 &&
          ep->ether_addr_octet[4] == 0x44 &&
          ep->ether_addr_octet[5] == 0x55, "ether_aton");
    char *es = ether_ntoa(ep);
    CHECK(es != NULL && strcmp(es, "00:11:22:33:44:55") == 0, "ether_ntoa");
    CHECK(ether_aton_r("aa:bb:cc:dd:ee:ff", &ea) == &ea &&
          ea.ether_addr_octet[0] == 0xaa && ea.ether_addr_octet[5] == 0xff,
          "ether_aton_r");
    char ebuf[32];
    CHECK(ether_ntoa_r(&ea, ebuf) == ebuf &&
          strcmp(ebuf, "aa:bb:cc:dd:ee:ff") == 0, "ether_ntoa_r");
    CHECK(ether_aton_r("aa:bb:cc:dd:ee", &ea) == NULL, "ether_aton_r short");
    CHECK(ether_aton_r("aa:bb:cc:dd:ee:gg", &ea) == NULL, "ether_aton_r invalid");
    CHECK(ether_aton_r("aa:bb:cc:dd:ee:ff:00", &ea) == NULL, "ether_aton_r long");

    char host[64];
    CHECK(ether_line("00:11:22:33:44:55 host1\n", &ea, host) == 0 &&
          strcmp(host, "host1") == 0 && ea.ether_addr_octet[3] == 0x33,
          "ether_line");
    CHECK(ether_line("not-a-mac host1\n", &ea, host) == -1, "ether_line invalid");
    struct ether_addr mac;
    memset(&mac, 0, sizeof mac);
    mac.ether_addr_octet[5] = 5;
    char hostname[128];
    int er = ether_hostton("keel-no-such-host", &mac);
    CHECK(er == -1 || er == 0, "ether_hostton");
    er = ether_ntohost(hostname, &mac);
    CHECK(er == -1 || er == 0, "ether_ntohost");
    CHECK(ether_hostton(NULL, &mac) == -1, "ether_hostton null");
    CHECK(ether_ntohost(NULL, &mac) == -1, "ether_ntohost null");

    /* ttyname and ttyname_r on a pty and on a non-tty */
    int pty = posix_openpt(O_RDWR | O_NOCTTY);
    if (pty >= 0) {
        CHECK(grantpt(pty) == 0, "grantpt");
        CHECK(unlockpt(pty) == 0, "unlockpt");
        char *pname = ptsname(pty);
        CHECK(pname != NULL, "ptsname");
        if (pname != NULL) {
            int slave = open(pname, O_RDWR | O_NOCTTY);
            if (slave >= 0) {
                char tbuf[256];
                CHECK(ttyname_r(slave, tbuf, sizeof tbuf) == 0 &&
                      strcmp(tbuf, pname) == 0, "ttyname_r pty");
                char *tn = ttyname(slave);
                CHECK(tn != NULL && strcmp(tn, pname) == 0, "ttyname pty");
                CHECK(ttyname_r(slave, tbuf, 2) == ERANGE, "ttyname_r ERANGE");
                CHECK(ttyname_r(slave, NULL, sizeof tbuf) == EINVAL,
                      "ttyname_r null");
                close(slave);
            }
        }
        close(pty);
    }
    int nullfd = open("/dev/null", O_RDONLY);
    if (nullfd >= 0) {
        char tbuf[64];
        CHECK(ttyname_r(nullfd, tbuf, sizeof tbuf) == ENOTTY, "ttyname_r non-tty");
        CHECK(ttyname(nullfd) == NULL, "ttyname non-tty");
        close(nullfd);
    }

    /* initgroups validates arguments and only needs privilege to change groups */
    errno = 0;
    CHECK(initgroups(NULL, 0) == -1 && errno == EINVAL, "initgroups null");
    errno = 0;
    int ir = initgroups("root", 0);
    if (geteuid() == 0)
        CHECK(ir == 0, "initgroups root");
    else
        CHECK(ir == -1 && errno == EPERM, "initgroups unprivileged");

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("netdb database ok");
    return 0;
}
