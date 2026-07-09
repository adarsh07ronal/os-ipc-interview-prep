/*
 * TRADITIONAL / MONOLITHIC-STYLE AUDIO IPC
 * -----------------------------------------
 * Models how a monolithic-kernel audio stack (e.g. Linux ALSA mmap mode,
 * or a driver living in the same address space as the kernel) moves PCM
 * samples between an "app" producer and an "audio driver" consumer:
 * both sides map the SAME physical memory and only exchange a couple of
 * index/semaphore updates. The sample data itself is never copied.
 *
 * Two processes (fork'd) share:
 *   - a ring buffer of audio chunks (POSIX shared memory, shm_open+mmap)
 *   - two counting semaphores (empty slots / full slots) for SPSC sync
 *
 * TRICK #1: macOS (Darwin) does not implement unnamed semaphores
 * (sem_init() compiles but fails at runtime with ENOSYS). You must use
 * NAMED semaphores (sem_open) for cross-process sync on macOS. Linux
 * supports both, so named semaphores are the portable choice.
 *
 * TRICK #2: because this is a true single-producer/single-consumer ring
 * buffer, you do NOT need a mutex around head/tail -- only the producer
 * writes head, only the consumer writes tail. The two semaphores alone
 * provide correct synchronization. Adding a mutex here would be wasted
 * overhead (a common over-engineering mistake).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <semaphore.h>
#include <time.h>

#define RING_SLOTS      64
#define CHUNK_SAMPLES   256          /* samples per audio chunk */
#define NUM_CHUNKS      200000       /* total chunks to stream  */

#define SHM_NAME  "/audio_ring_shm"
#define SEM_EMPTY "/audio_ring_sem_empty"
#define SEM_FULL  "/audio_ring_sem_full"

typedef struct {
    float    samples[CHUNK_SAMPLES];
    uint64_t seq;
} audio_chunk_t;

typedef struct {
    audio_chunk_t slots[RING_SLOTS];
    volatile uint64_t head;   /* written only by producer */
    volatile uint64_t tail;   /* written only by consumer */
} ring_buffer_t;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void producer(ring_buffer_t *rb, sem_t *empty, sem_t *full) {
    for (uint64_t i = 0; i < NUM_CHUNKS; i++) {
        sem_wait(empty);                         /* block for a free slot */
        audio_chunk_t *c = &rb->slots[rb->head % RING_SLOTS];
        for (int s = 0; s < CHUNK_SAMPLES; s++) c->samples[s] = (float)(i + s);
        c->seq = i;
        rb->head++;                              /* zero-copy: data already in shared mem */
        sem_post(full);                          /* wake consumer */
    }
    exit(0);
}

static void consumer(ring_buffer_t *rb, sem_t *empty, sem_t *full) {
    double t0 = now_ms();
    volatile float sink = 0;                     /* prevent optimizing the "playback" away */
    for (uint64_t i = 0; i < NUM_CHUNKS; i++) {
        sem_wait(full);                          /* block until a chunk is ready */
        audio_chunk_t *c = &rb->slots[rb->tail % RING_SLOTS];
        sink += c->samples[0];                   /* simulate touching the data */
        rb->tail++;
        sem_post(empty);                         /* free the slot */
    }
    double t1 = now_ms();
    double total_ms = t1 - t0;
    printf("[traditional/shared-memory] %d chunks in %.2f ms  (%.3f us/chunk, %.1f chunks/sec)\n",
           NUM_CHUNKS, total_ms, (total_ms * 1000.0) / NUM_CHUNKS, NUM_CHUNKS / (total_ms / 1000.0));
}

int main(void) {
    shm_unlink(SHM_NAME); sem_unlink(SEM_EMPTY); sem_unlink(SEM_FULL);

    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR | O_EXCL, 0600);
    if (fd < 0) { perror("shm_open"); return 1; }
    if (ftruncate(fd, sizeof(ring_buffer_t)) != 0) { perror("ftruncate"); return 1; }
    ring_buffer_t *rb = mmap(NULL, sizeof(ring_buffer_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (rb == MAP_FAILED) { perror("mmap"); return 1; }
    memset(rb, 0, sizeof(*rb));

    sem_t *empty = sem_open(SEM_EMPTY, O_CREAT | O_EXCL, 0600, RING_SLOTS);
    sem_t *full  = sem_open(SEM_FULL,  O_CREAT | O_EXCL, 0600, 0);
    if (empty == SEM_FAILED || full == SEM_FAILED) { perror("sem_open"); return 1; }

    pid_t pid = fork();
    if (pid == 0) {
        producer(rb, empty, full);
    } else {
        consumer(rb, empty, full);
        waitpid(pid, NULL, 0);
    }

    sem_close(empty); sem_close(full);
    sem_unlink(SEM_EMPTY); sem_unlink(SEM_FULL);
    munmap(rb, sizeof(ring_buffer_t));
    shm_unlink(SHM_NAME);
    return 0;
}
