#include <fcntl.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(void)
{
    int fd = open("/dev/ptz", O_RDWR);
    if (fd < 0)
    {
        perror("/dev/ptz");
        return 1;
    }
    printf("fd = %d\n", fd);
    int r[4] = {0};
    int ret = ioctl(fd, 0x81, r);
    if (ret < 0)
    {
        perror("ioctl 0x81");
        close(fd);
        return 1;
    }
    for (int i = 0; i < 4; i++)
    {
        printf("r[%d] = %d\n", i, r[i]);
    }
    int p[4] = {0};
    ret = ioctl(fd, 0x82, p);
    if (ret < 0)
    {
        perror("ioctl 0x82");
        close(fd);
        return 1;
    }

    for (int i = 0; i < 4; i++)
    {
        printf("p[%d] = %d\n", i, p[i]);
    }
    close(fd);
    return 0;
}
