# Linux 多核并行与 CPU 亲和性

在现代多核 CPU 架构下，编写高性能并发程序不仅要解决“正确性”（如上一章的同步问题），还要解决“效率性”。本章我们将学习如何利用多核实现真正的**物理并行**，以及如何通过 **CPU 亲和性 (CPU Affinity)** 进行调度优化。

---

## 1. 并发的伪影与并行的实体

再次强调两者的区别：
*   **并发 (Concurrency)**：在单核 CPU 上，操作系统调度器通过快速切换线程（如每 10 毫秒一次），让人产生“同时运行”的错觉。此时在物理时刻 $t$，只有一个线程在运行。
*   **并行 (Parallelism)**：在多核 CPU 上，不同的核心（Cores）同时加载并执行不同的线程。在物理时刻 $t$，有多个线程同时在物理运行。

---

## 2. 现代多核 CPU 的缓存结构与效率挑战

### 2.1 CPU 缓存层次 (Cache Hierarchy)

CPU 的运算速度远远快于内存访问速度。为了解决这个问题，CPU 引入了多级高速缓存（L1, L2, L3）：

```
+-------------------------------------------------+
|                    L3 Cache                     |  <- 所有核心共享 (较慢但较大)
+------------------------+------------------------+
            |                        |
+-----------v-----------+  +---------v-----------+
|    Core 0 (L2 Cache)  |  |    Core 1 (L2 Cache)  |  <- 核心专属 (中速)
+-----------------------+  +---------------------+
|    Core 0 (L1 Cache)  |  |    Core 1 (L1 Cache)  |  <- 核心专属 (最快但最小)
+-----------------------+  +---------------------+
|      ALU / Register   |  |     ALU / Register  |
+-----------------------+  +---------------------+
```

*   **Cache Line**：CPU 缓存不是按字节加载的，而是按固定大小的“缓存行”（通常是 64 字节）从内存中加载数据的。
*   **缓存一致性 (Cache Coherency)**：当 Core 0 和 Core 1 都将同一内存地址加载进自己的 L1 缓存并对其进行修改时，必须保证两边的缓存数据一致。硬件上通过 **MESI 协议** 来协调，但这会带来显著的总线通信开销。

### 2.2 伪共享 (False Sharing)
当两个不相关的变量（例如 `x` 和 `y`）恰好位于同一个 Cache Line 中，而两个线程分别在不同的核心上修改这两个变量时，虽然它们在逻辑上互不干扰，但因为它们位于同一个物理 Cache Line，CPU 会频繁使对方的缓存失效，并重新从内存中加载。这被称为**伪共享**，是多线程并行的重大性能杀手。

> [!TIP]
> **如何避免伪共享？**
> 对频繁修改的共享变量进行**字节对齐（Padding）**，确保它们不落在同一个 64 字节的缓存行内。在 C 语言中可以使用 `alignas(64)` 或属性 `__attribute__((aligned(64)))`。

---

## 3. CPU 亲和性 (CPU Affinity)

### 什么是 CPU 亲和性？
CPU 亲和性是一个调度属性，它将一个进程或线程**绑定**到 CPU 的一个或多个指定物理核心上。绑定后，操作系统调度器将不再允许该线程被移动到其他核心运行。

### 为什么要绑定 CPU？
1.  **最大化 Cache 命中率**：线程如果频繁在不同的 CPU 核心间迁移，每次迁移都会导致新核心上的 L1/L2 缓存未命中（Cache Miss），必须重新从 L3 或主存加载数据。
2.  **避免 TLB 刷新**：频繁迁移会带来虚拟内存页表切换带来的 TLB 刷新开销。
3.  **实时性/独占性**：将关键的计算/网络处理线程绑定到专用核心，可以不受其他进程的干扰，提供极其稳定的响应延迟。

### Linux 亲和性 API
在 Linux 下，我们可以使用以下接口：
*   **进程级别**：`sched_setaffinity(pid_t pid, size_t cpusetsize, const cpu_set_t *mask)`
*   **线程级别**：`pthread_setaffinity_np(pthread_t thread, size_t cpusetsize, const cpu_set_t *mask)`（这里的 `np` 表示 Non-Portable，是 GNU 扩展）

### CPU 集合操作宏：
*   `CPU_ZERO(&set)`: 清空 CPU 集合。
*   `CPU_SET(cpu, &set)`: 将某个 CPU 核心加入集合。
*   `CPU_CLR(cpu, &set)`: 从集合中移除。
*   `CPU_ISSET(cpu, &set)`: 检查某个 CPU 是否在集合中。

---

## 4. 示例代码执行流程图

为了帮助你更直观地理解 CPU 绑定和物理并行的工作过程，以下是 `cpu_affinity_demo.c` 程序的执行流程图：

```mermaid
graph TD
    Start([开始: 主线程]) --> Detect["sysconf() 获取物理 CPU 可用核心数"]
    Detect --> Create["启动两个工作线程，设置目标绑定核心"]
    
    subgraph 核心 0
        direction TB
        Bind0["pthread_setaffinity_np()<br>绑定到 Core 0"]
        Load0["进行 4 秒的密集浮点数学计算<br>(模拟高计算负载)"]
        Bind0 --> Load0
    end
    
    subgraph 核心 1
        direction TB
        Bind1["pthread_setaffinity_np()<br>绑定到 Core 1"]
        Load1["进行 4 秒的密集浮点数学计算<br>(模拟高计算负载)"]
        Bind1 --> Load1
    end
    
    Create -->|线程 0| Bind0
    Create -->|线程 1| Bind1
    
    Load0 --> Join["主线程 pthread_join() 等待全部完成"]
    Load1 --> Join
    
    Join --> End(["主线程结束"])
    
    style Bind0 fill:#d1ecf1,stroke:#17a2b8
    style Bind1 fill:#d1ecf1,stroke:#17a2b8
    style Load0 fill:#fff3cd,stroke:#ffc107
    style Load1 fill:#fff3cd,stroke:#ffc107
    Note0["注意：线程 0 被锁定在 Core 0，<br>操作系统调度器绝不会将其迁移到其他核心，<br>保证其 L1/L2 缓存处于热状态。"]
    Note1["注意：两个线程在不同的物理 CPU 核心上<br>在物理同一时刻并行运行。"]
    
    Load0 -.-> Note0
    Load1 -.-> Note1
    
    style Note0 fill:#fff3cd,stroke:#ffc107
    style Note1 fill:#fff3cd,stroke:#ffc107
```

