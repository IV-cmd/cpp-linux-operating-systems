# Module 4: File descriptors and Linux file I/O

Module 3 ended with `open()` returning a small integer. This module is about what that integer is, why pipes and sockets come back as the same kind of number, and the production bugs that follow: partial reads, shared offsets and leaked descriptors. For a storage server, this is the module that matters most.

The running example is still the EOS storage server. All the code is in [`examples/`](examples/), and `./run.sh` builds and runs every example. The output is from GCC 11 on an x86-64 Ubuntu machine.

| File | What it shows | Run it |
|---|---|---|
| [`fd_table.cpp`](examples/fd_table.cpp) | fds 0–2, and files, pipes and sockets in `/proc/self/fd` | [Compiler Explorer](https://godbolt.org/z/harhGsv71) |
| [`read_offset.cpp`](examples/read_offset.cpp) | The file offset moves with every `read()` | [Compiler Explorer](https://godbolt.org/z/q74xsx9x6) |
| [`partial_io.cpp`](examples/partial_io.cpp) | Short reads, pipe capacity, `EINTR`, and a `writeAll()` loop | [Compiler Explorer](https://godbolt.org/z/PfGdY8T8h) |
| [`pread_threads.cpp`](examples/pread_threads.cpp) | `lseek`+`read` races vs `pread` with two threads | [Compiler Explorer](https://godbolt.org/z/7Ef796Yo7) |
| [`fd_leak.cpp`](examples/fd_leak.cpp) | Opening per request without closing: `EMFILE` | [Compiler Explorer](https://godbolt.org/z/W3cqT5Kxv) |
| [`shared_offset.cpp`](examples/shared_offset.cpp) | `dup()` and `fork()` share one offset; a second `open()` doesn't | [Compiler Explorer](https://godbolt.org/z/8PjE4bGKE) |

---

## 1. The problem: how does my process refer to an open file?

A client asks the EOS server for `/data/experiment/run001.dat`. The server has to open it, read the bytes, send them to the client and release the resource. But after `open()` returns, what does it actually hold? Not the contents, not a disk address. Just a number.

![One storage request: find, open, read, send, release](images/01-request.png)

Linux's answer is the **file descriptor**: a small integer identifying an open file-like resource *within one process*.

## 2. What a file descriptor is

```cpp
int fd = open("/data/run001.dat", O_RDONLY);
// fd == 3
```

Each process has a table:

![An fd is an index into the process's file descriptor table](images/02-fd-table.png)

| FD | Name | Meaning |
|---|---|---|
| 0 | stdin | Standard input |
| 1 | stdout | Standard output |
| 2 | stderr | Standard error |
| 3+ | Other descriptors | Files, sockets, pipes, devices |

fds 0–2 are allocated automatically at start; everything else gets the lowest free number, so the first `open()` in a fresh process returns 3. The fd is not the contents, not the path, not the PID: it's an index. `fd_table.cpp` shows the whole table through `/proc/self/fd`, where each entry is a symlink to its target:

```text
fd 0 -> /dev/null
fd 1 -> /home/ubuntu/m3-24-out/p4m4-run.log
fd 2 -> /home/ubuntu/m3-24-out/p4m4-run.log
fd 3 -> /proc/394926/fd
file fd 3 -> .../eos-data.txt
pipe read fd 4 -> pipe:[244697]
pipe write fd 5 -> pipe:[244697]
socket fd 6 -> socket:[244700]
reopened file fd: 3
```

- fd 3 appears twice: while my program listed `/proc/self/fd`, the directory itself was fd 3. When the listing finished, that fd closed and the file got the same number. fds are recycled the moment they're closed.
- A pipe came back as **two** fds (4 and 5) pointing at the same `pipe:[…]`, and a socket is just another fd.
- After closing the file, reopening returned **3 again**.

On Compiler Explorer, stdin/stdout/stderr are sockets rather than `/dev/null` and a log file; the structure is identical.

## 3. What `open()` does, and the three layers

```cpp
int fd = open("/data/run001.dat", O_RDONLY);
```

The kernel finds the file, checks permissions, creates an **open file description** (kernel state for this open: the current offset and status flags), allocates the lowest free descriptor and returns it.

![fd → open file description → file](images/05-three-layers.png)

- The **fd** is per-process: two processes can both have fd 3 and mean different files.
- The **open file description** is per-`open()`: it holds the offset. `dup()` or `fork()` make two fds share one description; two separate `open()` calls make two descriptions for the same file. Section 6 shows the difference.
- The **file** is the actual data.

## 4. The file offset

`read_offset.cpp` works on the 18-byte file `HELLO EOS STORAGE\n`:

```text
first read: n = 5, offset = 5, data = HELLO
second read: n = 4, offset = 9, data =  EOS
read after seek: n = 8, offset = 18, data = STORAGE
read at EOF: n = 0, offset = 18, data =
```

![Measured: each read starts where the last one stopped](images/14-offset-measured.png)

Every `read()` starts at the current offset and advances it; reading past EOF returns **0**, not an error. `lseek()` moves the offset; `pread()` (Section 6) doesn't need to.

## 5. Reads and writes are not always complete

The most important production detail here:

```cpp
ssize_t n = read(fd, buffer, 1000);   // may return 40, or 0, or -1
ssize_t n = write(fd, buffer, 1000);  // may write 600
```

`partial_io.cpp` shows all three cases:

```text
(a) file read: 18 bytes
(b) pipe read: 100 bytes
(c) nonblocking pipe write: 65536 of 1048576 bytes; capacity 65536
(d) writeAll calls: 259
first write results: 69632 4096 4096 4096 4096
write calls returning -1/EINTR: 19
bytes received: 1048576
```

![Measured: file vs pipe, capacity, and a real partial-write loop](images/15-partial-measured.png)

- **(a)** A regular file returned everything in one call; local files are the easy case.
- **(b)** I wrote 100 bytes into a pipe and read with a 1000-byte buffer: `read()` returned 100. It gives me what's available, not what I asked for.
- **(c)** A non-blocking `write()` of 1 MiB into an empty pipe took exactly **65536** bytes, the pipe's capacity.
- **(d)** The real one: 1 MiB into a *blocking* pipe while a second thread read 4096 bytes at a time with a 1 ms sleep. `writeAll()` had to call `write()` **259 times**, 19 of which returned -1 with `errno == EINTR` because a `SIGALRM` timer fired every millisecond. All 1048576 bytes arrived.

![Short reads and writes are normal](images/07-partial.png)

The loop every robust I/O loop takes:

```cpp
bool writeAll(int fd, const char* buffer, size_t size) {
    size_t totalWritten = 0;
    while (totalWritten < size) {
        ssize_t n = write(fd, buffer + totalWritten, size - totalWritten);
        if (n < 0) {
            if (errno == EINTR) continue;   // interrupted by a signal: retry
            return false;
        }
        if (n == 0) return false;
        totalWritten += n;
    }
    return true;
}
```

`buffer + totalWritten` is the first byte not yet written; `size - totalWritten` is what's left; `EINTR` means a signal interrupted the call, so retry. My reader blocked `SIGALRM` with `pthread_sigmask` so the timer only interrupted the writer — that's how I got 19 real `EINTR`s. Compiler Explorer saw 286 calls for the same 1 MiB; the count varies, the lesson doesn't.

## 6. `pread()` vs `read()` — the storage-server one

Two threads need different parts of one file: A wants bytes 0–99, B wants 500–599. With `read()`, both use the **same** offset in the shared open file description and move each other's position. `pread(fd, buffer, size, offset)` carries its own offset instead. `pread_threads.cpp` runs 8 threads × 100,000 reads of a 100-byte block, half expecting block 'A' at offset 0, half 'F' at offset 500:

```text
lseek + read wrong reads: 197101
pread wrong reads: 0
offset before one pread: 17
offset after one pread: 17
```

![Measured: lseek+read races, pread doesn't](images/16-pread-measured.png)

With `lseek`+`read`, 197,101 of 200,000 reads got the wrong block. With `pread`, zero. And the offset proof: set to 17, one `pread`, still 17. For concurrent storage workloads, `pread`/`pwrite` are the right default; if I want sequential reads from several threads, each thread gets its own `open()`.

| Function | Uses current offset? | Changes current offset? |
|---|---|---|
| `read()` | Yes | Yes |
| `pread()` / `pwrite()` | No, uses the offset I pass | No |

## 7. Who shares the offset?

`shared_offset.cpp` reads 5 bytes, checks the offset through a `dup()`'d fd, `fork()`s a child that reads 4 more, then opens the file a second time:

```text
first read: HELLO
duplicate offset after first read: 5
child read:  EOS
parent offset after child read: 9
separate open offset: 0
```

![Measured: dup and fork share the offset, a second open doesn't](images/18-shared-offset-measured.png)

`dup()` and `fork()` copy the descriptor, not the position: both fds point at the same description, so the child's read moved the parent's offset to 9. A fresh `open()` starts its own description at 0. Sharing a position between threads "works", but every thread moves it for everyone else — the race from Section 6.

## 8. Closing them, and what happens when I don't

`close(fd)` releases the descriptor, and the lowest-free-number rule means the next `open()` reuses it. The failure mode is a server that opens per request and never closes:

```text
Max open files            65536                524288               files
request 62: open failed: Too many open files
leaked fds: 3..63 (61 of them)
RAII requests succeeded: 10000; highest fd: 3
```

![Measured: leaked fds hit EMFILE, an RAII wrapper doesn't](images/17-leak-measured.png)

`fd_leak.cpp` lowers the soft limit to 64 so the bug shows after 61 requests instead of 65,000; `open()` then fails with `EMFILE`. Repeating the loop with a tiny RAII wrapper whose destructor calls `close()` ran 10,000 requests with the highest fd still **3**. This is Phase 2's RAII rule applied to a kernel resource: the destructor runs on every exit path, so the fd can't leak.

![Open per request without close](images/10-leak.png)

To spot this in a real server: `ls /proc/<pid>/fd | wc -l` counts descriptors, `ulimit -n` shows the shell's limit, `cat /proc/<pid>/limits` the process's soft and hard limits.

## 9. Fds are not just files

| Resource | Example |
|---|---|
| Regular file | `/data/run001.dat` |
| TCP socket | A client connection |
| Pipe | Communication between processes |
| Event descriptor | `eventfd` |
| Device | `/dev/sda` |
| Terminal | `/dev/pts/0` |

![Everything is a file descriptor](images/11-not-just-files.png)

`fd_table.cpp` proved it: pipes and sockets sit in the same table as files. When my server accepts a client, the kernel hands back a socket fd, and I can `read()`/`write()` it like a file — or use `send()`/`recv()`. That's why the storage request ends with "send the data": it's another fd.

## 10. One request, end to end

![One storage request from client to disk and back](images/13-one-request.png)

1. **Memory (Module 2):** the request and buffer live in my process's address space.
2. **System call (Module 3):** `open()` asks the kernel.
3. **File descriptor (Module 4):** the kernel returns `fd = 3`.
4. **Read (Module 4):** `pread(fd, buffer, size, offset)` fetches exactly the bytes I want.
5. **Network I/O:** I `write()` them to the client's socket fd.
6. **Cleanup:** `close(fd)`, buffer out of scope.

## 11. Commands I practised

| Command | What it shows |
|---|---|
| `ls -l /proc/<pid>/fd` | Every fd and its target |
| `ls /proc/<pid>/fd \| wc -l` | How many are open |
| `ulimit -n` | The shell's descriptor limit |
| `cat /proc/<pid>/limits` | Soft and hard limits |
| `strace -e trace=openat,read,write,close ./program` | The syscalls behind the fds |

The Compiler Explorer links run every example. Two caveats: the sandbox's stdin/stdout/stderr are sockets rather than `/dev/null` and a log file, and its `RLIMIT_NOFILE` is lower (100 soft), so `fd_leak` fails earlier there; the local run used a soft limit of 64 on purpose, so both show the same bug.

## 12. Where this leaves me

I can now read a file safely: open it, `pread` the region I need, handle short reads and `EINTR`, close it exactly once. The next modules look at what else the kernel offers — signals, and how the EOS server juggles many clients at once. For now, the read path is: memory, system call, file descriptor, offset, cleanup.
