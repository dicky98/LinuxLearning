#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>

#define ITERATIONS 100000

/* 共享的全局变量 */
int g_counter = 0;

/* 声明静态初始化互斥锁 */
pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;

/* 线程函数 */
void *thread_func(void *arg)
{
    char *thread_name = (char *)arg;
    int i;

    printf("【线程 %s】已启动...\n", thread_name);

    for (i = 0; i < ITERATIONS; i++)
    {
        /* 
         * 加锁保护临界区 (Critical Section)
         * 互斥锁确保在同一时刻只有一个线程可以进入该区域执行 g_counter++
         */
        pthread_mutex_lock(&g_mutex);
        
        g_counter++;
        
        pthread_mutex_unlock(&g_mutex);
    }

    printf("【线程 %s】执行结束。\n", thread_name);
    return NULL;
}

int main()
{
    pthread_t t1, t2;

    printf("================== [Mutex Demo] ==================\n");
    printf("【主线程】初始全局变量 g_counter = %d\n", g_counter);
    printf("【主线程】启动两个工作线程，每个线程将累加计数器 %d 次，使用了互斥锁保护...\n\n", ITERATIONS);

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

    /* 销毁互斥锁 */
    pthread_mutex_destroy(&g_mutex);

    printf("\n【主线程】工作线程已全部结束。\n");
    printf("【主线程】期望的 g_counter 结果为: %d\n", ITERATIONS * 2);
    printf("【主线程】实际的 g_counter 结果为: %d\n", g_counter);
    
    if (g_counter == ITERATIONS * 2)
    {
        printf("【结论】结果完全正确！互斥锁成功消除了竞态条件，保证了数据一致性。\n");
    }
    else
    {
        printf("【结论】结果依然不正确，请检查互斥锁的实现。\n");
    }

    return EXIT_SUCCESS;
}
