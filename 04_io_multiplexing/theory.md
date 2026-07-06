# Linux I/O 多路复用与高并发

在前三章中，我们主要学习了基于**多线程/多进程**的并发模式。然而，在网络编程中，如果为每一个连接都创建一个线程，当面对成千上万个连接时（即 **C10K 问题**），内存开销和线程上下文切换开销将彻底崩溃。

为了解决这个问题，我们需要引入 **I/O 多路复用 (I/O Multiplexing)** 技术。

---

## 1. 经典的 5 种 I/O 模型

在 Unix/Linux 系统下，I/O 操作通常分为两个阶段：
1.  **等待数据准备好**（例如等待网络数据包到达并写入内核缓冲区）。
2.  **拷贝数据**（将数据从内核缓冲区拷贝到用户进程缓冲区）。

根据这两个阶段的不同处理方式，可分为 5 种模型：
*   **阻塞式 I/O (Blocking I/O)**：进程发起 I/O 请求后一直被挂起，直到两个阶段全部完成才返回。
*   **非阻塞式 I/O (Non-blocking I/O)**：进程发起请求后，如果数据未就绪立即返回 `EAGAIN` 错误。进程需要以**轮询 (Polling)** 方式不断发起请求，直到数据就绪。这会极其浪费 CPU。
*   **I/O 多路复用 (I/O Multiplexing)**：进程将多个文件描述符 (FD) 注册到系统调用（如 `select`/`poll`/`epoll`）中，阻塞在该调用上。一旦某个 FD 就绪，调用返回，进程再进行具体的读写。
*   **信号驱动式 I/O (Signal-driven I/O)**：利用信号（`SIGIO`），当数据就绪时由内核通知进程。
*   **异步 I/O (Asynchronous I/O)**：进程发起 I/O 后立即返回做别的事。整个 I/O（包括两个阶段）完全由内核完成，内核完成后通知进程。Linux 下的 `io_uring` 就是真正的异步 I/O。

---

## 2. select vs poll vs epoll

为了高效管理海量网络连接，Linux 的 I/O 多路复用机制经历了一系列演进：

| 维度 | `select` | `poll` | `epoll` |
| :--- | :--- | :--- | :--- |
| **底层数据结构** | 数组 / 位图 (`fd_set`) | 链表 / 结构体数组 (`pollfd`) | **红黑树 (RB-Tree)** + **双向链表 (Ready List)** |
| **最大连接数限制** | 默认有硬限制（32位系统下为 1024） | 无硬限制（仅受内存及系统最大 FD 限制） | 无硬限制 |
| **就绪 FD 返回方式** | 拷贝整个 FD 集合，用户态需**遍历**全部 FD。 | 同左，依然需要**遍历**全部 FD。 | 只返回**发生事件的 FD 数组**，用户态无需遍历未就绪 FD。 |
| **内核拷贝开销** | 每次调用都要将 FD 集合从用户态拷贝到内核态。 | 同左，每次调用都需拷贝。 | 仅在 `epoll_ctl` 注册/修改时拷贝一次，`epoll_wait` 无需拷贝 FD。 |
| **时间复杂度** | $O(N)$ (线性扫描) | $O(N)$ (线性扫描) | **$O(1)$** (事件触发驱动) |

---

## 3. epoll 的工作原理与内部数据结构

`epoll` 是 Linux 下高并发网络服务器（如 Nginx、Redis、Node.js）的核心。它在内核中维护了两个重要的数据结构：
1.  **红黑树 (Red-Black Tree)**：用于保存所有通过 `epoll_ctl` 监听的文件描述符（如 Socket）。利用红黑树的高效性，可以快速增删改查要监听的 FD。
2.  **就绪链表 (Ready List)**：用于保存所有已经就绪的事件对应的 FD。当某个 FD 发生状态改变时（比如网卡收到数据并触发中断），内核的回调函数会把该 FD 插入到就绪链表中。`epoll_wait` 只需要检查这个就绪链表是否为空即可，因此是 $O(1)$ 复杂度。

```
+----------------------------------------+
|             Linux 内核                 |
|                                        |
|   +--------------------+               |
|   |   红黑树 (RB-Tree)  |               |  <- 存放所有被监控的 FD (快速增删改查)
|   |  [FD 3] [FD 4] ... |               |
|   +---------+----------+               |
|             | (事件触发时回调)         |
|             v                        |
|   +--------------------+               |
|   |  就绪双向链表       |               |  <- 仅存放发生 I/O 事件的 FD
|   |  [FD 3] [FD 5]     |               |
|   +---------+----------+               |
+-------------|--------------------------+
              | (仅拷贝就绪的事件返回)
              v
       用户态 epoll_wait()
```

---

## 4. epoll 的触发模式：LT vs ET

`epoll` 支持两种事件触发模式，它们决定了 `epoll_wait` 何时返回事件：

### 4.1 水平触发 (Level Triggered, LT) —— 默认模式
*   **行为**：只要内核缓冲区中**有数据可读**，每次调用 `epoll_wait` 都会返回该 FD 的就绪事件。
*   **优点**：编程简单，不易漏掉事件。如果这次没读完，下次 `epoll_wait` 会继续通知你。
*   **缺点**：如果数据一直没处理完，内核会频繁通知，造成性能损耗。

### 4.2 边缘触发 (Edge Triggered, ET) —— 高性能模式
*   **行为**：只有当 FD 的状态**从“未就绪”变为“就绪”**（例如有新数据到达）时，`epoll_wait` 才会返回一次。如果用户没有一次性读完缓冲区的所有数据，内核**不会**再次通知，直到下一次有新数据到达。
*   **优点**：减少了 `epoll_wait` 的重复触发，性能最高。
*   **核心要求**：
    1.  FD 必须被设置为**非阻塞 (Non-blocking)**。
    2.  读写时必须在一个循环中读写，直到返回 `EAGAIN` 或 `EWOULDBLOCK`（表明缓冲区已读空/写满）。如果使用阻塞 FD，在读空数据时线程会被挂起，导致无法处理其他事件。

---

## 5. 示例代码执行流程图

为了让你彻底看清高并发 `epoll` 服务器在事件驱动下的工作细节，以下是 `epoll_demo.c` 服务端事件循环的完整执行流程图：

```mermaid
graph TD
    Start([开始: 启动服务器]) --> Init["创建 Socket 并监听端口 (8888)"]
    Init --> EpollInit["创建 epoll 实例: epoll_create1(0)"]
    EpollInit --> AddListen["将 listen_fd 加入 epoll 监控 (默认 LT 模式)"]
    
    AddListen --> Wait["【事件循环】<br>调用 epoll_wait() 阻塞等待事件发生"]
    
    Wait --> Loop["处理所有就绪的文件描述符 (0 ~ nfds-1)"]
    
    Loop --> CheckFD{"当前 fd == listen_fd ?"}
    
    CheckFD -- "是 (有新客户端请求连接)" --> Accept["调用 accept() 建立连接"]
    Accept --> NonBlock["使用 fcntl 将 client_fd 设置为非阻塞"]
    NonBlock --> AddClient["将 client_fd 加入 epoll 监控<br>(监控 EPOLLIN | EPOLLET 边缘触发)"]
    AddClient --> Next["处理下一个 fd"]
    
    CheckFD -- "否 (客户端发送了数据)" --> ET_Read["【ET 循环读取】"]
    
    ET_Read --> Read["调用 read() 读取数据"]
    Read --> CheckRead{"read 返回值?"}
    
    CheckRead -- "> 0 (成功读到数据)" --> Echo["将读到的数据原样写回客户端 (write)"]
    Echo --> ET_Read
    
    CheckRead -- "== 0 (客户端关闭连接)" --> Disconnect["清理：从 epoll 中删除当前 fd<br>调用 close() 关闭客户端套接字"]
    Disconnect --> Next
    
    CheckRead -- "-1 (但 errno == EAGAIN)" --> ReadDone["数据已全部读完，缓冲区变空"]
    ReadDone --> Next
    
    CheckRead -- "-1 (其他错误)" --> Disconnect
    
    Next --> AllDone{"是否处理完本次所有就绪 fd ?"}
    AllDone -- "否" --> Loop
    AllDone -- "是" --> Wait
    
    style ET_Read fill:#fff3cd,stroke:#ffc107
    style ReadDone fill:#d4edda,stroke:#28a745
    style Disconnect fill:#f8d7da,stroke:#dc3545
    
    Note["注意：边缘触发 (ET) 必须循环读取，<br>直到返回 EAGAIN 表示缓冲区为空，<br>否则剩余数据将永远无法触发下一次通知。"]
    ET_Read -.-> Note
    style Note fill:#fff3cd,stroke:#ffc107
```

