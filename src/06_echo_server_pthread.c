// 第9步:多线程版 echo server(pthread 模型)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>

void *handle_client(void *arg) {
    int client_fd = (int)(intptr_t)arg;
    pthread_t tid = pthread_self();

    printf("[Thread %lu] handling fd=%d\n", tid, client_fd);
    char buf[1024];
    while (1) {
        ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
        if (n == 0) { printf("[Thread %lu] closed\n", tid); break; }
        if (n < 0) { if (errno == EINTR) continue; perror("recv"); break; }

        ssize_t total = 0;
        while (total < n) {
            ssize_t s = send(client_fd, buf + total, n - total, MSG_NOSIGNAL);
            if (s < 0) { if (errno == EINTR) continue; perror("send"); break; }
            total += s;
        }
    }
    close(client_fd);
    return NULL;
}

int main() {
    signal(SIGPIPE, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listen_fd, 10);
    printf("[Main %d] 监听 8080\n", getpid());

    while (1) {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept"); continue;
        }

        pthread_t tid;
        int rc = pthread_create(&tid, NULL, handle_client,
                                (void *)(intptr_t)client_fd);
        if (rc != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(rc));
            close(client_fd);
            continue;
        }
        pthread_detach(tid);
    }
    return 0;
}
