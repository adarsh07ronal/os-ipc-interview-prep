/*
 * PRODUCER/CONSUMER WITH MUTEX + CONDITION VARIABLES (not semaphores)
 * -----------------------------------------------------------------
 * The same bounded-buffer problem as 02_semaphores/producer_consumer_sem.c,
 * solved with a different primitive so you can compare both approaches
 * side by side -- a very common interview follow-up is "now do it with
 * condition variables instead."
 *
 * TRICK: semaphores encode "how many" as their own internal counter;
 * condition variables have NO memory of their own -- pthread_cond_wait()
 * just parks a thread until signaled, but you still need explicit
 * shared state (here: count, head, tail) that the mutex protects, and
 * the condvar predicate is checked against THAT state. This is why
 * every pthread_cond_wait() call must be inside a `while (!predicate)`
 * loop (see thread_pool.c TRICK #2) -- the condvar itself carries no
 * information about whether the predicate is now true.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define BUFFER_SIZE 8
#define NUM_ITEMS   20

static int buffer[BUFFER_SIZE];
static int head = 0, tail = 0, count = 0;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  not_empty = PTHREAD_COND_INITIALIZER;
static pthread_cond_t  not_full  = PTHREAD_COND_INITIALIZER;

static void *producer(void *arg) {
    (void)arg;
    for (int i = 0; i < NUM_ITEMS; i++) {
        pthread_mutex_lock(&lock);
        while (count == BUFFER_SIZE) pthread_cond_wait(&not_full, &lock);

        buffer[tail] = i;
        tail = (tail + 1) % BUFFER_SIZE;
        count++;
        printf("  produced %d (count=%d)\n", i, count);

        pthread_cond_signal(&not_empty);
        pthread_mutex_unlock(&lock);
    }
    return NULL;
}

static void *consumer(void *arg) {
    (void)arg;
    for (int i = 0; i < NUM_ITEMS; i++) {
        pthread_mutex_lock(&lock);
        while (count == 0) pthread_cond_wait(&not_empty, &lock);

        int item = buffer[head];
        head = (head + 1) % BUFFER_SIZE;
        count--;
        printf("    consumed %d (count=%d)\n", item, count);

        pthread_cond_signal(&not_full);
        pthread_mutex_unlock(&lock);

        usleep(10000);   /* consumer slightly slower, to demonstrate blocking on not_empty */
    }
    return NULL;
}

int main(void) {
    pthread_t p, c;
    pthread_create(&p, NULL, producer, NULL);
    pthread_create(&c, NULL, consumer, NULL);
    pthread_join(p, NULL);
    pthread_join(c, NULL);

    pthread_mutex_destroy(&lock);
    pthread_cond_destroy(&not_empty);
    pthread_cond_destroy(&not_full);
    printf("Done: %d items produced and consumed via mutex+condvar bounded buffer.\n", NUM_ITEMS);
    return 0;
}
