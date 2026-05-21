/* =============================================================
 * 文件: 11_epoll_echo_server_et.c
 * 步骤: 第 16 步
 * 目标: 把 LT 改成 ET，体会"边沿触发"对编码的强约束
 * 新出场 API / 概念:
 *   - EPOLLET                  改成边沿触发
 *   - 为什么 ET 必须配非阻塞:
 *       ET 只通知一次"有数据"。如果用阻塞 recv，读一次后下一次没数据
 *       会卡死整个线程，根本回不到 epoll_wait → 全挂。
 *       所以 ET 下 recv 必须循环读，直到拿到 EAGAIN 才停。
 *   - accept4(listen_fd, addr, addrlen, flags)
 *       和 accept 一样，但能在第 4 个参数直接传 SOCK_NONBLOCK | SOCK_CLOEXEC
 *       一次系统调用完成 "accept + fcntl(O_NONBLOCK)"，省一个 syscall
 *   - socket(... | SOCK_NONBLOCK | SOCK_CLOEXEC, ...)
 *       同理: 创建时直接非阻塞 + close-on-exec，不用再 fcntl
 *   - EAGAIN / EWOULDBLOCK
 *       非阻塞 I/O 下"暂时没数据"的标志，是**正常**退出码，不是错
 *       Linux 上两者数值相同，保险起见两个都判
 * 本版未解决的问题:
 *   - send 失败 EAGAIN 时直接 break，丢数据！这就是"写半包"问题
 *   - 下一步 12 用 per-connection 输出缓冲 + 动态 EPOLLOUT 修掉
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

    /* 创建 socket 时直接带上 SOCK_NONBLOCK | SOCK_CLOEXEC:
     *   - SOCK_NONBLOCK: 设置 O_NONBLOCK（不阻塞）
     *   - SOCK_CLOEXEC : 设置 close-on-exec（exec 时自动关）
     *   这两个标志能让我们少调一次 fcntl，节省一个 syscall。
     */
    int listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listen_fd, 128);   // ET 服务器一般 backlog 给大点，避免突发被拒
    printf("[ET-Server] Listening on :8080\n");

    int epfd = epoll_create1(EPOLL_CLOEXEC);
    struct epoll_event ev;
    ev.events = EPOLLIN | EPOLLET;   // 关键：ET 模式
    ev.data.fd = listen_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);

    struct epoll_event events[MAX_EVENTS];
    while (1) {
        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait"); break;
        }

        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;

            if (fd == listen_fd) {
                /* ET 下 listen_fd 只通知一次"队列从空→非空"。
                 * 如果队列里其实有 5 个连接堆着，你只 accept 1 个就停的话，
                 * 剩下的 4 个永远不会再被通知！
                 * 所以必须 while 循环 accept，直到 EAGAIN。
                 */
                while (1) {
                    /* accept4 比 accept 多一个 flags 参数:
                     *   SOCK_NONBLOCK  新 client_fd 直接非阻塞
                     *   SOCK_CLOEXEC   新 client_fd 直接 close-on-exec
                     * 用 accept4 一步到位，比 accept + fcntl 节省一个 syscall。
                     */
                    int client_fd = accept4(listen_fd, NULL, NULL,
                                            SOCK_NONBLOCK | SOCK_CLOEXEC);
                    if (client_fd < 0) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) break;   // 队列空了，正常
                        if (errno == EINTR) continue;
                        perror("accept4"); break;
                    }

                    // 新连接也用 ET 模式监听可读
                    struct epoll_event cev;
                    cev.events = EPOLLIN | EPOLLET;
                    cev.data.fd = client_fd;
                    epoll_ctl(epfd, EPOLL_CTL_ADD, client_fd, &cev);
                    printf("[Server] new fd=%d\n", client_fd);
                }
            } else {
                /* ET 下普通 fd 读也要 while 循环，直到 EAGAIN。
                 * 否则内核可能还剩几 KB 在 recv buffer 里，你读了一次没读完就走，
                 * 下次 epoll_wait 不会再报这个 fd，数据就卡住了。
                 */
                while (1) {
                    char buf[BUF_SIZE];
                    ssize_t n_read = recv(fd, buf, sizeof(buf), 0);

                    if (n_read == 0) {
                        printf("[Server] fd=%d closed\n", fd);
                        epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                        close(fd);
                        break;
                    }
                    if (n_read < 0) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) break;   // 读干净了
                        if (errno == EINTR) continue;
                        perror("recv");
                        epoll_ctl(epfd, EPOLL_CTL_DEL, fd, NULL);
                        close(fd);
                        break;
                    }

                    printf("[Server] fd=%d recv %ld bytes\n", fd, n_read);
                    ssize_t total = 0;
                    while (total < n_read) {
                        ssize_t s = send(fd, buf + total, n_read - total, MSG_NOSIGNAL);
                        if (s < 0) {
                            // 【已知缺陷】这里遇到 EAGAIN 就 break，剩下没发完的字节丢了！
                            // 真正的解法在 12_epoll_echo_server_et_v2.c
                            if (errno == EAGAIN) break;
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
