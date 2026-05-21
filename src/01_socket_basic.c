/* =============================================================
 * 文件: 01_socket_basic.c
 * 步骤: 第 2 步
 * 目标: 用最小代码搞清楚 socket() 到底返回了什么、fd 是怎么分配的
 * 新出场 API:
 *   - socket()   创建一个通信端点，返回一个文件描述符 (fd)
 *   - close()    关闭 fd，释放内核里对应的 socket 结构
 * 实验:
 *   ./01_socket_basic   →  观察 fd 一般是 3,4,5（0/1/2 被 stdin/stdout/stderr 占了）
 * ============================================================= */

#include <stdio.h>
#include <unistd.h>       // close()
#include <sys/socket.h>   // socket() AF_INET SOCK_STREAM

int main() {
    /* socket(domain, type, protocol):
     *   domain   = AF_INET  → IPv4（AF_INET6 是 v6，AF_UNIX 是本机 UDS）
     *   type     = SOCK_STREAM → 面向连接、可靠、字节流（即 TCP）
     *              （SOCK_DGRAM 是 UDP）
     *   protocol = 0        → 按 domain+type 自动选默认协议（TCP）
     * 返回值: 成功返回 fd (>= 0)，失败返回 -1 并设置 errno
     *
     * fd 是"最小可用整数"分配规则：每次内核找编号最小、当前未占用的整数。
     * 进程启动时 0/1/2 已被占（stdin/stdout/stderr），所以第一个 socket
     * 通常拿到 3。
     */
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        perror("socket");   // perror 会把 errno 翻成可读文字打到 stderr
        return 1;
    }
    printf("Socket 创建成功,fd = %d\n", sock);

    // 同时创建多个,观察 fd 递增（依次拿到 4、5）
    int s2 = socket(AF_INET, SOCK_STREAM, 0);
    int s3 = socket(AF_INET, SOCK_STREAM, 0);
    printf("s2 = %d, s3 = %d\n", s2, s3);

    /* close(fd):
     *   告诉内核"我不再用这个 fd 了"，内核会释放对应资源。
     *   对 socket 来说，close 还会触发 TCP 的关闭流程（如发 FIN）。
     *   忘记 close 会泄漏 fd，最终撞到 ulimit -n 的上限。
     */
    close(sock);
    close(s2);
    close(s3);
    return 0;
}
