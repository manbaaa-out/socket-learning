// 第5-6步:阻塞单连接 echo server
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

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
    printf("[Server] 监听 8080\n");

    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(listen_fd, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) { perror("accept"); continue; }

        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));
        printf("[Server] 新连接 %s:%d, fd=%d\n", ip, ntohs(client_addr.sin_port), client_fd);

        char buf[1024];
        while (1) {
            ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
            if (n == 0) { printf("[Server] 客户端关闭\n"); break; }
            if (n < 0) {
                if (errno == EINTR) continue;
                perror("recv"); break;
            }
            printf("[Server] 收到 %ld 字节\n", n);

            ssize_t total = 0;
            while (total < n) {
                ssize_t s = send(client_fd, buf + total, n - total, MSG_NOSIGNAL);
                if (s < 0) {
                    if (errno == EINTR) continue;
                    perror("send"); break;
                }
                total += s;
            }
        }
        close(client_fd);
        printf("[Server] 等下一个连接...\n");
    }
    return 0;
}
