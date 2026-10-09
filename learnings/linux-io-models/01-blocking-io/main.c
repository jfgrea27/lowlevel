#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char buf[4096];

    ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
    if (n < 0)
        printf("read failed: %s\n", strerror(errno));
    else
        printf("read %zd bytes\n", n);

    return 0;
}