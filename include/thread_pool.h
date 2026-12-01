/*
 * thread_pool.h
 * The thread pool from the Module V notes (section 5.1), adapted to our server.
 * A fixed number of worker threads take tasks from a queue.
 * For us, one task = "talk to one client until it disconnects".
 */
#ifndef THREAD_POOL_H
#define THREAD_POOL_H

#include <pthread.h>
#include "config.h"

typedef struct {
    void (*function)(void *);   /* function pointer (Module II) */
    void *argument;
} Task;

typedef struct {
    Task tasks[QUEUE_SIZE];     /* circular queue */
    int front;
    int rear;
    int count;
    pthread_mutex_t mutex;
    pthread_cond_t not_empty;
    pthread_cond_t not_full;
    int shutdown;
    pthread_t threads[POOL_SIZE];
} ThreadPool;

int pool_start(ThreadPool *pool);
void pool_add_task(ThreadPool *pool, void (*function)(void *), void *argument);
void pool_stop(ThreadPool *pool);

#endif
