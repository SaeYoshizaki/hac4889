#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <sys/socket.h>

/* ヘッダ領域から Content-Length を取り出す（大文字小文字無視）。無ければ -1。 */
static long content_length(const unsigned char *h, size_t n)
{
    const char *key = "content-length:";
    for (size_t i = 0; i + 15 < n; i++) {
        size_t k = 0;
        while (k < 15 && tolower(h[i + k]) == key[k]) k++;
        if (k == 15) {
            const char *p = (const char *)h + i + 15;
            while (*p == ' ') p++;
            return atol(p);
        }
    }
    return -1;
}

int main(int argc, char **argv)
{
    const char *outfile = argc >= 2 ? argv[1] : "snapshot.jpg";
    int port = argc >= 3 ? atoi(argv[2]) : 8001;
    const char *path = argc >= 4 ? argv[3] : "/snapshot";

    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); return 1; }

    struct timeval tv = { 3, 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);

    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) < 0) { perror("connect"); close(fd); return 1; }

    char req[256];
    int rn = snprintf(req, sizeof req, "GET %s HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n", path);
    if (write(fd, req, rn) < 0) { perror("write"); close(fd); return 1; }

    unsigned char *resp = NULL;
    size_t len = 0, cap = 0, hdr = 0;   /* hdr = 本体開始オフセット(0=ヘッダ未確定) */
    long clen = -1;
    for (;;) {
        if (cap - len < 4096) {
            cap = cap ? cap * 2 : 16384;
            unsigned char *tmp = realloc(resp, cap);
            if (!tmp) { perror("realloc"); free(resp); close(fd); return 1; }
            resp = tmp;
        }
        ssize_t n = read(fd, resp + len, cap - len);
        if (n < 0) { fprintf(stderr, "read: timeout after %zu bytes\n", len); break; }
        if (n == 0) break;
        len += (size_t)n;

        if (!hdr) {
            for (size_t i = 0; i + 3 < len; i++) {
                if (resp[i] == '\r' && resp[i+1] == '\n' && resp[i+2] == '\r' && resp[i+3] == '\n') {
                    hdr = i + 4;
                    clen = content_length(resp, i);
                    break;
                }
            }
        }
        /* Content-Length ぶん本体を受け取ったら、接続が閉じるのを待たずに終了（=一瞬） */
        if (hdr && clen >= 0 && len >= hdr + (size_t)clen) break;
    }
    close(fd);

    if (len == 0) { fprintf(stderr, "no response\n"); free(resp); return 1; }

    fprintf(stderr, "[headers] %.*s\n", (int)((hdr ? hdr : len) < 400 ? (hdr ? hdr : len) : 400), (char *)resp);

    int ok200 = (len >= 12 && memcmp(resp, "HTTP/1.", 7) == 0 && memcmp(resp + 9, "200", 3) == 0);
    if (!ok200 || !hdr) { free(resp); return 2; }

    size_t bodylen = len - hdr;
    if (clen >= 0 && (size_t)clen < bodylen) bodylen = (size_t)clen;

    int out = open(outfile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) { perror(outfile); free(resp); return 1; }
    ssize_t w = write(out, resp + hdr, bodylen);
    close(out);
    free(resp);
    if (w < 0 || (size_t)w != bodylen) { fprintf(stderr, "write failed\n"); return 1; }

    printf("saved %zu bytes to %s\n", bodylen, outfile);
    return 0;
}
