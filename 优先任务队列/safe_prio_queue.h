#pragma once
#include <pthread.h>
#include <stdio.h>

// 错误码定义
#define SPQ_SUCCESS 0
#define SPQERROR 1
#define SPQERRORMemory 2
#define SPQERRORQueueEmpty 3

// 任务结构体定义
typedef struct Task {
    int priority;  // 优先级（数值越小优先级越高）
    void* data;    // 用户数据指针
} Task;

// 比较函数指针定义
typedef int (*CompareFunc)(const Task*, const Task*, void* context);

// 不透明指针，隐藏内部实现
typedef struct SafePrioQueue SafePrioQueue;

// 队列创建函数
SafePrioQueue* spq_create(CompareFunc compare, void* context, char** error);

// 队列销毁函数
void spq_destroy(SafePrioQueue* pq);

// 入队函数
int spqPush(SafePrioQueue* pq, int priority, void* data, char** error);

// 阻塞出队函数
int spqPop(SafePrioQueue* pq, Task** out_task, unsigned int timeout, char** error);

// 非阻塞出队函数
int spqTryPop(SafePrioQueue* pq, Task** out_task, char** error);

// 检查队列是否为空
bool spqEmpty(SafePrioQueue* pq, char** error);

// 获取队列大小
size_t spqSize(SafePrioQueue* pq, char** error);

// 释放任务数据内存（用户需实现）
void spqFreeTask(void* data);