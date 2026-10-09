#include <fcntl.h>
#include <liburing.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

struct req
{
    const char *name;
    char buf[4096];
};

static struct req file_req = {.name = "file"};
static struct req pipe_req = {.name = "pipe"};

int main(void)
{
    struct io_uring ring;
    int ret = io_uring_queue_init(8, &ring, 0); // create the rings (8 entries)
    if (ret < 0)
    {
        fprintf(stderr, "io_uring_queue_init: %s\n", strerror(-ret));
        return 1;
    }

    int file_fd = open("input.txt", O_RDONLY);
    if (file_fd < 0)
    {
        perror("input.txt");
        return 1;
    }

    // 1. Describe two reads (nothing is sent to the kernel yet)
    struct io_uring_sqe *sqe;

    sqe = io_uring_get_sqe(&ring);
    io_uring_prep_read(sqe, file_fd, file_req.buf, sizeof file_req.buf, 0); // offset 0
    io_uring_sqe_set_data(sqe, &file_req);                                  // tag, so we know which one finished

    sqe = io_uring_get_sqe(&ring);
    io_uring_prep_read(sqe, STDIN_FILENO, pipe_req.buf, sizeof pipe_req.buf, -1); // -1 = current position (pipes)
    io_uring_sqe_set_data(sqe, &pipe_req);

    // 2. Hand both to the kernel in ONE syscall, then carry on immediately
    io_uring_submit(&ring);

    // 3. Do work; collect completions as they arrive
    int done = 0;
    long work = 0;
    while (done < 2)
    {
        struct io_uring_cqe *cqe;
        while (io_uring_peek_cqe(&ring, &cqe) == 0)
        { // no syscall: reads shared memory
            struct req *r = io_uring_cqe_get_data(cqe);
            if (cqe->res < 0)
                fprintf(stderr, "%s: %s\n", r->name, strerror(-cqe->res));
            else
                printf("%s done after %ld units of work: %d bytes: %.*s\n",
                       r->name, work, cqe->res, cqe->res, r->buf);
            io_uring_cqe_seen(&ring, cqe); // mark the completion as consumed
            done++;
        }
        work++;
        usleep(100000); // stand-in for real work
    }

    io_uring_queue_exit(&ring);
    close(file_fd);
    return 0;
}