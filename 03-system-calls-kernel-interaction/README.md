# Module 3: System calls and kernel interaction

Module 2 showed that my process lives in a private virtual address space. But that space is useless on its own: to read a file, open a socket or create a process, my program has to ask the kernel. This module is about that door: the **system call**.

The running example is still the EOS storage server. All the code is in [`examples/`](examples/), and `./run.sh` builds and runs every example (it also runs `strace`, which has to be installed). The output is from GCC 11 on an x86-64 Ubuntu machine.

| File | What it shows | Run it |
|---|---|---|
| [`raw_read.cpp`](examples/raw_read.cpp) | `open`/`read`/`close` directly, traced with `strace` | [Compiler Explorer](https://godbolt.org/z/T6fWoWa1M) |
| [`raw_syscall.cpp`](examples/raw_syscall.cpp) | The same operations through `syscall(SYS_*)`, with the numbers | [Compiler Explorer](https://godbolt.org/z/G9Kcz8rfb) |
| [`cout_buffering.cpp`](examples/cout_buffering.cpp) | `\n` vs `endl`: how many `write()` calls each makes | [Compiler Explorer](https://godbolt.org/z/dYacvfYao) |
| [`syscall_cost.cpp`](examples/syscall_cost.cpp) | What one system call costs, and why buffering matters | [Compiler Explorer](https://godbolt.org/z/3avEfM3M1) |

---

## 1. The problem: my program can't just drive the hardware

The server gets a request and wants to read `/data/file001`. In C++ that looks like a function call, but my program runs in **user space** and can't issue commands to the disk directly. If every program could touch hardware, one buggy program could corrupt another process's memory or hang the machine. Linux splits execution into two privilege levels and makes user programs ask for privileged work.

![Why my program can't drive the disk directly](images/01-the-problem.png)

## 2. User space vs kernel space

![User space above the line, kernel space below it, hardware at the bottom](images/02-user-kernel.png)

- **User space**: ordinary programs. No direct hardware access.
- **Kernel space**: the privileged part of Linux: scheduler, memory manager, filesystem, drivers, network stack.

The only way across is a **system call**: a controlled entry point where the CPU switches to kernel mode, the kernel validates the request and permissions, does the work, and returns a result. The calls I'll meet most often:

| System call | Purpose |
|---|---|
| `open()` / `openat()` | Open a file |
| `read()` / `write()` | Read / write data |
| `close()` | Close a file descriptor |
| `fork()`, `execve()`, `waitpid()` | Processes (Module 1) |
| `mmap()` | Map memory (Module 2) |
| `socket()`, `connect()` | Networking |

These are kernel interfaces, not C++ features; `<unistd.h>` and `<fcntl.h>` just declare them. Not every library call is one, though: `std::cout << "Hello"` is a C++ facility that may end in a `write()`, but isn't one itself.

## 3. A real one, line by line

`raw_read.cpp` creates a small file, opens it read-only, reads it and prints what came back. The first block writes the sample so the program is self-contained and runs on Compiler Explorer too:

```cpp
const int fd = open("eos-data.txt", O_CREAT | O_TRUNC | O_WRONLY, 0600);
write(fd, "HELLO EOS STORAGE\n", 18);
close(fd);

int fd = open("eos-data.txt", O_RDONLY);
if (fd == -1) { perror("open eos-data.txt"); return 1; }

char buffer[100];
ssize_t bytesRead = read(fd, buffer, sizeof(buffer));
std::cout << "bytes read: " << bytesRead << '\n';
std::cout.write(buffer, bytesRead);
```

- `open(path, O_RDONLY)` asks the kernel to open the file. It returns a **file descriptor**, a small integer identifying this open file inside my process (Module 4). `-1` means failure.
- `read(fd, buffer, 100)` asks for *up to* 100 bytes: fewer is possible, 0 means EOF, -1 means error.
- `close(fd)` tells the kernel I'm done with it.

```text
bytes read: 18
HELLO EOS STORAGE
```

## 4. Is `open()` itself a system call?

No. `open()` is a glibc wrapper that calls the kernel's **`openat`** system call, the modern path-relative version. So the path is: my code → `open()` wrapper → `openat` system call → kernel.

![open() library wrapper, then the openat system call](images/06-wrapper.png)

`raw_syscall.cpp` skips the wrapper and calls the kernel directly:

```cpp
std::cout << "SYS_openat: " << SYS_openat << '\n'
          << "SYS_read: " << SYS_read << '\n'
          << "SYS_write: " << SYS_write << '\n'
          << "SYS_close: " << SYS_close << '\n';

const long fd = syscall(SYS_openat, AT_FDCWD, "eos-data.txt", O_RDONLY, 0);
```

```text
SYS_openat: 257
SYS_read: 0
SYS_write: 1
SYS_close: 3
bytes read: 18
HELLO EOS STORAGE
```

![Measured: the syscall numbers on x86-64 Linux](images/10-syscall-numbers-measured.png)

Those numbers are the kernel's table for this architecture; they differ on aarch64 or RISC-V, which is why I never hard-code them. `open` itself was retired in favour of the `*at` variants, hence 257.

## 5. Watching them happen: `strace`

`strace` runs a program and prints every system call with arguments and return values. `run.sh` traces `raw_read`. The first three lines are the setup writing the sample; then the real program: open, read 18 bytes (I asked for 100, the file had 18), close.

```text
openat(AT_FDCWD, "eos-data.txt", O_WRONLY|O_CREAT|O_TRUNC, 0600) = 3
write(3, "HELLO EOS STORAGE\n", 18)     = 18
close(3)                                = 0
openat(AT_FDCWD, "eos-data.txt", O_RDONLY) = 3
read(3, "HELLO EOS STORAGE\n", 100)     = 18
close(3)                                = 0
write(1, "bytes read: 18\nHELLO EOS STORAGE"..., 33) = 33
+++ exited with 0 +++
```

Useful commands:

![The strace commands from this module](images/09-strace.png)

`strace -c ls` is a nice shock: listing a directory costs **154 system calls**, mostly `openat` (34), `mmap` (31) and `close` (24), because the loader pulls in libraries and `ls` stats everything it lists. Every one of those is a trip into the kernel.

## 6. Crossing into the kernel has a price

The CPU switches mode, the kernel validates the request, finds the file, checks permissions, does the I/O and switches back. `syscall_cost.cpp` measures one `syscall(SYS_getppid)` versus one ordinary call, and writing 1 MiB to `/dev/null` one byte at a time versus 4096 bytes at a time:

```text
syscall(SYS_getppid): 1004.61 ns/call, checksum 394824000000
ordinary function: 0.86 ns/call, checksum 500000500000
1-byte writes: 1048576 write calls, 1099.296 ms
4096-byte writes: 256 write calls, 0.272 ms
```

![Measured: a system call is ~1000x an ordinary call, and 1-byte writes are ~4000x slower](images/12-syscall-cost-measured.png)

About 1170× apart on my machine (Compiler Explorer: 350 ns vs 1.7 ns, same story). The second pair is the one that matters for a storage server: the same 1 MiB, but 1,048,576 system calls instead of 256, took **1099 ms instead of 0.27 ms**.

This is why libc buffers stdout and why a storage server reads 4 KiB or 1 MiB chunks instead of byte by byte. Buffering isn't style; it's the difference between a syscall per byte and a syscall per kilobyte.

## 7. `std::cout`, `endl` and buffering

`cout_buffering.cpp` makes buffering visible:

```cpp
std::cout << "newline line 1\n";
std::cout << "newline line 2\n";
std::cout << "newline line 3\n";

std::cout << "endl line 1" << std::endl;
std::cout << "endl line 2" << std::endl;
std::cout << "endl line 3" << std::endl;
```

Under `strace -e write`:

```text
write(1, "newline line 1\nnewline line 2\nne"..., 57) = 57
write(1, "endl line 2\n", 12)           = 12
write(1, "endl line 3\n", 12)           = 12
```

![Measured: one write for the buffered lines, one per endl](images/11-cout-buffering-measured.png)

`'\n'` only fills the buffer. The three newline lines sat there until the first `endl` flushed everything: one `write()` of 57 bytes. Each later `endl` flushed immediately, becoming its own 12-byte `write()`. `std::cout` isn't a system call, but it ends in one.

## 8. Attaching to a running process

`strace -p <pid>` attaches to a running process. On my machine it failed:

```text
strace: Could not attach to process. ... check the setting of
/proc/sys/kernel/yama/ptrace_scope ... Operation not permitted
strace -p exit status: 1
```

![Measured: ptrace_scope 1 blocks strace -p](images/13-strace-attach-measured.png)

`kernel.yama.ptrace_scope` is `1`, so a process can only trace its own children; attaching to an unrelated server needs `sudo`. Compiler Explorer has no `strace`, so these traces only appear in this post.

## 9. Compiler Explorer

The links above run every example, but the sandbox has no `strace`, so you won't see the traces there; the `syscall_cost` timings will differ on your hardware — the ratio is the lesson.

## 10. What I'll use next

System calls give me `open()`, which hands back a small integer. What is that integer, why do pipes and sockets come back as the same kind of number, and why does `read()` on one fd move a position another fd doesn't share? That's file descriptors, in Module 4.
