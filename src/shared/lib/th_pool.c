#include "th_pool.h"

#include <err.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>

static void *work(void *th_pool);

int th_pool_init(struct th_pool_t *th_pool, unsigned max_threads) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        th_pool->pending_tasks = 0;

        th_pool->max_threads = max_threads;

        th_pool->threads = calloc(max_threads, sizeof(pthread_t));

        if (NULL == th_pool->threads)
                return -2;

        // important that this is before threads are created
        if (-1 == sem_init(&th_pool->task_queue_semaphore, 0, 0))
                return -4;

        // create threads
        for (size_t i = 0; i < max_threads; ++i) {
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

        th_pool->response_queue_head = NULL;
        th_pool->response_queue_tail = NULL;

        pthread_mutex_init(&th_pool->task_queue_access_mutex, NULL);
        pthread_mutex_init(&th_pool->response_queue_access_mutex, NULL);

        if (0 != pthread_cond_init(&th_pool->cond_idle, NULL))
                return -5;

        return 0;
}

// Thread safe.
struct th_task_t *th_pool_pop_task(struct th_pool_t *th_pool) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return NULL;
        }

        if (0 != pthread_mutex_lock(&th_pool->task_queue_access_mutex))
                return NULL;

        struct th_task_t *th_task = th_pool->task_queue_head;

        if (NULL != th_task) {
                th_pool->task_queue_head = th_task->next;

                if (NULL == th_task->next) {
                        th_pool->task_queue_tail = NULL;
                }
        }

        // TODO: fix resource leak (th_task) if unlock fails
        if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex))
                return NULL;

        return th_task;
}

// thread safe
static void *work(void *_th_pool) {
        struct th_pool_t *th_pool = _th_pool;

        if (NULL == th_pool) {
                errno = EINVAL;
                err(EXIT_FAILURE, "");
        }

        while (1) {

                if (-1 == sem_wait(&th_pool->task_queue_semaphore))
                        err(-1, "sem_wait");

                struct th_task_t *th_task = th_pool_pop_task(th_pool);

                // cannot be NULL due to empty queue. An error must have 
                // occurred (or task_queue_semaphore usage is incorrect)
                if (NULL == th_task)
                        err(EXIT_FAILURE, "th_pool_pop_task");

                th_task->task(th_task->task_args);
                free(th_task);
                
                // Decrement pending tasks and signal if th_pool has no more
                // tasks
                if (0 != pthread_mutex_lock(&th_pool->task_queue_access_mutex))
                        err(EXIT_FAILURE, "pthread_mutex_lock");

                --th_pool->pending_tasks;

                if (0 == th_pool->pending_tasks) {
                        if (0 != pthread_cond_broadcast(&th_pool->cond_idle))
                                err(EXIT_FAILURE, "pthread_mutex_broadcast");
                }

                if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex))
                        err(EXIT_FAILURE, "pthread_mutex_unlock");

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

        if (0 != pthread_mutex_lock(&th_pool->task_queue_access_mutex))
                return -3;

        if (NULL == th_pool->task_queue_head) {
                th_pool->task_queue_head = th_task;
                th_pool->task_queue_tail = th_task;
        } else {
                th_pool->task_queue_tail->next = th_task;
                th_pool->task_queue_tail = th_task;
        }

        ++th_pool->pending_tasks;

        if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex))
                return -4;

        if (-1 == sem_post(&th_pool->task_queue_semaphore))
                return -5;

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

                // memory leak here, if task or task_args were
                // dynamically allocated
                iter_task->task = NULL;
                iter_task->task_args = NULL;
                iter_task->next = NULL;

                free(iter_task);
                iter_task = next_task;
        }
        th_pool->task_queue_head = th_pool->task_queue_tail = NULL;

        // free pending responses
        struct th_response_t  *iter_response = th_pool->response_queue_head;
        while (iter_response != NULL) {
                struct th_response_t *next_response = iter_response->next;

                // memory leak here, if task or task_args were
                // dynamically allocated
                iter_response->data = NULL;
                iter_response->next = NULL;

                free(iter_response);
                iter_response = next_response;
        }

        th_pool->response_queue_head = th_pool->response_queue_tail = NULL;

        // free semaphores
        pthread_mutex_destroy(&th_pool->task_queue_access_mutex);
        pthread_mutex_destroy(&th_pool->response_queue_access_mutex);

        if (-1 == sem_destroy(&th_pool->task_queue_semaphore)) {
                if (-1 == pthread_cond_destroy(&th_pool->cond_idle)) {
                        return -4;
                }

                return -2;
        }

        if (-1 == pthread_cond_destroy(&th_pool->cond_idle)) {
                return -3;
        }

        return 0;
}


int th_pool_add_response(struct th_pool_t *th_pool, void *response) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        struct th_response_t *th_response = malloc(sizeof(struct th_response_t));
        if (NULL == th_response) 
                return -2;

        th_response->data = response;
        th_response->next = NULL;

        if (0 != pthread_mutex_lock(&th_pool->response_queue_access_mutex)) {
                free(th_response);
                return -3;
        }

        if (NULL == th_pool->response_queue_head) {
                th_pool->response_queue_head = th_response;
                th_pool->response_queue_tail = th_response;
        } else {
                th_pool->response_queue_tail->next = th_response;
                th_pool->response_queue_tail = th_response;
        }

        if (0 != pthread_mutex_unlock(&th_pool->response_queue_access_mutex)) {
                free(th_response);
                return -4;
        }

        return 0;
}

void *th_pool_pop_response(struct th_pool_t *th_pool) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return NULL;
        }

        if (0 != pthread_mutex_lock(&th_pool->response_queue_access_mutex))
                return NULL;

        struct th_response_t *th_response = th_pool->response_queue_head;

        if (NULL != th_response) {
                th_pool->response_queue_head = th_response->next;

                if (NULL == th_response->next) {
                        th_pool->response_queue_tail = NULL;
                }

        }

        // TODO: fix resource leak (th_response) if unlock fails
        if (0 != pthread_mutex_unlock(&th_pool->response_queue_access_mutex))
                return NULL;

        return th_response;
}

int th_pool_join(struct th_pool_t *th_pool) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        pthread_mutex_lock(&th_pool->task_queue_access_mutex);

        while (th_pool->pending_tasks > 0) {
                // unlocks and suspends. Once awoken, locks
                if (0 != pthread_cond_wait(&th_pool->cond_idle, &th_pool->task_queue_access_mutex))
                        return -2;
        }

        pthread_mutex_unlock(&th_pool->task_queue_access_mutex);

        return 0;
}
