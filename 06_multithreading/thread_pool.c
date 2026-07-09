/*
 * FIXED-SIZE THREAD POOL WITH A TASK QUEUE
 * -----------------------------------------------------------------
 * A very common "design this" interview exercise: N worker threads
 * are created once and reused across many short-lived tasks, instead
 * of pthread_create()/pthread_join() per task (thread creation is
 * relatively expensive -- allocating a stack, kernel bookkeeping).
 *
 * TRICK #1: this uses a mutex + CONDITION VARIABLE, not a semaphore,
 * to implement the task queue. A condvar lets a thread atomically
 * "unlock the mutex and go to sleep" via pthread_cond_wait(), which
 * re-acquires the mutex automatically on wakeup. You could build the
 * same thing with semaphores (see 02_semaphores/producer_consumer_sem.c
 * for that style) -- interviewers often ask you to compare the two:
 * condvars pair naturally with a mutex you already need for the queue
 * data structure; semaphores are simpler when you just need a counter.
 *
 * TRICK #2: pthread_cond_wait() must ALWAYS be called in a while loop
 * re-checking the predicate (here: queue empty && !shutdown), never a
 * plain if. This guards against SPURIOUS WAKEUPS (POSIX explicitly
 * allows a condvar to wake up with no corresponding signal/broadcast)
 * and also handles the case where another thread grabbed the task
 * first between your wakeup and re-acquiring the lock.
 *
 * TRICK #3: shutdown uses pthread_cond_broadcast() (wake ALL waiters),
 * not pthread_cond_signal() (wakes only one) -- every idle worker needs
 * to notice the shutdown flag, not just one of them.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define NUM_WORKERS   4
#define QUEUE_CAPACITY 32

typedef struct {
    int task_id;
} task_t;

typedef struct {
    task_t   items[QUEUE_CAPACITY];
    int      head, tail, count;
    int      shutdown;
    pthread_mutex_t lock;
    pthread_cond_t  not_empty;
    pthread_cond_t  not_full;
} task_queue_t;

static void queue_init(task_queue_t *q) {
    q->head = q->tail = q->count = q->shutdown = 0;
    pthread_mutex_init(&q->lock, NULL);
    pthread_cond_init(&q->not_empty, NULL);
    pthread_cond_init(&q->not_full, NULL);
}

static void queue_push(task_queue_t *q, task_t t) {
    pthread_mutex_lock(&q->lock);
    while (q->count == QUEUE_CAPACITY) pthread_cond_wait(&q->not_full, &q->lock);  /* TRICK #2 */
    q->items[q->tail] = t;
    q->tail = (q->tail + 1) % QUEUE_CAPACITY;
    q->count++;
    pthread_cond_signal(&q->not_empty);      /* one waiting worker can proceed */
    pthread_mutex_unlock(&q->lock);
}

/* Returns 0 on success with *out filled, -1 if queue is shutting down and empty. */
static int queue_pop(task_queue_t *q, task_t *out) {
    pthread_mutex_lock(&q->lock);
    while (q->count == 0 && !q->shutdown) pthread_cond_wait(&q->not_empty, &q->lock);  /* TRICK #2 */
    if (q->count == 0 && q->shutdown) {
        pthread_mutex_unlock(&q->lock);
        return -1;
    }
    *out = q->items[q->head];
    q->head = (q->head + 1) % QUEUE_CAPACITY;
    q->count--;
    pthread_cond_signal(&q->not_full);
    pthread_mutex_unlock(&q->lock);
    return 0;
}

static void queue_shutdown(task_queue_t *q) {
    pthread_mutex_lock(&q->lock);
    q->shutdown = 1;
    pthread_cond_broadcast(&q->not_empty);   /* TRICK #3: wake every idle worker */
    pthread_mutex_unlock(&q->lock);
}

typedef struct {
    int worker_id;
    task_queue_t *queue;
} worker_ctx_t;

static void *worker_fn(void *arg) {
    worker_ctx_t *ctx = (worker_ctx_t *)arg;
    task_t task;
    while (queue_pop(ctx->queue, &task) == 0) {
        printf("  worker %d: processing task %d\n", ctx->worker_id, task.task_id);
        usleep(20000);   /* simulate work */
    }
    printf("  worker %d: shutting down\n", ctx->worker_id);
    return NULL;
}

int main(void) {
    task_queue_t queue;
    queue_init(&queue);

    pthread_t workers[NUM_WORKERS];
    worker_ctx_t ctxs[NUM_WORKERS];
    for (int i = 0; i < NUM_WORKERS; i++) {
        ctxs[i].worker_id = i;
        ctxs[i].queue = &queue;
        pthread_create(&workers[i], NULL, worker_fn, &ctxs[i]);
    }

    printf("Submitting 20 tasks to a pool of %d workers...\n", NUM_WORKERS);
    for (int i = 0; i < 20; i++) {
        task_t t = { .task_id = i };
        queue_push(&queue, t);
    }

    queue_shutdown(&queue);
    for (int i = 0; i < NUM_WORKERS; i++) pthread_join(workers[i], NULL);

    pthread_mutex_destroy(&queue.lock);
    pthread_cond_destroy(&queue.not_empty);
    pthread_cond_destroy(&queue.not_full);
    printf("All tasks completed, pool shut down cleanly.\n");
    return 0;
}
