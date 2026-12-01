// Tests for src/thread_pool.c
#include <gtest/gtest.h>
#include <unistd.h>

extern "C" {
#include "thread_pool.h"
}

static int tasks_done = 0;
static pthread_mutex_t done_lock = PTHREAD_MUTEX_INITIALIZER;

static void count_task(void *arg) {
    (void)arg;
    pthread_mutex_lock(&done_lock);
    tasks_done++;
    pthread_mutex_unlock(&done_lock);
}

static int get_done(void) {
    pthread_mutex_lock(&done_lock);
    int n = tasks_done;
    pthread_mutex_unlock(&done_lock);
    return n;
}

TEST(ThreadPoolTest, RunsEveryTask) {
    static ThreadPool pool;
    tasks_done = 0;
    ASSERT_EQ(pool_start(&pool), 0);

    // more tasks than the queue can hold, so pool_add_task has to wait sometimes
    for (int i = 0; i < 100; i++) {
        pool_add_task(&pool, count_task, NULL);
    }

    // wait (max 5 seconds) for the workers to finish
    for (int i = 0; i < 500 && get_done() < 100; i++) {
        usleep(10000);
    }
    EXPECT_EQ(get_done(), 100);
    pool_stop(&pool);
}
