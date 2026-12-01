/* thread_pool.c - based on the thread pool example in the Module V notes */
#include <stdio.h>
#include "thread_pool.h"

static void *worker_thread(void *arg)
{
    ThreadPool *pool = (ThreadPool *)arg;
    Task task;

    while (1) {
        pthread_mutex_lock(&pool->mutex);
        while (pool->count == 0) {
            pthread_cond_wait(&pool->not_empty, &pool->mutex);   /* sleep until there is work */
        }
        task = pool->tasks[pool->front];                          /* take the first task */
        pool->front = (pool->front + 1) % QUEUE_SIZE;
        pool->count--;
        pthread_cond_signal(&pool->not_full);
        pthread_mutex_unlock(&pool->mutex);

        task.function(task.argument);       /* run it without holding the lock */
    }
    return NULL;
}

int pool_start(ThreadPool *pool)
{
    int i;

    pool->front = 0;
    pool->rear = 0;
    pool->count = 0;
    pthread_mutex_init(&pool->mutex, NULL);
    pthread_cond_init(&pool->not_empty, NULL);
    pthread_cond_init(&pool->not_full, NULL);

    for (i = 0; i < POOL_SIZE; i++) {
        if (pthread_create(&pool->threads[i], NULL, worker_thread, pool) != 0) {
            perror("pthread_create");
            return -1;
        }
    }
    return 0;
}

void pool_add_task(ThreadPool *pool, void (*function)(void *), void *argument)
{
    pthread_mutex_lock(&pool->mutex);
    while (pool->count == QUEUE_SIZE) {
        pthread_cond_wait(&pool->not_full, &pool->mutex);        /* queue full: wait */
    }
    pool->tasks[pool->rear].function = function;
    pool->tasks[pool->rear].argument = argument;
    pool->rear = (pool->rear + 1) % QUEUE_SIZE;
    pool->count++;
    pthread_cond_signal(&pool->not_empty);                        /* wake up one worker */
    pthread_mutex_unlock(&pool->mutex);
}
