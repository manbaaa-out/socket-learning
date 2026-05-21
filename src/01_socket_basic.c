// 第2步:创建一个 socket
#include <stdio.h>
#include <unistd.h>
#include <sys/socket.h>

int main() {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket");
        return 1;
    }
    printf("Socket 创建成功,fd = %d\n", sock);

    // 同时创建多个,观察 fd 递增
    int s2 = socket(AF_INET, SOCK_STREAM, 0);
    int s3 = socket(AF_INET, SOCK_STREAM, 0);
    printf("s2 = %d, s3 = %d\n", s2, s3);

    close(sock);
    close(s2);
    close(s3);
    return 0;
}
