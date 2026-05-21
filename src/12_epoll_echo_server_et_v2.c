// 第17步:ET 模式 + 处理写半包(per-connection output buffer)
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
#define WRITE_BUF_SIZE 8192
#define MAX_FDS 1024

typedef struct {
    int fd;
    char write_buf[WRITE_BUF_SIZE];
    size_t write_pending;
    int watching_out;
} Connection;

Connection *g_conns[MAX_FDS] = {0};
int g_epfd;

void epoll_mod(int fd, uint32_t events) {
    struct epoll_event ev;
    ev.events = events;
    ev.data.fd = fd;
    epoll_ctl(g_epfd, EPOLL_CTL_MOD, fd, &ev);
}

void enable_write(Connection *c) {
    if (!c->watching_out) {
        epoll_mod(c->fd, EPOLLIN | EPOLLOUT | EPOLLET);
        c->watching_out = 1;
    }
}

void disable_write(Connection *c) {
    if (c->watching_out) {
        epoll_mod(c->fd, EPOLLIN | EPOLLET);
        c->watching_out = 0;
    }
}

void send_data(Connection *c, const char *data, size_t len) {
    size_t sent_now = 0;

    if (c->write_pending == 0) {
        while (sent_now < len) {
            ssize_t s = send(c->fd, data + sent_now, len - sent_now, MSG_NOSIGNAL);
            if (s < 0) {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                if (errno == EINTR) continue;
                perror("send"); return;
            }
            sent_now += s;
        }
    }

    size_t remaining = len - sent_now;
    if (remaining > 0) {
        if (c->write_pending + remaining > WRITE_BUF_SIZE) {
            fprintf(stderr, "[Server] fd=%d write_buf overflow!\n", c->fd);
            return;
        }
        memcpy(c->write_buf + c->write_pending, data + sent_now, remaining);
        c->write_pending += remaining;
        enable_write(c);
    }
}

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
        memmove(c->write_buf, c->write_buf + sent, c->write_pending - sent);
        c->write_pending -= sent;
    }

    if (c->write_pending == 0) {
        disable_write(c);
    }
}

void on_accept(int listen_fd) {
    while (1) {
        int client_fd = accept4(listen_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (client_fd < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK) break;
            if (errno == EINTR) continue;
            perror("accept4"); break;
        }
        if (client_fd >= MAX_FDS) {
            fprintf(stderr, "fd too large\n");
            close(client_fd);
            continue;
        }

        Connection *c = calloc(1, sizeof(Connection));
        c->fd = client_fd;
        g_conns[client_fd] = c;

        struct epoll_event ev;
        ev.events = EPOLLIN | EPOLLET;
        ev.data.fd = client_fd;
        epoll_ctl(g_epfd, EPOLL_CTL_ADD, client_fd, &ev);
        printf("[Server] new fd=%d\n", client_fd);
    }
}

void close_conn(Connection *c) {
    printf("[Server] fd=%d closed\n", c->fd);
    epoll_ctl(g_epfd, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    g_conns[c->fd] = NULL;
    free(c);
}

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
        send_data(c, buf, n);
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
            uint32_t mask = events[i].events;

            if (fd == listen_fd) {
                on_accept(listen_fd);
                continue;
            }

            Connection *c = g_conns[fd];
            if (!c) continue;

            if (mask & (EPOLLERR | EPOLLHUP)) {
                close_conn(c);
                continue;
            }
            if (mask & EPOLLIN) {
                on_readable(c);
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
