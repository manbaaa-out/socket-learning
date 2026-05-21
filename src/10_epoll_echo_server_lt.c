/* =============================================================
 * 文件: 10_epoll_echo_server_lt.c
 * 步骤: 第 15 步
 * 目标: 第一个用 epoll 真正能服务多客户端的 echo server (LT 模式)
 *       单线程 + 事件驱动，是 muduo / Redis / Nginx 单 reactor 的最小骨架
 * 新出场 API / 模式:
 *   - EPOLL_CTL_DEL  把 fd 从 epoll 摘掉
 *   - "事件分发"主循环:
 *       epoll_wait → 遍历事件 → 判断 fd 是 listen_fd 还是 client_fd
 *                 → listen_fd: accept 新连接，加入 epoll
 *                 → client_fd: recv 数据回 echo，或处理关闭
 * LT 模式的简化:
 *   - 不要求 fd 必须非阻塞（recv 一次拿不完，下一轮 epoll_wait 还会报）
 *   - 代码简单、易写对
 * 缺点:
 *   - 高并发下事件触发开销略高（同样的数据来回报多次）
 *   → 下一步 11 换成 ET，更贴近高性能服务器
 * ============================================================= */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>

#define MAX_EVENTS 64
#define BUF_SIZE 1024

int main() {
    signal(SIGPIPE, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listen_fd, 10);
    printf("[LT-Server] Listening on :8080\n");

    int epfd = epoll_create1(EPOLL_CLOEXEC);
    struct epoll_event ev;
    ev.events = EPOLLIN;          // LT 模式：listen_fd 可读 = 有新连接
    ev.data.fd = listen_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);

    struct epoll_event events[MAX_EVENTS];
    while (1) {
        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait"); break;
        }

        // 遍历所有就绪事件，逐个分发
        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;

            if (fd == listen_fd) {
                /* listen_fd 可读 = 至少有一个连接完成了三次握手躺在 accept 队列。
                 * LT 模式一次 accept 一个就行——队列里还有的话下一轮 epoll_wait
                 * 还会再报（LT 状态驱动）。ET 模式下必须 while 循环 accept 到底
                 * （见 11）。
                 */
                int client_fd = accept(listen_fd, NULL, NULL);
                if (client_fd < 0) { perror("accept"); continue; }
                printf("[Server] new fd=%d\n", client_fd);

                // 新连接也加入 epoll 监控（只关心可读）
                struct epoll_event cev;
                cev.events = EPOLLIN;
                cev.data.fd = client_fd;
                epoll_ctl(epfd, EPOLL_CTL_ADD, client_fd, &cev);
            } else {
                // 普通客户端 fd 可读
                char buf[BUF_SIZE];
                ssize_t n_read = recv(fd, buf, sizeof(buf), 0);

                if (n_read == 0) {
                    // 对端正常关闭
                    printf("[Server] fd=%d closed\n", fd);
                    /* EPOLL_CTL_DEL: 把 fd 从 epoll 摘掉。
                     * close(fd) 时内核其实也会自动从 epoll 里清掉，
                     * 但显式 DEL 一下心里踏实（且与"复杂场景下 fd 复用"无冲突）。
                     */
                    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                } else if (n_read < 0) {
                    if (errno == EINTR) continue;
                    perror("recv");
                    epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                } else {
                    printf("[Server] fd=%d recv %ld bytes\n", fd, n_read);
                    // 短写循环回显，参考 03 的注释
                    ssize_t total = 0;
                    while (total < n_read) {
                        ssize_t s = send(fd, buf + total, n_read - total, MSG_NOSIGNAL);
                        if (s < 0) {
                            if (errno == EINTR) continue;
                            perror("send"); break;
                        }
                        total += s;
                    }
                }
            }
        }
    }

    close(listen_fd);
    close(epfd);
    return 0;
}
