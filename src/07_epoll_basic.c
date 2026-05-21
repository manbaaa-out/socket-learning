/* =============================================================
 * 文件: 07_epoll_basic.c
 * 步骤: 第 11 步
 * 目标: 摸清楚 epoll_create1 到底创建了什么"东西"
 * 新出场 API / 概念:
 *   - epoll_create1(flags)   创建一个"epoll 实例"，返回一个 fd
 *   - EPOLL_CLOEXEC          fork+exec 时自动关闭，防 fd 泄漏到子进程
 *   - "匿名 inode"            epoll 实例不是磁盘文件，在内核里挂在
 *                            一个匿名 inode 上，但对用户态来说就是普通 fd
 * 实验:
 *   终端 1: ./07_epoll_basic
 *   终端 2: ls -l /proc/$(pgrep 07_epoll_basic)/fd/
 *           → 看到一个 fd 指向 anon_inode:[eventpoll]
 * ============================================================= */

#include <stdio.h>
#include <unistd.h>
#include <sys/epoll.h>     // epoll_create1 EPOLL_CLOEXEC

int main() {
    /* epoll_create1(flags):
     *   创建一个 epoll 实例，返回一个 fd（用于后续 epoll_ctl / epoll_wait）。
     *   flags 一般就两个选择:
     *     0              : 无特殊行为
     *     EPOLL_CLOEXEC  : 子进程 exec 后自动 close 此 fd（生产推荐）
     *
     *   旧 API epoll_create(size) 的 size 参数早已被忽略（历史包袱），
     *   现在统一用 epoll_create1。
     *
     *   epoll 实例本身在内核里维护两个东西:
     *     - 一棵红黑树: 存"被监控的 fd 集合"
     *     - 一个就绪链表: 存"已就绪、等待 epoll_wait 取走的事件"
     */
    int epfd = epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) { perror("epoll_create1"); return 1; }

    printf("Epoll fd = %d\n", epfd);
    printf("Inspect with: ls -l /proc/$(pgrep 07_epoll_basic)/fd/\n");
    sleep(30);   // 留 30s 给你 ls /proc/<pid>/fd/ 看一眼

    close(epfd);
    return 0;
}
