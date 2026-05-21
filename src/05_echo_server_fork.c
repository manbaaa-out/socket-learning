// 第8步:多进程版 echo server(fork 模型)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>

void handle_client(int client_fd);

int main() {
    signal(SIGPIPE, SIG_IGN);
    signal(SIGCHLD, SIG_IGN);   // 自动回收子进程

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
    printf("[Parent %d] 监听 8080\n", getpid());

    while (1) {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept"); continue;
        }

        pid_t pid = fork();
        if (pid < 0) { perror("fork"); close(client_fd); continue; }

        if (pid == 0) {
            // 子进程
            close(listen_fd);
            handle_client(client_fd);
            close(client_fd);
            exit(0);
        } else {
            // 父进程
            close(client_fd);
            printf("[Parent] fork child=%d\n", pid);
        }
    }
    return 0;
}

void handle_client(int client_fd) {
    printf("[Child %d] handling fd=%d\n", getpid(), client_fd);
    char buf[1024];
    while (1) {
        ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
        if (n == 0) { printf("[Child %d] closed\n", getpid()); break; }
        if (n < 0) { if (errno == EINTR) continue; perror("recv"); break; }

        ssize_t total = 0;
        while (total < n) {
            ssize_t s = send(client_fd, buf + total, n - total, MSG_NOSIGNAL);
            if (s < 0) { if (errno == EINTR) continue; perror("send"); return; }
            total += s;
        }
    }
}
