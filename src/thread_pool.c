/*
 * thread_pool.c
 * Based on the thread pool example in the Module V notes:
 * a circular queue protected by a mutex, and two condition variables
 * (not_empty wakes up workers, not_full wakes up whoever adds tasks).
 */
#include <stdio.h>
#include "thread_pool.h"

static void *worker_thread(void *arg)
{
    ThreadPool *pool = (ThreadPool *)arg;
    Task task;

    while (1) {
        pthread_mutex_lock(&pool->mutex);

        /* sleep until there is a task or we are told to stop */
        while (pool->count == 0 && !pool->shutdown) {
            pthread_cond_wait(&pool->not_empty, &pool->mutex);
        }
        if (pool->shutdown) {
            pthread_mutex_unlock(&pool->mutex);
            break;
        }

        /* take the task at the front of the queue */
        task = pool->tasks[pool->front];
        pool->front = (pool->front + 1) % QUEUE_SIZE;
        pool->count--;
        pthread_cond_signal(&pool->not_full);
        pthread_mutex_unlock(&pool->mutex);

        /* run it outside the lock, so other workers can take tasks */
        task.function(task.argument);
    }
    return NULL;
}

int pool_start(ThreadPool *pool)
{
    int i;

    pool->front = 0;
    pool->rear = 0;
    pool->count = 0;
    pool->shutdown = 0;
    pthread_mutex_init(&pool->mutex, NULL);
    pthread_cond_init(&pool->not_empty, NULL);
    pthread_cond_init(&pool->not_full, NULL);

    for (i = 0; i < POOL_SIZE; i++) {
        if (pthread_create(&pool->threads[i], NULL, worker_thread, pool) != 0) {
            printf("could not create worker thread %d\n", i);
            return -1;
        }
    }
    return 0;
}

/* Puts a task at the back of the queue. Waits if the queue is full. */
void pool_add_task(ThreadPool *pool, void (*function)(void *), void *argument)
{
    pthread_mutex_lock(&pool->mutex);

    while (pool->count == QUEUE_SIZE && !pool->shutdown) {
        pthread_cond_wait(&pool->not_full, &pool->mutex);
    }
    if (!pool->shutdown) {
        pool->tasks[pool->rear].function = function;
        pool->tasks[pool->rear].argument = argument;
        pool->rear = (pool->rear + 1) % QUEUE_SIZE;
        pool->count++;
        pthread_cond_signal(&pool->not_empty);
    }

    pthread_mutex_unlock(&pool->mutex);
}

/* Tells every worker to stop and waits for them with pthread_join. */
void pool_stop(ThreadPool *pool)
{
    int i;

    pthread_mutex_lock(&pool->mutex);
    pool->shutdown = 1;
    pthread_cond_broadcast(&pool->not_empty);
    pthread_cond_broadcast(&pool->not_full);
    pthread_mutex_unlock(&pool->mutex);

    for (i = 0; i < POOL_SIZE; i++) {
        pthread_join(pool->threads[i], NULL);
    }

    pthread_mutex_destroy(&pool->mutex);
    pthread_cond_destroy(&pool->not_empty);
    pthread_cond_destroy(&pool->not_full);
}
