#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <unistd.h>

#define MAX_FDS 16

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        fprintf(stderr, "usage: %s FILE...\n", argv[0]);
        return 1;
    }

    int nfds = argc - 1 < MAX_FDS ? argc - 1 : MAX_FDS;
    struct pollfd fds[MAX_FDS];

    for (int i = 0; i < nfds; i++)
    {
        fds[i].fd = open(argv[i + 1], O_RDONLY);
        if (fds[i].fd < 0)
        {
            perror(argv[i + 1]);
            return 1;
        }
        fds[i].events = POLLIN; // tell me when it's readable
    }

    int remaining = nfds;
    while (remaining > 0)
    {
        // Sleep until at least one fd is ready (-1 = no timeout)
        int ready = poll(fds, nfds, -1);
        if (ready < 0)
        {
            perror("poll");
            return 1;
        }

        for (int i = 0; i < nfds; i++)
        {
            if (!(fds[i].revents & (POLLIN | POLLHUP | POLLERR)))
                continue; // this one isn't ready

            char buf[4096];
            ssize_t n = read(fds[i].fd, buf, sizeof buf); // won't block: poll said ready
            if (n > 0)
            {
                printf("source %d: %.*s", i, (int)n, buf);
            }
            else
            { // 0 = EOF (or error): stop watching it
                close(fds[i].fd);
                fds[i].fd = -1; // poll ignores negative fds
                remaining--;
            }
        }
    }
    return 0;
}