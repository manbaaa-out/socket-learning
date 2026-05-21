/* =============================================================
 * 文件: 03_echo_server_blocking.c
 * 步骤: 第 5-6 步
 * 目标: 第一个能跑起来的"完整 server"——单连接阻塞 echo
 *       一次只能服务一个客户端，下一个排队等
 * 新出场 API / 概念:
 *   - signal(SIGPIPE, SIG_IGN)  写已关闭连接时进程不被杀
 *   - accept()                  从已完成队列取出一个连接，返回新 fd
 *   - socklen_t (值-结果参数)   传入"buffer 大小"，函数写回"实际写了多少"
 *   - inet_ntop / ntohs         二进制 IP/端口 → 字符串
 *   - recv() 三态返回值          >0 收到字节 / =0 对端正常关闭 / <0 出错
 *   - send() + MSG_NOSIGNAL     等价于全局 ignore SIGPIPE（更细粒度）
 *   - EINTR                     系统调用被信号打断，重试即可
 *   - send 短写循环              一次可能没发完，要循环到 total == n
 * 实验:
 *   终端 1: ./03_echo_server_blocking
 *   终端 2: nc 127.0.0.1 8080  →  键入文字回车
 * ============================================================= */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>          // errno EINTR
#include <signal.h>         // signal SIGPIPE
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>      // inet_ntop INET_ADDRSTRLEN

int main() {
    /* SIGPIPE 的故事:
     *   往对端已 close 的 socket 写数据，内核给本进程发 SIGPIPE，
     *   默认动作 = "杀死进程"。服务器绝不能被一个客户端断连干掉，
     *   所以这里一上来就 ignore，让 send 改为返回 -1 并设 errno=EPIPE。
     */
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
    printf("[Server] 监听 8080\n");

    while (1) {
        /* accept(listen_fd, addr_out, addrlen_in_out):
         *   - listen_fd 必须是 listen 过的"监听 socket"
         *   - addr_out  输出参数: 对端的地址（可传 NULL 表示不关心）
         *   - addrlen_in_out  值-结果参数:
         *       传入时 = 你提供的 buffer 大小
         *       传出时 = 内核实际写入的字节数
         *     传错了内核可能只填一半！所以一定要每次重新赋值。
         *   返回值: 一个**新的** fd，专门用于跟这个客户端通信；
         *          原 listen_fd 继续接下一个连接。
         *
         * 注意"阻塞"二字：没新连接时 accept 会一直等，本线程啥都做不了。
         */
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);
        int client_fd = accept(listen_fd, (struct sockaddr*)&client_addr, &client_len);
        if (client_fd < 0) { perror("accept"); continue; }

        /* inet_ntop(af, src_binary, dst_str, str_size):
         *   把网络字节序的二进制 IP 转成人看得懂的字符串。
         *   INET_ADDRSTRLEN = 16（"255.255.255.255\0" 最长）。
         *   反向函数: inet_pton（见 04_echo_client.c）。
         * ntohs 把 sin_port 转回主机字节序方便打印。
         */
        char ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));
        printf("[Server] 新连接 %s:%d, fd=%d\n", ip, ntohs(client_addr.sin_port), client_fd);

        char buf[1024];
        while (1) {
            /* recv(fd, buf, len, flags) 三态返回值:
             *   > 0  ：成功，返回实际读到的字节数（可能小于 len，这就是"半包"）
             *   = 0  ：对端正常关闭（收到 FIN），后面再读永远是 0；要 close fd
             *   < 0  ：出错，看 errno
             *          EINTR  被信号打断，再来一次
             *          EAGAIN 非阻塞模式下"暂时没数据"（这里是阻塞，不会出现）
             *          其他   真出错了，关连接
             */
            ssize_t n = recv(client_fd, buf, sizeof(buf), 0);
            if (n == 0) { printf("[Server] 客户端关闭\n"); break; }
            if (n < 0) {
                if (errno == EINTR) continue;   // 被信号打断不算错
                perror("recv"); break;
            }
            printf("[Server] 收到 %ld 字节\n", n);

            /* send 短写循环（"半写"问题）:
             *   send 一次不一定把 n 字节全发完——内核发送缓冲区满了就只接一部分。
             *   必须循环，直到 total == n 才算真正发完。
             *
             * MSG_NOSIGNAL: 仅对本次 send 抑制 SIGPIPE（即便没有全局 ignore）。
             *   等价于一次性的"不要因为这个 send 杀我进程"。
             */
            ssize_t total = 0;
            while (total < n) {
                ssize_t s = send(client_fd, buf + total, n - total, MSG_NOSIGNAL);
                if (s < 0) {
                    if (errno == EINTR) continue;
                    perror("send"); break;
                }
                total += s;
            }
        }
        close(client_fd);
        printf("[Server] 等下一个连接...\n");
    }
    return 0;
}
