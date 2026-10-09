#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static volatile sig_atomic_t io_ready = 0;

static void on_sigio(int sig)
{
    (void)sig;
    io_ready = 1; // just set a flag: very little is safe inside a signal handler
}

int main(void)
{
    // 1. Install a handler for SIGIO
    struct sigaction sa = {0};
    sa.sa_handler = on_sigio;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGIO, &sa, NULL);

    // 2. Tell the kernel which process gets the signal
    fcntl(STDIN_FILENO, F_SETOWN, getpid());

    // 3. Turn on signal-driven mode (plus non-blocking, so draining can't hang)
    int flags = fcntl(STDIN_FILENO, F_GETFL);
    fcntl(STDIN_FILENO, F_SETFL, flags | O_ASYNC | O_NONBLOCK);

    long work = 0;
    for (;;)
    {
        if (io_ready)
        {
            io_ready = 0; // clear BEFORE reading, so a new signal isn't lost
            char buf[4096];
            ssize_t n;
            while ((n = read(STDIN_FILENO, buf, sizeof buf)) > 0)
                printf("got %zd bytes after %ld units of work: %.*s",
                       n, work, (int)n, buf);
            if (n == 0)
            {
                printf("EOF\n");
                break;
            }
            if (errno != EAGAIN)
            {
                perror("read");
                break;
            }
        }
        work++; // stand-in for real work
        usleep(100000);
    }
    return 0;
}