# Module 1: Processes and process management

Phases 1 to 3 were about what happens inside my C++ program: types, memory, threads. This phase goes one level down and asks what happens when that program actually runs on a Linux machine. The first question is the most basic one: once I've compiled `eos-server`, who runs it?

The running example is still my storage server. All the code is in [`examples/`](examples/), and `./run.sh` builds and runs every example. The output is from GCC 11 on an x86-64 Ubuntu machine. PIDs change on every run.

| File | What it shows | Run it |
|---|---|---|
| [`eos_server.cpp`](examples/eos_server.cpp) | A stand-in server that prints its PID and parent, then sleeps | [Compiler Explorer](https://godbolt.org/z/zjr8rcosM) |
| [`process_contents.cpp`](examples/process_contents.cpp) | A process's own PID, user, threads and open files, read from `/proc` | [Compiler Explorer](https://godbolt.org/z/6oPGqozYd) |
| [`fork_exec_wait.cpp`](examples/fork_exec_wait.cpp) | `fork()`, then `exec()` in the child, then `waitpid()` | [Compiler Explorer](https://godbolt.org/z/cfbrdrvhh) |
| [`exec_ls.cpp`](examples/exec_ls.cpp) | The classic pattern: fork, `execl("/bin/ls")`, wait | [Compiler Explorer](https://godbolt.org/z/9neb78vdx) |
| [`zombie.cpp`](examples/zombie.cpp) | A child that exits before its parent waits for it | [Compiler Explorer](https://godbolt.org/z/d7d8EosTh) |
| [`orphan.cpp`](examples/orphan.cpp) | A child whose parent exits first | [Compiler Explorer](https://godbolt.org/z/hnPhMbsq3) |

---

## 1. The problem: who actually runs my program?

I compile my server:

```bash
g++ -std=c++20 eos_server.cpp -o eos-server
```

Now there's a file called `eos-server` on disk. But having the file doesn't mean anything is running. It's just bytes: machine code and some data. Before a single instruction of mine executes, something has to load it into memory, give it resources, set up its environment and start it, and then keep managing it while it runs.

![The five things that have to happen before an executable is running](images/04-file-is-not-running.png)

On Linux that something is the operating system, and mostly its kernel.

## 2. What an operating system is

My machine has a CPU, RAM, an SSD and a network card, and every program on it wants to use them. If 50 programs all tried to drive the same CPU or hand out the same physical memory themselves, it would be chaos. The operating system sits in between: it owns the hardware and gives each program controlled access to it.

![Linux kernel architecture: user space on top, the system call interface, the kernel's scheduler, memory manager, VFS and network stack, then the hardware](images/01-linux-kernel-architecture.png)

This is the map I'm going to fill in over this whole phase. Each request my program makes goes down through it:

![What my program asks for and which part of Linux provides it](images/06-who-helps.png)

### What is the kernel?

The kernel is the core of the operating system. It manages processes and threads, memory, CPU scheduling, filesystems, devices, networking and permissions.

One thing I hadn't appreciated: strictly speaking, "Linux" *is* the kernel. The shell, `ps`, glibc, systemd and my own programs all run around it in **userspace**.

![The layers from user applications down to hardware, with the kernel below the system call interface](images/02-os-layers.png)

![Userspace above the line, the kernel below it](images/07-linux-is-the-kernel.png)

The line between the two matters. Userspace code can't touch hardware or another process's memory directly. To do anything like that, my program has to ask the kernel through a system call, which is Module 3.

## 3. Program vs process

This distinction is the foundation for everything else:

- A **program** is the executable file: `eos-server` on disk.
- A **process** is a running instance of it, managed by the kernel.

![eos-server on disk; running it creates Process 1; running it again creates Process 2](images/03-program-vs-process-card.png)

So I can start the same program twice and get two separate processes. `eos_server.cpp` prints its own PID, its parent's PID and the file it was started from, then sleeps. `run.sh` starts two of them in the background:

```text
eos-server: pid 377524 ppid 377517 exe /home/ubuntu/repos/linux-operating-systems/01-processes-and-process-management/examples/eos-server
eos-server: pid 377525 ppid 377517 exe /home/ubuntu/repos/linux-operating-systems/01-processes-and-process-management/examples/eos-server
```

Same executable, two different PIDs. Each one has its own memory and its own open files, and neither can see the other's variables.

![Program vs process](images/09-program-vs-process.png)

## 4. PIDs, and finding my process

Every process gets a **process ID**. It's how I point at a particular process when something goes wrong. If my server is stuck at 100% CPU, finding its PID is the first step.

`pgrep` finds PIDs by name:

```text
$ pgrep -a eos-server
377524 ./eos-server 5
377525 ./eos-server 5
```

`ps` then tells me about a specific PID:

```text
$ ps -o pid,ppid,stat,cmd -p 377524,377525
    PID    PPID STAT CMD
 377524  377517 SN   ./eos-server 5
 377525  377517 SN   ./eos-server 5
```

![One program and the two processes it became](images/13-two-processes-measured.png)

![What each ps column means](images/11-ps-fields.png)

The STAT column is the one I find most useful. Both servers show `S`: they're asleep inside `sleep_for`, waiting on a timer, not using any CPU. The extra `N` means they're running with a lower priority (a positive nice value). They inherited it from the shell that started them, so it says something about how my session was set up, not about the server.

![The STAT letters I see most often](images/12-stat-letters.png)

The whole system list is `ps aux`. The first lines on my machine:

```text
USER         PID %CPU %MEM    VSZ   RSS TTY      STAT START   TIME COMMAND
root           1  0.0  0.0 167732 13316 ?        Ss   Nov22   0:15 /sbin/init
root           2  0.0  0.0      0     0 ?        S    Nov22   0:00 [kthreadd]
root           3  0.0  0.0      0     0 ?        S    Nov22   0:00 [pool_workqueue_release]
root           4  0.0  0.0      0     0 ?        I<   Nov22   0:00 [kworker/R-rcu_g]
```

PID 1 is `/sbin/init`, which on Ubuntu is systemd. The names in square brackets are kernel threads: they belong to the kernel itself, so they use no userspace memory (VSZ and RSS are 0).

## 5. What a process contains

A process isn't just "the program, running". The kernel keeps a lot of state for it:

1. a virtual address space,
2. one or more threads,
3. open file descriptors,
4. its identity: PID, parent, user and group,
5. other kernel-managed state, like its working directory, limits and signal handlers.

![A process: its resources on top, and its main thread and three workers inside it](images/05-process-resources-card.png)

This is the same picture as Phase 3, seen from the kernel's side: one process, several threads sharing its address space and files, each with its own stack.

I wanted to see all of this for a real process, and it turns out the kernel shows it in `/proc`. Every process has a directory `/proc/<pid>`:

```text
$ ls /proc/377524 | head -15
arch_status
attr
autogroup
auxv
cgroup
clear_refs
cmdline
comm
coredump_filter
cpu_resctrl_groups
cpuset
cwd
environ
exe
fd
```

`/proc/self` is a shortcut for "the process reading this". `process_contents.cpp` opens `/etc/hostname`, starts three worker threads, and then reads its own entries:

```text
pid: 377634
ppid: 377633
uid: 1000
gid: 1000
cwd: /home/ubuntu/repos/linux-operating-systems/01-processes-and-process-management/examples
Threads:	4
thread tids: 377634 377635 377636 377637
file descriptors:
fd 0 -> /dev/pts/0
fd 1 -> /dev/pts/0
fd 2 -> /dev/pts/0
fd 3 -> /etc/hostname
fd 4 -> /proc/377634/status
fd 5 -> /proc/377634/fd
worker 1 tid 377636
worker 2 tid 377637
worker 0 tid 377635
```

Every item from the list above is there: the PID and parent, the user and group (1000 is me, `ubuntu`), the working directory, four threads (`main` plus three workers, all listed under `/proc/self/task`), and the open file descriptors. fd 0, 1 and 2 are stdin, stdout and stderr, all connected to my terminal (`/dev/pts/0`). fd 3 is the `/etc/hostname` I opened. The last two are what my program was reading at that moment: `/proc/self/status` and the `/proc/self/fd` directory itself. Module 4 is all about file descriptors.

## 6. Parents and children

When I type `./eos-server` in a terminal, the terminal's shell is itself a process, and it creates a new process for my server. The shell is the **parent**, and my server is the **child**.

![systemd, then the terminal, then bash, then eos-server](images/14-parent-child.png)

The PPID column shows the relationship. In my run, both servers had PPID 377517, the bash running `run.sh`, and `pstree` draws it as a tree:

```text
$ ps -ef | grep '[e]os-server'
ubuntu    377524  377517  0 05:38 ?        00:00:00 ./eos-server 5
ubuntu    377525  377517  0 05:38 ?        00:00:00 ./eos-server 5

$ pstree -p $$
bash(377517)-+-eos-server(377524)
             |-eos-server(377525)
             `-pstree(377534)
```

`pstree` even shows itself, because the shell started it as a child too.

## 7. How Linux creates a process: `fork()` and `exec()`

Two system calls do the work.

**`fork()`** creates a new process. The child starts as a copy of the parent: same code, same memory contents, same open files, and it carries on from the same point in the program. The only difference at that moment is the return value: `fork()` returns 0 in the child and the child's PID in the parent.

![How fork() works: parent and child each with stack, data, heap and code pages, and their own kernel process state](images/08-fork-process-creation.png)

One correction to the text under that slide: the child doesn't really *share* all memory with the parent. Each gets its own copy. Linux makes this cheap with **copy-on-write**: both point at the same physical pages until one of them writes, and only then does the kernel copy that page. I saw the result in Phase 3, where a child's change to `counter` didn't show up in the parent. Module 2 looks at how copy-on-write works.

**`exec()`** (really a family: `execl`, `execv`, `execve`, ...) replaces the program running in the *current* process with a different one. No new process is created, and the PID stays the same.

![fork() vs exec()](images/16-fork-vs-exec.png)

Together they're how a shell runs anything: fork a copy of itself, then have the child exec the program I asked for, while the parent waits.

![How a shell runs ./eos-server with fork, exec and waitpid](images/15-fork-exec-wait.png)

`fork_exec_wait.cpp` does exactly this. The child prints its PID, then execs `/bin/sh` to print its PID again and exit with code 7:

```text
parent: pid 377553
child: pid 377554, ppid 377553 (before exec)
child: pid 377554 is now running sh (after exec)
parent: child 377554 exited with status 7
```

![What each line of fork_exec_wait's output shows](images/17-fork-exec-measured.png)

Same PID before and after `exec`, but a completely different program. The C++ line I put after `execl` ("this line only runs if exec failed") never printed: a successful `exec` doesn't return, because the code that would have returned to is gone. And the parent got the 7 back through `waitpid()`.

`exec_ls.cpp` is the shorter version of the same pattern, running `ls -l /proc/self/fd`:

```text
total 0
lr-x------ 1 ubuntu ubuntu 64 Dec  1 05:38 0 -> /dev/null
l-wx------ 1 ubuntu ubuntu 64 Dec  1 05:38 1 -> /home/ubuntu/m3-24-out/p4m1-run.log
l-wx------ 1 ubuntu ubuntu 64 Dec  1 05:38 2 -> /home/ubuntu/m3-24-out/p4m1-run.log
lr-x------ 1 ubuntu ubuntu 64 Dec  1 05:38 3 -> /proc/377561/fd
parent: ls finished
```

Here `/proc/self` means `ls`, so this is `ls` looking at its own open files. It inherited fd 0, 1 and 2 from my program across both `fork` and `exec`. (I was saving `run.sh`'s output to a log file, which is why 1 and 2 point there.)

## 8. When a process finishes

When a process exits, the kernel doesn't throw everything away immediately. It keeps the exit status until the parent collects it with `wait()` or `waitpid()`. That gives two special cases.

### Zombies

A **zombie** is a child that has already exited, but whose parent hasn't collected its exit status yet. It isn't running anything. All that's left is an entry in the process table.

`zombie.cpp` makes one: the child exits immediately, and the parent waits 200 ms before calling `waitpid()`:

```text
child state before wait: Z
    PID    PPID STAT CMD
 377568  377567 ZN   [zombie] <defunct>
    PID    PPID STAT CMD
child proc entry: no longer exists (ENOENT)
```

Before the wait, the child's state is `Z` and `ps` calls it `<defunct>`. After `waitpid()`, the entry is gone completely: `/proc/377568` no longer exists and `ps` has nothing to show.

A zombie uses no CPU and no memory, but it does keep its PID. A long-running server that starts children and never waits for them leaks one PID per child, and eventually the system can't create new processes.

### Orphans

An **orphan** is the other way round: the parent exits while the child is still running. Linux doesn't leave it without a parent. It's reparented to PID 1, or to a process that has registered itself as a "subreaper".

`orphan.cpp`'s parent exits after 100 ms, and the child checks its parent before and after:

```text
parent: pid 377578 exiting soon
child: pid 377579 initial ppid 377578
child: ppid after parent exit 1
child: new parent comm systemd
```

On my machine the new parent was PID 1, systemd. systemd now becomes the one that calls `wait()` for it when it eventually exits, so an orphan never becomes a permanent zombie.

![What zombie.cpp and orphan.cpp showed](images/19-zombie-orphan-measured.png)

![Zombie vs orphan](images/18-zombie-vs-orphan.png)

## 9. Back to my storage server

Putting it all together, this is what happens when I run `./eos-server`:

1. My shell `fork()`s, and the child `exec()`s `eos-server`.
2. The new process gets a PID, with the shell as its parent.
3. The kernel sets up its address space, its file descriptors and its first thread.
4. My code starts running and creates worker threads, which share the process's memory.
5. The server opens files and sockets, each one a new file descriptor.
6. When it exits, the kernel keeps its exit status until the shell collects it.

![A Linux machine: the kernel on top, the EOS server process with its main thread and three workers, and the hardware underneath](images/10-linux-machine-card.png)

At the end of `run.sh`, I stop both servers with `kill`:

```text
eos-server pid 377524 exit status: 143
eos-server pid 377525 exit status: 143
```

143 is 128 + 15, and 15 is `SIGTERM`, the signal `kill` sends by default. Signals are Module 7.

## 10. Commands I practised

![The process commands I used in this module](images/20-commands.png)

The Compiler Explorer links are good for reading and compiling these examples, but the sandbox isn't a normal Linux machine. It has no `/bin/sh`, `/bin/ls` or `/etc/hostname`, so `fork_exec_wait` and `exec_ls` fail at `execl` and `process_contents` can't open its file. `zombie.cpp` does show the `Z` state there. To see everything in this post, run `run.sh` on a Linux machine.

The `fork()` slide above shows the child's memory as a copy of the parent's. How can two processes both have a variable at the same address, with different values? That's virtual memory, in Module 2.
