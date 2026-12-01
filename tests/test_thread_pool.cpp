// Tests for src/thread_pool.c
#include <gtest/gtest.h>
#include <unistd.h>

extern "C" {
#include "thread_pool.h"
}

static int done = 0;
static pthread_mutex_t done_lock = PTHREAD_MUTEX_INITIALIZER;

static void count_task(void *arg) {
    (void)arg;
    pthread_mutex_lock(&done_lock);
    done++;
    pthread_mutex_unlock(&done_lock);
}

TEST(ThreadPoolTest, RunsEveryTask) {
    static ThreadPool pool;
    ASSERT_EQ(pool_start(&pool), 0);
    for (int i = 0; i < 100; i++) {         // more than QUEUE_SIZE, so the queue fills up
        pool_add_task(&pool, count_task, NULL);
    }
    int finished = 0;
    for (int i = 0; i < 500 && finished < 100; i++) {   // wait at most 5 seconds
        usleep(10000);
        pthread_mutex_lock(&done_lock);
        finished = done;
        pthread_mutex_unlock(&done_lock);
    }
    EXPECT_EQ(finished, 100);
}
