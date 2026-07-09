/*
 * pthread_mutex_t -- the real-world mutual exclusion primitive
 * -----------------------------------------------------------------
 * Contrasts three mutex flavors interviewers commonly ask about:
 *   1. PTHREAD_MUTEX_NORMAL (default)  -- deadlocks if the SAME thread
 *      locks it twice (no recursion, no self-deadlock detection by
 *      default on all platforms).
 *   2. PTHREAD_MUTEX_ERRORCHECK        -- detects self-deadlock and
 *      returns EDEADLK instead of hanging. Useful for debugging.
 *   3. PTHREAD_MUTEX_RECURSIVE         -- same thread may lock it
 *      multiple times; must unlock the same number of times.
 *
 * TRICK: a mutex has ownership. Only the thread that locked it may
 * unlock it -- unlocking from a different thread is undefined behavior.
 * This is the key difference from a semaphore (topic 02), which has no
 * ownership and can be posted by any thread. That distinction is one of
 * the most common OS-interview trick questions.
 */
#include <stdio.h>
#include <pthread.h>
#include <errno.h>
#include <string.h>

static long counter = 0;
static pthread_mutex_t normal_mutex = PTHREAD_MUTEX_INITIALIZER;

#define NUM_THREADS 8
#define INCREMENTS_EACH 100000

static void *increment_worker(void *arg) {
    (void)arg;
    for (int i = 0; i < INCREMENTS_EACH; i++) {
        pthread_mutex_lock(&normal_mutex);
        counter++;
        pthread_mutex_unlock(&normal_mutex);
    }
    return NULL;
}

static void demo_recursive_mutex(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_t recursive_mutex;
    pthread_mutex_init(&recursive_mutex, &attr);

    printf("\nRecursive mutex: locking 3 times from the same thread...\n");
    pthread_mutex_lock(&recursive_mutex);
    pthread_mutex_lock(&recursive_mutex);
    pthread_mutex_lock(&recursive_mutex);
    printf("  acquired 3 nested locks without deadlocking\n");
    pthread_mutex_unlock(&recursive_mutex);
    pthread_mutex_unlock(&recursive_mutex);
    pthread_mutex_unlock(&recursive_mutex);
    printf("  released all 3 -- balanced lock/unlock is the caller's responsibility\n");

    pthread_mutex_destroy(&recursive_mutex);
    pthread_mutexattr_destroy(&attr);
}

static void demo_errorcheck_mutex(void) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_ERRORCHECK);
    pthread_mutex_t ec_mutex;
    pthread_mutex_init(&ec_mutex, &attr);

    printf("\nError-checking mutex: locking twice from the same thread (self-deadlock)...\n");
    pthread_mutex_lock(&ec_mutex);
    int rc = pthread_mutex_lock(&ec_mutex);   /* would hang forever with PTHREAD_MUTEX_NORMAL */
    if (rc == EDEADLK) {
        printf("  caught EDEADLK instead of hanging: %s\n", strerror(rc));
    } else {
        printf("  unexpected return code: %d\n", rc);
    }
    pthread_mutex_unlock(&ec_mutex);
    pthread_mutex_destroy(&ec_mutex);
    pthread_mutexattr_destroy(&attr);
}

int main(void) {
    printf("Default (NORMAL) mutex protecting a counter across %d threads...\n", NUM_THREADS);
    pthread_t threads[NUM_THREADS];
    for (int i = 0; i < NUM_THREADS; i++) pthread_create(&threads[i], NULL, increment_worker, NULL);
    for (int i = 0; i < NUM_THREADS; i++) pthread_join(threads[i], NULL);

    long expected = (long)NUM_THREADS * INCREMENTS_EACH;
    printf("  expected=%ld actual=%ld %s\n", expected, counter, counter == expected ? "OK" : "*** BUG ***");

    demo_recursive_mutex();
    demo_errorcheck_mutex();

    pthread_mutex_destroy(&normal_mutex);
    return 0;
}
