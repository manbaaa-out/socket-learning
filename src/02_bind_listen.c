/* =============================================================
 * 文件: 02_bind_listen.c
 * 步骤: 第 3-4 步
 * 目标: 让一个 socket 真正"挂"到一个端口上、进入 LISTEN 状态
 * 新出场 API / 概念:
 *   - setsockopt() + SO_REUSEADDR   解决"端口 TIME_WAIT 还没释放就重启"
 *   - struct sockaddr_in            IPv4 地址结构
 *   - htons / htonl / INADDR_ANY    主机字节序 → 网络字节序
 *   - bind()                        把地址绑到 socket 上
 *   - listen()                      转成"被动监听 socket"，准备 accept
 *   - sleep()                       仅用于让程序停在这里方便观察
 * 实验:
 *   终端 1: ./02_bind_listen
 *   终端 2: ss -tlnp | grep 8080   →   看到 LISTEN 状态
 * ============================================================= */

#include <stdio.h>
#include <string.h>        // memset
#include <unistd.h>        // sleep close
#include <sys/socket.h>    // setsockopt bind listen
#include <netinet/in.h>    // sockaddr_in htons htonl INADDR_ANY

int main() {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); return 1; }

    /* setsockopt(fd, level, optname, optval, optlen):
     *   level   = SOL_SOCKET     → 通用 socket 层选项
     *   optname = SO_REUSEADDR   → 允许绑定一个 TIME_WAIT 状态下的本地地址
     *   optval  = &opt (int=1)   → 1 表示开启
     *
     * 没设这个的话：服务器刚崩重启，bind 会报 "Address already in use"，
     * 因为旧连接还在 TIME_WAIT（默认 60s）。开发期间几乎必开。
     */
    int opt = 1;
    if (setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        return 1;
    }

    /* struct sockaddr_in (IPv4 地址三元组):
     *   sin_family       = AF_INET  地址族
     *   sin_port         = 端口号  ←  必须是"网络字节序"(大端)
     *   sin_addr.s_addr  = IP 地址 ←  也是网络字节序
     *
     * 字节序辅助函数:
     *   htons (Host TO Network Short) : 16-bit 端口
     *   htonl (Host TO Network Long ) : 32-bit IP
     *   反向: ntohs / ntohl
     * x86 是小端，网络协议规定大端，所以必须转。
     *
     * INADDR_ANY = 0.0.0.0，含义"绑到本机所有网卡的所有 IP"。
     * 写 127.0.0.1 就只能本机访问，写网卡 IP 就只接来自该网卡的请求。
     */
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));   // 一定要清零，否则结构里残留字段会让 bind 失败
    addr.sin_family = AF_INET;
    addr.sin_port   = htons(8080);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    /* bind(fd, addr, addrlen):
     *   把 fd 跟一个本地地址（IP+port）关联起来。
     *   addr 要强转成 struct sockaddr*（这是 BSD socket 历史遗留——所有地址族
     *   共用一个统一指针类型，具体类型靠 sin_family 区分）。
     */
    if (bind(sock, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        perror("bind"); return 1;
    }

    /* listen(fd, backlog):
     *   把 fd 从"主动连出 socket"转成"被动监听 socket"，从此可以被 accept。
     *   backlog = 已完成三次握手但还没被 accept 的连接队列长度上限。
     *   太小：高并发瞬时连接会被内核拒掉；生产里通常给 128~SOMAXCONN。
     */
    if (listen(sock, 10) < 0) {
        perror("listen"); return 1;
    }
    printf("Listening on :8080 (backlog=10)\n");
    printf("Inspect with: ss -tlnp | grep 8080\n");

    sleep(30);   // 仅为让进程留 30s 方便用 ss/netstat 观察，不是必须
    close(sock);
    return 0;
}
