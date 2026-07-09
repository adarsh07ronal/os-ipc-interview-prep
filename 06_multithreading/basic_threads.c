/*
 * BASIC PTHREAD USAGE: create, join, pass args, return results
 * -----------------------------------------------------------------
 * The building blocks interviewers expect you to type from memory.
 *
 * TRICK #1: pthread_create()'s arg parameter is `void *`. Passing an
 * int by casting to (void *)(long)i works for simple values, but if
 * you pass a pointer to a LOOP VARIABLE (e.g. &i in a for-loop that
 * reuses i), all threads race to read the same memory and you get
 * garbage/duplicate values. malloc a per-thread struct (see
 * thread_args_t below) or use the cast-to-value trick for small ints.
 *
 * TRICK #2: pthread_join() is how you get a thread's return value AND
 * how you avoid a zombie-like resource leak. A thread that finishes
 * without being joined (and isn't detached) leaks its thread resources
 * until the process exits -- "thread leak" is a real interview term.
 * Use pthread_detach() explicitly for fire-and-forget threads instead
 * of just never joining them.
 *
 * TRICK #3: threads share the process's heap and globals but each get
 * their OWN stack. A pointer to a local (stack) variable in a thread
 * function becomes invalid the instant that thread returns -- don't
 * return &local_var from a thread function.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

/* ---- Part 1: passing a per-thread heap-allocated argument ---- */
typedef struct {
    int thread_index;
    int input_value;
} thread_args_t;

typedef struct {
    int thread_index;
    long computed_square;
} thread_result_t;

static void *square_worker(void *arg) {
    thread_args_t *args = (thread_args_t *)arg;
    thread_result_t *result = malloc(sizeof(thread_result_t));
    result->thread_index = args->thread_index;
    result->computed_square = (long)args->input_value * args->input_value;
    free(args);                 /* we own this heap allocation, free it here */
    return result;               /* caller (pthread_join) takes ownership of this */
}

#define NUM_THREADS 5

int main(void) {
    pthread_t threads[NUM_THREADS];

    printf("Part 1: %d threads each squaring a different number\n", NUM_THREADS);
    for (int i = 0; i < NUM_THREADS; i++) {
        thread_args_t *args = malloc(sizeof(thread_args_t));  /* TRICK #1: heap, not a loop variable address */
        args->thread_index = i;
        args->input_value = i + 1;
        pthread_create(&threads[i], NULL, square_worker, args);
    }
    for (int i = 0; i < NUM_THREADS; i++) {
        void *ret;
        pthread_join(threads[i], &ret);         /* TRICK #2: join to reclaim resources + get result */
        thread_result_t *result = (thread_result_t *)ret;
        printf("  thread %d: %d^2 = %ld\n", result->thread_index,
               result->thread_index + 1, result->computed_square);
        free(result);
    }

    /* ---- Part 2: detached "fire and forget" thread ---- */
    printf("\nPart 2: detached thread (main won't wait for it explicitly)\n");
    pthread_t detached;
    thread_args_t *detached_args = malloc(sizeof(thread_args_t));
    detached_args->thread_index = 99;
    detached_args->input_value = 7;
    pthread_create(&detached, NULL, square_worker, detached_args);
    pthread_detach(detached);   /* TRICK #2: tells the runtime to auto-reclaim on completion */

    /* give the detached thread a moment before main() exits (in real code
     * you'd coordinate this properly, e.g. with a semaphore/condvar) */
    struct timespec ts = {0, 50 * 1000 * 1000};
    nanosleep(&ts, NULL);
    printf("  (detached thread's pthread resources are auto-reclaimed; note its\n"
           "   malloc'd RESULT is still leaked here since nobody can pthread_join()\n"
           "   a detached thread to retrieve it -- detach only fire-and-forget work\n"
           "   whose result you don't need, or have it report results some other way)\n");

    return 0;
}
