/*
 * POSIX SHARED MEMORY (shm_open + mmap) -- the fastest IPC
 * -------------------------------------------------------------
 * Two unrelated processes map the SAME physical pages into their own
 * address spaces. Once mapped, reads/writes are ordinary memory
 * accesses -- no syscall, no copying, no kernel mediation per access.
 * This is why shared memory is the fastest IPC mechanism (see topic 01
 * for measured numbers vs message passing).
 *
 * TRICK #1: shared memory gives you NO synchronization for free. You
 * must pair it with a semaphore, mutex (in shared memory, with
 * PTHREAD_PROCESS_SHARED attr), or other signaling mechanism -- two
 * processes writing/reading the same memory with no coordination is a
 * data race, full stop. Here we use a named semaphore (see topic 02
 * TRICK about macOS lacking unnamed semaphores).
 *
 * TRICK #2: shm_open() creates an entry that OUTLIVES the process
 * (like a file) until shm_unlink() is called -- if your process
 * crashes before unlinking, the segment leaks in /dev/shm (Linux) or
 * the equivalent macOS shared memory namespace. Always unlink, and
 * consider unlinking immediately after both sides have opened it if
 * you don't need the name to persist.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <semaphore.h>

#define SHM_NAME "/os_ipc_demo_shm"
#define SEM_NAME "/os_ipc_demo_shm_sem"

typedef struct {
    char message[256];
    int  ready;    /* 1 = writer has produced data, 0 = consumed */
} shared_data_t;

int main(void) {
    shm_unlink(SHM_NAME);
    sem_unlink(SEM_NAME);

    int fd = shm_open(SHM_NAME, O_CREAT | O_RDWR | O_EXCL, 0600);
    if (fd < 0) { perror("shm_open"); return 1; }
    ftruncate(fd, sizeof(shared_data_t));
    shared_data_t *data = mmap(NULL, sizeof(shared_data_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) { perror("mmap"); return 1; }
    memset(data, 0, sizeof(*data));

    /* counting semaphore doubling as a "data ready" signal, starts at 0 */
    sem_t *ready_sem = sem_open(SEM_NAME, O_CREAT | O_EXCL, 0600, 0);
    if (ready_sem == SEM_FAILED) { perror("sem_open"); return 1; }

    pid_t pid = fork();
    if (pid == 0) {
        /* child: writer */
        for (int i = 0; i < 5; i++) {
            snprintf(data->message, sizeof(data->message), "shared-memory message #%d", i);
            sem_post(ready_sem);             /* signal: data is ready */
            usleep(50000);
        }
        _exit(0);
    } else {
        /* parent: reader */
        for (int i = 0; i < 5; i++) {
            sem_wait(ready_sem);             /* block until writer signals  */
            printf("Reader saw: %s\n", data->message);
        }
        waitpid(pid, NULL, 0);
    }

    sem_close(ready_sem);
    sem_unlink(SEM_NAME);
    munmap(data, sizeof(shared_data_t));
    shm_unlink(SHM_NAME);
    return 0;
}
