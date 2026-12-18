/* Copyright (c) 2026 Meng Zhuo */
/* SPDX-License-Identifier: BSD-3-Clause */

#include <arpa/inet.h>
#include <errno.h>
#include <ifaddrs.h>
#include <limits.h>
#include <net/if.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static int failures;
#define CHECK(cond, msg) do { \
    if (!(cond)) { printf("FAIL: %s\n", msg); failures++; } \
} while (0)

int main(void)
{
    struct ifaddrs *ifa = NULL;
    errno = 0;
    CHECK(getifaddrs(NULL) == -1 && errno == EINVAL, "getifaddrs null");
    freeifaddrs(NULL);

    CHECK(getifaddrs(&ifa) == 0 && ifa != NULL, "getifaddrs");
    int count = 0;
    int saw_lo = 0;
    int saw_address = 0;
    for (struct ifaddrs *p = ifa; p != NULL; p = p->ifa_next) {
        count++;
        CHECK(p->ifa_name != NULL && p->ifa_name[0] != '\0', "ifa_name");
        if (p->ifa_name != NULL && strcmp(p->ifa_name, "lo") == 0) {
            saw_lo = 1;
            CHECK((p->ifa_flags & IFF_LOOPBACK) != 0, "lo flags");
        }
        if (p->ifa_addr != NULL) {
            int family = p->ifa_addr->sa_family;
            CHECK(family == AF_INET || family == AF_INET6 || family == AF_PACKET,
                  "ifa_addr family");
            if (family == AF_INET || family == AF_INET6) {
                saw_address = 1;
                CHECK(p->ifa_netmask != NULL, "ifa_netmask");
                CHECK(p->ifa_netmask->sa_family == family, "netmask family");
                if (family == AF_INET) {
                    struct sockaddr_in *sin = (struct sockaddr_in *)p->ifa_addr;
                    struct sockaddr_in *mask = (struct sockaddr_in *)p->ifa_netmask;
                    char addr[INET_ADDRSTRLEN];
                    CHECK(inet_ntop(AF_INET, &sin->sin_addr, addr, sizeof addr) != NULL,
                          "inet_ntop");
                    (void)mask;
                }
            }
        }
    }
    CHECK(count > 0, "ifaddrs entries");
    CHECK(saw_lo, "loopback entry");
    (void)saw_address;
    freeifaddrs(ifa);

    unsigned lo_idx = if_nametoindex("lo");
    CHECK(lo_idx > 0, "if_nametoindex lo");
    CHECK(if_nametoindex(NULL) == 0, "if_nametoindex null");
    CHECK(if_nametoindex("") == 0, "if_nametoindex empty");
    CHECK(if_nametoindex("keel-no-such-if") == 0, "if_nametoindex missing");

    char name[IF_NAMESIZE];
    CHECK(if_indextoname(lo_idx, name) == name && strcmp(name, "lo") == 0,
          "if_indextoname");
    errno = 0;
    CHECK(if_indextoname(0, name) == NULL && errno == ENODEV, "if_indextoname 0");
    errno = 0;
    CHECK(if_indextoname(lo_idx, NULL) == NULL && errno == ENODEV,
          "if_indextoname null");
    errno = 0;
    CHECK(if_indextoname(UINT_MAX, name) == NULL && errno == ENODEV,
          "if_indextoname missing");

    struct if_nameindex *ni = if_nameindex();
    CHECK(ni != NULL, "if_nameindex");
    if (ni != NULL) {
        int found = 0;
        for (struct if_nameindex *p = ni; p->if_index != 0; p++) {
            CHECK(p->if_name != NULL && p->if_name[0] != '\0', "nameindex name");
            if (p->if_index == lo_idx && p->if_name != NULL &&
                strcmp(p->if_name, "lo") == 0)
                found = 1;
        }
        CHECK(ni[0].if_index != 0 || ni[0].if_name == NULL, "nameindex terminator");
        CHECK(found, "nameindex has lo");
        if_freenameindex(ni);
    }
    if_freenameindex(NULL);

    if (failures) {
        printf("FAILURES: %d\n", failures);
        return 1;
    }
    puts("ifaddrs ok");
    return 0;
}
