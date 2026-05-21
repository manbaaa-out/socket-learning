// 第11步:创建 epoll 实例
#include <stdio.h>
#include <unistd.h>
#include <sys/epoll.h>

int main() {
    int epfd = epoll_create1(EPOLL_CLOEXEC);
    if (epfd < 0) { perror("epoll_create1"); return 1; }

    printf("Epoll fd = %d\n", epfd);
    printf("Inspect with: ls -l /proc/$(pgrep 07_epoll_basic)/fd/\n");
    sleep(30);

    close(epfd);
    return 0;
}
