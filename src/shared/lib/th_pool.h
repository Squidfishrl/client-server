#ifndef __TPOOL_H__
#define __TPOOL_H__

#include <pthread.h>
#include <semaphore.h>

struct th_task_t {
        void *(*task)(void *);
        void *task_args;

        struct th_task_t *next;
};

struct th_pool_t {
        int max_threads;
        pthread_t *threads;

        struct th_task_t *task_queue_head;
        struct th_task_t *task_queue_tail;

        pthread_mutex_t  task_queue_access_mutex;
        sem_t task_queue_semaphore;

        int pending_tasks;
};


int th_pool_init(struct th_pool_t *th_pool, unsigned max_threads);
int th_pool_add_task(struct th_pool_t *th_pool, void *(*task)(void *), void *task_args);


int th_pool_free(struct th_pool_t *th_pool);


void *process_request(void *arg);

#endif // !__TPOOL_H__
