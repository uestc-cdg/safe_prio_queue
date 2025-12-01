#include "safe_prio_queue.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// 堆结构体定义
typedef struct Heap {
    Task* elements;  // 动态数组存储任务
    size_t size;     // 当前元素数量
    size_t capacity; // 当前容量
    CompareFunc compare; // 比较函数指针
    void* context;   // 比较函数上下文
} Heap;

// 向上调整函数
static void siftUp(Heap* h, size_t index) {
    while (index > 0) {
        size_t parent = (index - 1) / 2;
        if (h->compare(h->elements[index], h->elements[parent], h->context) <= 0) {
            break;  // 当前节点优先级不大于父节点，调整完成
        }

        // 交换当前节点和父节点
        Task temp = h->elements[index];
        h->elements[index] = h->elements[parent];
        h->elements[parent] = temp;
        index = parent;
    }
}

// 向下调整函数
static void siftDown(Heap* h, size_t index) {
    size_t smallest = index;
    size_t left = 2 * index + 1;
    size_t right = 2 * index + 2;

    // 找到左右子节点中优先级较小的节点
    if (left < h->size && h->compare(h->elements[left], h->elements[smallest], h->context) < 0) {
        smallest = left;
    }
    if (right < h->size && h->compare(h->elements[right], h->elements[smallest], h->context) < 0) {
        smallest = right;
    }

    // 若当前节点不是优先级最小的，则交换并继续下沉
    if (smallest != index) {
        Task temp = h->elements[index];
        h->elements[index] = h->elements[smallest];
        h->elements[smallest] = temp;
        siftDown(h, smallest);
    }
}

// 动态扩容函数
static bool heapRealloc(Heap* h, char** error) {
    size_t new_capacity = h->capacity == 0 ? 4 : h->capacity * 2;
    Task* new_elements = realloc(h->elements, new_capacity * sizeof(Task));
    if (new_elements == NULL) {
        *error = "Failed to reallocate memory";
        return false;
    }

    h->elements = new_elements;
    h->capacity = new_capacity;
    return true;
}

// 默认比较函数
static int default_compare(const Task* a, const Task* b, void* context) {
    return (a->priority > b->priority) ? 1 : -1;
}

// 队列结构体定义
struct SafePrioQueue {
    Heap heap;        // 底层堆结构
    pthread_mutex_t mutex;  // 互斥锁
    pthread_cond_t cond;    // 条件变量
    bool destroyed;   // 标记队列是否已销毁
};

// 队列创建函数
SafePrioQueue* spq_create(CompareFunc compare, void* context, char** error) {
    if (error != NULL) *error = NULL;

    SafePrioQueue* pq = malloc(sizeof(SafePrioQueue));
    if (pq == NULL) {
        if (error != NULL) {
            *error = malloc(28);
            if (*error != NULL) {
                strcpy(*error, "Memory allocation failed");
            }
        }
        return NULL;
    }

    // 初始化堆结构
    pq->heap.size = 0;
    pq->heap.capacity = 0;
    pq->heap.elements = NULL;
    pq->heap.compare = compare ? compare : default_compare;
    pq->heap.context = context;

    // 初始化互斥锁
    if (pthread_mutex_init(&pq->mutex, NULL) != 0) {
        if (error != NULL) {
            *error = malloc(33);
            if (*error != NULL) {
                strcpy(*error, "Mutex initialization failed");
            }
        }
        free(pq);  // 销毁已创建的队列
        return NULL;
    }

    // 初始化条件变量
    if (pthread_cond_init(&pq->cond, NULL) != 0) {
        if (error != NULL) {
            *error = malloc(38);
            if (*error != NULL) {
                strcpy(*error, "Condition variable initialization failed");
            }
        }
        pthread_mutex_destroy(&pq->mutex);
        free(pq);  // 销毁已创建的队列
        return NULL;
    }

    pq->destroyed = false;
    return pq;
}

// 队列销毁函数
void spq_destroy(SafePrioQueue* pq) {
    if (pq == NULL) return;

    pthread_mutex_lock(&pq->mutex);
    
    // 释放堆内存
    if (pq->heap.elements != NULL) {
        free(pq->heap.elements);
        pq->heap.elements = NULL;
    }
    
    pq->destroyed = true;
    pthread_mutex_unlock(&pq->mutex);

    // 销毁互斥锁和条件变量
    pthread_mutex_destroy(&pq->mutex);
    pthread_cond_destroy(&pq->cond);

    free(pq);
}

// 入队函数
int spqPush(SafePrioQueue* pq, int priority, void* data, char** error) {
    if (error != NULL) *error = NULL;

    if (pq == NULL || pq->destroyed) {
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return SPQERROR;
    }

    pthread_mutex_lock(&pq->mutex);

    if (pq->destroyed) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return SPQERROR;
    }

    // 若容量不足，扩容
    if (pq->heap.size >= pq->heap.capacity) {
        if (!heapRealloc(&pq->heap, error)) {
            pthread_mutex_unlock(&pq->mutex);
            return SPQERROR;
        }
    }

    // 插入新任务
    pq->heap.elements[pq->heap.size].priority = priority;
    pq->heap.elements[pq->heap.size].data = data;
    pq->heap.size++;

    // 向上调整以维持堆序性
    siftUp(&pq->heap, pq->heap.size - 1);

    // 释放互斥锁
    pthread_mutex_unlock(&pq->mutex);

    // 触发条件变量通知等待线程
    pthread_cond_signal(&pq->cond);

    return SPQ_SUCCESS;
}

// 非阻塞出队函数
int spqTryPop(SafePrioQueue* pq, Task** out_task, char** error) {
    if (error != NULL) *error = NULL;

    if (pq == NULL || pq->destroyed) {
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return SPQERROR;
    }

    pthread_mutex_lock(&pq->mutex);

    if (pq->destroyed) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return SPQERROR;
    }

    if (pq->heap.size == 0) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(26);
            if (*error != NULL) {
                strcpy(*error, "Queue is empty");
            }
        }
        return SPQERRORQueueEmpty;
    }

    // 分配内存存储取出的任务
    *out_task = malloc(sizeof(Task));
    if (*out_task == NULL) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(28);
            if (*error != NULL) {
                strcpy(*error, "Memory allocation failed");
            }
        }
        return SPQERRORMemory;
    }

    // 复制堆顶任务
    **out_task = pq->heap.elements[0];

    // 移除堆顶并调整堆
    pq->heap.elements[0] = pq->heap.elements[pq->heap.size - 1];
    pq->heap.size--;
    if (pq->heap.size > 0) {
        siftDown(&pq->heap, 0);
    }

    pthread_mutex_unlock(&pq->mutex);

    return SPQ_SUCCESS;
}

// 阻塞出队函数
int spqPop(SafePrioQueue* pq, Task** out_task, unsigned int timeout, char** error) {
    if (error != NULL) *error = NULL;

    if (pq == NULL || pq->destroyed) {
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return SPQERROR;
    }

    pthread_mutex_lock(&pq->mutex);

    if (pq->destroyed) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return SPQERROR;
    }

    // 等待队列非空
    struct timespec ts;
    if (timeout > 0) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += timeout / 1000;
        ts.tv_nsec += (timeout % 1000) * 1000000;
        if (ts.tv_nsec >= 1000000000) {
            ts.tv_sec++;
            ts.tv_nsec -= 1000000000;
        }
    }

    // 循环检查队列状态，避免虚假唤醒
    while (pq->heap.size == 0 && !pq->destroyed) {
        if (timeout == 0) {
            // 不等待，立即返回
            break;
        }
        
        int ret = pthread_cond_timedwait(&pq->cond, &pq->mutex, &ts);
        if (ret == ETIMEDOUT) {
            pthread_mutex_unlock(&pq->mutex);
            if (error != NULL) {
                *error = malloc(19);
                if (*error != NULL) {
                    strcpy(*error, "Timeout occurred");
                }
            }
            return SPQERRORQueueEmpty;
        }
        else if (ret != 0) {
            pthread_mutex_unlock(&pq->mutex);
            if (error != NULL) {
                *error = malloc(30);
                if (*error != NULL) {
                    strcpy(*error, "Condition wait failed");
                }
            }
            return SPQERROR;
        }
    }

    if (pq->destroyed) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(28);
            if (*error != NULL) {
                strcpy(*error, "Queue has been destroyed");
            }
        }
        return SPQERROR;
    }

    if (pq->heap.size == 0) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(26);
            if (*error != NULL) {
                strcpy(*error, "Queue is empty");
            }
        }
        return SPQERRORQueueEmpty;
    }

    // 分配内存存储取出的任务
    *out_task = malloc(sizeof(Task));
    if (*out_task == NULL) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(28);
            if (*error != NULL) {
                strcpy(*error, "Memory allocation failed");
            }
        }
        return SPQERRORMemory;
    }

    // 复制堆顶任务
    **out_task = pq->heap.elements[0];

    // 移除堆顶并调整堆
    pq->heap.elements[0] = pq->heap.elements[pq->heap.size - 1];
    pq->heap.size--;
    if (pq->heap.size > 0) {
        siftDown(&pq->heap, 0);
    }

    pthread_mutex_unlock(&pq->mutex);

    return SPQ_SUCCESS;
}

// 检查队列是否为空
bool spqEmpty(SafePrioQueue* pq, char** error) {
    if (error != NULL) *error = NULL;

    if (pq == NULL || pq->destroyed) {
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return true;  // 视为无效状态
    }

    pthread_mutex_lock(&pq->mutex);
    
    if (pq->destroyed) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return true;
    }

    bool empty = pq->heap.size == 0;
    pthread_mutex_unlock(&pq->mutex);

    return empty;
}

// 获取队列大小
size_t spqSize(SafePrioQueue* pq, char** error) {
    if (error != NULL) *error = NULL;

    if (pq == NULL || pq->destroyed) {
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return 0;
    }

    pthread_mutex_lock(&pq->mutex);
    
    if (pq->destroyed) {
        pthread_mutex_unlock(&pq->mutex);
        if (error != NULL) {
            *error = malloc(19);
            if (*error != NULL) {
                strcpy(*error, "Invalid queue");
            }
        }
        return 0;
    }

    size_t size = pq->heap.size;
    pthread_mutex_unlock(&pq->mutex);

    return size;
}

// 释放任务数据内存（用户需实现）
void spqFreeTask(void* data) {
    if (data != NULL) {
        free(data);
    }
}