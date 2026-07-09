/*
 * CLASSIC DEADLOCK: inconsistent lock ordering
 * -----------------------------------------------
 * Two threads, two mutexes. Thread A locks mutex1 then mutex2. Thread B
 * locks mutex2 then mutex1. If they interleave unluckily, each holds
 * one lock and waits forever for the other -> deadlock. All four
 * Coffman conditions are present:
 *   1. Mutual exclusion   -- each mutex is exclusive
 *   2. Hold and wait      -- each thread holds one lock while waiting for another
 *   3. No preemption      -- locks aren't forcibly taken away
 *   4. Circular wait      -- A waits on B's lock, B waits on A's lock
 *
 * TRICK #1: a real deadlock hangs forever, which is useless in an
 * automated demo/interview setting. We DETECT the deadlock with a
 * timeout (a real technique used in production systems and databases)
 * instead of hanging the process. This also doubles as a demo of
 * deadlock DETECTION, distinct from prevention (next file) and
 * avoidance (banker's algorithm file).
 *
 * TRICK #2: the obvious way to do a timed lock is
 * pthread_mutex_timedlock() -- but that function is a Linux/glibc
 * extension and DOES NOT EXIST on macOS/BSD (POSIX doesn't mandate it).
 * Portable code has to poll with pthread_mutex_trylock() in a sleep
 * loop instead, which is what timed_trylock() below does. This is a
 * real-world portability gotcha worth remembering.
 */
#include <stdio.h>
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <string.h>

static pthread_mutex_t mutex1 = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mutex2 = PTHREAD_MUTEX_INITIALIZER;

/* Portable stand-in for pthread_mutex_timedlock() (not available on
 * macOS/BSD): poll trylock() until it succeeds or the deadline passes. */
static int timed_trylock(pthread_mutex_t *m, int timeout_ms) {
    int waited_ms = 0;
    const int poll_interval_ms = 10;
    while (pthread_mutex_trylock(m) != 0) {
        if (waited_ms >= timeout_ms) return ETIMEDOUT;
        usleep(poll_interval_ms * 1000);
        waited_ms += poll_interval_ms;
    }
    return 0;
}

static void *thread_a(void *arg) {
    (void)arg;
    printf("Thread A: locking mutex1...\n");
    pthread_mutex_lock(&mutex1);
    printf("Thread A: locked mutex1, sleeping to widen the race window...\n");
    usleep(200000);

    printf("Thread A: trying to lock mutex2 (with 2s timeout)...\n");
    int rc = timed_trylock(&mutex2, 2000);
    if (rc == ETIMEDOUT) {
        printf("Thread A: *** TIMED OUT waiting for mutex2 -- deadlock detected! ***\n");
    } else {
        printf("Thread A: acquired mutex2 (no deadlock this run)\n");
        pthread_mutex_unlock(&mutex2);
    }
    pthread_mutex_unlock(&mutex1);
    return NULL;
}

static void *thread_b(void *arg) {
    (void)arg;
    printf("Thread B: locking mutex2...\n");
    pthread_mutex_lock(&mutex2);
    printf("Thread B: locked mutex2, sleeping to widen the race window...\n");
    usleep(200000);

    printf("Thread B: trying to lock mutex1 (with 2s timeout)...\n");
    int rc = timed_trylock(&mutex1, 2000);
    if (rc == ETIMEDOUT) {
        printf("Thread B: *** TIMED OUT waiting for mutex1 -- deadlock detected! ***\n");
    } else {
        printf("Thread B: acquired mutex1 (no deadlock this run)\n");
        pthread_mutex_unlock(&mutex1);
    }
    pthread_mutex_unlock(&mutex2);
    return NULL;
}

int main(void) {
    printf("=== Deadlock demo: opposite lock ordering (A: 1->2, B: 2->1) ===\n");
    pthread_t a, b;
    pthread_create(&a, NULL, thread_a, NULL);
    pthread_create(&b, NULL, thread_b, NULL);
    pthread_join(a, NULL);
    pthread_join(b, NULL);
    printf("=== Done (see 04_deadlock/deadlock_prevention_ordering.c for the fix) ===\n");
    return 0;
}
