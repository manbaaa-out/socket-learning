/* =============================================================
 * 文件: 05_echo_server_fork.c
 * 步骤: 第 8 步
 * 目标: 解决"单连接阻塞"的问题——一个连接来了 fork 一个子进程伺候
 * 新出场 API / 概念:
 *   - fork()                       一变二，父子并行
 *   - signal(SIGCHLD, SIG_IGN)     让内核自动回收僵尸子进程
 *   - getpid()                     拿当前进程 pid
 *   - 父子各 close 对方的 fd       fd 是引用计数；不互 close 会泄漏
 * 模型代价:
 *   每连接一进程：内存重、上下文切换贵。1000 并发就吃不消。
 *   下一版换 pthread（06）。
 * 实验:
 *   终端 1: ./05_echo_server_fork
 *   多个终端: 各自 nc 127.0.0.1 8080  →  能同时回显
 *   ps -ef | grep echo_server_fork    →  看到多个子进程
 * ============================================================= */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/wait.h>     // wait/waitpid（这里用 SIG_IGN 替代）
#include <netinet/in.h>

void handle_client(int client_fd);

int main() {
    signal(SIGPIPE, SIG_IGN);

    /* SIGCHLD 的故事:
     *   子进程 exit 后会变成"僵尸"，要父进程 wait() 一下才彻底消失。
     *   默认信号处理 = 通知父进程 SIGCHLD。如果父进程没处理，僵尸会堆积。
     *   把 SIGCHLD 设为 SIG_IGN（Linux 特殊语义）= 让内核自动回收，省事。
     *   传统方式: 在 SIGCHLD handler 里循环 waitpid(-1, NULL, WNOHANG)
     */
    signal(SIGCHLD, SIG_IGN);

    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr));
    listen(listen_fd, 10);
    printf("[Parent %d] 监听 8080\n", getpid());

    while (1) {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept"); continue;
        }

        /* fork() 的三态返回值:
         *   < 0  : 出错（资源不够，比如进程数到 ulimit）
         *   = 0  : 在**子进程**里返回 0
         *   > 0  : 在**父进程**里返回，值 = 子进程的 pid
         * fork 之后父子共享 fd 表（每个 fd 内部引用计数 +1）。
         * 谁先 close 谁就把引用计数减 1，到 0 才真正关闭 TCP 连接。
         */
        pid_t pid = fork();
        if (pid < 0) { perror("fork"); close(client_fd); continue; }

        if (pid == 0) {
            /* 子进程:
             *   - 不再需要 listen_fd（不负责 accept），close 掉
             *   - 专心处理 client_fd
             *   - 处理完 close + exit；千万别再回 while(1) 否则又去 accept 了
             */
            close(listen_fd);
            handle_client(client_fd);
            close(client_fd);
            exit(0);
        } else {
            /* 父进程:
             *   - 不再处理 client_fd（已交给子进程），close 掉自己手上这份
             *     注意: 这里 close 不会断 TCP 连接！因为子进程那份还活着。
             *   - 回去继续 accept 下一个连接。
             */
            close(client_fd);
            printf("[Parent] fork child=%d\n", pid);
        }
    }
    return 0;
}

void handle_client(int client_fd) {
    printf("[Child %d] handling fd=%d\n", getpid(), client_fd);
    char buf[1024];
    while (1) {
        ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
        if (n == 0) { printf("[Child %d] closed\n", getpid()); break; }
        if (n < 0) { if (errno == EINTR) continue; perror("recv"); break; }

        ssize_t total = 0;
        while (total < n) {
            ssize_t s = send(client_fd, buf + total, n - total, MSG_NOSIGNAL);
            if (s < 0) { if (errno == EINTR) continue; perror("send"); return; }
            total += s;
        }
    }
}
