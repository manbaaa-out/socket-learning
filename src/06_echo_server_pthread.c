/* =============================================================
 * 文件: 06_echo_server_pthread.c
 * 步骤: 第 9 步
 * 目标: 把 fork 模型换成线程模型——更轻、共享内存
 * 新出场 API / 概念:
 *   - pthread_create()    创建线程
 *   - pthread_self()      拿当前线程 id
 *   - pthread_detach()    "分离"线程，结束后自动回收（不用 join）
 *   - intptr_t            把 int 安全地塞进 void* 传给线程函数的技巧
 *   - strerror()          pthread 错误是把 errno-like 值放在返回值 rc 里
 *                        （不是放在 errno），所以 perror 不行
 * 编译: 需要链接 -lpthread（CMakeLists 已配 Threads::Threads）
 * 比 fork 强在哪:
 *   - 内存共享（fork 是 COW，但页表/数据复制还是有代价）
 *   - 切换更快
 *   - 但仍然"每连接一线程"，1 万连接就 1 万线程，挡不住 C10K
 *     → 真正的解法是 epoll（看 07 起）
 * ============================================================= */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>       // intptr_t
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>

/* 线程入口函数签名固定为: void* (*)(void*)
 * 想传"一个 int (fd)"进来怎么办? 直接 (void*)fd 在某些平台 int/指针位宽不一样
 * 会爆 warning。用 intptr_t 做中转，标准且安全：
 *   传出: (void *)(intptr_t)client_fd
 *   收回: int fd = (int)(intptr_t)arg;
 */
void *handle_client(void *arg) {
    int client_fd = (int)(intptr_t)arg;
    pthread_t tid = pthread_self();   // 拿当前线程 id，仅用于打印区分

    printf("[Thread %lu] handling fd=%d\n", tid, client_fd);
    char buf[1024];
    while (1) {
        ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
        if (n == 0) { printf("[Thread %lu] closed\n", tid); break; }
        if (n < 0) { if (errno == EINTR) continue; perror("recv"); break; }

        ssize_t total = 0;
        while (total < n) {
            ssize_t s = send(client_fd, buf + total, n - total, MSG_NOSIGNAL);
            if (s < 0) { if (errno == EINTR) continue; perror("send"); break; }
            total += s;
        }
    }
    close(client_fd);
    return NULL;
}

int main() {
    signal(SIGPIPE, SIG_IGN);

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
    printf("[Main %d] 监听 8080\n", getpid());

    while (1) {
        int client_fd = accept(listen_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            perror("accept"); continue;
        }

        /* pthread_create(out_tid, attr, fn, arg):
         *   - out_tid : 出参，写入新线程 id
         *   - attr    : 线程属性，NULL = 默认（栈大小 8M 等）
         *   - fn      : 线程入口
         *   - arg     : 传给入口函数的唯一参数
         *   返回值 rc :  0 成功；非 0 = 错误码（不是设置 errno！）
         *              所以要用 strerror(rc) 而不是 perror。
         */
        pthread_t tid;
        int rc = pthread_create(&tid, NULL, handle_client,
                                (void *)(intptr_t)client_fd);
        if (rc != 0) {
            fprintf(stderr, "pthread_create: %s\n", strerror(rc));
            close(client_fd);
            continue;
        }

        /* pthread_detach(tid):
         *   告诉系统"这个线程跑完后自动回收资源，我不会去 join"。
         *   不 detach 又不 join 的话，每个结束线程会泄漏一小块资源
         *   （类似僵尸进程）。短任务线程几乎都该 detach。
         */
        pthread_detach(tid);
    }
    return 0;
}
