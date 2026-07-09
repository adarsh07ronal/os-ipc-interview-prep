/*
 * CLASSIC BOUNDED-BUFFER PRODUCER/CONSUMER WITH COUNTING SEMAPHORES
 * --------------------------------------------------------------------
 * Multiple producer threads and multiple consumer threads share a
 * fixed-size buffer. Three semaphores are used:
 *   - empty : counts free slots   (starts at BUFFER_SIZE)
 *   - full  : counts filled slots (starts at 0)
 *   - mutex : binary semaphore guarding the buffer indices, needed here
 *             because with MULTIPLE producers/consumers, head/tail are
 *             no longer touched by a single thread each (unlike the
 *             SPSC ring buffer in 01_ipc_audio_microkernel).
 *
 * TRICK: this is the textbook "two counting semaphores + one mutex"
 * pattern. Forgetting the mutex is a classic interview bug -- with 1
 * producer/1 consumer you can drop it (see topic 01), but the moment
 * you have >1 producer or >1 consumer you need it to protect the
 * shared index update (read-modify-write is not atomic).
 *
 * TRICK: order matters. Always acquire the counting semaphore (empty/
 * full) BEFORE the mutex, and release the mutex BEFORE posting the
 * other counting semaphore. Acquiring mutex first can deadlock if the
 * buffer is full/empty and every thread is holding the mutex while
 * blocked on empty/full.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

#define BUFFER_SIZE   8
#define NUM_ITEMS     20   /* items each producer makes */
#define NUM_PRODUCERS 3
#define NUM_CONSUMERS 2

static int buffer[BUFFER_SIZE];
static int head = 0, tail = 0;

/* macOS has no sem_init() (unnamed semaphores) -- see topic 01 trick #1.
 * Named semaphores work fine even for same-process thread sync, so we
 * use them uniformly for portability. */
static sem_t *empty_sem, *full_sem, *mutex_sem;

static void *producer(void *arg) {
    long id = (long)arg;
    for (int i = 0; i < NUM_ITEMS; i++) {
        int item = (int)(id * 1000 + i);

        sem_wait(empty_sem);          /* wait for a free slot            */
        sem_wait(mutex_sem);          /* enter critical section          */

        buffer[head] = item;
        head = (head + 1) % BUFFER_SIZE;
        printf("  producer %ld -> item %d\n", id, item);

        sem_post(mutex_sem);          /* leave critical section          */
        sem_post(full_sem);           /* signal a new item is available  */
    }
    return NULL;
}

static void *consumer(void *arg) {
    long id = (long)arg;
    int consumed = 0;
    int total_to_consume = (NUM_PRODUCERS * NUM_ITEMS) / NUM_CONSUMERS;
    while (consumed < total_to_consume) {
        sem_wait(full_sem);           /* wait for an available item      */
        sem_wait(mutex_sem);

        int item = buffer[tail];
        tail = (tail + 1) % BUFFER_SIZE;
        printf("    consumer %ld <- item %d\n", id, item);

        sem_post(mutex_sem);
        sem_post(empty_sem);          /* signal a free slot              */
        consumed++;
    }
    return NULL;
}

int main(void) {
    sem_unlink("/pc_empty"); sem_unlink("/pc_full"); sem_unlink("/pc_mutex");
    empty_sem = sem_open("/pc_empty", O_CREAT | O_EXCL, 0600, BUFFER_SIZE);
    full_sem  = sem_open("/pc_full",  O_CREAT | O_EXCL, 0600, 0);
    mutex_sem = sem_open("/pc_mutex", O_CREAT | O_EXCL, 0600, 1);
    if (empty_sem == SEM_FAILED || full_sem == SEM_FAILED || mutex_sem == SEM_FAILED) {
        perror("sem_open"); return 1;
    }

    pthread_t producers[NUM_PRODUCERS], consumers[NUM_CONSUMERS];
    for (long i = 0; i < NUM_PRODUCERS; i++) pthread_create(&producers[i], NULL, producer, (void *)i);
    for (long i = 0; i < NUM_CONSUMERS; i++) pthread_create(&consumers[i], NULL, consumer, (void *)i);
    for (int i = 0; i < NUM_PRODUCERS; i++) pthread_join(producers[i], NULL);
    for (int i = 0; i < NUM_CONSUMERS; i++) pthread_join(consumers[i], NULL);

    sem_close(empty_sem); sem_close(full_sem); sem_close(mutex_sem);
    sem_unlink("/pc_empty"); sem_unlink("/pc_full"); sem_unlink("/pc_mutex");
    printf("Done: %d items produced and consumed via bounded buffer.\n", NUM_PRODUCERS * NUM_ITEMS);
    return 0;
}
