#include "th_pool.h"

#include <err.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <stdio.h>

// Removes a task from the task queue. Thread safe. Caller is responsible for
// freeing the returned task. Return NULL on error.
static struct th_task_t *th_pool_pop_task(struct th_pool_t *th_pool);

static void *work(void *th_pool);

int th_pool_init(struct th_pool_t *th_pool, unsigned num_threads) {
        if (NULL == th_pool || 0 == num_threads) {
                errno = EINVAL;
                return -1;
        }

        th_pool->pending_tasks = 0;

        th_pool->max_threads = num_threads;

        th_pool->threads = calloc(num_threads, sizeof(pthread_t));

        if (NULL == th_pool->threads) {
                warn("calloc");
                *th_pool = THREADPOOL_UNINITIALIZED;
                return -2;
        }

        // important that this is before threads are created
        if (-1 == sem_init(&th_pool->task_queue_semaphore, 0, 0)) {
                warn("sem_init");
                free(th_pool->threads);
                *th_pool = THREADPOOL_UNINITIALIZED;
                return -4;
        }

        // TODO: check for errors
        //th_pool_set_th_stack_limit(th_pool->max_threads * THREADPOOL_THREAD_STACK_LIMIT);

        pthread_attr_t attr;
        pthread_attr_init(&attr);
        //pthread_attr_setstacksize(&attr, THREADPOOL_THREAD_STACK_LIMIT);

        // create threads
        for (size_t i = 0; i < num_threads; ++i) {
                if (0 != pthread_create(th_pool->threads + i, &attr, *work, th_pool)) {
                        int tmp_errno = errno;
                        warn("pthread_create");

                        // close existing threads
                        for (int j = 0; j < i; ++j) {
                                if (0 != pthread_cancel(th_pool->threads[i]))
                                        warn("pthread_cancel");
                        }

                        free(th_pool->threads);

                        if (-1 == sem_destroy(&th_pool->task_queue_semaphore))
                                warn("sem_destroy");

                        *th_pool = THREADPOOL_UNINITIALIZED;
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

        if (0 != pthread_cond_init(&th_pool->cond_idle, NULL)) {
                int tmp_errno = errno;

                // free threads
                for (size_t i = 0; i < num_threads; ++i) {
                        if (0 != pthread_cancel(th_pool->threads[i]))
                                warn("pthread_cancel");
                }

                // free thread array
                free(th_pool->threads);

                // destroy mutexes
                pthread_mutex_destroy(&th_pool->task_queue_access_mutex);
                pthread_mutex_destroy(&th_pool->response_queue_access_mutex);

                // destroy semaphore
                if (-1 == sem_destroy(&th_pool->task_queue_semaphore))
                        warn("sem_destroy");

                // set values to uninitialized
                *th_pool = THREADPOOL_UNINITIALIZED;

                errno = tmp_errno;
                return -5;
        }

        return 0;
}

int th_pool_add_task(struct th_pool_t *th_pool, void *(*task)(void *), void *task_args) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        struct th_task_t *th_task = malloc(sizeof(struct th_task_t));
        if (NULL == th_task) {
                warn("malloc");
                return -2;
        }

        th_task->task = task;
        th_task->task_args = task_args;
        th_task->next = NULL;

        if (0 != pthread_mutex_lock(&th_pool->task_queue_access_mutex)) {
                free(th_task);
                warn("pthread_mutex_lock");
                return -3;
        }

        if (NULL == th_pool->task_queue_head) {  // if no tasks in queue
                th_pool->task_queue_head = th_task;
                th_pool->task_queue_tail = th_task;
        } else {  // if at least one task in queue
                th_pool->task_queue_tail->next = th_task;
                th_pool->task_queue_tail = th_task;
        }

        ++th_pool->pending_tasks;

        if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex)) {
                warn("pthread_mutex_unlock");
                return -4;
        }

        if (-1 == sem_post(&th_pool->task_queue_semaphore)) {
                warn("sem_post");
                return -5;
        }

        return 0;
}

int th_pool_add_response(struct th_pool_t *th_pool, void *response) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        struct th_response_t *th_response = malloc(sizeof(struct th_response_t));
        if (NULL == th_response) {
                warn("malloc");
                return -2;
        }

        th_response->data = response;
        th_response->next = NULL;

        if (0 != pthread_mutex_lock(&th_pool->response_queue_access_mutex)) {
                warn("pthread_mutex_lock");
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
                warn("pthread_mutex_unlock");
                return -4;
        }

        return 0;
}

void *th_pool_pop_response(struct th_pool_t *th_pool) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return NULL;
        }

        if (0 != pthread_mutex_lock(&th_pool->response_queue_access_mutex)) {
                warn("pthread_mutex_lock");
                return NULL;
        }

        struct th_response_t *th_response = th_pool->response_queue_head;

        if (NULL != th_response) {
                th_pool->response_queue_head = th_response->next;

                if (NULL == th_response->next) {
                        th_pool->response_queue_tail = NULL;
                }

        }

        if (0 != pthread_mutex_unlock(&th_pool->response_queue_access_mutex)) {
                warn("pthread_mutex_unlock");
                free(th_response);  // NB: potential resource leak if th_response fields utilze dynamic memory
                return NULL;
        }

        return th_response;
}

int th_pool_join(struct th_pool_t *th_pool) {
        if (NULL == th_pool) {
                errno = EINVAL;
                return -1;
        }

        if (0 != pthread_mutex_lock(&th_pool->task_queue_access_mutex)) {
                warn("pthread_mutex_lock");
                return -2;
        }

        while (th_pool->pending_tasks > 0) {
                // unlocks and suspends. Once awoken, locks
                if (0 != pthread_cond_wait(&th_pool->cond_idle, &th_pool->task_queue_access_mutex))
                        return -4;
        }

        if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex)) {
                warn("pthread_mutex_unlock");
                return -3;
        }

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

                /* NB: memory leak here, if task or task_args were
                 * dynamically allocated */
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

                /* NB: memory leak here, if response data was dynamically 
                 * allocated */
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


static struct th_task_t *th_pool_pop_task(struct th_pool_t *th_pool) {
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

        if (0 != pthread_mutex_unlock(&th_pool->task_queue_access_mutex)) {
                // readd task to queue. NOTE: it will be last in the queue
                th_pool_add_task(th_pool, th_task->task, th_task->task_args);
                free(th_task);
                return NULL;
        }

        return th_task;
}

// thread safe
static void *work(void *_th_pool) {
        struct th_pool_t *th_pool = _th_pool;

        if (NULL == th_pool) {
                errno = EINVAL;
                err(EXIT_FAILURE, NULL);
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

void th_pool_set_th_stack_limit(size_t bytes) {
        struct rlimit rl;
        rl.rlim_cur = bytes;

        if (0 != (setrlimit(RLIMIT_STACK, &rl)))
                err(EXIT_FAILURE, "setrlimit");
}
