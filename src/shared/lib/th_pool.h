#ifndef __TPOOL_H__
#define __TPOOL_H__

#include <pthread.h>
#include <semaphore.h>

struct th_task_t {
        void *(*task)(void *);
        void *task_args;

        struct th_task_t *next;
};

struct th_response_t {
        void *data;

        struct th_response_t *next;
};

struct th_pool_t {
        int pending_tasks;

        int max_threads;
        pthread_t *threads;

        struct th_task_t *task_queue_head;
        struct th_task_t *task_queue_tail;

        struct th_response_t *response_queue_head;
        struct th_response_t *response_queue_tail;

        pthread_mutex_t  task_queue_access_mutex;
        pthread_mutex_t  response_queue_access_mutex;

        sem_t task_queue_semaphore;

        pthread_cond_t cond_idle;
};


int th_pool_init(struct th_pool_t *th_pool, unsigned max_threads);

// Thread safe.
int th_pool_add_task(struct th_pool_t *th_pool, void *(*task)(void *), void *task_args);

// Thread safe.
// Caller is responsible for freeing the th_task
struct th_task_t *th_pool_pop_task(struct th_pool_t *th_pool);

// Thread safe.
// response must be dynamically allocated
int th_pool_add_response(struct th_pool_t *th_pool, void *response);

// Thread safe.
// The caller is responsible for freeing the response
void *th_pool_pop_response(struct th_pool_t *th_pool);

// Not thread safe
// The caller is responsible for freeing any lingering th_task_t->task,
// th_task_t->task_args or th_response_t->data, if necessary.
int th_pool_free(struct th_pool_t *th_pool);

int th_pool_join(struct th_pool_t *th_pool);

#endif // !__TPOOL_H__
