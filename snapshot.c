#include <arpa/inet.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0); // TCP
    if (fd < 0)
    {
        perror("socket");
        return 1;
    }
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;                     // アドレスの種類
    a.sin_port = htons(8001);                   // ポート番号
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // IPアドレス

    int ret = connect(fd, (struct sockaddr *)&a, sizeof(a));
    if (ret < 0)
    {
        perror("connect");
        close(fd);
        return 1;
    }
    const char *req = "GET /snapshot HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n";
    ssize_t n = write(fd, req, strlen(req));
    close(fd);
    return 0;
}

// AF_INET: IPv4を利用する
