# Linux 线程同步与互斥

在上一章的 `pthread_demo.c` 中，我们看到了多个线程并发读写共享变量导致的结果错误。这一章我们将学习如何利用 Linux 提供的同步原语来保护共享数据。

---

## 1. 核心概念

### 竞态条件 (Race Condition)
当多个线程并发访问并试图修改同一块共享数据，且最终执行结果取决于线程执行的**精确时序**时，就发生了**竞态条件**。

### 临界区 (Critical Section)
访问共享资源的那段**代码区域**。为了避免竞态条件，必须保证在任意时刻，**最多只能有一个线程**处于临界区内。这称为**互斥 (Mutual Exclusion)**。

---

## 2. 线程同步原语

Linux 提供了多种同步机制，用于解决互斥和有序协作的问题。

### 2.1 互斥锁 (Mutex)
互斥锁（Mutex, Mutual Exclusion）是最基本的同步机制，用于实现**互斥**。
*   **状态**：锁定 (Locked) 或 未锁定 (Unlocked)。
*   **工作机制**：线程进入临界区前必须先获取锁，如果锁已被占用，线程会被**阻塞（挂起睡眠）**，直到锁被释放。
*   **Linux API**：
    *   `pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;`
    *   `pthread_mutex_lock(&mutex);` (阻塞加锁)
    *   `pthread_mutex_unlock(&mutex);` (解锁)

> [!TIP]
> **互斥锁与自旋锁 (Spinlock) 的区别**
> *   **互斥锁**：拿不到锁时，线程会让出 CPU 并进入睡眠，有上下文切换开销。适合锁持有时间较长的场景。
> *   **自旋锁**：拿不到锁时，线程在 CPU 上忙等待（死循环），不释放 CPU。没有上下文切换，但消耗 CPU。适合锁持有时间极短的场景。

---

### 2.2 条件变量 (Condition Variable)
条件变量用于线程之间的**同步（有序协作）**。它允许线程在某个特定条件未满足时**释放锁并进入睡眠**，当条件满足时被其他线程唤醒。
*   **工作机制**：必须与互斥锁配合使用，以防止发生竞态条件（如错过唤醒信号）。
*   **Linux API**：
    *   `pthread_cond_t cond = PTHREAD_COND_INITIALIZER;`
    *   `pthread_cond_wait(&cond, &mutex);` (释放锁，睡眠；被唤醒后自动重新获取锁)
    *   `pthread_cond_signal(&cond);` (唤醒一个等待该条件的线程)
    *   `pthread_cond_broadcast(&cond);` (唤醒所有等待该条件的线程)

---

### 2.3 信号量 (Semaphore)
信号量（Semaphore）是一个整型计数器，用于控制对**有限数量的共享资源**的并发访问。
*   **工作机制**：
    *   **P 操作 (Wait / Decrement)**：计数器减 1。如果计数器 < 0，线程阻塞，直到计数器 >= 0。
    *   **V 操作 (Post / Increment)**：计数器加 1。如果计数器 <= 0（说明有线程在等待），唤醒一个阻塞的线程。
*   **分类**：
    *   **二值信号量**：计数器初始值为 1，等价于互斥锁。
    *   **计数信号量**：计数器初始值 > 1，用于限制资源最大并发使用数（限流）。
*   **Linux API**：
    *   `sem_init(sem_t *sem, int pshared, unsigned int value);`
    *   `sem_wait(sem_t *sem);` (P操作)
    *   `sem_post(sem_t *sem);` (V操作)

---

### 2.4 原子操作 (Atomic Operations)
原子操作是指**不可分割**的操作。在多线程环境下，一个线程执行原子操作时，其他线程无法看到其执行的半完成状态，只能看到操作前或操作后的状态。

*   **无锁化 (Lock-free)**：传统的互斥锁需要调用系统调用让线程挂起/唤醒，开销较大。原子操作直接依赖 CPU 的硬件指令（例如 x86 的 `LOCK` 前缀指令，如 `LOCK XADD`，`LOCK CMPXCHG`），在硬件层面保证操作的独占性，从而实现无锁化，性能极高。
*   **C11 标准 `<stdatomic.h>`**：
    从 C11 标准开始，C 语言原生引入了原子操作库。
    *   **声明原子变量**：使用 `_Atomic` 关键字或 `atomic_int` 等类型定义。
    *   **常用 API**：
        *   `atomic_init(volatile A *obj, C value)`：初始化原子变量。
        *   `atomic_fetch_add(volatile A *obj, M operand)`：原子加操作，并返回旧值（等价于旧的 `g_counter++`）。
        *   `atomic_fetch_sub(volatile A *obj, M operand)`：原子减操作。
        *   `atomic_load(const volatile A *obj)`：原子地读取值。
        *   `atomic_store(volatile A *obj, C desr)`：原子地写入值。

> [!NOTE]
> **互斥锁与原子操作的适用场景**
> *   **原子操作**：仅适用于对单个简单变量（如整型、指针）进行简单的算术运算或状态标记（如 CAS 比较并交换）。
> *   **互斥锁**：适用于需要保护复杂临界区（包含多条语句、涉及多个变量或包含 I/O 操作等）的场景。

---

## 3. 死锁 (Deadlock)

### 什么是死锁？
死锁是指两个或两个以上的线程在执行过程中，因争夺资源而造成的一种**互相等待**的现象，若无外力作用，它们都将无法推进下去。

```mermaid
sequenceDiagram
    participant 线程 A
    participant 线程 B
    线程 A->>锁 1: 获取锁 1 (成功)
    线程 B->>锁 2: 获取锁 2 (成功)
    线程 A->>锁 2: 请求锁 2 (阻塞，等待线程 B 释放)
    线程 B->>锁 1: 请求锁 1 (阻塞，等待线程 A 释放)
    Note over 线程 A, 线程 B: 发生死锁！双方永久等待。
```

### 死锁产生的四个必要条件
必须同时满足以下四个条件才会产生死锁：
1.  **互斥条件**：资源只能被一个线程占用。
2.  **持有并等待 (占有且等待) 条件**：线程已经持有了至少一个资源，但又提出了新的资源请求，而该资源已被其他线程占有。
3.  **不可剥夺 (不可抢占) 条件**：线程已获得的资源在未使用完之前，不能被其他线程强行剥夺。
4.  **环路等待 (循环等待) 条件**：存在一个线程等待环路：`T1` 等待 `T2` 持有的资源，`T2` 等待 `T1` 持有的资源。

### 如何防范死锁？
*   **破坏循环等待**：规定所有线程必须**按相同的顺序**获取锁。例如，总是先锁锁 1，再锁锁 2。
*   **使用尝试锁**：使用 `pthread_mutex_trylock()` 替代 `pthread_mutex_lock()`。如果获取锁失败，则释放已持有的所有锁，过段时间重试。

---

## 4. 示例代码执行流程图

为了让你更清楚地了解线程同步和互斥的工作原理，以下是本章四个示例程序的流程图与交互图：

### 4.1 `mutex_demo.c` 流程图 (互斥锁)
互斥锁保证在同一时刻只有一个线程可以进入临界区，其他线程必须挂起等待锁释放：

```mermaid
graph TD
    StartA[工作线程 A] --> LockA{"请求互斥锁 (pthread_mutex_lock)"}
    StartB[工作线程 B] --> LockB{"请求互斥锁 (pthread_mutex_lock)"}
    
    LockA -- "成功获得锁" --> CS_A["【临界区】<br>执行 g_counter++"]
    LockA -- "锁已被占用" --> SleepA["进入睡眠阻塞状态"]
    
    LockB -- "成功获得锁" --> CS_B["【临界区】<br>执行 g_counter++"]
    LockB -- "锁已被占用" --> SleepB["进入睡眠阻塞状态"]
    
    CS_A --> UnlockA["释放锁 (pthread_mutex_unlock)"]
    UnlockA --> WakeB["唤醒等待该锁的线程 B"]
    
    WakeB -.-> LockB
```

### 4.2 `cond_var_demo.c` 时序图 (条件变量)
条件变量用于协调生产者与消费者线程之间的执行顺序。消费者在条件未满足时主动释放锁并休眠，生产者在产品准备好时唤醒消费者：

```mermaid
sequenceDiagram
    participant P as 生产者线程
    participant Q as 环形缓冲区 (限制大小=5)
    participant C as 消费者线程
    
    Note over P, C: 初始状态: 缓冲区为空 (count=0)
    
    C->>Q: 检查是否为空 (count == 0)
    Note over C: 确实为空！
    C->>C: 调用 pthread_cond_wait 并释放互斥锁
    Note over C: 进入阻塞挂起状态...
    
    P->>Q: 获取互斥锁，生产产品并放入队列 (count++)
    P->>C: 调用 pthread_cond_signal 唤醒消费者
    P->>Q: 释放互斥锁
    
    Note over C: 被唤醒，自动重新抢占互斥锁并恢复执行
    C->>Q: 从队列取出产品消费 (count--)
    C->>Q: 释放互斥锁
```

### 4.3 `semaphore_demo.c` 流程图 (信号量限制并发)
信号量可以允许多个线程同时访问有限数量的资源。在这里限制最大并发数为 3：

```mermaid
graph TD
    Start["客户端线程 (6 个)"] --> sem_w{"调用 sem_wait()"}
    
    sem_w -- "计数器 > 0<br>(计数器自动减 1)" --> Connect["成功建立连接<br>(最大允许 3 个并发)"]
    sem_w -- "计数器 == 0" --> Block["阻塞在等待队列中"]
    
    Connect --> Sleep["模拟网络工作 (sleep 2秒)"]
    Sleep --> sem_p["调用 sem_post()<br>(计数器自动加 1)"]
    
    sem_p --> Wake["唤醒阻塞队列中的下一个客户端"]
    Wake -.-> sem_w
```

### 4.4 `atomic_demo.c` 流程图 (原子操作)
原子操作不需要昂贵的操作系统线程挂起和锁管理，直接利用底层 CPU 硬件的总线锁定（如 x86 的 LOCK 前缀指令）实现无锁并发保护：

```mermaid
graph TD
    StartA[线程 A] --> AddA["atomic_fetch_add(&g_counter, 1)"]
    StartB[线程 B] --> AddB["atomic_fetch_add(&g_counter, 1)"]
    
    subgraph CPU_Hardware ["CPU 硬件层面 (Lock-free)"]
        AddA --> Hardware["LOCK 前缀指令保证<br>寄存器到内存的操作不可分割"]
        AddB --> Hardware
    end
    
    Hardware --> End["得出精确结果 (200000)"]
    
    style Hardware fill:#d4edda,stroke:#28a745
    Note["注意：无锁，无上下文切换开销，直接硬件保证安全"]
    Hardware -.-> Note
    style Note fill:#fff3cd,stroke:#ffc107
```
