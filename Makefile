CC = gcc
CFLAGS = -Wall -Wextra -pthread -O0

# Targets
TARGETS = \
	01_process_vs_thread/fork_demo \
	01_process_vs_thread/pthread_demo \
	02_synchronization/mutex_demo \
	02_synchronization/cond_var_demo \
	02_synchronization/semaphore_demo \
	02_synchronization/atomic_demo \
	03_parallelism/cpu_affinity_demo \
	04_io_multiplexing/epoll_demo

.PHONY: all clean

all: $(TARGETS)

01_process_vs_thread/fork_demo: 01_process_vs_thread/fork_demo.c
	$(CC) $(CFLAGS) $< -o $@

01_process_vs_thread/pthread_demo: 01_process_vs_thread/pthread_demo.c
	$(CC) $(CFLAGS) $< -o $@

02_synchronization/mutex_demo: 02_synchronization/mutex_demo.c
	$(CC) $(CFLAGS) $< -o $@

02_synchronization/cond_var_demo: 02_synchronization/cond_var_demo.c
	$(CC) $(CFLAGS) $< -o $@

02_synchronization/semaphore_demo: 02_synchronization/semaphore_demo.c
	$(CC) $(CFLAGS) $< -o $@

02_synchronization/atomic_demo: 02_synchronization/atomic_demo.c
	$(CC) $(CFLAGS) $< -o $@

03_parallelism/cpu_affinity_demo: 03_parallelism/cpu_affinity_demo.c
	$(CC) $(CFLAGS) $< -o $@ -lm

04_io_multiplexing/epoll_demo: 04_io_multiplexing/epoll_demo.c
	$(CC) $(CFLAGS) $< -o $@

clean:
	rm -f $(TARGETS)
