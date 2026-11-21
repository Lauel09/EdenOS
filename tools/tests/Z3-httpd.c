/* Z3-httpd.c -- tiny fixed-response HTTP server for the Z3 loopback gate.
 * Binds 127.0.0.1:18080, serves one GET, exits. */
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>

int main(void) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return 1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(18080);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0) return 2;
    if (listen(s, 4) < 0) return 3;
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) continue;
        char req[4096];
        ssize_t n = recv(c, req, sizeof(req) - 1, 0);
        if (n < 0) n = 0;
        req[n] = 0;
        const char *body = "hello-z3";
        char resp[512];
        int len = snprintf(resp, sizeof(resp),
            "HTTP/1.1 200 OK\r\n"
            "Content-Type: text/plain\r\n"
            "Content-Length: %d\r\n"
            "Connection: close\r\n"
            "\r\n"
            "%s", (int)strlen(body), body);
        send(c, resp, (size_t)len, 0);
        close(c);
    }
    return 0;
}
