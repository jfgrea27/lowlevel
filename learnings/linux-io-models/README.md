# Linux I/O models

I/O is the process of reading & writing data. 
Linux offers 5 models for I/O:

1. Blocking I/O: process sleeps until the data is ready. 
2. Non-blocking I/O: call returns immediately and the caller busy loops/polls for results.
3. I/O multiplexing: one thread waits on many **File Descriptors (FD)**.
4. Signal-driven I/O: kernel raise a signal when FD is ready. 
5. Asynchronous I/O: kernel notifies on completion. 

This project will go through each of them through small C code examples. 

## File descriptors

I/O reads/writes to file/stream/socket. 
Each Linux process holds which of these are open in the process' File Descriptor Table. 
Initially, a process will have 3 FDs: `stdout`, `stdin`, `stderr`. 
You can inspect FDs, through `/proc/self/fd/*`. 

Let's take a very simple [fd-demo](00-fd-demo/main.c):

```c
// 00-fd-demo/main.c
#include <stdio.h>

int main(void)
{
    char line[256];

    // sdtin/stdout/stderr
    fgets(line, sizeof line, stdin);
    printf("out: %s", line);
    fprintf(stderr, "err: %s", line);

    // adding fd:
    FILE *log = fopen("log.txt", "w");
    fprintf(log, "log: %s", line);
    fclose(log);

    return 0;
}
```

Compiling
```sh
cd 00-fd-demo
gcc -g main.c -o main # note the -g is for debugging. 

gdb ./main
```

```gdb
(gdb) info proc
(gdb) run
(gdb) n
...
# before the fd init
(gdb) shell ls -l /proc/PID/fd
lrwx------ 1 user group 64 Oct  6 09:41 0 -> /dev/pts/0
lrwx------ 1 user group 64 Oct  6 09:41 1 -> /dev/pts/0
lrwx------ 1 user group 64 Oct  6 09:41 2 -> /dev/pts/0
(gdb) continue
(gdb) shell ls -l /proc/PID/fd
lrwx------ 1 user group 64 Oct  6 09:25 0 -> /dev/pts/0
lrwx------ 1 user group 64 Oct  6 09:25 1 -> /dev/pts/0
lrwx------ 1 user group 64 Oct  6 09:25 2 -> /dev/pts/0
l-wx------ 1 user group 64 Oct  6 09:41 3 -> /path/to/linux-io-models/00-fd-demo/log.txt
...
# after the fd close
(gdb) shell ls -l /proc/PID/fd
lrwx------ 1 user group 64 Oct  6 09:41 0 -> /dev/pts/0
lrwx------ 1 user group 64 Oct  6 09:41 1 -> /dev/pts/0
lrwx------ 1 user group 64 Oct  6 09:41 2 -> /dev/pts/0
```

As you can see, an `fd` is recorded in the process when we open the I/O. 
Note that fds 0, 1, 2 are the `stdin`, `stdout`, `stderr`. 


## 1. Blocking I/O: 

TLDR; Block process during I/O 
System calls: `read()` and `write()`. This is the default. 

Under the hood, the thread waits until the full data has been returned from kernel space. 

Let's look at an [example](01-blocking-io/main.c). Here, the important line is: 

```c
// ...
    ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
// ...
```

This will try to read from `stdin` `fd`, write to the empty buffer `buf`. 

However, if we use `(sleep 3; echo hi)`, the main thread is blocked until data arrives from the pipe. 

```sh
# compile
gcc -O0 main.c -g -o main
# inspect
(sleep 3; echo hi) | strace -T -e trace=read,fcntl ./main
# output: 
# read(3, "\177ELF\2\1\1\3\0\0\0\0\0\0\0\0\3\0\267\0\1\0\0\0\360\206\2\0\0\0\0\0"..., 832) = 832 <0.000122>
## sleeps for 3 seconds
# read(0, "hi\n", 4096)                   = 3 <2.996911>
# read 3 bytes
# +++ exited with 0 +++
```

As we can see, until the 3 seconds of sleep had gone by, the main thread was blocked. 
This is because `(seelp 3; echo hi) |` will: 
1. sleep for 3s, then
2. echo "hi", then
3. pipe the "hi" to our `./main`. 

So the program that runs straight away will only be able to read the data once the data is in the pipe. 

## 2. Non-blocking I/O

TLDR; Block process during I/O 
System calls: `read()` and `write()` but with the additional `O_NONBLOCK` flag: 


Under the hood, the thread can poll for the kernel until the I/O is ready to be consumed (passed back to the user space). This means the thread can continue to do work in the meantime. 

Let's look at an [example](02-blocking-io/main.c). Here, the important line is: 

```c
    // adding the flags including `NONBLOCK`. 
    int fl = fcntl(0, F_GETFL);
    fcntl(0, F_SETFL, fl | O_NONBLOCK);

    ssize_t n = read(STDIN_FILENO, buf, sizeof buf);

// ...
    for (int tries = 0;; tries++) {
        // ...
        ssize_t n = read(STDIN_FILENO, buf, sizeof buf);
        if (errno != EAGAIN)
        {
            perror("read");
            break;
        }
        usleep(1000); // busy doing work. 
        // ...
    }
// ...
```

This time, with the same `(sleep 3; echo hi)`, the main thread is not blocked (it can do work).

```sh
# compile
gcc -O0 main.c -g -o main
# inspect
(sleep 3; echo hi) | strace -T -e trace=read,fcntl ./main
# output: 
# read(3, "\177ELF\2\1\1\3\0\0\0\0\0\0\0\0\3\0\267\0\1\0\0\0\360\206\2\0\0\0\0\0"..., 832) = 832 <0.000073>
# fcntl(0, F_GETFL)                       = 0 (flags O_RDONLY) <0.000077>
# fcntl(0, F_SETFL, O_RDONLY|O_NONBLOCK)  = 0 <0.000076>
# read(0, 0xffffc4190c88, 4096)           = -1 EAGAIN (Resource temporarily unavailable) <0.000047>
# read(0, 0xffffc4190c88, 4096)           = -1 EAGAIN (Resource temporarily unavailable) <0.000063>
# ... 3 seconds worth of these.
# read(0, 0xffffc4190c88, 4096)           = -1 EAGAIN (Resource temporarily unavailable) <0.000046>
# read(0, 0xffffc4190c88, 4096)           = -1 EAGAIN (Resource temporarily unavailable) <0.000065>
# read(0, "hi\n", 4096)                   = 3 <0.000182>
# got 3 bytes after 29 tries
# +++ exited with 0 +++
```

As you can see here, we get a `EAGAIN` error code that signifies 'we're busy with the I/O on this'. 
The thread is therefore not blocked from doing the second call. 

Here, the main thread acts as the event loop, which uses the programs resources on I/O. This wastes system calls which are expensive to a program. 

Looking at the `(seelp 3; echo hi) |` command again, the flow for the program is: 
1. Is there some data to consume? No, go step 2; Yes, go step 4.
2. Do something else for X amount of time. 
3. Go step 1. 
4. Consume the data available. 

## 3. I/O multiplexing

Multiplexing I/O takes [1. Blocking I/0](#1-blocking-io) and handles many `fd`. In order to manage when each `fd` is ready to be consumed, we use the `poll` syscall that tells you if the `fd` is ready. 

`poll` sets up a `pollfd`: 

```c
struct pollfd {
               int   fd;         /* file descriptor */
               short events;     /* requested events */
               short revents;    /* returned events */
           };
```

Let's look at an [example](03-multiplexing-io/main.c). Here, the important line is: 

```c
// define a list of pollfds
struct pollfd fds[MAX_FDS];
    // open the file descriptors
    for (int i = 0; i < nfds; i++)
    {
        fds[i].fd = open(argv[i + 1], O_RDONLY);
        // ...
        fds[i].events = POLLIN; // tell me when it's readable
    }

    while (remaining > 0)
    {
        // Sleep until at least one fd is ready (-1 = no timeout)
        int ready = poll(fds, nfds, -1);
        // ...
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
```

The flow is: 
1. Register the file descriptors. 
2. `poll` the kernel to get updates on the files. This will block until at least one `fd` is ready. 
3. Read from the `fd`, this won't block since the data has arrived (as signalled by step 2.).

`poll` has two types of events: `events` (from user to kernel space) and `revents` (r=returning - from kernel to user space). 
Please refer to the `poll` C API for more details on the types of events `poll` supports. 

Unlike [2. Non-blocking I/O](#2-non-blocking-io), this does still block. However, it allows for handling of several blocking calls concurrently. 

With [1. Blocking I/O](#1-blocking-io), running 2 I/O operations in a single program will run them sequentially. 
But with multiplexing, this can be ran concurrently: 

```sh
# compile
gcc -O0 main.c -g -o main
# inspect
time strace -T -e trace=read,ppoll ./main  <(sleep 3; echo slow) <(sleep 1; echo fast)

# read(3, "\177ELF\2\1\1\3\0\0\0\0\0\0\0\0\3\0\267\0\1\0\0\0\360\206\2\0\0\0\0\0"..., 832) = 832 <0.000116>
# ppoll([{fd=3, events=POLLIN}, {fd=4, events=POLLIN}], 2, NULL, NULL, 0) = 1 ([{fd=4, revents=POLLIN}]) <0.995887>
# read(4, "fast\n", 4096)                 = 5 <0.000010>
# source 1: fast
# ppoll([{fd=3, events=POLLIN}, {fd=4, events=POLLIN}], 2, NULL, NULL, 0) = 1 ([{fd=4, revents=POLLHUP}]) <0.000052>
# read(4, "", 4096)                       = 0 <0.000087>
# ppoll([{fd=3, events=POLLIN}, {fd=-1}], 2, NULL, NULL, 0) = 1 ([{fd=3, revents=POLLIN}]) <1.998587>
# read(3, "slow\n", 4096)                 = 5 <0.000037>
# source 0: slow
# ppoll([{fd=3, events=POLLIN}, {fd=-1}], 2, NULL, NULL, 0) = 1 ([{fd=3, revents=POLLHUP}]) <0.000047>
# read(3, "", 4096)                       = 0 <0.000046>
# +++ exited with 0 +++

# TIME TAKE 3 seconds - not 3 + 1 seconds, these I/O operations are running concurrently. 
# real    0m3.009s
# user    0m0.001s
# sys     0m0.014s
```

So the `fd` gets the `fast` data and then on subsequent poll, the kernel emits a `POLLHUP`, meaning hang up (no more data), so it can close the `fd`. 
This is working concurrently with the other request. 

One of the drawbacks of using I/O multiplexing is that it needs to scan the entire list of file descriptors to determine if I/O is ready. This leaves with a time complexit of `O(N)`. 

## 4. Signal-driven I/O

In both [2. Non-blocking I/O](#2-non-blocking-io) and [3. I/O multiplexing](#3-io-multiplexing), the caller (user space) calls the kernel to get the latest on whether data is ready to be read. 

What if we let the kernel signal to the user space program? 
This is what Signal-driven I/O looks like. 

Let's look at an [example](04-signal-driven-io/main.c). Here, the important line is: 

```c
    // 1. Install a handler for SIGIO
    struct sigaction sa = {0}; // this sets the sigaction object to default 0s. 
    sa.sa_handler = on_sigio; // call on_sigio when the signal arrives (callback)
    sigemptyset(&sa.sa_mask); // masking any other signal. 
    sigaction(SIGIO, &sa, NULL); // wire up the SIGIO signal with the sigaction. 

    // 2. Tell the kernel which process gets the signal
    fcntl(STDIN_FILENO, F_SETOWN, getpid());

    // 3. Turn on signal-driven mode (plus non-blocking, so draining can't hang)
    int flags = fcntl(STDIN_FILENO, F_GETFL);
    fcntl(STDIN_FILENO, F_SETFL, flags | O_ASYNC | O_NONBLOCK);
```

The remaining of the code is just putting the data in a buffer etc. 


```sh
# compile
gcc -O0 main.c -g -o main
# inspect
time strace -T -e trace=read,ppoll ./main  <(sleep 3; echo slow) <(sleep 1; echo fast)

# read(3, "\177ELF\2\1\1\3\0\0\0\0\0\0\0\0\3\0\267\0\1\0\0\0\360\206\2\0\0\0\0\0"..., 832) = 832 <0.000050>
# fcntl(0, F_SETOWN, 25191)               = 0 <0.000099>
# fcntl(0, F_GETFL)                       = 0 (flags O_RDONLY) <0.000150>
# fcntl(0, F_SETFL, O_RDONLY|O_NONBLOCK|FASYNC) = 0 <0.000076>
## sleep 3 seconds whilst the I/O is busy. 
# --- SIGIO {si_signo=SIGIO, si_code=SI_KERNEL} ---
# --- SIGIO {si_signo=SIGIO, si_code=SI_KERNEL} ---
# read(0, "hi\n", 4096)                   = 3 <0.000345>
# got 3 bytes after 29 units of work: hi
# read(0, "", 4096)                       = 0 <0.000152>
```
Cruciall here, the signal comes from the `SIGIO` signal. 


## 5. Asynchronous I/O

Since the release of the 5.1 version of the Kernel, a newer asynchronous model for I/O is available: `io_uring`. 

The core idea realies on two ring buffers: 

```txt
 user space                         kernel
 ┌──────────────────────┐
 │ Submission Queue (SQ)│ ──────▶  picks up SQEs, does the I/O
 │  [sqe][sqe][sqe]...  │
 └──────────────────────┘
 ┌──────────────────────┐
 │ Completion Queue (CQ)│ ◀──────  writes a CQE when each op finishes
 │  [cqe][cqe]...       │
 └──────────────────────┘
```

Here the user space will submit a new request to the SQE, and will be notified that the CQE.

The entry in SQE will human read something like "read fd X into buffer Y, length N, offset Z". No syscalls are made; the request is just appended to the buffer. 
The entry in CQE will have the result of what the syscall would have retruned. 

Let's look at an [example](05-asynchronous-io/main.c). Here, the important line is: 

```c
#include <liburing.h> // this is the library used for io_uring. 

int ret = io_uring_queue_init(8, &ring, 0); // this registers the ring with 8 items in the submission queue.

// get from the submission queue so that we can insert the request
struct io_uring_sqe *sqe;
sqe = io_uring_get_sqe(&ring);
// prepare the request - here we say what fd, where to save, what offset. 
io_uring_prep_read(sqe, file_fd, file_req.buf, sizeof file_req.buf, 0); // offset 0
// prepare submission
io_uring_sqe_set_data(sqe, &file_req);    

// note that we can submit multiple at any given time (under the 8 number of entries in initialisation). In the example, we initialise for stdin and a file. 

// submit the ring
io_uring_submit(&ring); 

// do work, collect as they arrive
int done = 0;
long work = 0;
while (done < 2) {
    struct io_uring_cqe *cqe;
    while (io_uring_peek_cqe(&ring, &cqe) == 0) {  
        // ...

        printf("%s done after %ld units of work: %d bytes: %.*s\n",
                       r->name, work, cqe->res, cqe->res, r->buf);

        // ...
        io_uring_cqe_seen(&ring, cqe); // mark the completion as consumed
        done++;
    }
    usleep(100000); // stand-in for real work
}
// close the io_uring ring.
io_uring_queue_exit(&ring);
close(file_fd);

```

Here we can see that we:
1. Prepare and submit multiple requests for I/O to the SQE. 
2. Do busy work whilst we wait for the I/O to be ready. 
3. Consume the I/O result from the CQE. 

By default CQ ring will have twice the number of entries. 


The remaining of the code is just putting the data in a buffer etc. 

```sh
# add missing liburing library if not there
sudo apt install liburing-dev -y
# compile
gcc -O0 main.c -g -o main
# inspect
(sleep 3; echo hi) | strace -T -e trace=io_uring_setup,io_uring_enter,mmap,read ./main

# ...
## Preparation of io_uring
# mmap(NULL, 196632, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_DENYWRITE, -1, 0) = 0xfdfbb22de000 <0.000038>
# mmap(0xfdfbb22e0000, 131096, PROT_READ|PROT_EXEC, MAP_PRIVATE|MAP_FIXED|MAP_DENYWRITE, 3, 0) = 0xfdfbb22e0000 <0.000050>
# mmap(0xfdfbb22ff000, 8192, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_FIXED|MAP_DENYWRITE, 3, 0xf000) = 0xfdfbb22ff000 <0.000028>
# read(3, "\177ELF\2\1\1\3\0\0\0\0\0\0\0\0\3\0\267\0\1\0\0\0\360\206\2\0\0\0\0\0"..., 832) = 832 <0.000024>
# mmap(NULL, 1892240, PROT_NONE, MAP_PRIVATE|MAP_ANONYMOUS|MAP_DENYWRITE, -1, 0) = 0xfdfbb2112000 <0.000040>
# mmap(0xfdfbb2120000, 1826704, PROT_READ|PROT_EXEC, MAP_PRIVATE|MAP_FIXED|MAP_DENYWRITE, 3, 0) = 0xfdfbb2120000 <0.000064>
# mmap(0xfdfbb22cd000, 20480, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_FIXED|MAP_DENYWRITE, 3, 0x19d000) = 0xfdfbb22cd000 <0.000032>
# mmap(0xfdfbb22d2000, 49040, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_FIXED|MAP_ANONYMOUS, -1, 0) = 0xfdfbb22d2000 <0.000048>
# mmap(NULL, 8192, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0) = 0xfdfbb2341000 <0.000032>
# io_uring_setup(8, {flags=0, sq_thread_cpu=0, sq_thread_idle=0, sq_entries=8, cq_entries=16, features=IORING_FEAT_SINGLE_MMAP|IORING_FEAT_NODROP|IORING_FEAT_SUBMIT_STABLE|IORING_FEAT_RW_CUR_POS|IORING_FEAT_CUR_PERSONALITY|IORING_FEAT_FAST_POLL|IORING_FEAT_POLL_32BITS|IORING_FEAT_SQPOLL_NONFIXED|IORING_FEAT_EXT_ARG|IORING_FEAT_NATIVE_WORKERS|IORING_FEAT_RSRC_TAGS|IORING_FEAT_CQE_SKIP|IORING_FEAT_LINKED_FILE|IORING_FEAT_REG_REG_RING, sq_off={head=0, tail=4, ring_mask=16, ring_entries=24, flags=36, dropped=32, array=320, user_addr=0}, cq_off={head=8, tail=12, ring_mask=20, ring_entries=28, overflow=44, cqes=64, flags=40, user_addr=0}}) = 3 <0.000110>

## mapping shared memory
# mmap(NULL, 352, PROT_READ|PROT_WRITE, MAP_SHARED|MAP_POPULATE, 3, 0) = 0xfdfbb2347000 <0.000046>
# mmap(NULL, 512, PROT_READ|PROT_WRITE, MAP_SHARED|MAP_POPULATE, 3, 0x10000000) = 0xfdfbb2346000 <0.000044>
## submit requests
# io_uring_enter(3, 2, 0, 0, NULL, 8)     = 2 <0.000150>
# file done after 1 units of work: 6 bytes: foobar
## sleep for 5 seconds..
# pipe done after 29 units of work: 3 bytes: hi
```

How does this work without retrieving system calls for the actual data? 

`io_uring` uses `mmap`, which creates a new mapping in the virtual address space of the process using page-aligned memory addresses. This mapping, once created enables the user space to retrieve data without requiring a syscall. 
(Note on `mmap`: A first touch of a page will cause a page fault in the kernel, but once in-memory, no more syscalls). 

So `io_uring` makes use of `mmap` to help signal to the user space program that the I/O is ready. 

So why would you not use `io_uring`? 
- Portability - runs on Linux only, for MacOS, `kqueue` can be used, however a per-architecture code will be required. 
- Security - kernel priveledge-access bugs are still frequent with `io_uring`. Google, for instance, has disabled this syscall for Android. 

So when should you use `io_uring`? 
-> I/O is very high and syscalls/thread overheads cause some issues. 

### Where is `io_uring` used?

Databases & storage engines (the main adopters):

| Project | Usage |
|---|---|
| **PostgreSQL 18** | `io_method = io_uring`: the async I/O subsystem batches data-file reads instead of one blocking `pread` per page |
| **TigerBeetle** | financial DB (Zig); its whole I/O layer is built on `io_uring` on Linux |
| **ScyllaDB** (Seastar) | `io_uring` is one of the reactor backends (alongside linux-aio and `epoll`) |
| **RocksDB** | async/batched reads (`MultiGet`, `async_io`) |
| **MariaDB** (InnoDB) | alternative to the older `libaio` for data-file I/O |
| **Ceph** (BlueStore) | optional `io_uring` block device backend |

Virtualisation & kernel plumbing:

| Project | Usage |
|---|---|
| **QEMU** | `aio=io_uring` drive option: guest disk I/O goes through a ring |
| **ublk** (Linux 6.0+) | userspace block devices: the kernel forwards block requests to a process via `io_uring` commands |
| **NVMe passthrough** | `uring_cmd` sends raw NVMe commands asynchronously, bypassing the filesystem |

Benchmarking:

| Project | Usage |
|---|---|
| **fio** | `ioengine=io_uring` is the standard way to benchmark NVMe on Linux (same author as `io_uring`: Jens Axboe) |

Language runtimes & libraries (opt-in):

| Project | Usage |
|---|---|
| **Netty** (Java) | `io_uring` transport as an alternative to its `epoll` transport |
| **Rust**: `tokio-uring`, `glommio`, `monoio`, `compio` | thread-per-core async runtimes built on `io_uring` |
| **Zig** | standard library ships an `IoUring` wrapper |
| **libuv** (Node.js) | added `io_uring` for file ops, then disabled it by default after bugs and a security issue (opt back in via env var) |
| **Samba** | `vfs_io_uring` module for file serving |

The pattern: almost every adopter is **disk-heavy**. That's where `io_uring` wins most, since `epoll` can't do async file I/O and the alternative is a thread pool. Network-first software (nginx, Redis, Go, standard Tokio) mostly stays on `epoll`.


## So what does my higher level language use? 

Here's a table per language/framework:


| Language / framework | 1. Blocking | 2. Non-blocking | 3. Multiplexing | 4. Signal-driven | 5. Asynchronous (`io_uring`) |
|---|---|---|---|---|---|
| **Python** (plain `socket`, `open`) | default for sockets & files | opt-in: `sock.setblocking(False)` | opt-in: `selectors` / `select` module | ✗ | ✗ |
| **Python** (`asyncio`) | files, via `asyncio.to_thread` (thread pool) | sockets set non-blocking internally | sockets: `selectors` → `epoll` | ✗ | ✗ (third-party only) |
| **Go** | files, the runtime moves the blocked thread aside | all network fds set non-blocking internally | network "netpoller" → `epoll` (goroutines *look* blocking) | ✗ | ✗ (third-party only) |
| **Rust** (`std`) | default for sockets & files | opt-in: `set_nonblocking(true)` | ✗ (needs a crate) | ✗ | ✗ |
| **Rust** (Tokio) | `tokio::fs`, via `spawn_blocking` thread pool | sockets set non-blocking internally | sockets: `mio` → `epoll` | ✗ | separate runtimes: `tokio-uring`, `glommio`, `monoio` |
| **Node.js** (libuv) | files, via libuv thread pool | sockets set non-blocking internally | sockets: `epoll` | ✗ | ✗ by default |
| **Java** | classic `java.io` | NIO channels | NIO `Selector` → `epoll` (virtual threads build on it) | ✗ | Netty io_uring transport |
| **nginx / Redis** | ✗ | sockets | `epoll` event loop | ✗ | ✗ |

Takeaways:
- On Linux, almost everything runs **non-blocking sockets + `epoll`** for the network and a **thread pool of blocking calls** for files (`epoll` can't help with regular files: they always report "ready").
- Signal-driven I/O is essentially unused by runtimes.
- `io_uring` is completion-based (the kernel owns your buffer until the CQE arrives), which doesn't fit APIs designed around readiness (`epoll`): hence it lives in separate, opt-in libraries.

## Closing remarks

All five models answer the same question: **what does my process do while the data isn't there yet?**

1. **Blocking:** sleep inside `read()`.
2. **Non-blocking:** keep asking (`EAGAIN`, `EAGAIN`, `EAGAIN`...), burning CPU.
3. **Multiplexing:** sleep in one place (`poll`/`epoll`) on behalf of *many* fds, then `read()` the ready ones.
4. **Signal-driven:** get on with other work and let the kernel interrupt you with `SIGIO`, then `read()`.
5. **Asynchronous:** hand the whole `read()` to the kernel and pick up the result from shared memory.

Each step moves a bit more of the work from the process to the kernel. Models 1-4 tell you when you **can** read (readiness). Only `io_uring` tells you the read **has happened** (completion).

`strace` made the difference visible every time: the 3-second wait moves from a blocking `read(0, ...) <2.99>`, to a stream of `EAGAIN` retries, to a single `ppoll`, to a `SIGIO`, and finally to no syscall at all.

In practice you'll rarely write any of this by hand. Python's `asyncio`, Go's goroutines, Tokio, and Node all wrap model 3 (`epoll`) plus a thread pool for files, and `io_uring` stays an opt-in for disk-heavy software like databases. Knowing what sits underneath still pays off: when something hangs, spins at 100% CPU, or just seems slow, `strace -T` will usually show you which of these five models you're really running.
