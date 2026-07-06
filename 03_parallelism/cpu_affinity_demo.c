#define _GNU_SOURCE /* pthread_setaffinity_np 需要此宏 */
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <unistd.h>
#include <sched.h>
#include <sys/sysinfo.h>
#include <math.h>

/* 线程参数结构体 */
typedef struct ThreadArg
{
    int thread_id;
    int target_core;
} ThreadArg;

/* 密集计算函数，使 CPU 达到 100% 负载约 4 秒 */
void run_cpu_load()
{
    double val = 0.0;
    time_t start_time = time(NULL);

    while (time(NULL) - start_time < 4)
    {
        /* 连续的浮点数学计算，防止被编译器优化掉 */
        val += sin(val) + cos(val);
    }
}

/* 线程函数 */
void *worker_thread(void *arg)
{
    ThreadArg *t_arg = (ThreadArg *)arg;
    int tid = t_arg->thread_id;
    int core = t_arg->target_core;

    /* 1. 设置 CPU 亲和性，绑定当前线程到目标核心 */
    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(core, &cpuset);

    pthread_t current_thread = pthread_self();
    int result = pthread_setaffinity_np(current_thread, sizeof(cpu_set_t), &cpuset);

    if (result != 0)
    {
        perror("设置 CPU 亲和性失败");
        return NULL;
    }

    /* 获取当前实际运行的 CPU 核心编号 */
    int current_core = sched_getcpu();

    printf("【线程 %d】成功启动，并成功绑定到物理核心: %d (当前实际在核心: %d 运行)\n", 
           tid, core, current_core);

    printf("【线程 %d】开始进行密集计算以施加负载，请在此期间运行 `htop` 或 `top` 观察核心 %d 的使用率...\n", 
           tid, core);

    /* 运行 CPU 负载 */
    run_cpu_load();

    /* 再次确认核心，防止在非绑定情况下发生迁移 */
    current_core = sched_getcpu();
    printf("【线程 %d】密集计算结束！(退出前实际在核心: %d 运行)\n", tid, current_core);

    return NULL;
}

int main()
{
    /* 获取当前系统的可用 CPU 核心数 */
    int num_cores = sysconf(_SC_NPROCESSORS_ONLN);
    printf("================== [CPU Affinity Demo] ==================\n");
    printf("【主线程】检测到系统当前可用 CPU 核心数: %d\n", num_cores);

    if (num_cores < 2)
    {
        printf("【警告】检测到系统少于 2 个 CPU 核心，无法演示多核并行绑定效果！\n");
    }

    /* 打算创建 2 个工作线程，分别绑定到核心 0 和核心 1（如果核心数充足） */
    int thread_count = 2;
    pthread_t threads[thread_count];
    ThreadArg args[thread_count];
    int i;

    for (i = 0; i < thread_count; i++)
    {
        args[i].thread_id = i;
        /* 将线程 i 绑定到核心 i % num_cores */
        args[i].target_core = i % num_cores;

        printf("【主线程】准备创建工作线程 %d，绑定目标为核心: %d\n", i, args[i].target_core);

        if (pthread_create(&threads[i], NULL, worker_thread, &args[i]) != 0)
        {
            perror("创建工作线程失败");
            return EXIT_FAILURE;
        }
    }

    /* 等待所有工作线程结束 */
    for (i = 0; i < thread_count; i++)
    {
        pthread_join(threads[i], NULL);
    }

    printf("\n【主线程】所有绑核计算任务结束。\n");
    printf("【结论】通过绑定 CPU 核心，能确保计算任务在指定的物理核心上独占运行，避免上下文切换的迁移开销。\n");

    return EXIT_SUCCESS;
}
