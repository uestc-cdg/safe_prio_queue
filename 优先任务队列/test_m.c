#include "safe_prio_queue.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// 任务处理函数
void process_task(void* data) {
    char* task_data = (char*)data;
    printf("Processing task: %s\n", task_data);
    free(task_data);  // 释放任务数据
}

// 消费者线程函数
void* consumer_thread(void* arg) {
    SafePrioQueue* pq = arg;
    char* error = NULL;

    while (true) {
        Task* task;
        // 阻塞等待任务，超时5秒
        int ret = spqPop(pq, &task, 5000, &error);
        if (ret == SPQERRORQueueEmpty) {
            printf("Consumer: Queue empty or timeout.\n");
            break;
        }
        else if (ret != SPQ_SUCCESS) {
            printf("Consumer: Error occurred: %s\n", error);
            free(error);
            break;
        }

        // 处理任务
        process_task(task->data);

        // 释放任务结构体
        free(task);
    }

    return NULL;
}

// 生产者线程函数
void* producer_thread(void* arg) {
    SafePrioQueue* pq = arg;
    char* error = NULL;

    // 生成任务
    for (int i = 0; i < 5; i++) {
        char* data = malloc(50);
        if (data == NULL) {
            printf("Producer: Memory allocation failed\n");
            return NULL;
        }
        sprintf(data, "Task %d (Priority: %d)", i, (i % 2) ? 1 : 2);

        // 入队任务
        if (spqPush(pq, (i % 2) ? 1 : 2, data, &error) != SPQ_SUCCESS) {
            printf("Producer: Error occurred: %s\n", error);
            free(error);
            free(data);
            return NULL;
        }
        printf("Producer: Pushed task: %s\n", data);

        // 模拟生产间隔
        sleep(1);
    }

    return NULL;
}

int main() {
    char* error = NULL;

    // 创建队列
    SafePrioQueue* pq = spq_create(NULL, NULL, &error);
    if (pq == NULL) {
        printf("Failed to create queue: %s\n", error);
        free(error);
        return 1;
    }

    // 创建消费者线程
    pthread_t consumer;
    pthread_create(&consumer, NULL, consumer_thread, pq);

    // 创建生产者线程
    pthread_t producer;
    pthread_create(&producer, NULL, producer_thread, pq);

    // 等待线程完成
    pthread_join(consumer, NULL);
    pthread_join(producer, NULL);

    // 销毁队列
    spq_destroy(pq);

    return 0;
}