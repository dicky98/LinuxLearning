#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 8888
#define MAX_EVENTS 10
#define BUFFER_SIZE 1024
#define THREAD_COUNT 4
#define QUEUE_SIZE 128

/* 任务结构体 */
typedef struct Task
{
    int client_fd;
    int epoll_fd;
} Task;

/* 线程池结构体 */
typedef struct ThreadPool
{
    pthread_mutex_t lock;
    pthread_cond_t cond;
    pthread_t threads[THREAD_COUNT];
    Task queue[QUEUE_SIZE];
    int head;
    int tail;
    int size;
    int shutdown;
} ThreadPool;

/* 全局线程池指针 */
ThreadPool *g_pool = NULL;

/* 将文件描述符设置为非阻塞模式 */
int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1)
    {
        perror("fcntl F_GETFL");
        return -1;
    }
    
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1)
    {
        perror("fcntl F_SETFL");
        return -1;
    }
    
    return 0;
}

/* 重置 EPOLLONESHOT 事件，以便下一次继续监听该 FD */
void reset_oneshot(int epoll_fd, int fd)
{
    struct epoll_event ev;
    ev.events = EPOLLIN | EPOLLET | EPOLLONESHOT;
    ev.data.fd = fd;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_MOD, fd, &ev) == -1)
    {
        perror("epoll_ctl: reset_oneshot");
    }
}

/* 创建并初始化线程池 */
ThreadPool *threadpool_create()
{
    ThreadPool *pool = (ThreadPool *)malloc(sizeof(ThreadPool));
    if (pool == NULL)
    {
        perror("malloc threadpool");
        return NULL;
    }

    pthread_mutex_init(&pool->lock, NULL);
    pthread_cond_init(&pool->cond, NULL);
    pool->head = 0;
    pool->tail = 0;
    pool->size = 0;
    pool->shutdown = 0;

    return pool;
}

/* 向任务队列中添加任务 */
int threadpool_add(ThreadPool *pool, Task task)
{
    pthread_mutex_lock(&pool->lock);

    if (pool->size >= QUEUE_SIZE)
    {
        fprintf(stderr, "[ThreadPool] 任务队列已满！\n");
        pthread_mutex_unlock(&pool->lock);
        return -1;
    }

    pool->queue[pool->tail] = task;
    pool->tail = (pool->tail + 1) % QUEUE_SIZE;
    pool->size++;

    /* 唤醒一个阻塞在条件变量上的工作线程 */
    pthread_cond_signal(&pool->cond);

    pthread_mutex_unlock(&pool->lock);
    return 0;
}

/* 工作线程入口函数 */
void *worker_thread(void *arg)
{
    ThreadPool *pool = (ThreadPool *)arg;
    pthread_t tid = pthread_self();
    char buffer[BUFFER_SIZE];

    printf("[Worker %lu] 启动成功，正在等待任务...\n", (unsigned long)tid);

    while (1)
    {
        pthread_mutex_lock(&pool->lock);

        /* 队列为空且未关闭，则阻塞等待 */
        while (pool->size == 0 && !pool->shutdown)
        {
            pthread_cond_wait(&pool->cond, &pool->lock);
        }

        if (pool->shutdown)
        {
            pthread_mutex_unlock(&pool->lock);
            printf("[Worker %lu] 线程正在退出...\n", (unsigned long)tid);
            pthread_exit(NULL);
        }

        /* 获取任务 */
        Task task = pool->queue[pool->head];
        pool->head = (pool->head + 1) % QUEUE_SIZE;
        pool->size--;

        pthread_mutex_unlock(&pool->lock);

        int fd = task.client_fd;
        int epoll_fd = task.epoll_fd;
        int done = 0;

        printf("[Worker %lu] 开始处理 FD: %d 的 I/O 事件\n", (unsigned long)tid, fd);

        /* ET 模式：循环读取套接字上的所有数据，直到返回 EAGAIN */
        while (1)
        {
            ssize_t count = read(fd, buffer, sizeof(buffer) - 1);
            if (count == -1)
            {
                if (errno == EAGAIN || errno == EWOULDBLOCK)
                {
                    /* 数据已读取完毕 */
                    printf("[Worker %lu] FD %d 数据已全部读完 (EAGAIN)\n", (unsigned long)tid, fd);
                    break;
                }
                perror("read error");
                done = 1;
                break;
            }
            else if (count == 0)
            {
                /* 客户端关闭连接 */
                printf("[Worker %lu] 客户端主动断开连接，FD: %d\n", (unsigned long)tid, fd);
                done = 1;
                break;
            }

            buffer[count] = '\0';
            printf("[Worker %lu] 从 FD %d 收到数据: %s", (unsigned long)tid, fd, buffer);

            /* Echo 回显给客户端 */
            if (write(fd, buffer, count) == -1)
            {
                perror("write");
                done = 1;
                break;
            }
        }

        if (done)
        {
            /* 关闭连接，系统会自动将其从 epoll 树中移出 */
            printf("[Worker %lu] 清理并关闭 FD: %d\n", (unsigned long)tid, fd);
            epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
            close(fd);
        }
        else
        {
            /* 
             * 重要步骤：因为设置了 EPOLLONESHOT，如果不重置，
             * 该套接字之后再收到数据就不会触发任何 epoll 事件了。
             * 当本次数据读取处理完毕且套接字未关闭时，需要在此重置套接字上的 EPOLLONESHOT 标志。
             */
            printf("[Worker %lu] 重置 FD: %d 的 EPOLLONESHOT 事件监控\n", (unsigned long)tid, fd);
            reset_oneshot(epoll_fd, fd);
        }
    }

    return NULL;
}

/* 启动并初始化线程 */
int threadpool_start(ThreadPool *pool)
{
    int i;
    for (i = 0; i < THREAD_COUNT; i++)
    {
        if (pthread_create(&(pool->threads[i]), NULL, worker_thread, (void *)pool) != 0)
        {
            perror("pthread_create");
            return -1;
        }
    }
    return 0;
}

/* 销毁线程池 */
void threadpool_destroy(ThreadPool *pool)
{
    if (pool == NULL)
    {
        return;
    }

    pthread_mutex_lock(&pool->lock);
    pool->shutdown = 1;
    pthread_cond_broadcast(&pool->cond); /* 广播唤醒所有工作线程准备退出 */
    pthread_mutex_unlock(&pool->lock);

    int i;
    for (i = 0; i < THREAD_COUNT; i++)
    {
        pthread_join(pool->threads[i], NULL);
    }

    pthread_mutex_destroy(&pool->lock);
    pthread_cond_destroy(&pool->cond);
    free(pool);
    printf("[ThreadPool] 线程池已被销毁。\n");
}

/* 运行多线程 Epoll 服务器 */
void run_multithread_server()
{
    int listen_fd;
    struct sockaddr_in server_addr;

    printf("[Server] 正在初始化多线程 TCP Echo 服务器...\n");

    /* 创建监听套接字 */
    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    /* 端口复用 */
    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1)
    {
        perror("setsockopt");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    /* 绑定端口 */
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(PORT);

    if (bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1)
    {
        perror("bind");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    /* 开启监听 */
    if (listen(listen_fd, 5) == -1)
    {
        perror("listen");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    printf("[Server] 成功监听端口: %d\n", PORT);

    /* 创建 epoll 实例 */
    int epoll_fd = epoll_create1(0);
    if (epoll_fd == -1)
    {
        perror("epoll_create1");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    /* 将监听套接字加入 epoll 监控 (此处采用普通 LT 模式，无需 ONESHOT) */
    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = listen_fd;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, listen_fd, &ev) == -1)
    {
        perror("epoll_ctl: listen_fd");
        close(listen_fd);
        close(epoll_fd);
        exit(EXIT_FAILURE);
    }

    /* 初始化并启动线程池 */
    g_pool = threadpool_create();
    if (g_pool == NULL)
    {
        close(listen_fd);
        close(epoll_fd);
        exit(EXIT_FAILURE);
    }

    if (threadpool_start(g_pool) == -1)
    {
        threadpool_destroy(g_pool);
        close(listen_fd);
        close(epoll_fd);
        exit(EXIT_FAILURE);
    }

    struct epoll_event events[MAX_EVENTS];
    printf("[Server] epoll + 线程池初始化就绪，开始事件主循环...\n\n");

    while (1)
    {
        int nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        if (nfds == -1)
        {
            if (errno == EINTR)
            {
                continue;
            }
            perror("epoll_wait");
            break;
        }

        int i;
        for (i = 0; i < nfds; i++)
        {
            int fd = events[i].data.fd;

            if (fd == listen_fd)
            {
                /* 监听套接字有可读事件，说明有新连接 */
                struct sockaddr_in client_addr;
                socklen_t client_len = sizeof(client_addr);
                int client_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_len);
                
                if (client_fd == -1)
                {
                    perror("accept");
                    continue;
                }

                printf("[Server] 建立新连接，IP: %s, Port: %d, FD: %d\n",
                       inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), client_fd);

                /* 设置为非阻塞 */
                if (set_nonblocking(client_fd) == -1)
                {
                    close(client_fd);
                    continue;
                }

                /* 
                 * 重要：将新客户端套接字加入 epoll 监控时：
                 * 1. 采用 EPOLLET (边缘触发) 以获取高性能；
                 * 2. 必须设置 EPOLLONESHOT，保证在同一时刻只有一个工作线程能处理该客户端的读写事件，
                 *    避免多个线程因同时并发读取同一个 FD 而造成竞争和数据紊乱。
                 */
                ev.events = EPOLLIN | EPOLLET | EPOLLONESHOT;
                ev.data.fd = client_fd;
                if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &ev) == -1)
                {
                    perror("epoll_ctl: client_fd");
                    close(client_fd);
                }
            }
            else if (events[i].events & EPOLLIN)
            {
                /* 
                 * 客户端套接字有可读事件。由于我们设置了 EPOLLONESHOT，
                 * 该套接字在此次被唤醒处理后将不再被 epoll 监听，
                 * 直到我们在工作线程中重新为其 MOD 注册 EPOLLONESHOT。
                 * 
                 * 我们并不在主线程（监听线程）进行读写，而是将任务分发到线程池。
                 */
                Task task;
                task.client_fd = fd;
                task.epoll_fd = epoll_fd;

                printf("[Server] 主线程收到可读事件，将 FD: %d 作为任务派发给工作线程...\n", fd);
                if (threadpool_add(g_pool, task) == -1)
                {
                    /* 队列满等异常情况，直接关闭连接 */
                    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                }
            }
            
            if (events[i].events & (EPOLLERR | EPOLLHUP))
            {
                printf("[Server] FD %d 发生异常或挂起，正在进行清理。\n", fd);
                epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
                close(fd);
            }
        }
    }

    threadpool_destroy(g_pool);
    close(listen_fd);
    close(epoll_fd);
}

/* 客户端代码（同基础 epoll 示例，用于进行回显测试） */
void run_client()
{
    int sock_fd;
    struct sockaddr_in server_addr;
    char buffer[BUFFER_SIZE];

    printf("[Client] 正在连接服务器 127.0.0.1:%d ...\n", PORT);

    sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd == -1)
    {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    server_addr.sin_port = htons(PORT);

    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1)
    {
        perror("connect");
        close(sock_fd);
        exit(EXIT_FAILURE);
    }

    printf("[Client] 连接成功！准备发送测试数据...\n");

    int i;
    for (i = 0; i < 3; i++)
    {
        snprintf(buffer, sizeof(buffer), "Hello Multi-thread Epoll Server! Message index: %d\n", i);
        printf("[Client] 发送: %s", buffer);
        
        if (write(sock_fd, buffer, strlen(buffer)) == -1)
        {
            perror("write");
            break;
        }

        /* 接收回显 */
        ssize_t count = read(sock_fd, buffer, sizeof(buffer) - 1);
        if (count > 0)
        {
            buffer[count] = '\0';
            printf("[Client] 收到回显: %s", buffer);
        }
        else
        {
            printf("[Client] 服务器关闭或读取错误\n");
            break;
        }

        sleep(1);
    }

    printf("[Client] 任务结束，正在关闭...\n");
    close(sock_fd);
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "用法: %s <server|client>\n", argv[0]);
        return EXIT_FAILURE;
    }

    if (strcmp(argv[1], "server") == 0)
    {
        run_multithread_server();
    }
    else if (strcmp(argv[1], "client") == 0)
    {
        run_client();
    }
    else
    {
        fprintf(stderr, "无效参数: '%s'，请指定 'server' 或 'client'\n", argv[1]);
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
