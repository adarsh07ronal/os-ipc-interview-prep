/*
 * PETERSON'S ALGORITHM -- software-only mutual exclusion for 2 threads
 * -----------------------------------------------------------------------
 * No hardware atomic instruction, no OS lock -- just two flags and a
 * "turn" variable. Historically important (interviewers love asking you
 * to derive/explain it), but NOT safe to use as-is on real modern
 * multicore hardware. It's included here specifically to explain WHY.
 *
 * Algorithm for threads 0 and 1:
 *   flag[self] = true;        // "I want to enter"
 *   turn = other;              // "but you go first"
 *   while (flag[other] && turn == other) { spin; }
 *   ... critical section ...
 *   flag[self] = false;
 *
 * TRICK #1 (the big interview gotcha): this algorithm is only correct
 * under SEQUENTIAL CONSISTENCY. Real CPUs and compilers reorder
 * independent stores/loads for performance (store buffers, out-of-order
 * execution). Without memory barriers, the write to flag[self] can be
 * observed by the other core AFTER the read of flag[other], breaking
 * the mutual exclusion guarantee. That's why we mark the shared state
 * `volatile` AND use C11 atomic fences below -- `volatile` alone only
 * stops compiler reordering, not CPU reordering.
 *
 * TRICK #2: Peterson's algorithm does NOT generalize cleanly beyond 2
 * threads (the N-thread "tournament" version exists but is rarely used
 * in practice). In real code you'd use a hardware-backed primitive
 * (pthread_mutex, atomic CAS, spinlock) instead -- this file exists to
 * demonstrate the *concept* of software mutual exclusion, not as
 * something to actually ship.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdatomic.h>
#include <unistd.h>

#define ITERATIONS 200000

static volatile int flag[2] = {0, 0};
static volatile int turn = 0;
static volatile long shared_counter = 0;

static void enter_critical(int self) {
    int other = 1 - self;
    flag[self] = 1;
    turn = other;
    atomic_thread_fence(memory_order_seq_cst);   /* prevent CPU/compiler reordering across this line */
    while (flag[other] && turn == other) {
        /* busy-wait (spin) */
    }
}

static void leave_critical(int self) {
    atomic_thread_fence(memory_order_seq_cst);
    flag[self] = 0;
}

static void *thread_fn(void *arg) {
    int self = (int)(long)arg;
    for (int i = 0; i < ITERATIONS; i++) {
        enter_critical(self);
        shared_counter++;                        /* the protected critical section */
        leave_critical(self);
    }
    return NULL;
}

int main(void) {
    pthread_t t0, t1;
    pthread_create(&t0, NULL, thread_fn, (void *)0);
    pthread_create(&t1, NULL, thread_fn, (void *)1);
    pthread_join(t0, NULL);
    pthread_join(t1, NULL);

    long expected = 2L * ITERATIONS;
    printf("Peterson's algorithm result: expected=%ld actual=%ld %s\n",
           expected, shared_counter, shared_counter == expected ? "OK" : "*** BROKEN ***");
    printf("(With the atomic_thread_fence() calls removed, this can fail on weakly-\n"
           " ordered hardware -- that's the exact point interviewers probe for.)\n");
    return 0;
}
