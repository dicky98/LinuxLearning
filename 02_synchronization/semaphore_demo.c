#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>

#define TOTAL_CLIENTS 6
#define MAX_CONCURRENT_CONNECTIONS 3

/* 声明信号量 */
sem_t g_connection_pool;

/* 线程函数，模拟客户端连接服务器 */
void *client_thread(void *arg)
{
    long client_id = (long)arg;

    printf("【客户端 %ld】尝试获取网络连接...\n", client_id);

    /* 
     * P 操作 (Wait)：信号量值减 1。
     * 如果信号量当前值为 0，则该线程阻塞挂起，直到有其他线程释放信号量。
     */
    sem_wait(&g_connection_pool);

    printf("【客户端 %ld】连接建立成功！[当前占用连接数限制: %d]\n", client_id, MAX_CONCURRENT_CONNECTIONS);
    
    /* 模拟连接占用（2秒） */
    sleep(2);

    printf("【客户端 %ld】断开连接，释放资源。\n", client_id);

    /* 
     * V 操作 (Post)：信号量值加 1。
     * 如果有其他线程正在等待该信号量，则会唤醒其中一个线程。
     */
    sem_post(&g_connection_pool);

    return NULL;
}

int main()
{
    pthread_t threads[TOTAL_CLIENTS];
    long i;

    printf("================== [Semaphore Demo] ==================\n");
    printf("【主线程】初始化连接池信号量，最大并发数限制为: %d\n", MAX_CONCURRENT_CONNECTIONS);
    printf("【主线程】启动 %d 个客户端并发发起连接...\n\n", TOTAL_CLIENTS);

    /* 
     * 初始化信号量
     * 参数 2: 0 表示该信号量仅在当前进程的线程间共享
     * 参数 3: 信号量的初值，这里为 MAX_CONCURRENT_CONNECTIONS (3)
     */
    if (sem_init(&g_connection_pool, 0, MAX_CONCURRENT_CONNECTIONS) != 0)
    {
        perror("信号量初始化失败");
        return EXIT_FAILURE;
    }

    /* 创建多个工作线程 */
    for (i = 0; i < TOTAL_CLIENTS; i++)
    {
        if (pthread_create(&threads[i], NULL, client_thread, (void *)i) != 0)
        {
            perror("线程创建失败");
            return EXIT_FAILURE;
        }
    }

    /* 等待所有线程结束 */
    for (i = 0; i < TOTAL_CLIENTS; i++)
    {
        pthread_join(threads[i], NULL);
    }

    /* 销毁信号量 */
    sem_destroy(&g_connection_pool);

    printf("\n【主线程】所有客户端连接测试完毕。\n");
    printf("【结论】信号量成功限制了最多同时有 %d 个线程占用连接资源。\n", MAX_CONCURRENT_CONNECTIONS);

    return EXIT_SUCCESS;
}
