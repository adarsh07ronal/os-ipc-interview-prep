/*
 * NAMED PIPE (FIFO) -- pipe-style IPC between UNRELATED processes
 * -----------------------------------------------------------------
 * mkfifo() creates a special file in the filesystem namespace. Any two
 * processes that can see that path can open it and talk -- unlike
 * anonymous pipes, they don't need a parent/child relationship.
 *
 * TRICK #1: open() on a FIFO BLOCKS until a peer opens the other end
 * (by default). Opening for read blocks until a writer opens; opening
 * for write blocks until a reader opens. This is a common surprise if
 * you're used to opening plain files. (You can pass O_NONBLOCK to
 * change this, at the cost of trickier state handling.)
 *
 * TRICK #2: still a byte stream like anonymous pipes -- same framing
 * caveat applies (see anon_pipe.c TRICK #1).
 *
 * This demo forks so it's self-contained and runnable as one program,
 * but the whole point of a FIFO is that `writer` and `reader` could be
 * two completely separate executables started independently, e.g.:
 *   mkfifo /tmp/demo.fifo
 *   ./reader_binary /tmp/demo.fifo &
 *   ./writer_binary /tmp/demo.fifo
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>

#define FIFO_PATH "/tmp/os_ipc_demo_fifo"

static void writer_process(void) {
    int fd = open(FIFO_PATH, O_WRONLY);      /* blocks until a reader opens it */
    if (fd < 0) { perror("open (writer)"); _exit(1); }
    for (int i = 0; i < 5; i++) {
        char buf[64];
        int len = snprintf(buf, sizeof(buf), "fifo message #%d\n", i);
        write(fd, buf, len);
        usleep(50000);
    }
    close(fd);
    _exit(0);
}

static void reader_process(void) {
    int fd = open(FIFO_PATH, O_RDONLY);      /* blocks until a writer opens it */
    if (fd < 0) { perror("open (reader)"); _exit(1); }
    char buf[256];
    ssize_t n;
    printf("Reader received:\n");
    while ((n = read(fd, buf, sizeof(buf) - 1)) > 0) {
        buf[n] = '\0';
        printf("  %s", buf);
    }
    close(fd);
}

int main(void) {
    unlink(FIFO_PATH);
    if (mkfifo(FIFO_PATH, 0600) != 0) { perror("mkfifo"); return 1; }

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }

    if (pid == 0) {
        writer_process();
    } else {
        reader_process();
        waitpid(pid, NULL, 0);
    }

    unlink(FIFO_PATH);
    return 0;
}
