// 第7步:TCP echo client
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

int main() {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); return 1; }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons(8080);

    if (inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr) <= 0) {
        perror("inet_pton"); return 1;
    }

    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect"); return 1;
    }
    printf("[Client] Connected to 127.0.0.1:8080\n");

    const char *msg = "Hello, Server!\n";
    ssize_t n = send(sock, msg, strlen(msg), 0);
    printf("[Client] Sent %ld bytes\n", n);

    char buf[1024];
    n = recv(sock, buf, sizeof(buf) - 1, 0);
    if (n > 0) {
        buf[n] = '\0';
        printf("[Client] Recv %ld bytes: %s", n, buf);
    } else if (n == 0) {
        printf("[Client] Server closed\n");
    } else {
        perror("recv");
    }

    close(sock);
    return 0;
}
