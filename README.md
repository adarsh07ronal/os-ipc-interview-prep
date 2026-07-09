# OS / IPC Interview Prep

Runnable, tested C (POSIX) reference programs for the classic operating-systems
interview topics: IPC, semaphores, mutual exclusion, deadlock, multi-process
communication, and multithreading. Every program compiles clean with
`-Wall -Wextra` and was actually run to confirm its output during development.

**Full write-up with explanations, tradeoffs, and "tricks" call-outs:**
[`docs/index.html`](docs/index.html) — open it in a browser, or view it live via GitHub Pages once enabled.

## Layout

| Dir | Topic |
|---|---|
| [`01_ipc_audio_microkernel/`](01_ipc_audio_microkernel/) | Audio-pipeline IPC: shared-memory (traditional/monolithic) vs message-passing (microkernel), with measured throughput comparison |
| [`02_semaphores/`](02_semaphores/) | Counting & binary semaphores, producer/consumer, concurrency throttling |
| [`03_mutual_exclusion/`](03_mutual_exclusion/) | Peterson's algorithm, `pthread_mutex_t` variants, atomic spinlocks |
| [`04_deadlock/`](04_deadlock/) | Deadlock demo + detection (timeout), prevention (lock ordering), avoidance (Banker's algorithm) |
| [`05_multiprocess_comm/`](05_multiprocess_comm/) | Anonymous pipes, named pipes (FIFO), POSIX shared memory, SysV message queues, Unix domain sockets |
| [`06_multithreading/`](06_multithreading/) | `pthread_create`/`join`/`detach`, a fixed-size thread pool, mutex+condvar producer/consumer |

## Build & run

```sh
make            # builds every .c file in every topic directory
make run-all    # builds and runs every demo in sequence
make clean      # removes binaries and any leftover /tmp IPC objects
```

Or build/run a single demo directly, e.g.:

```sh
cd 04_deadlock
cc -Wall -O2 -o deadlock_avoidance_bankers deadlock_avoidance_bankers.c
./deadlock_avoidance_bankers
```

## Platform notes (read before assuming a Linux snippet "just works")

- Tested on **macOS (Apple clang)**; portable to Linux with the same `cc` invocation.
- macOS has **no unnamed POSIX semaphores** (`sem_init()` compiles but fails at
  runtime with `ENOSYS`) — every semaphore demo here uses **named** semaphores
  (`sem_open`) instead, which work identically on Linux.
- macOS has **no POSIX message queues** (`mqueue.h` doesn't exist on Darwin) —
  the IPC demos use **SysV message queues** (`sys/msg.h`) instead, which are
  supported on both macOS and Linux.
- macOS has **no `pthread_mutex_timedlock()`** (Linux/glibc extension) — the
  deadlock-detection demo polls with `pthread_mutex_trylock()` in a sleep loop
  instead, which is portable.

These aren't incidental bugs — each one is called out inline in the source as
a `TRICK` comment, because "why doesn't this compile on my Mac" is exactly the
kind of portability question that comes up in interviews.

## Why C

These are OS/systems-level primitives (semaphores, mutexes, raw IPC syscalls).
C is what the underlying POSIX APIs actually are, so the code here maps
directly onto what you'd say out loud in an interview — no
language-runtime abstraction in the way.
