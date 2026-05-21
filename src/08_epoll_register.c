/* =============================================================
 * 文件: 08_epoll_register.c
 * 步骤: 第 12 步
 * 目标: 学会用 epoll_ctl 把一个 fd 注册进 epoll 实例
 * 新出场 API / 概念:
 *   - epoll_ctl(epfd, op, fd, event)  增/改/删监控
 *     op 三个值:
 *       EPOLL_CTL_ADD  新增监控
 *       EPOLL_CTL_MOD  修改已有监控的事件（见 12）
 *       EPOLL_CTL_DEL  取消监控
 *   - struct epoll_event 两个字段:
 *       events  位掩码，关心什么事件（EPOLLIN/EPOLLOUT/EPOLLET 等）
 *       data    union，最常用 data.fd = 你要监控的 fd（事件回来时识别）
 *   - EPOLLIN  "可读"事件（accept 队列有连接 / recv 有数据 / 对端关闭）
 * 注意:
 *   本程序故意不调 epoll_wait，所以即使有客户端连上也不会有任何反应。
 *   下一步（09）才把 epoll_wait 加进来。
 * ============================================================= */

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>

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
    printf("listen_fd = %d\n", listen_fd);

    int epfd = epoll_create1(EPOLL_CLOEXEC);
    printf("epfd = %d\n", epfd);

    /* struct epoll_event 设计要点:
     *   - events: 用位或组合，比如 EPOLLIN | EPOLLET
     *   - data:   typedef union { void *ptr; int fd; uint32_t u32; uint64_t u64; }
     *     最常用 data.fd——事件触发时通过 epoll_wait 拿回来的就是这个 fd。
     *     高级用法可以塞 data.ptr 指向自定义的 Connection 结构体。
     */
    struct epoll_event event;
    event.events = EPOLLIN;       // 关心"可读"
    event.data.fd = listen_fd;    // 事件回来时用 events[i].data.fd 区分

    /* epoll_ctl(epfd, op, fd, event):
     *   把 fd 注册/修改/删除到 epfd 上。
     *   EPOLL_CTL_ADD 时 event 不能为 NULL。
     *   EPOLL_CTL_DEL 时 event 可以为 NULL（不关心）。
     *   返回 0 成功，-1 失败。
     */
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &event) < 0) {
        perror("epoll_ctl"); return 1;
    }
    printf("Registered listen_fd to epoll. Note: this program does NOT call epoll_wait,\n");
    printf("so connections will arrive but the program won't react.\n");
    sleep(30);

    close(listen_fd);
    close(epfd);
    return 0;
}
