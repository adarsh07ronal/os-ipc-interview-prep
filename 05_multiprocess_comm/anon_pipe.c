/*
 * ANONYMOUS PIPE -- the simplest IPC, only between RELATED processes
 * -----------------------------------------------------------------
 * pipe() creates a unidirectional byte stream with a read end and a
 * write end. It only works between a process and its descendants
 * (typically parent/child after fork()) because the file descriptors
 * are inherited across fork(), not looked up by name.
 *
 * TRICK #1: a pipe is a byte stream, NOT a message stream -- there are
 * no record boundaries. If you write() 3 times, the reader might see
 * it as one read() or ten; you must build your own framing (e.g. fixed
 * size records, length-prefixing, or a delimiter) if boundaries matter.
 * Contrast with message queues (sysv_message_queue.c) which preserve
 * discrete message boundaries for free.
 *
 * TRICK #2: close the end you don't use! The child must close the
 * write end if it's only reading (and vice versa in the parent).
 * Forgetting this is a classic bug: the read end never sees EOF
 * because a lingering open write-fd (even unused) keeps the pipe alive.
 *
 * TRICK #3: pipe() capacity is limited (commonly 64KB on Linux, 16KB on
 * older macOS) -- writes larger than the buffer block until a reader
 * drains it. A producer and consumer that only ever write can deadlock
 * if both fill their output pipes waiting for each other to read.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

int main(void) {
    int fd[2];
    if (pipe(fd) != 0) { perror("pipe"); return 1; }

    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }

    if (pid == 0) {
        /* child: writer */
        close(fd[0]);                       /* TRICK #2: close unused read end */
        const char *messages[] = {"hello", "from", "the", "child", "process"};
        for (int i = 0; i < 5; i++) {
            char buf[64];
            int len = snprintf(buf, sizeof(buf), "%s\n", messages[i]);
            write(fd[1], buf, len);
            usleep(50000);
        }
        close(fd[1]);                       /* triggers EOF for the reader */
        _exit(0);
    } else {
        /* parent: reader */
        close(fd[1]);                       /* TRICK #2: close unused write end */
        char buf[256];
        ssize_t n;
        printf("Parent received:\n");
        while ((n = read(fd[0], buf, sizeof(buf) - 1)) > 0) {
            buf[n] = '\0';
            printf("  %s", buf);
        }
        close(fd[0]);
        waitpid(pid, NULL, 0);
    }
    return 0;
}
