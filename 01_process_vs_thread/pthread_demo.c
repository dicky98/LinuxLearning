#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>

#define ITERATIONS 10000000

/* 共享的全局变量，用于测试多线程共享内存和竞态条件 */
int g_counter = 0;

/* 线程函数：将全局计数器累加 ITERATIONS 次 */
void *thread_func(void *arg)
{
    char *thread_name = (char *)arg;
    int i;

    printf("【线程 %s】已启动...\n", thread_name);

    for (i = 0; i < ITERATIONS; i++)
    {
        /* 
         * 这是一个临界区 (Critical Section)
         * g_counter++ 在汇编层面分为三步：
         * 1. 从内存读取 g_counter 到寄存器
         * 2. 在寄存器中将值加 1
         * 3. 将新值写回内存
         * 多个线程同时执行这三步会产生竞态条件 (Race Condition)
         */
        g_counter++;
    }

    printf("【线程 %s】执行结束。\n", thread_name);
    return NULL;
}

int main()
{
    pthread_t t1, t2;

    printf("================== [Pthread Demo] ==================\n");
    printf("【主线程】初始全局变量 g_counter = %d\n", g_counter);
    printf("【主线程】启动两个工作线程，每个线程将累加计数器 %d 次...\n\n", ITERATIONS);

    /* 创建两个线程，共享相同的全局变量 g_counter */
    if (pthread_create(&t1, NULL, thread_func, "A") != 0)
    {
        perror("线程 A 创建失败");
        return EXIT_FAILURE;
    }

    if (pthread_create(&t2, NULL, thread_func, "B") != 0)
    {
        perror("线程 B 创建失败");
        return EXIT_FAILURE;
    }

    /* 等待两个工作线程结束 */
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("\n【主线程】工作线程已全部结束。\n");
    printf("【主线程】期望的 g_counter 结果为: %d\n", ITERATIONS * 2);
    printf("【主线程】实际的 g_counter 结果为: %d\n", g_counter);
    
    if (g_counter == ITERATIONS * 2)
    {
        printf("【结论】结果正确（极少发生于无锁高并发情况下）。\n");
    }
    else
    {
        printf("【结论】结果偏小！因为多个线程共享同一块内存，发生了数据竞争 (Data Race)。\n");
        printf("【提示】我们需要在下一个模块中引入“线程同步与互斥锁”来解决这个问题。\n");
    }

    return EXIT_SUCCESS;
}
