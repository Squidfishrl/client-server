#include "th_pool.h"
#include <err.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>

static void *work(void *th_pool);

int th_pool_init(struct th_pool_t *th_pool, unsigned max_threads) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        th_pool->max_threads = max_threads;

        th_pool->threads = calloc(max_threads, sizeof(pthread_t));

        if (NULL == th_pool->threads)
                return -2;

        // create threads
        for (int i = 0; i < max_threads; ++i) {
                if (0 != pthread_create(th_pool->threads + i, NULL, *work, th_pool)) {
                        warn("pthread_create");
                        int tmp_errno = errno;

                        // close existing threads
                        for (int j = 0; j < i; ++j) {
                                if (0 != pthread_cancel(th_pool->threads[i])) {
                                        warn("pthread_cancel");
                                }
                        }

                        errno = tmp_errno;
                        return -3;
                }
        }

        th_pool->task_queue_head = NULL;
        th_pool->task_queue_tail = NULL;
        th_pool->pending_tasks = 0;

        pthread_mutex_init(&th_pool->task_queue_access_mutex, NULL);

        if (-1 == sem_init(&th_pool->task_queue_semaphore, 0, 0))
                return -4;

        return 0;
}

static void *work(void *_th_pool) {
        struct th_pool_t *th_pool = _th_pool;
        struct th_task_t *th_task = NULL;

        while (1) {

                if (-1 == sem_wait(&th_pool->task_queue_semaphore))
                        err(-1, "sem_wait");
        
                if (0 != pthread_mutex_lock(&th_pool->task_queue_access_mutex))
                        err(-1, "pthread_mutex_lock");
        
                /* LOCKED */

                th_task = th_pool->task_queue_head;
        
                // should never happen
                if (NULL == th_task) {
                        printf("work: NULL task (should never happen)");
                        exit(-2);
                }
        
                th_pool->task_queue_head = th_task->next;
        
                if (NULL == th_task->next) {
                        th_pool->task_queue_tail = NULL;
                }
        
                --th_pool->pending_tasks;
        
                if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex))
                        err(-3, "pthread_mutex_lock");
        
                /* UNLOCKED */
        
                th_task->task(th_task->task_args);
        
                free(th_task);
        
        }
        
        return NULL;
}

int th_pool_add_task(struct th_pool_t *th_pool, void *(*task)(void *), void *task_args) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        struct th_task_t *th_task = malloc(sizeof(struct th_task_t));
        if (NULL == th_task)
                return -2;

        th_task->task = task;
        th_task->task_args = task_args;
        th_task->next = NULL;

        ++th_pool->pending_tasks;

        if (NULL == th_pool->task_queue_head) {
                th_pool->task_queue_head = th_task;
                th_pool->task_queue_tail = th_task;
        } else {
                th_pool->task_queue_tail->next = th_task;
                th_pool->task_queue_tail = th_task;
        }

        if (-1 == sem_post(&th_pool->task_queue_semaphore))
                return -3;

        return 0;
}

int th_pool_free(struct th_pool_t *th_pool) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        // free threads
        for (int i = 0; i < th_pool->max_threads; ++i) {
                if (0 != pthread_cancel(th_pool->threads[i]))
                        warn("pthread_cancel");
        }

        free(th_pool->threads);
        th_pool->threads = NULL;

        // free pending tasks
        struct th_task_t  *iter_task = th_pool->task_queue_head;
        while (iter_task != NULL) {
                struct th_task_t *next_task = iter_task->next;
                iter_task->task = NULL;
                iter_task->task_args = NULL;

                free(iter_task);
                iter_task = next_task;
        }

        th_pool->task_queue_head = th_pool->task_queue_tail = NULL;

        // free semaphores
        pthread_mutex_destroy(&th_pool->task_queue_access_mutex);

        if (-1 == sem_destroy(&th_pool->task_queue_semaphore)) {
                return -2;
        }

        return 0;
}

