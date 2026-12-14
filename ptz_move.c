#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    if (argc != 3)
    { // プログラム名 x座標 y座標 と入力した時以外は受け付けないため
        printf("Usage: ./ptz_move <x> <y>\n");
        return 2;
    }
    char *end;
    errno = 0;
    long x = strtol(argv[1], &end, 10);
    if (end == argv[1] || *end != '\0' || errno == ERANGE)
    {
        printf("Invalid X coordinate\n");
        return 2;
    }
    errno = 0;
    long y = strtol(argv[2], &end, 10);
    if (end == argv[2] || *end != '\0' || errno == ERANGE)
    {
        printf("Invalid Y coordinate\n");
        return 2;
    }
    printf("x = %ld\ny = %ld\n", x, y);

    int fd = open("/dev/ptz", O_RDWR);
    if (fd < 0)
    {
        perror("/dev/ptz");
        return 1;
    }
    int r[4] = {0};
    int ret = ioctl(fd, 0x81, r);
    if (ret < 0)
    {
        perror("ioctl 0x81");
        close(fd);
        return 1;
    }
    if (x <= r[0] && x >= 0 && y >= 0 && y <= r[1])
    {
        int p[4] = {x, y, 0, 0};

        ret = ioctl(fd, 0x83, p);
        if (ret < 0)
        {
            perror("ioctl 0x83");
            close(fd);
            return 1;
        }
    }
    else
    {
        printf("Out of range\n");
        close(fd);
        return 1;
    }
    printf("Move requested: x = %ld, y = %ld\n", x, y);
    close(fd);

    return 0;
}
// 0x81: 可動範囲の取得
// 0x82: 現在位置の取得
// 0x83: 指定位置への移動
