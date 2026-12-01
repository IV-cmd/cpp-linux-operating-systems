# Module 2: Virtual memory and address spaces

Module 1 ended with a puzzle. After `fork()`, parent and child had `counter` at the *same* address, yet the child could set it to 100 while the parent still read 0. This module is the answer: every process gets its own private virtual address space, and the kernel plus hardware translate it into real RAM.

The running example is still my EOS storage server. All the code is in [`examples/`](examples/), and `./run.sh` builds and runs every example. The output is from GCC 11 on an x86-64 Ubuntu machine. Addresses change on every run because of ASLR.

| File | What it shows | Run it |
|---|---|---|
| [`same_address.cpp`](examples/same_address.cpp) | Two processes, one address, different values | [Compiler Explorer](https://godbolt.org/z/Tcjv6hj18) |
| [`memory_layout.cpp`](examples/memory_layout.cpp) | Where text, data, bss, heap, stack, libraries and `mmap` live | [Compiler Explorer](https://godbolt.org/z/PKM3fhEq9) |
| [`pages.cpp`](examples/pages.cpp) | Page number and offset for three addresses | [Compiler Explorer](https://godbolt.org/z/r5qxTvhhv) |
| [`page_faults.cpp`](examples/page_faults.cpp) | Minor faults: reserving 64 MiB, then touching it | [Compiler Explorer](https://godbolt.org/z/8KE9Koa6x) |
| [`major_faults.cpp`](examples/major_faults.cpp) | Major faults: reading a 16 MiB file through `mmap` twice | [Compiler Explorer](https://godbolt.org/z/qGcWG3hPh) |
| [`segfault.cpp`](examples/segfault.cpp) | `SIGSEGV` for unmapped and protected memory | [Compiler Explorer](https://godbolt.org/z/oTceKfcrK) |

---

## 1. The problem: where does a process store its data?

When `./eos-server` starts, it needs memory for its instructions, config, client connections, request objects, buffers, thread stacks and everything `new` hands out. If `eos-server`, Prometheus and a Grafana agent all share the same physical RAM, one process writing into another's memory by accident could corrupt it. Linux solves this with **virtual memory**: every process gets its own private-looking address space.

![Three processes sharing one RAM, each with its own address space](images/01-three-processes-one-ram.png)

## 2. Virtual vs physical addresses, pages and frames

The address my program uses is a **virtual address**; the location in RAM is a **physical address**. The CPU's memory management unit (MMU) translates between them on every access, using page tables the kernel maintains. Both processes can have a variable at virtual address `0x1000` that lands in different RAM.

![Virtual address 0x1000 in two processes translating to different physical addresses](images/03-translation.png)

![Your slide: address translation and pages](images/05b-translation-and-pages.png)

Linux doesn't track memory byte by byte. It cuts virtual memory into fixed-size **pages** (4 KiB here) and RAM into matching **frames**, and the page table maps pages to frames. A page doesn't have to be in RAM: it might not be loaded yet, or be backed by a file or swap.

![Virtual pages mapped to physical frames through the page table](images/06-pages-frames.png)

## 3. What happens when memory is accessed

Take the simplest C++:

```cpp
int requestCount = 100;
requestCount++;
```

The CPU asks for the virtual address, the MMU looks it up in the page tables, and the access lands on a physical frame. If the mapping isn't there, the CPU raises a **page fault**, the kernel handles it, and the instruction runs again. A page fault is not automatically an error; it's how Linux implements demand paging.

![The path from requestCount++ to a physical access](images/07-access-path.png)

There are three kinds:

| Fault | What it means | What the kernel does |
|---|---|---|
| Minor | The page exists but isn't mapped yet | Maps it, no disk I/O |
| Major | The page has to come from storage | Reads it in (or back from swap) |
| Invalid | The access isn't allowed | Sends `SIGSEGV` |

![Minor, major and invalid page faults](images/08-fault-kinds.png)

## 4. The process memory layout

A process's address space is laid out in regions, high addresses at the top:

![A simplified Linux process layout](images/09-layout.png)

| Region | What's in it |
|---|---|
| Stack | Local variables, call frames |
| mmap / shared libraries | `mmap` allocations, shared objects |
| Heap | `new`, `malloc` |
| BSS | Uninitialised globals |
| Data | Initialised globals |
| Text | My machine code, read and execute only |

This is a simplification; the real layout varies. `memory_layout.cpp` takes one address from each region and asks `/proc/self/maps` which mapping each falls in:

```cpp
int globalCount = 100;
int uninitialisedCount;

int main() {
    int requestId = 42;
    int* buffer = new int[1000];
    void* mapped = mmap(nullptr, 1024 * 1024, PROT_READ | PROT_WRITE,
                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    // print &main, &globalCount, &uninitialisedCount, buffer, &requestId, &buffer, &puts, mapped
}
```

One subtle thing: `buffer` (the pointer) lives on the stack, but the array lives on the heap. The pointer and the object are two different things in two regions. One real run:

```text
text address: 0x62077354b9bd
data address: 0x620773550010
bss address: 0x620773550274
heap address: 0x620780f0ceb0
stack requestId address: 0x7ffe48904d84
stack buffer pointer address: 0x7ffe48904d88
shared library address: 0x790f9ba80e10
mmap address: 0x790f9b900000
text mapping: 62077354b000-62077354d000 r-xp ... /home/ubuntu/.../memory_layout
data mapping: 620773550000-620773551000 rw-p ... /home/ubuntu/.../memory_layout
heap mapping: 620780efb000-620780f1c000 rw-p ... [heap]
stack requestId mapping: 7ffe488e6000-7ffe48907000 rw-p ... [stack]
shared library mapping: 790f9ba28000-790f9bbbd000 r-xp ... libc.so.6
mmap mapping: 790f9b900000-790f9ba00000 rw-p
```

![Measured addresses from one run of memory_layout.cpp](images/17-layout-measured.png)

Text, data and bss sit together low down; heap, `mmap` and libraries in the middle; the stack near the top. `data` and `bss` share one mapping because the linker puts both in one read-write segment, though their addresses differ. `pages.cpp` shows the arithmetic: an address is a page number plus an offset.

```text
page size: 4096
global: address 0x5b4fafdea010, page 24511184362, offset 16
heap: address 0x5b4fb9b1ceb0, page 24511224604, offset 3760
local: address 0x7ffefbbf7454, page 34358672375, offset 1108
```

## 5. Same address, different processes

Back to the Module 1 puzzle. `same_address.cpp` is the smallest version: a global `counter`, `fork()`, the child sets it to 100, both print `&counter`:

```text
pid 394735, &counter 0x5bc920556154, counter 100
pid 394734, &counter 0x5bc920556154, counter 0
```

![Measured: parent and child at the same virtual address with different values](images/13-same-address-measured.png)

Identical virtual addresses, different values: the child got its own copy of the page when it wrote (copy-on-write), and the parent's page table still points at its own frame.

## 6. Demand paging, measured

`page_faults.cpp` reserves 64 MiB with `mmap`, then touches one byte per page, watching `/proc/self/status` and `getrusage()`:

```text
start: VmSize 6064 kB, VmRSS 3384 kB, minor faults 155, major faults 0
after mmap: VmSize 71600 kB, VmRSS 3520 kB, minor faults 157, major faults 0
after mmap delta: VmSize 65536 kB, VmRSS 136 kB, minor faults 2, major faults 0
after touch: VmSize 71600 kB, VmRSS 69056 kB, minor faults 16541, major faults 0
after touch delta: VmSize 0 kB, VmRSS 65536 kB, minor faults 16384, major faults 0
```

![Measured: mmap adds 64 MiB of VmSize, touching adds 16384 minor faults](images/14-demand-paging-measured.png)

The reservation was nearly free: VmSize grew by 65536 kB but RSS only by 136 kB, with 2 minor faults. `mmap` pointed every page at the shared read-only **zero page**. Then touching every page cost exactly **16384** minor faults, one per 4 KiB page, each copying the zero page into a fresh frame. No disk, so no major faults.

`major_faults.cpp` shows the other side. It writes a 16 MiB file, calls `posix_fadvise(..., POSIX_FADV_DONTNEED)` to push it out of the page cache, `mmap`s it read-only, and reads one byte per page twice:

```text
pass 1: major faults 1, minor faults 256, checksum 282624
pass 2: major faults 0, minor faults 0, checksum 282624
```

![Measured: first pass faults the file in, second pass finds it resident](images/15-major-faults-measured.png)

The first pass needed storage I/O (one major fault can bring in many pages thanks to readahead); the second found everything resident. Same checksum both times.

## 7. When a fault is an error

If there's no file or swap to get the page from, or the access violates permissions, the kernel sends `SIGSEGV`. `segfault.cpp` shows both cases with a handler that prints the fault address and `si_code`:

```text
SIGSEGV at 0x10 code SEGV_MAPERR
unmapped exit status: 139
SIGSEGV at 0x7e9416b28000 code SEGV_ACCERR
protected exit status: 139
```

![Measured: both segfault cases exit with status 139](images/16-segfault-measured.png)

`unmapped` writes to `0x10`, never mapped (`SEGV_MAPERR`); `protected` writes to a `PROT_NONE` page (`SEGV_ACCERR`). Without the handler the default is the same death: `Segmentation fault`, exit 139. The handler only changes *how* the process dies.

## 8. Reading `/proc/<pid>/maps` and `status`

Everything above is visible from outside. For any PID, `cat /proc/<pid>/maps` lists every mapping:

```text
5c5b7ea22000-5c5b7ea24000 r--p 00000000 fd:01 1587  /usr/bin/sleep
5c5b7ea24000-5c5b7ea28000 r-xp 00002000 fd:01 1587  /usr/bin/sleep
5c5b7ea28000-5c5b7ea29000 r--p 00006000 fd:01 1587  /usr/bin/sleep
5c5b7ea2a000-5c5b7ea2b000 r--p 00007000 fd:01 1587  /usr/bin/sleep
5c5b7ea2b000-5c5b7ea2c000 rw-p 00008000 fd:01 1587  /usr/bin/sleep
5c5ba4edf000-5c5ba4f00000 rw-p 00000000 00:00 0     [heap]
78865ae00000-78865b0e9000 r--p 00000000 fd:01 6132  /usr/lib/locale/locale-archive
78865b200000-78865b228000 r--p 00000000 fd:01 16804 /usr/lib/x86_64-linux-gnu/libc.so.6
78865b228000-78865b3bd000 r-xp 00028000 fd:01 16804 /usr/lib/x86_64-linux-gnu/libc.so.6
78865b3bd000-78865b415000 r--p 001bd000 fd:01 16804 /usr/lib/x86_64-linux-gnu/libc.so.6
```

The first field is the range, the second the permissions (`r`/`w`/`x`, `p` private, `s` shared), the last names the file or `[heap]`/`[stack]`. The executable appears several times with different permissions: that's the text/data/bss split from Section 4.

`cat /proc/<pid>/status` gives:

```text
VmPeak:   6192 kB
VmSize:   6192 kB
VmHWM:    2104 kB
VmRSS:    2104 kB
```

The distinction that matters for a storage server: **VmSize is virtual, VmRSS is physical**. A process can reserve far more virtual memory than it uses, like the 64 MiB `mmap` that cost 136 kB of RSS. VmRSS is what the machine actually has to hold.

## 9. Commands I practised

| Command | What it shows |
|---|---|
| `cat /proc/<pid>/maps` | Every virtual mapping of the process |
| `cat /proc/<pid>/status` | VmSize, VmRSS, VmPeak, VmHWM |
| `sysconf(_SC_PAGESIZE)` | The page size from inside the program |
| `getrusage(RUSAGE_SELF, …)` | Minor and major fault counts |

The Compiler Explorer links compile and run these examples, and they work there: `page_faults` and `major_faults` use sizes (64 MiB and 16 MiB) that fit the sandbox. But Compiler Explorer is a container, not my machine: addresses differ, fault counts differ, and there's no separate process's `/proc/<pid>/maps` to inspect. For that walkthrough, run `run.sh` on a Linux machine.

## 10. What I'll use next

Virtual memory explains where my process's bytes live, but not how they get there from a file, or how my process asks the kernel for anything at all. Every `read()`, `mmap()` and `fork()` I've used went through a **system call**, the controlled door from user space into the kernel. That's Module 3.
