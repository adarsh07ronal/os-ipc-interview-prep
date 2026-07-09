/*
 * SYSTEM V MESSAGE QUEUE -- kernel-mediated, discrete messages
 * -----------------------------------------------------------------
 * Unlike a pipe (byte stream) or shared memory (raw bytes, no framing
 * at all), a message queue preserves MESSAGE BOUNDARIES and lets you
 * tag messages with a type (mtype) that receivers can filter on. This
 * is the "traditional Unix" analog of the microkernel message-passing
 * IPC shown in topic 01 -- see that topic for the isolation/throughput
 * tradeoff versus shared memory.
 *
 * TRICK #1: mtype filtering is a built-in priority/routing mechanism --
 * msgrcv() with a positive type argument gets only messages of that
 * exact type; a negative argument gets the lowest type <= abs(value);
 * 0 gets messages in FIFO order regardless of type. Many candidates
 * don't realize msgrcv() can selectively filter without extra queues.
 *
 * TRICK #2: POSIX message queues (mq_open/mq_send/mq_receive, mqueue.h)
 * are a DIFFERENT, newer API that does NOT exist on macOS/Darwin at
 * all. SysV queues (sys/msg.h, used here) are the portable choice
 * across macOS and Linux -- that's why topic 01 and this file both use
 * SysV rather than POSIX message queues.
 *
 * TRICK #3: like shared memory, a SysV queue is a kernel-persistent
 * object identified by a key (here derived via ftok()) that OUTLIVES
 * the process until explicitly removed with msgctl(IPC_RMID) -- or by
 * `ipcrm` from the shell if a program crashes and leaks one.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/wait.h>

#define MSG_TYPE_INFO  1
#define MSG_TYPE_ERROR 2

typedef struct {
    long mtype;
    char text[128];
} queue_msg_t;

int main(void) {
    key_t key = ftok("/tmp", 'Q');
    int qid = msgget(key, IPC_CREAT | 0600);
    if (qid < 0) { perror("msgget"); return 1; }

    pid_t pid = fork();
    if (pid == 0) {
        /* child: sends a mix of INFO and ERROR typed messages */
        queue_msg_t msg;
        msg.mtype = MSG_TYPE_INFO;
        strcpy(msg.text, "system started");
        msgsnd(qid, &msg, sizeof(msg.text), 0);

        msg.mtype = MSG_TYPE_ERROR;
        strcpy(msg.text, "disk almost full");
        msgsnd(qid, &msg, sizeof(msg.text), 0);

        msg.mtype = MSG_TYPE_INFO;
        strcpy(msg.text, "background job finished");
        msgsnd(qid, &msg, sizeof(msg.text), 0);

        msg.mtype = MSG_TYPE_ERROR;
        strcpy(msg.text, "connection timeout");
        msgsnd(qid, &msg, sizeof(msg.text), 0);
        _exit(0);
    } else {
        waitpid(pid, NULL, 0);

        queue_msg_t msg;
        printf("Draining ERROR-type messages first (mtype filtering):\n");
        while (msgrcv(qid, &msg, sizeof(msg.text), MSG_TYPE_ERROR, IPC_NOWAIT) > 0) {
            printf("  [ERROR] %s\n", msg.text);
        }
        printf("Draining remaining INFO-type messages:\n");
        while (msgrcv(qid, &msg, sizeof(msg.text), MSG_TYPE_INFO, IPC_NOWAIT) > 0) {
            printf("  [INFO]  %s\n", msg.text);
        }
    }

    msgctl(qid, IPC_RMID, NULL);     /* TRICK #3: always clean up, or use `ipcs`/`ipcrm` to inspect/remove leaks */
    return 0;
}
