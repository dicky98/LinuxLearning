#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <stdatomic.h>

#define ITERATIONS 100000

/* 
 * 声明 C11 原子整型变量 
 * 也可以写作 _Atomic int g_counter = 0;
 */
atomic_int g_counter = 0;

/* 线程函数 */
void *thread_func(void *arg)
{
    char *thread_name = (char *)arg;
    int i;

    printf("【线程 %s】已启动...\n", thread_name);

    for (i = 0; i < ITERATIONS; i++)
    {
        /* 
         * 使用 C11 原生的原子加操作。
         * 这是一个无锁 (Lock-free) 操作，直接通过 CPU 硬件指令保证原子性，
         * 避免了线程进入内核阻塞和上下文切换的开销。
         */
        atomic_fetch_add(&g_counter, 1);
    }

    printf("【线程 %s】执行结束。\n", thread_name);
    return NULL;
}

int main()
{
    pthread_t t1, t2;

    printf("================== [Atomic Demo] ==================\n");
    printf("【主线程】初始原子全局变量 g_counter = %d\n", g_counter);
    printf("【主线程】启动两个工作线程，每个线程将使用原子操作累加计数器 %d 次...\n\n", ITERATIONS);

    /* 创建两个线程 */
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

    /* 等待两个线程结束 */
    pthread_join(t1, NULL);
    pthread_join(t2, NULL);

    printf("\n【主线程】工作线程已全部结束。\n");
    printf("【主线程】期望的 g_counter 结果为: %d\n", ITERATIONS * 2);
    printf("【主线程】实际的 g_counter 结果为: %d\n", atomic_load(&g_counter));
    
    if (g_counter == ITERATIONS * 2)
    {
        printf("【结论】结果完全正确！原子操作成功在无锁状态下解决了竞态条件，保证了数据一致性，性能优于互斥锁。\n");
    }
    else
    {
        printf("【结论】结果不正确，请检查原子变量的实现。\n");
    }

    return EXIT_SUCCESS;
}
