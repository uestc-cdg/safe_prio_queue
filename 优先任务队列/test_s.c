#include "safe_prio_queue.h"
#include <stdio.h>
#include <stdlib.h>

// 自定义比较函数示例：数值越小优先级越高
int custom_compare(const Task* a, const Task* b, void* context) {
    return (a->priority > b->priority) ? 1 : -1;
}

int main() {
    char* error = NULL;

    // 创建队列，使用自定义比较函数
    SafePrioQueue* pq = spq_create(custom_compare, NULL, &error);
    if (pq == NULL) {
        printf("Failed to create queue: %s\n", error);
        free(error);
        return 1;
    }

    // 入队任务
    spqPush(pq, 2, "Task 2", &error);
    spqPush(pq, 1, "Task 1", &error);
    spqPush(pq, 3, "Task 3", &error);

    // 出队任务
    Task* task;
    while (spqTryPop(pq, &task, &error) == SPQ_SUCCESS) {
        printf("Processing task: %s (Priority: %d)\n",
               (char*)task->data, task->priority);
        free(task);  // 释放任务结构体
    }

    // 销毁队列
    spq_destroy(pq);

    return 0;
}