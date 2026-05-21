/* =============================================================
 * 文件: 12_epoll_echo_server_et_v2.c
 * 步骤: 第 17 步（终篇）
 * 目标: 修掉 11 里的"写半包丢数据"bug，做出真正工业级的 ET echo server
 *
 * 写半包问题:
 *   send() 在非阻塞 + 内核 send buffer 满 时会返回 EAGAIN，意思是
 *   "现在写不进，等会再来"。11 版本遇到 EAGAIN 直接 break，没发完的字节就丢了。
 *
 * 正确解法 (本文件):
 *   1. 每个连接配一个**输出缓冲区** (write_buf)
 *   2. 想发数据时先尝试直接 send；发不完的塞进 write_buf，并打开 EPOLLOUT 监听
 *   3. 当 socket 可写 (EPOLLOUT 触发) 时，从 write_buf 续发
 *   4. write_buf 清空了，关掉 EPOLLOUT 监听（避免空转 = "epoll busy loop"）
 *
 * 新出场 API / 概念:
 *   - EPOLLOUT              "可写"事件（send buffer 有空位）
 *   - EPOLL_CTL_MOD         修改已注册 fd 的事件掩码（动态切 EPOLLOUT）
 *   - EPOLLERR / EPOLLHUP   错误 / 挂起，要立即关连接
 *   - memcpy / memmove      memmove 允许源和目标重叠（这里要从缓冲头部移走已发送字节）
 *   - calloc                和 malloc 一样但额外清零，省一次 memset
 *
 * 数据结构: Connection
 *   per-connection 状态：fd、输出缓冲、未发字节数、是否在监听 EPOLLOUT
 *
 * 极限/简化:
 *   - 用 g_conns[fd] 数组按 fd 索引连接，fd 不能 >= MAX_FDS（1024）
 *   - 输出缓冲固定 8KB，超过就丢弃（生产应该用 ringbuf / 动态扩容）
 *   - 单线程；多核请配合 SO_REUSEPORT 跑多份
 * ============================================================= */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>

#define MAX_EVENTS 64
#define BUF_SIZE 1024
#define WRITE_BUF_SIZE 8192   // 每连接输出缓冲；生产应动态扩
#define MAX_FDS 1024          // 简化: 用数组按 fd 索引

typedef struct {
    int fd;
    char write_buf[WRITE_BUF_SIZE];  // 待发送的字节
    size_t write_pending;            // write_buf 里还有多少字节没发
    int watching_out;                // 当前是否在监听 EPOLLOUT (用于去重 MOD)
} Connection;

Connection *g_conns[MAX_FDS] = {0};  // 全局: fd → Connection*
int g_epfd;

/* 工具: 把 fd 在 epoll 上的事件掩码改成 events */
void epoll_mod(int fd, uint32_t events) {
    struct epoll_event ev;
    ev.events = events;
    ev.data.fd = fd;
    /* EPOLL_CTL_MOD: 修改已注册 fd 的事件掩码。
     * 这是动态切 EPOLLOUT 的核心——用得着才监听，不用就摘掉，避免空转。
     */
    epoll_ctl(g_epfd, EPOLL_CTL_MOD, fd, &ev);
}

/* 切到"同时监听可读 + 可写"——有数据待发时调 */
void enable_write(Connection *c) {
    if (!c->watching_out) {
        epoll_mod(c->fd, EPOLLIN | EPOLLOUT | EPOLLET);
        c->watching_out = 1;
    }
}

/* 切回"只监听可读"——缓冲发空时调
 * 不切回的代价: socket 一直可写 → ET 触发一次后虽不再报，但 LT/混用场景下
 *               EPOLLOUT 会反复触发 = CPU 空转。习惯上"发完就关"是铁律。
 */
void disable_write(Connection *c) {
    if (c->watching_out) {
        epoll_mod(c->fd, EPOLLIN | EPOLLET);
        c->watching_out = 0;
    }
}

/* 给一个连接发数据（核心）:
 *   1) 如果缓冲是空的，先直接 send 一把（多数情况能一次发完）
 *   2) 没发完的字节追加到缓冲，并 enable_write
 *   3) 如果缓冲已经有积压，新数据全部追加（保证发送顺序）
 */
void send_data(Connection *c, const char *data, size_t len) {
    size_t sent_now = 0;

    // 缓冲为空才能直接 send，否则会乱序
    if (c->write_pending == 0) {
        while (sent_now < len) {
            ssize_t s = send(c->fd, data + sent_now, len - sent_now, MSG_NOSIGNAL);
            if (s < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;  // 写满了，剩下进缓冲
                if (errno == EINTR) continue;
                perror("send"); return;
            }
            sent_now += s;
        }
    }

    // 把没发完的（或全部追加的）字节塞进 write_buf
    size_t remaining = len - sent_now;
    if (remaining > 0) {
        if (c->write_pending + remaining > WRITE_BUF_SIZE) {
            // 简化：缓冲溢出直接丢弃。真正生产里要扩容或踢掉慢客户端
            fprintf(stderr, "[Server] fd=%d write_buf overflow!\n", c->fd);
            return;
        }
        memcpy(c->write_buf + c->write_pending, data + sent_now, remaining);
        c->write_pending += remaining;
        enable_write(c);  // 关键：告诉 epoll "等 socket 能写时叫我"
    }
}

/* socket 可写事件触发时调（EPOLLOUT）:
 *   从 write_buf 头部继续发，发完一部分就 memmove 把剩下的往前挪。
 */
void handle_writable(Connection *c) {
    size_t sent = 0;
    while (sent < c->write_pending) {
        ssize_t s = send(c->fd, c->write_buf + sent, c->write_pending - sent, MSG_NOSIGNAL);
        if (s < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (errno == EINTR) continue;
            perror("send"); return;
        }
        sent += s;
    }

    if (sent > 0) {
        /* memmove(dst, src, n) vs memcpy(dst, src, n):
         *   memcpy 不允许源/目标重叠（undefined behavior）
         *   memmove 允许重叠，内部会判方向
         * 这里 src=write_buf+sent、dst=write_buf，必然重叠 → 必须用 memmove。
         */
        memmove(c->write_buf, c->write_buf + sent, c->write_pending - sent);
        c->write_pending -= sent;
    }

    if (c->write_pending == 0) {
        disable_write(c);   // 发空了，关掉 EPOLLOUT 监听
    }
}

/* listen_fd 可读 → accept 一批新连接 */
void on_accept(int listen_fd) {
    while (1) {
        int client_fd = accept4(listen_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (client_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (errno == EINTR) continue;
            perror("accept4"); break;
        }
        if (client_fd >= MAX_FDS) {
            // 简化方案的硬上限。真实工程应该用 hashmap 而不是数组
            fprintf(stderr, "fd too large\n");
            close(client_fd);
            continue;
        }

        /* calloc(n, size):
         *   分配 n*size 字节并清零（= malloc + memset(0)）。
         *   清零省事，结构体里 write_pending=0 / watching_out=0 不用再赋值。
         */
        Connection *c = calloc(1, sizeof(Connection));
        c->fd = client_fd;
        g_conns[client_fd] = c;

        struct epoll_event ev;
        ev.events = EPOLLIN | EPOLLET;   // 初始只监听可读，需要写时再 enable
        ev.data.fd = client_fd;
        epoll_ctl(g_epfd, EPOLL_CTL_ADD, client_fd, &ev);
        printf("[Server] new fd=%d\n", client_fd);
    }
}

/* 关闭一个连接：从 epoll 摘掉、close fd、释放 Connection */
void close_conn(Connection *c) {
    printf("[Server] fd=%d closed\n", c->fd);
    epoll_ctl(g_epfd, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    g_conns[c->fd] = NULL;
    free(c);
}

/* 普通 fd 可读 → 循环读到 EAGAIN，echo 回去 */
void on_readable(Connection *c) {
    char buf[BUF_SIZE];
    while (1) {
        ssize_t n = recv(c->fd, buf, sizeof(buf), 0);
        if (n == 0) { close_conn(c); return; }
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) return;
            if (errno == EINTR) continue;
            perror("recv"); close_conn(c); return;
        }
        printf("[Server] fd=%d recv %ld bytes\n", c->fd, n);
        send_data(c, buf, n);    // 不再直接 send，而是走带缓冲的 send_data
    }
}

int main() {
    signal(SIGPIPE, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listen_fd, 128);

    g_epfd = epoll_create1(EPOLL_CLOEXEC);

    struct epoll_event ev;
    ev.events = EPOLLIN | EPOLLET;
    ev.data.fd = listen_fd;
    epoll_ctl(g_epfd, EPOLL_CTL_ADD, listen_fd, &ev);
    printf("[ET-v2 Server] Listening on :8080\n");

    struct epoll_event events[MAX_EVENTS];
    while (1) {
        int n = epoll_wait(g_epfd, events, MAX_EVENTS, -1);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait"); break;
        }

        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
            uint32_t mask = events[i].events;   // 一个事件可能同时有多个 bit

            if (fd == listen_fd) {
                on_accept(listen_fd);
                continue;
            }

            Connection *c = g_conns[fd];
            if (!c) continue;   // 防御：fd 已被清理

            /* EPOLLERR / EPOLLHUP:
             *   ERR = 出错（比如 socket 被重置）
             *   HUP = 对端挂断
             * 任一发生都没法继续，直接关连接。注意要先判这个，
             * 后面的 EPOLLIN/EPOLLOUT 都没意义。
             */
            if (mask & (EPOLLERR | EPOLLHUP)) {
                close_conn(c);
                continue;
            }
            if (mask & EPOLLIN) {
                on_readable(c);
                // on_readable 可能已经把连接关掉了；判一下再继续
                if (g_conns[fd] == NULL) continue;
            }
            if (mask & EPOLLOUT) {
                handle_writable(c);
            }
        }
    }

    close(listen_fd);
    close(g_epfd);
    return 0;
}
