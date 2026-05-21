/* =============================================================
 * 文件: 04_echo_client.c
 * 步骤: 第 7 步
 * 目标: 写一个最小 TCP 客户端，配合 03/05/06/10/11/12 任意一个 server 用
 * 新出场 API:
 *   - connect()    主动跟服务端三次握手
 *   - inet_pton()  字符串 IP → 网络字节序二进制（与 inet_ntop 对偶）
 * 实验:
 *   终端 1: ./10_epoll_echo_server_lt   （或任意其它 server）
 *   终端 2: ./04_echo_client
 *   →  应看到 "Hello, Server!" 被回显
 * ============================================================= */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>      // inet_pton

int main() {
    /* 客户端的 socket 不需要 bind（内核会自动分配一个临时端口）、
     * 不需要 listen（不是被动方），直接 socket() + connect() 即可。
     */
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); return 1; }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port   = htons(8080);

    /* inet_pton(af, src_str, dst_binary):
     *   "presentation to network"——把人写的字符串 IP 转成
     *   sockaddr_in.sin_addr 能直接用的二进制（已经是网络字节序）。
     *   返回值: 1 成功 / 0 字符串格式不合法 / -1 系统错
     *   常见错: 跟 inet_addr() 不一样，inet_pton 返回 0 不算成功。
     */
    if (inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr) <= 0) {
        perror("inet_pton"); return 1;
    }

    /* connect(fd, addr, addrlen):
     *   阻塞模式下：发起三次握手，握完才返回 0；失败返回 -1（如对端 RST）。
     *   非阻塞模式下：立即返回 -1 + errno=EINPROGRESS，要靠 epoll 等 EPOLLOUT
     *   再用 getsockopt(SO_ERROR) 拿真正的握手结果。
     */
    if (connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect"); return 1;
    }
    printf("[Client] Connected to 127.0.0.1:8080\n");

    const char *msg = "Hello, Server!\n";
    ssize_t n = send(sock, msg, strlen(msg), 0);
    printf("[Client] Sent %ld bytes\n", n);

    // 读一次回显就退出；演示用足够，正经客户端要循环读
    char buf[1024];
    n = recv(sock, buf, sizeof(buf) - 1, 0);
    if (n > 0) {
        buf[n] = '\0';      // recv 不会自动加 '\0'，要打印必须自己补
        printf("[Client] Recv %ld bytes: %s", n, buf);
    } else if (n == 0) {
        printf("[Client] Server closed\n");
    } else {
        perror("recv");
    }

    close(sock);
    return 0;
}
