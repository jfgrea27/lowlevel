#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    char buf[4096];

    // this sets the non-blocking flags.
    int fl = fcntl(STDIN_FILENO, F_GETFL);
    fcntl(STDIN_FILENO, F_SETFL, fl | O_NONBLOCK);

    ssize_t n = read(STDIN_FILENO, buf, sizeof buf);

    for (int tries = 0;; tries++)
    {
        ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
        if (n >= 0)
        {
            printf("got %zd bytes after %d tries\n", n, tries);
            break;
        }
        if (errno != EAGAIN)
        {
            perror("read");
            break;
        }
        /* "other work" goes here */
        usleep(100000);
    }

    return 0;
}