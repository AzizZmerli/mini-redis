/* thread_pool.h - the thread pool from the Module V notes (5.1).
   For our server, one task = talk to one client until it leaves. */
#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <pthread.h>
#include "config.h"

typedef struct {
    void (*function)(void *);   /* function pointer (Module II) */
    void *argument;
} Task;

typedef struct {
    Task tasks[QUEUE_SIZE];
    int front;
    int rear;
    int count;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
    pthread_t threads[POOL_SIZE];
} ThreadPool;

int pool_start(ThreadPool *pool);
void pool_add_task(ThreadPool *pool, void (*function)(void *), void *argument);

#endif
