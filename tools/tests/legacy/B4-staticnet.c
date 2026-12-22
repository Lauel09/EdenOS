#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>

static int find_iface(char *out, size_t outlen) {
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) != 0) return 0;
    int ok = 0;
    for (struct ifaddrs *cur = list; cur; cur = cur->ifa_next) {
        if (!cur->ifa_addr || cur->ifa_addr->sa_family != AF_LINK) continue;
        if (strncmp(cur->ifa_name, "en", 2) != 0) continue;
        snprintf(out, outlen, "%s", cur->ifa_name);
        ok = 1;
        break;
    }
    freeifaddrs(list);
    return ok;
}

int main(int argc, char **argv) {
    char name[IFNAMSIZ] = "";
    if (!find_iface(name, sizeof name)) { printf("B4-STATIC no-interface\n"); return 1; }
    const char *addr = argc > 1 ? argv[1] : "10.0.2.15";
    const char *mask = argc > 2 ? argv[2] : "255.255.255.0";
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) { printf("B4-STATIC socket-fail\n"); return 1; }
    struct ifreq ifr;
    memset(&ifr, 0, sizeof ifr);
    snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "%s", name);
    struct sockaddr_in *sin = (struct sockaddr_in *)&ifr.ifr_addr;
    sin->sin_family = AF_INET;
    inet_pton(AF_INET, addr, &sin->sin_addr);
    if (ioctl(fd, SIOCSIFADDR, &ifr) != 0) { printf("B4-STATIC addr-fail\n"); close(fd); return 1; }
    memset(&ifr, 0, sizeof ifr);
    snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "%s", name);
    sin = (struct sockaddr_in *)&ifr.ifr_addr;
    sin->sin_family = AF_INET;
    inet_pton(AF_INET, mask, &sin->sin_addr);
    ioctl(fd, SIOCSIFNETMASK, &ifr);
    memset(&ifr, 0, sizeof ifr);
    snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "%s", name);
    if (ioctl(fd, SIOCGIFFLAGS, &ifr) == 0) {
        ifr.ifr_flags |= IFF_UP;
        ioctl(fd, SIOCSIFFLAGS, &ifr);
    }
    close(fd);
    printf("B4-STATIC ok %s %s %s\n", name, addr, mask);
    return 0;
}
