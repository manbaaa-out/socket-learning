/* =============================================================
 * 文件: 09_epoll_wait_demo.c
 * 步骤: 第 13 步
 * 目标: 用 epoll_wait 取出就绪事件，亲眼看 LT 模式"疯狂触发"
 * 新出场 API / 概念:
 *   - epoll_wait(epfd, events, maxevents, timeout)
 *       从内核的"就绪链表"取走最多 maxevents 个事件
 *       timeout: -1 阻塞 / 0 立即返回 / >0 毫秒数
 *   - LT 模式 (Level Triggered, 默认)
 *       只要 fd 还"处于就绪状态"，每次 epoll_wait 都会再报一次
 *   - ET 模式 (Edge Triggered, EPOLLET)
 *       只在"从不就绪 → 就绪"那一刻报一次，之后哪怕一直就绪也不再报
 * 实验现象:
 *   这里故意 **不调 accept**，所以 listen_fd 的"可读"状态一直持续
 *   →  LT 下 epoll_wait 会一直返回（屏幕刷屏）
 *   把 EPOLLIN 改成 EPOLLIN|EPOLLET 试试 → 只打印一次
 * ============================================================= */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>

#define MAX_EVENTS 64    // 单次 epoll_wait 最多取多少事件，按经验 64~512

int main() {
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

    int epfd = epoll_create1(EPOLL_CLOEXEC);
    struct epoll_event ev;
    ev.events = EPOLLIN;   // LT 模式(默认),改成 EPOLLIN | EPOLLET 观察 ET
    ev.data.fd = listen_fd;
    epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev);

    printf("Demo: NO accept() call. Watch how LT keeps firing on the same event.\n");

    struct epoll_event events[MAX_EVENTS];   // 内核会把就绪事件写到这个数组
    while (1) {
        /* epoll_wait(epfd, events_out, maxevents, timeout_ms):
         *   返回值:
         *     > 0  : 就绪事件数 n，events_out[0..n-1] 已被填充
         *     = 0  : timeout 到点了，没事件
         *     < 0  : 出错（EINTR 要重试，其它错关 epoll）
         */
        int n = epoll_wait(epfd, events, MAX_EVENTS, -1);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("epoll_wait"); break;
        }
        printf("[epoll_wait] %d fd(s) ready\n", n);
        for (int i = 0; i < n; i++) {
            // events[i].data.fd 就是注册时塞进去的那个值（这里 = listen_fd）
            // events[i].events  是实际触发的事件位掩码（可能多个，如 EPOLLIN|EPOLLHUP）
            printf("  fd=%d, events=0x%x\n", events[i].data.fd, events[i].events);
        }
        // 注意：这里没有调 accept！所以 listen_fd 一直保持"可读"，
        //       LT 模式下下一轮 epoll_wait 会立刻又返回——刷屏！
    }

    close(listen_fd);
    close(epfd);
    return 0;
}
