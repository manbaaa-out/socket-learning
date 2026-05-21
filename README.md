# Socket & Epoll 学习项目

一条循序渐进的 Linux 网络编程动手实践路径：**从原生 socket API 出发，一步步走到工业级 epoll 事件循环（含写半包处理）**。

12 个独立可运行的 C 程序，按学习顺序编号；每一步都聚焦一个核心概念，配合实验观察现象。

---

## 📚 学习路线

| #  | 文件                                  | 主题                          | 核心概念 |
|----|---------------------------------------|-------------------------------|----------|
| 1  | `01_socket_basic.c`                   | `socket()` 入门               | fd 分配规则、`AF_INET` / `SOCK_STREAM` |
| 2  | `02_bind_listen.c`                    | `bind` + `listen`             | `sockaddr_in`、字节序、`SO_REUSEADDR`、backlog |
| 3  | `03_echo_server_blocking.c`           | 阻塞式 echo 服务器            | `recv=0` 语义、`SIGPIPE`、`send` 短写 |
| 4  | `04_echo_client.c`                    | TCP 客户端                    | `connect()`、`inet_pton` |
| 5  | `05_echo_server_fork.c`               | 多进程并发模型                | `fork`、僵尸进程、`SIGCHLD` |
| 6  | `06_echo_server_pthread.c`            | 多线程并发模型                | `pthread_create`、detach、线程安全 |
| 7  | `07_epoll_basic.c`                    | `epoll_create1`               | 匿名 inode、`CLOEXEC` |
| 8  | `08_epoll_register.c`                 | `epoll_ctl` 注册              | 红黑树、`epoll_event` |
| 9  | `09_epoll_wait_demo.c`                | `epoll_wait` + LT 观察        | 就绪队列、LT 触发行为 |
| 10 | `10_epoll_echo_server_lt.c`           | LT 模式 echo 服务器           | 单线程服务多客户端 |
| 11 | `11_epoll_echo_server_et.c`           | ET 模式 echo 服务器           | 边沿触发、`accept4`、非阻塞 I/O |
| 12 | `12_epoll_echo_server_et_v2.c`        | ET + 写半包处理               | 每连接发送缓冲区、动态切换 `EPOLLOUT` |

---

## 🛠️ 构建

依赖：Linux 系统、`gcc`、`cmake`（>= 3.10）。

```bash
mkdir build && cd build
cmake ..
make
```

构建完成后，每个源文件都会编出一个独立可执行文件（位于 `build/` 目录）。

---

## 🚀 运行

任意一个 echo 服务器都可以这样测试：

```bash
# 1. 启动服务器（比如 LT 版）
./10_epoll_echo_server_lt

# 2. 另开终端，用 nc 或自带客户端连上
nc 127.0.0.1 8080
# 或
./04_echo_client
```

服务器都监听 `:8080`，输入任意文本观察回显。

---

## 🔑 核心收获

- **TCP 是字节流，不是消息流** —— 应用层必须自己定义"帧边界"（粘包处理）
- **三种并发模型对比**：fork（重、隔离好）→ pthread（轻、共享状态）→ epoll（单线程、事件驱动）
- **LT vs ET 取舍**：LT 简单直观；ET 性能更好但**必须**配非阻塞 I/O，并一次性把数据读到 `EAGAIN`
- **写半包处理**：每个连接配输出缓冲区，发不完先存起来，**动态切换 `EPOLLOUT` 监听**，避免空转
- **新手常见坑**：`SIGPIPE` 崩溃、`recv=0` 没处理导致 `CLOSE_WAIT`、`TIME_WAIT` 堆积、`EAGAIN` / `EINTR` 没重试

---

## 📖 参考资料

- 《UNIX 网络编程 卷1》（W. Richard Stevens）
- 《UNIX 环境高级编程》（Stevens & Rago）—— 第 16、17 章
- 《Linux 多线程服务端编程：使用 muduo C++ 网络库》（陈硕）—— 第 6-8 章
- Linux man pages：`socket(2)`、`epoll(7)`、`accept4(2)`

---

## 📁 目录结构

```
socket-learning/
├── README.md             本文件
├── CMakeLists.txt        构建脚本（一条命令编出全部 demo）
├── docs/                 预留：学习笔记、踩坑记录
└── src/
    ├── 01_socket_basic.c
    ├── 02_bind_listen.c
    ├── 03_echo_server_blocking.c
    ├── 04_echo_client.c
    ├── 05_echo_server_fork.c
    ├── 06_echo_server_pthread.c
    ├── 07_epoll_basic.c
    ├── 08_epoll_register.c
    ├── 09_epoll_wait_demo.c
    ├── 10_epoll_echo_server_lt.c
    ├── 11_epoll_echo_server_et.c
    └── 12_epoll_echo_server_et_v2.c
```
