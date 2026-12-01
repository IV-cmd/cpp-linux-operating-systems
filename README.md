# cpp-linux-operating-systems

Phase 4 of my systems engineering notes: what actually happens when a C++ program runs on a Linux machine. Processes, virtual memory, system calls, file descriptors, filesystems, scheduling, signals and debugging, each one shown with small C++ programs and real output from my own machine. Phase 1 is [cpp-language-foundations](https://github.com/IV-cmd/cpp-language-foundations), Phase 2 is [cpp-memory-management](https://github.com/IV-cmd/cpp-memory-management) and Phase 3 is [cpp-concurrency-multithreading](https://github.com/IV-cmd/cpp-concurrency-multithreading).

## Curriculum

| Phase | Topic | Covers |
|---|---|---|
| 1 | [C++ Language Foundations](https://github.com/IV-cmd/cpp-language-foundations) | Compilation, types, pointers, references, functions, classes, object lifetimes, constructors, destructors, inheritance, polymorphism |
| 2 | [Memory Management and Modern C++](https://github.com/IV-cmd/cpp-memory-management) | Stack, heap, RAII, smart pointers, ownership, move/copy semantics, Rule of Zero/Five |
| 3 | [Concurrency and Multithreading](https://github.com/IV-cmd/cpp-concurrency-multithreading) | Threads, mutexes, locks, condition variables, atomics, memory ordering, race conditions, deadlocks, thread pools |
| **4** | **Linux and Operating Systems** (this repo) | Processes, virtual memory, syscalls, file descriptors, filesystems, scheduling, signals, debugging |
| 5 | Storage Systems and Linux I/O | Block devices, page cache, buffered/direct I/O, `pread`/`pwrite`, `io_uring`, `fsync`, RAID, performance |
| 6 | Distributed Systems | Replication, consistency, quorum, consensus, failure detection, recovery, erasure coding, distributed metadata |

## Phase 4 modules

| # | Module |
|---|---|
| 1 | [Processes and process management](01-processes-and-process-management/) |
| 2 | [Virtual memory and address spaces](02-virtual-memory-address-spaces/) |
| 3 | [System calls and kernel interaction](03-system-calls-kernel-interaction/) |
| 4 | [File descriptors and Linux I/O](04-file-descriptors-linux-io/) |
| 5 | Filesystems and disk management |
| 6 | CPU scheduling and context switching |
| 7 | Signals, IPC and process communication |
| 8 | Linux debugging and system administration |

## Diagrams

Every diagram I drew is a small HTML file in a module's `images/src/` folder. `python3 tools/diagrams/render.py` turns them into the PNGs in `images/` (it needs `pip install playwright`). Images without a source file are ones I collected while learning.
