#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/epoll.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#define PORT 8888
#define MAX_EVENTS 10
#define BUFFER_SIZE 1024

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

/* 运行服务器端 */
void run_server()
{
    int listen_fd;
    struct sockaddr_in server_addr;

    printf("[Server] 正在初始化 TCP Echo 服务器...\n");

    /* 1. 创建监听套接字 */
    listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd == -1)
    {
        perror("socket");
        exit(EXIT_FAILURE);
    }

    /* 设置端口复用，避免 Address already in use 错误 */
    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == -1)
    {
        perror("setsockopt");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    /* 2. 绑定到指定端口 */
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY; /* 监听所有本地网卡 */
    server_addr.sin_port = htons(PORT);

    if (bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) == -1)
    {
        perror("bind");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    /* 3. 开始监听 */
    if (listen(listen_fd, 5) == -1)
    {
        perror("listen");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    printf("[Server] 成功监听端口: %d\n", PORT);

    /* 4. 创建 epoll 实例 */
    int epoll_fd = epoll_create1(0);
    if (epoll_fd == -1)
    {
        perror("epoll_create1");
        close(listen_fd);
        exit(EXIT_FAILURE);
    }

    /* 5. 将监听套接字加入 epoll 监控中 (采用默认的 LT 水平触发) */
    struct epoll_event ev;
    ev.events = EPOLLIN; /* 监控可读事件 */
    ev.data.fd = listen_fd;
    if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, listen_fd, &ev) == -1)
    {
        perror("epoll_ctl: listen_fd");
        close(listen_fd);
        close(epoll_fd);
        exit(EXIT_FAILURE);
    }

    struct epoll_event events[MAX_EVENTS];
    char buffer[BUFFER_SIZE];

    printf("[Server] epoll 准备就绪，开始事件循环...\n\n");

    while (1)
    {
        /* 6. 等待事件发生 (阻塞直到有事件或超时) */
        int nfds = epoll_wait(epoll_fd, events, MAX_EVENTS, -1);
        if (nfds == -1)
        {
            if (errno == EINTR)
            {
                continue; /* 被信号中断，继续循环 */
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
                /* 7. 监听套接字有可读事件，说明有新客户端连接 */
                struct sockaddr_in client_addr;
                socklen_t client_len = sizeof(client_addr);
                int client_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_len);
                
                if (client_fd == -1)
                {
                    perror("accept");
                    continue;
                }

                printf("[Server] 新连接建立，IP: %s, Port: %d, FD: %d\n",
                       inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port), client_fd);

                /* 设置为非阻塞 */
                if (set_nonblocking(client_fd) == -1)
                {
                    close(client_fd);
                    continue;
                }

                /* 将新客户端套接字加入 epoll 监控 */
                ev.events = EPOLLIN | EPOLLET; /* 使用 ET (边缘触发) 模式监控客户端 */
                ev.data.fd = client_fd;
                if (epoll_ctl(epoll_fd, EPOLL_CTL_ADD, client_fd, &ev) == -1)
                {
                    perror("epoll_ctl: client_fd");
                    close(client_fd);
                }
            }
            else if (events[i].events & EPOLLIN)
            {
                /* 8. 客户端套接字有可读事件，读取数据 */
                int done = 0;
                
                /* 因为是 ET 模式，必须用循环读完缓冲区的所有数据，直到返回 EAGAIN */
                while (1)
                {
                    ssize_t count = read(fd, buffer, sizeof(buffer) - 1);
                    
                    if (count == -1)
                    {
                        if (errno == EAGAIN || errno == EWOULDBLOCK)
                        {
                            /* 数据已全部读取完毕 */
                            break;
                        }
                        perror("read error");
                        done = 1;
                        break;
                    }
                    else if (count == 0)
                    {
                        /* 客户端关闭了连接 */
                        printf("[Server] 客户端断开连接，FD: %d\n", fd);
                        done = 1;
                        break;
                    }

                    buffer[count] = '\0';
                    printf("[Server] 从 FD %d 收到数据: %s", fd, buffer);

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
                    /* 移除监控并关闭套接字 */
                    epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
                    close(fd);
                }
            }
            
            if (events[i].events & (EPOLLERR | EPOLLHUP))
            {
                /* 错误或挂起事件 */
                printf("[Server] FD %d 发生异常或关闭，清理资源。\n", fd);
                epoll_ctl(epoll_fd, EPOLL_CTL_DEL, fd, NULL);
                close(fd);
            }
        }
    }

    close(listen_fd);
    close(epoll_fd);
}

/* 运行客户端端 */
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
        snprintf(buffer, sizeof(buffer), "Hello Epoll Server! Message index: %d\n", i);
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

        sleep(1); /* 间隔 1 秒发送下一次 */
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
        run_server();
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
