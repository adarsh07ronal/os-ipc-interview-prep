/*
 * MICROKERNEL-STYLE AUDIO IPC (message passing)
 * -----------------------------------------------
 * Models how a microkernel audio stack (e.g. QNX Neutrino's MsgSend /
 * MsgReceive / MsgReply used by automotive infotainment audio drivers,
 * or seL4 IPC endpoints) moves data: the audio driver is an isolated
 * SERVER process. Nothing is shared between address spaces -- every
 * chunk of audio is COPIED into a kernel-managed channel, the server
 * wakes up, copies it out, processes it, and replies. This is a
 * synchronous send/receive/reply transaction per chunk.
 *
 * We approximate this with SysV message queues (msgget/msgsnd/msgrcv),
 * which exist on both macOS and Linux (unlike POSIX mq_* which Darwin
 * does not implement -- TRICK: mq_open() simply doesn't exist on macOS,
 * so SysV queues are the portable choice for this demo).
 *
 * Client -> Server queue carries the audio chunk (request).
 * Server -> Client queue carries a small ack (reply), completing the
 * synchronous transaction, mirroring QNX's blocking MsgSend() which
 * doesn't return until MsgReply() is called.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/ipc.h>
#include <sys/msg.h>
#include <sys/wait.h>
#include <time.h>

#define CHUNK_SAMPLES 256
#define NUM_CHUNKS    200000

typedef struct {
    long     mtype;                 /* SysV requires this leading field */
    uint64_t seq;
    float    samples[CHUNK_SAMPLES];
} audio_msg_t;

typedef struct {
    long mtype;
    uint64_t seq;                   /* server -> client ack */
} ack_msg_t;

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void client_app(int req_q, int rep_q) {
    audio_msg_t msg;
    ack_msg_t ack;
    msg.mtype = 1;
    for (uint64_t i = 0; i < NUM_CHUNKS; i++) {
        msg.seq = i;
        for (int s = 0; s < CHUNK_SAMPLES; s++) msg.samples[s] = (float)(i + s);
        /* explicit kernel-mediated copy #1: user -> kernel queue */
        if (msgsnd(req_q, &msg, sizeof(msg) - sizeof(long), 0) != 0) { perror("msgsnd"); exit(1); }
        /* block for the server's reply, like QNX MsgSend() blocking until MsgReply() */
        if (msgrcv(rep_q, &ack, sizeof(ack) - sizeof(long), 1, 0) < 0) { perror("msgrcv ack"); exit(1); }
    }
    exit(0);
}

static void audio_driver_server(int req_q, int rep_q) {
    audio_msg_t msg;
    ack_msg_t ack;
    ack.mtype = 1;
    volatile float sink = 0;
    double t0 = now_ms();
    for (uint64_t i = 0; i < NUM_CHUNKS; i++) {
        /* explicit kernel-mediated copy #2: kernel queue -> server's memory */
        if (msgrcv(req_q, &msg, sizeof(msg) - sizeof(long), 1, 0) < 0) { perror("msgrcv"); exit(1); }
        sink += msg.samples[0];               /* simulate driver processing/playback */
        ack.seq = msg.seq;
        if (msgsnd(rep_q, &ack, sizeof(ack) - sizeof(long), 0) != 0) { perror("msgsnd ack"); exit(1); }
    }
    double t1 = now_ms();
    double total_ms = t1 - t0;
    printf("[microkernel/message-passing] %d chunks in %.2f ms  (%.3f us/chunk, %.1f chunks/sec)\n",
           NUM_CHUNKS, total_ms, (total_ms * 1000.0) / NUM_CHUNKS, NUM_CHUNKS / (total_ms / 1000.0));
}

int main(void) {
    key_t req_key = ftok("/tmp", 'A');
    key_t rep_key = ftok("/tmp", 'B');
    int req_q = msgget(req_key, IPC_CREAT | 0600);
    int rep_q = msgget(rep_key, IPC_CREAT | 0600);
    if (req_q < 0 || rep_q < 0) { perror("msgget"); return 1; }

    pid_t pid = fork();
    if (pid == 0) {
        audio_driver_server(req_q, rep_q);
    } else {
        client_app(req_q, rep_q);
        waitpid(pid, NULL, 0);
    }

    msgctl(req_q, IPC_RMID, NULL);
    msgctl(rep_q, IPC_RMID, NULL);
    return 0;
}
