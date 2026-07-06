#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define BUFFER_SIZE 5
#define TOTAL_ITEMS 15

/* 环形缓冲区结构 */
int g_buffer[BUFFER_SIZE];
int g_count = 0; /* 缓冲区当前产品数量 */
int g_head = 0;  /* 消费者取数据的索引 */
int g_tail = 0;  /* 生产者放数据的索引 */

/* 同步原语 */
pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t g_cond_not_empty = PTHREAD_COND_INITIALIZER; /* 缓冲区非空条件 */
pthread_cond_t g_cond_not_full = PTHREAD_COND_INITIALIZER;  /* 缓冲区非满条件 */

/* 生产者线程 */
void *producer(void *arg)
{
    (void)arg;
    int i;
    for (i = 0; i < TOTAL_ITEMS; i++)
    {
        pthread_mutex_lock(&g_mutex);

        /* 
         * 【关键点】必须使用 while 循环检查条件，而不是 if。
         * 这是因为线程可能在被唤醒到重新获得锁的期间，条件又被其他线程改变了（虚假唤醒 Spurious Wakeup）。
         */
        while (g_count == BUFFER_SIZE)
        {
            printf("【生产者】缓冲区已满 (%d/%d)，等待消费者消费...\n", g_count, BUFFER_SIZE);
            pthread_cond_wait(&g_cond_not_full, &g_mutex);
        }

        /* 放入数据 */
        g_buffer[g_tail] = i;
        printf("【生产者】生产了产品: %d，放入位置: %d\n", i, g_tail);
        g_tail = (g_tail + 1) % BUFFER_SIZE;
        g_count++;

        /* 唤醒可能正在等待“缓冲区非空”的消费者线程 */
        pthread_cond_signal(&g_cond_not_empty);

        pthread_mutex_unlock(&g_mutex);

        /* 模拟生产耗时 */
        usleep(100 * 1000); 
    }

    return NULL;
}

/* 消费者线程 */
void *consumer(void *arg)
{
    (void)arg;
    int i;
    for (i = 0; i < TOTAL_ITEMS; i++)
    {
        pthread_mutex_lock(&g_mutex);

        /* 缓冲区为空时，等待生产 */
        while (g_count == 0)
        {
            printf("【消费者】缓冲区已空 (%d/%d)，等待生产者生产...\n", g_count, BUFFER_SIZE);
            pthread_cond_wait(&g_cond_not_empty, &g_mutex);
        }

        /* 取出数据 */
        int item = g_buffer[g_head];
        printf("【消费者】消费了产品: %d，取出位置: %d\n", item, g_head);
        g_head = (g_head + 1) % BUFFER_SIZE;
        g_count--;

        /* 唤醒可能正在等待“缓冲区非满”的生产者线程 */
        pthread_cond_signal(&g_cond_not_full);

        pthread_mutex_unlock(&g_mutex);

        /* 模拟消费耗时（比生产稍慢，触发缓冲区满状态） */
        usleep(250 * 1000);
    }

    return NULL;
}

int main()
{
    pthread_t prod_tid, cons_tid;

    printf("================== [Condition Variable Demo] ==================\n");
    printf("【主线程】启动生产者与消费者线程，展示互斥与条件唤醒同步机制...\n\n");

    /* 创建生产者和消费者线程 */
    if (pthread_create(&prod_tid, NULL, producer, NULL) != 0)
    {
        perror("创建生产者线程失败");
        return EXIT_FAILURE;
    }

    if (pthread_create(&cons_tid, NULL, consumer, NULL) != 0)
    {
        perror("创建消费者线程失败");
        return EXIT_FAILURE;
    }

    /* 等待线程结束 */
    pthread_join(prod_tid, NULL);
    pthread_join(cons_tid, NULL);

    /* 销毁同步原语 */
    pthread_mutex_destroy(&g_mutex);
    pthread_cond_destroy(&g_cond_not_empty);
    pthread_cond_destroy(&g_cond_not_full);

    printf("\n【主线程】生产者与消费者任务已全部完成，程序退出。\n");
    return EXIT_SUCCESS;
}
