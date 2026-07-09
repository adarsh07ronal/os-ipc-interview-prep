/*
 * SPINLOCK BUILT FROM ATOMIC COMPARE-AND-SWAP, vs pthread_mutex
 * -----------------------------------------------------------------
 * A spinlock busy-waits (spends CPU cycles looping) instead of asking
 * the OS scheduler to block the thread. Implemented here with C11
 * atomics (test-and-set), which is what pthread_spinlock_t or a
 * hand-rolled lock-free structure would use under the hood.
 *
 * TRICK #1 (when to use a spinlock): only when the critical section is
 * VERY short and you expect the lock to be held only briefly -- e.g.
 * inside kernel code or lock-free data structures on a multicore
 * machine where the cost of a syscall-based context switch (mutex
 * blocking) is larger than just spinning for a few cycles. On a SINGLE
 * core, a spinlock is almost always the wrong choice: the thread
 * holding the lock can't run while the spinning thread hogs the CPU,
 * so you spin for a full scheduling quantum for nothing.
 *
 * TRICK #2 (priority inversion / starvation risk): if a low-priority
 * thread holds a spinlock and gets preempted, high-priority threads
 * spinning on it burn CPU without making progress -- this is a classic
 * real-time systems gotcha and part of why RTOS/microkernel code is
 * careful about spinlock hold times and disabling preemption.
 *
 * We benchmark both to show: spinlock wins when contention is low /
 * critical sections are tiny; a blocking mutex wins as contention or
 * critical-section length grows because it stops burning CPU.
 */
#include <stdio.h>
#include <stdatomic.h>
#include <pthread.h>
#include <time.h>

typedef struct {
    atomic_flag locked;
} spinlock_t;

static void spinlock_init(spinlock_t *s)  { atomic_flag_clear(&s->locked); }
static void spinlock_lock(spinlock_t *s)  { while (atomic_flag_test_and_set_explicit(&s->locked, memory_order_acquire)) { /* spin */ } }
static void spinlock_unlock(spinlock_t *s){ atomic_flag_clear_explicit(&s->locked, memory_order_release); }

#define NUM_THREADS 4
#define INCREMENTS_EACH 500000

static long spin_counter = 0;
static spinlock_t spin_lock;

static long mutex_counter = 0;
static pthread_mutex_t plain_mutex = PTHREAD_MUTEX_INITIALIZER;

static void *spin_worker(void *arg) {
    (void)arg;
    for (int i = 0; i < INCREMENTS_EACH; i++) {
        spinlock_lock(&spin_lock);
        spin_counter++;
        spinlock_unlock(&spin_lock);
    }
    return NULL;
}

static void *mutex_worker(void *arg) {
    (void)arg;
    for (int i = 0; i < INCREMENTS_EACH; i++) {
        pthread_mutex_lock(&plain_mutex);
        mutex_counter++;
        pthread_mutex_unlock(&plain_mutex);
    }
    return NULL;
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

int main(void) {
    spinlock_init(&spin_lock);
    pthread_t threads[NUM_THREADS];

    double t0 = now_ms();
    for (int i = 0; i < NUM_THREADS; i++) pthread_create(&threads[i], NULL, spin_worker, NULL);
    for (int i = 0; i < NUM_THREADS; i++) pthread_join(threads[i], NULL);
    double t1 = now_ms();

    for (int i = 0; i < NUM_THREADS; i++) pthread_create(&threads[i], NULL, mutex_worker, NULL);
    for (int i = 0; i < NUM_THREADS; i++) pthread_join(threads[i], NULL);
    double t2 = now_ms();

    long expected = (long)NUM_THREADS * INCREMENTS_EACH;
    printf("spinlock : expected=%-9ld actual=%-9ld  %.2f ms  %s\n",
           expected, spin_counter, t1 - t0, spin_counter == expected ? "OK" : "*** BUG ***");
    printf("mutex    : expected=%-9ld actual=%-9ld  %.2f ms  %s\n",
           expected, mutex_counter, t2 - t1, mutex_counter == expected ? "OK" : "*** BUG ***");
    printf("(Relative timing depends heavily on core count and contention --\n"
           " run this on the target machine rather than trusting one sample.)\n");
    return 0;
}
