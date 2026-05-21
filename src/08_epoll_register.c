// 第12步:epoll_ctl 注册 fd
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

    struct epoll_event event;
    event.events = EPOLLIN;
    event.data.fd = listen_fd;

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
