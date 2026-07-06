# Linux 并发与并行系统学习指南

欢迎来到 Linux 并发与并行学习项目！本项目旨在通过理论与实践相结合的方式，帮助你深入理解 Linux 操作系统底层的多任务处理机制。

---

## 核心概念对比

在开始之前，我们需要清晰地区分两个极其容易混淆的概念：**并发 (Concurrency)** 和 **并行 (Parallelism)**。

| 概念 | 英文 | 定义 | 核心特点 | 比喻 |
| :--- | :--- | :--- | :--- | :--- |
| **并发** | Concurrency | 多个任务在**同一时间段**内交替执行。 | 关注任务的**结构设计**和调度，通常在单核或多核上通过分时复用（时间片）实现。 | 一个人同时照顾两个婴儿，给一个喂奶，另一个哭时再去安抚，交替进行。 |
| **并行** | Parallelism | 多个任务在**同一时刻**同时执行。 | 关注物理上的**同时运行**，必须依赖多核/多处理器硬件支持。 | 两个保姆同时照顾两个婴儿，每人负责一个，同时进行。 |

> [!NOTE]
> 在 Linux 操作系统中，**并发是并行的基础**。你可以编写并发程序（例如有 100 个线程），但它们能否并行运行取决于当前系统有多少个可用的 CPU 物理核心。

---

## 学习路线图与目录结构

本项目划分为四个核心模块，每个模块均包含详细的 `theory.md` 理论文档与可运行的 C 语言示例代码。

```mermaid
graph TD
    A[Linux 并发与并行学习] --> B[01_process_vs_thread: 进程与线程]
    A --> C[02_synchronization: 线程同步与互斥]
    A --> D[03_parallelism: 多核并行与 CPU 亲和性]
    A --> E[04_io_multiplexing: 异步高并发 I/O]
```

### 1. [01_process_vs_thread](file:///home/youyi/OpenProjects/LinuxLearning/01_process_vs_thread/) - 进程与线程
*   **[theory.md](file:///home/youyi/OpenProjects/LinuxLearning/01_process_vs_thread/theory.md)**: 探讨 Linux 进程与线程模型、地址空间隔离与共享、写时复制 (COW) 以及上下文切换开销。
*   **[fork_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/01_process_vs_thread/fork_demo.c)**: 使用 `fork()` 系统调用创建进程，观察父子进程独立内存空间。
*   **[pthread_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/01_process_vs_thread/pthread_demo.c)**: 使用 POSIX 线程库 `pthread_create()` 创建线程，观察共享内存空间与数据竞态。

### 2. [02_synchronization](file:///home/youyi/OpenProjects/LinuxLearning/02_synchronization/) - 线程同步与互斥
*   **[theory.md](file:///home/youyi/OpenProjects/LinuxLearning/02_synchronization/theory.md)**: 深入理解竞态条件 (Race Conditions)、临界区 (Critical Sections) 以及死锁的产生与防范。
*   **[mutex_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/02_synchronization/mutex_demo.c)**: 使用互斥锁 (`pthread_mutex_t`) 保护临界资源，解决数据竞争。
*   **[cond_var_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/02_synchronization/cond_var_demo.c)**: 使用条件变量 (`pthread_cond_t`) 与互斥锁实现经典的“生产者-消费者”模型。
*   **[semaphore_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/02_synchronization/semaphore_demo.c)**: 使用 POSIX 信号量 (`sem_t`) 控制对有限共享资源的并发访问。
*   **[atomic_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/02_synchronization/atomic_demo.c)**: 使用 C11 `<stdatomic.h>` 原生原子操作，进行无锁 (Lock-free) 线程同步保护。

### 3. [03_parallelism](file:///home/youyi/OpenProjects/LinuxLearning/03_parallelism/) - 多核并行与 CPU 亲和性
*   **[theory.md](file:///home/youyi/OpenProjects/LinuxLearning/03_parallelism/theory.md)**: 探究真正的并行执行、多核 CPU 的缓存一致性与伪共享，以及 CPU 亲和性（Affinity）的作用。
*   **[cpu_affinity_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/03_parallelism/cpu_affinity_demo.c)**: 通过 `sched_setaffinity` 将计算密集型线程绑定到特定的物理 CPU 核心，观察并行计算及 CPU 使用率。

### 4. [04_io_multiplexing](file:///home/youyi/OpenProjects/LinuxLearning/04_io_multiplexing/) - 异步与高并发网络 I/O
*   **[theory.md](file:///home/youyi/OpenProjects/LinuxLearning/04_io_multiplexing/theory.md)**: 阻塞/非阻塞 I/O，以及 `select`、`poll` 和 `epoll` 的演进，理解事件驱动与并发网络模型。
*   **[epoll_demo.c](file:///home/youyi/OpenProjects/LinuxLearning/04_io_multiplexing/epoll_demo.c)**: 编写基于 `epoll` 的高并发 TCP Echo 服务端与客户端，演示如何以单线程/极少线程处理成千上万的网络连接。

---

## 编译与运行方法

根目录下配置了统一的 `Makefile`。

### 1. 编译所有示例
```bash
make
```

### 2. 清理编译产物
```bash
make clean
```

### 3. 运行示例
在编译完成后，可以直接运行各个目录下的可执行程序，例如：
```bash
./01_process_vs_thread/fork_demo
./01_process_vs_thread/pthread_demo
```
每个程序在运行后都有清晰的输出与注释说明，引导你对照源码进行深入体会。

---

> **注意：** 所有 C 语言代码示例均严格使用 **Allman** 风格进行编写，以提供极佳的排版与层次感。
