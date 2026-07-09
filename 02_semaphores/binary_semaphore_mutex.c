/*
 * BINARY SEMAPHORE USED AS A MUTEX  vs  COUNTING SEMAPHORE
 * ------------------------------------------------------------
 * Part A: several threads increment a shared counter. We run it once
 * WITHOUT protection (race condition -> wrong final count) and once
 * WITH a binary semaphore (initial value 1) acting as a mutex.
 *
 * Part B: a counting semaphore used to limit concurrency -- e.g. only
 * N worker threads may hold a "connection" at a time. This is the
 * other classic semaphore use case interviewers ask about: mutex
 * (binary, ownership-less lock) vs resource-counting (throttle).
 *
 * TRICK: a semaphore has NO concept of "owner" -- any thread can post()
 * a semaphore even if it never called wait() on it. A pthread_mutex_t,
 * by contrast, must be unlocked by the same thread that locked it
 * (undefined behavior otherwise). That's the key interview distinction:
 * mutex = ownership + protects a critical section; semaphore = a
 * counter used for signaling AND/OR mutual exclusion.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

#define NUM_THREADS      8
#define INCREMENTS_EACH  100000

/* volatile forces an actual memory read-modify-write on every ++,
 * instead of letting -O2 hoist the counter into a register for the
 * whole loop (which would hide the race almost entirely). */
static volatile long shared_counter = 0;
static sem_t *binary_sem;

static void *unsafe_increment(void *arg) {
    (void)arg;
    for (int i = 0; i < INCREMENTS_EACH; i++) {
        shared_counter++;              /* read-modify-write: NOT atomic */
    }
    return NULL;
}

static void *safe_increment(void *arg) {
    (void)arg;
    for (int i = 0; i < INCREMENTS_EACH; i++) {
        sem_wait(binary_sem);          /* acquire (like mutex_lock)   */
        shared_counter++;
        sem_post(binary_sem);          /* release (like mutex_unlock) */
    }
    return NULL;
}

static void run(void *(*fn)(void *), const char *label) {
    shared_counter = 0;
    pthread_t threads[NUM_THREADS];
    for (int i = 0; i < NUM_THREADS; i++) pthread_create(&threads[i], NULL, fn, NULL);
    for (int i = 0; i < NUM_THREADS; i++) pthread_join(threads[i], NULL);
    long expected = (long)NUM_THREADS * INCREMENTS_EACH;
    printf("%-28s expected=%-9ld actual=%-9ld %s\n",
           label, expected, shared_counter, shared_counter == expected ? "OK" : "*** RACE CONDITION ***");
}

/* --- Part B: counting semaphore throttling concurrent "connections" --- */
#define MAX_CONCURRENT_CONNECTIONS 3
#define NUM_WORKERS 10
static sem_t *conn_sem;

static void *worker(void *arg) {
    long id = (long)arg;
    sem_wait(conn_sem);
    printf("  worker %2ld: acquired connection slot\n", id);
    usleep(50000);                     /* simulate work while holding a slot */
    printf("  worker %2ld: releasing connection slot\n", id);
    sem_post(conn_sem);
    return NULL;
}

int main(void) {
    sem_unlink("/binmutex_sem");
    binary_sem = sem_open("/binmutex_sem", O_CREAT | O_EXCL, 0600, 1);
    if (binary_sem == SEM_FAILED) { perror("sem_open"); return 1; }

    printf("Part A: shared counter race condition demo\n");
    run(unsafe_increment, "no protection");
    run(safe_increment,   "binary semaphore (mutex)");

    sem_close(binary_sem);
    sem_unlink("/binmutex_sem");

    printf("\nPart B: counting semaphore throttles concurrency to %d\n", MAX_CONCURRENT_CONNECTIONS);
    sem_unlink("/conn_sem");
    conn_sem = sem_open("/conn_sem", O_CREAT | O_EXCL, 0600, MAX_CONCURRENT_CONNECTIONS);
    if (conn_sem == SEM_FAILED) { perror("sem_open"); return 1; }

    pthread_t workers[NUM_WORKERS];
    for (long i = 0; i < NUM_WORKERS; i++) pthread_create(&workers[i], NULL, worker, (void *)i);
    for (int i = 0; i < NUM_WORKERS; i++) pthread_join(workers[i], NULL);

    sem_close(conn_sem);
    sem_unlink("/conn_sem");
    return 0;
}
