#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>

/* 全局变量，用于测试进程间内存隔离 */
int g_var = 100;

int main()
{
    pid_t pid;
    int l_var = 50; /* 局部栈变量 */

    printf("================== [Fork Demo] ==================\n");
    printf("【主进程】开始运行，PID: %d\n", getpid());
    printf("【主进程】初始变量值: 全局 g_var = %d, 局部 l_var = %d\n\n", g_var, l_var);

    /* 创建子进程 */
    pid = fork();

    if (pid < 0)
    {
        /* fork 失败 */
        perror("Fork 失败");
        return EXIT_FAILURE;
    }
    else if (pid == 0)
    {
        /* 子进程分支 */
        printf("【子进程】创建成功，PID: %d, 父进程 PPID: %d\n", getpid(), getppid());
        
        /* 修改变量值 */
        g_var += 10;
        l_var += 10;
        printf("【子进程】修改了变量！新值: 全局 g_var = %d, 局部 l_var = %d\n", g_var, l_var);
        
        printf("【子进程】即将退出...\n\n");
        exit(EXIT_SUCCESS);
    }
    else
    {
        /* 父进程分支 */
        printf("【父进程】继续运行，子进程 PID: %d\n", pid);
        
        /* 等待子进程运行并退出，以确保子进程先修改变量并输出 */
        int status;
        wait(&status);
        
        printf("【父进程】子进程已退出，开始检查变量...\n");
        printf("【父进程】当前变量值: 全局 g_var = %d, 局部 l_var = %d\n", g_var, l_var);
        printf("【结论】子进程对变量的修改【没有】影响到父进程，证明了父子进程拥有独立的虚拟地址空间（内存隔离）。\n");
    }

    return EXIT_SUCCESS;
}
