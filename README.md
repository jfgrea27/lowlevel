# lowlevel

Small C programs I write to learn how Linux works underneath the languages I normally use. Each topic has its own folder, with short examples and notes on what the kernel is doing.

## Topics

| Topic | What it covers |
|---|---|
| [Linux I/O models](learnings/linux-io-models) | Blocking, non-blocking, multiplexed (`poll`), signal-driven and asynchronous (`io_uring`) I/O, compared with `strace` |

There is also a [blog post](https://jfgrea27.github.io/posts/07-linux-io-models/) on the I/O models.

Next on the list:

- Memory mapping (`mmap`)
- Interrupts and signals
- Virtualisation
- Booting
- A first kernel module

## Running the examples

You need Linux, a C compiler and `strace`. On macOS, use a VM or a container.

Each example is a single `main.c`. For instance, to watch a blocking read wait three seconds for its data:

```sh
cd learnings/linux-io-models/01-blocking-io
cc -g main.c -o main
(sleep 3; echo hi) | strace -T -e trace=read ./main
```

The `io_uring` example also needs `liburing` (`sudo apt install liburing-dev` on Debian or Ubuntu):

```sh
cd learnings/linux-io-models/05-asynchronous-io
cc -g main.c -o main -luring
(sleep 3; echo hi) | ./main
```

If you use Nix, `nix develop` gives you a shell with `clang` and `make`. It doesn't include `strace` or `liburing`.
