/* B7 httpd: one-shot loopback HTTP server for the curl probe.
 * Usage: B7-httpd PORT
 * Serves "B7-HTTPD-OK" on http://127.0.0.1:PORT/ until killed.
 */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    static const char body[] = "B7-HTTPD-OK\n";
    char resp[256], req[1024];
    struct sockaddr_in sa;
    int one = 1, s, c, n, len;

    if(argc != 2)
        return 2;
    s = socket(AF_INET, SOCK_STREAM, 0);
    if(s < 0)
        return 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((unsigned short)atoi(argv[1]));
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if(bind(s, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(s, 5) < 0)
        return 1;
    printf("LISTENING %s\n", argv[1]);
    fflush(stdout);
    len = snprintf(resp, sizeof(resp),
                   "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
                   "Content-Length: %zu\r\nConnection: close\r\n\r\n%s",
                   sizeof(body) - 1, body);
    for(;;) {
        c = accept(s, NULL, NULL);
        if(c < 0)
            continue;
        n = (int)read(c, req, sizeof(req));
        (void)n;
        (void)write(c, resp, (size_t)len);
        close(c);
    }
    return 0;
}
