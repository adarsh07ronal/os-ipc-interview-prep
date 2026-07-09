/*
 * DEADLOCK PREVENTION: consistent lock ordering (attacks circular wait)
 * --------------------------------------------------------------------
 * Same scenario as deadlock_demo.c, but now BOTH threads acquire
 * mutex1 before mutex2, no matter which "logical" order the caller
 * wants. This eliminates the circular-wait Coffman condition, which is
 * enough to make deadlock structurally impossible for this lock pair --
 * you don't need to touch the other 3 conditions.
 *
 * TRICK (the general technique, not just this toy example): assign
 * every lock a global total order (e.g. by memory address, or by an
 * ID you define), and always acquire locks in ascending order. This is
 * exactly how you'd prevent deadlock when locking two arbitrary bank
 * accounts for a transfer: lock the lower account ID first. See
 * lock_ordered_transfer() below for that exact pattern.
 *
 * Also demonstrated: TRYLOCK WITH BACKOFF, an alternative prevention
 * technique that attacks "hold and wait" instead of "circular wait" --
 * if you can't get the second lock immediately, release everything you
 * hold and retry, rather than blocking while holding a lock.
 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

static pthread_mutex_t mutex1 = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mutex2 = PTHREAD_MUTEX_INITIALIZER;

/* ---- Technique 1: strict global lock ordering ---- */
static void *ordered_thread_a(void *arg) {
    (void)arg;
    pthread_mutex_lock(&mutex1);   /* always mutex1 first */
    usleep(200000);
    pthread_mutex_lock(&mutex2);
    printf("Thread A: acquired both locks in order 1->2\n");
    pthread_mutex_unlock(&mutex2);
    pthread_mutex_unlock(&mutex1);
    return NULL;
}

static void *ordered_thread_b(void *arg) {
    (void)arg;
    /* Thread B "wants" mutex2 first logically, but we still take
     * mutex1 first to respect the global order -- this is the fix. */
    pthread_mutex_lock(&mutex1);
    usleep(200000);
    pthread_mutex_lock(&mutex2);
    printf("Thread B: acquired both locks in order 1->2 (not 2->1!)\n");
    pthread_mutex_unlock(&mutex2);
    pthread_mutex_unlock(&mutex1);
    return NULL;
}

/* ---- Technique 2: order-by-address, generalized (bank transfer example) ---- */
typedef struct {
    pthread_mutex_t lock;
    int balance;
    int id;
} account_t;

static void lock_ordered_transfer(account_t *from, account_t *to, int amount) {
    /* Lock the lower-ID account first, regardless of transfer direction.
     * Two concurrent transfers (A->B and B->A) can never deadlock because
     * both threads agree on the same acquisition order. */
    account_t *first  = from->id < to->id ? from : to;
    account_t *second = from->id < to->id ? to   : from;

    pthread_mutex_lock(&first->lock);
    pthread_mutex_lock(&second->lock);

    from->balance -= amount;
    to->balance   += amount;

    pthread_mutex_unlock(&second->lock);
    pthread_mutex_unlock(&first->lock);
}

static void *transfer_worker(void *arg) {
    account_t *accounts = (account_t *)arg;
    for (int i = 0; i < 1000; i++) {
        lock_ordered_transfer(&accounts[0], &accounts[1], 1);
        lock_ordered_transfer(&accounts[1], &accounts[0], 1);
    }
    return NULL;
}

/* ---- Technique 3: trylock with backoff (attacks "hold and wait") ---- */
static void *trylock_thread(void *arg) {
    long id = (long)arg;
    pthread_mutex_t *first  = id == 0 ? &mutex1 : &mutex2;
    pthread_mutex_t *second = id == 0 ? &mutex2 : &mutex1;

    for (int attempt = 0; attempt < 5; attempt++) {
        pthread_mutex_lock(first);
        if (pthread_mutex_trylock(second) == 0) {
            printf("Thread %ld: got both locks on attempt %d\n", id, attempt);
            pthread_mutex_unlock(second);
            pthread_mutex_unlock(first);
            return NULL;
        }
        /* couldn't get second lock -- release first and back off instead
         * of blocking while holding it (this is what breaks hold-and-wait) */
        pthread_mutex_unlock(first);
        usleep(1000 * (attempt + 1));
    }
    return NULL;
}

int main(void) {
    printf("=== Technique 1: global lock ordering (no deadlock possible) ===\n");
    pthread_t a, b;
    pthread_create(&a, NULL, ordered_thread_a, NULL);
    pthread_create(&b, NULL, ordered_thread_b, NULL);
    pthread_join(a, NULL);
    pthread_join(b, NULL);

    printf("\n=== Technique 2: order-by-ID bank transfer, bidirectional, no deadlock ===\n");
    account_t accounts[2] = {
        { PTHREAD_MUTEX_INITIALIZER, 10000, 0 },
        { PTHREAD_MUTEX_INITIALIZER, 10000, 1 },
    };
    pthread_t t1, t2;
    pthread_create(&t1, NULL, transfer_worker, accounts);
    pthread_create(&t2, NULL, transfer_worker, accounts);
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);
    printf("Final balances: account0=%d account1=%d (sum should stay 20000)\n",
           accounts[0].balance, accounts[1].balance);

    printf("\n=== Technique 3: trylock + backoff (attacks hold-and-wait) ===\n");
    pthread_create(&a, NULL, trylock_thread, (void *)0);
    pthread_create(&b, NULL, trylock_thread, (void *)1);
    pthread_join(a, NULL);
    pthread_join(b, NULL);

    return 0;
}
