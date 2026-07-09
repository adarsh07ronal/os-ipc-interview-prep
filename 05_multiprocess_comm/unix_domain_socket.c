/*
 * UNIX DOMAIN SOCKET -- bidirectional, connection-oriented IPC
 * -----------------------------------------------------------------
 * The IPC mechanism real-world client/server systems actually reach
 * for most often (Docker daemon, X11, systemd, database drivers all
 * use it). Same socket API as TCP/IP (socket/bind/listen/accept/
 * connect/send/recv), but addressed by a filesystem path instead of an
 * IP:port, and traffic never leaves the kernel -- no network stack
 * overhead, no serialization to wire format required.
 *
 * TRICK #1: SOCK_STREAM (used here) gives a reliable, ordered BYTE
 * STREAM like TCP/a pipe (no message boundaries -- same framing caveat
 * as anon_pipe.c). If you want message boundaries preserved, use
 * SOCK_DGRAM or SOCK_SEQPACKET instead -- SOCK_SEQPACKET is the
 * unix-socket equivalent of "TCP but keeps your write() boundaries",
 * and is a good answer if an interviewer asks "how do you get
 * reliable + boundary-preserving IPC on one call."
 *
 * TRICK #2: unlike a pipe, a unix socket can pass FILE DESCRIPTORS
 * between unrelated processes via sendmsg()/recvmsg() with SCM_RIGHTS
 * ancillary data -- worth mentioning even though this demo doesn't use
 * it, because it's a very common systems-interview follow-up ("how
 * would you hand a process an already-open fd?").
 *
 * TRICK #3: the socket file persists on disk like a FIFO -- bind()
 * fails with EADDRINUSE if the path already exists, so always unlink()
 * the path before bind() (and after you're done).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>

#define SOCKET_PATH "/tmp/os_ipc_demo.sock"

static void run_server(void) {
    int listen_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (listen_fd < 0) { perror("socket"); _exit(1); }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    unlink(SOCKET_PATH);              /* TRICK #3 */
    if (bind(listen_fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) { perror("bind"); _exit(1); }
    if (listen(listen_fd, 1) != 0) { perror("listen"); _exit(1); }

    printf("Server: listening on %s\n", SOCKET_PATH);
    int client_fd = accept(listen_fd, NULL, NULL);
    if (client_fd < 0) { perror("accept"); _exit(1); }

    char buf[256];
    ssize_t n;
    while ((n = recv(client_fd, buf, sizeof(buf) - 1, 0)) > 0) {
        buf[n] = '\0';
        printf("Server received: %s\n", buf);
        char reply[300];
        int len = snprintf(reply, sizeof(reply), "ack: %s", buf);
        send(client_fd, reply, len, 0);
    }
    close(client_fd);
    close(listen_fd);
    unlink(SOCKET_PATH);
    _exit(0);
}

static void run_client(void) {
    usleep(100000);  /* give the server a moment to start listening */
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) { perror("socket"); exit(1); }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strncpy(addr.sun_path, SOCKET_PATH, sizeof(addr.sun_path) - 1);

    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) { perror("connect"); exit(1); }

    const char *messages[] = {"hello server", "unix sockets are fast", "goodbye"};
    char buf[256];
    for (int i = 0; i < 3; i++) {
        send(fd, messages[i], strlen(messages[i]), 0);
        ssize_t n = recv(fd, buf, sizeof(buf) - 1, 0);
        if (n > 0) { buf[n] = '\0'; printf("Client got reply: %s\n", buf); }
    }
    close(fd);
}

int main(void) {
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }

    if (pid == 0) {
        run_server();
    } else {
        run_client();
        waitpid(pid, NULL, 0);
    }
    return 0;
}
