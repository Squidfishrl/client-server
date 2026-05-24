#ifndef __TPOOL_H__
#define __TPOOL_H__

#include <pthread.h>
#include <semaphore.h>

#define THREADPOOL_UNINITIALIZED (struct th_pool_t) {0}
#define THREADPOOL_THREAD_STACK_LIMIT 16*1024*1024

struct th_task_t {
        void *(*task)(void *);    // task to be completed by a thread
        void *task_args;          // a single argument to the task function

        struct th_task_t *next;   // the next task in the task queue
};

struct th_response_t {
        void *data;                   // thread response data

        struct th_response_t *next;   // next response in the response queue
};

struct th_pool_t {
        int pending_tasks;                              // amount of tasks that are in-progress or in the task queue

        int max_threads;                                // the number of threads the threadpool uses
        pthread_t *threads;                             // array of threads (with size max_threads)

        struct th_task_t *task_queue_head;              // first task of the task queue
        struct th_task_t *task_queue_tail;              // last element of the task queue

        struct th_response_t *response_queue_head;      // first element of the response queue
        struct th_response_t *response_queue_tail;      // last element of the response queue

        pthread_mutex_t  task_queue_access_mutex;       // mutex for accessing the task queue
        pthread_mutex_t  response_queue_access_mutex;   // mutex for accessing the response queue

        sem_t task_queue_semaphore;                     // semaphore used to "count" and remove pending tasks from the task queue

        pthread_cond_t cond_idle;                       // condition that signals when there are no more tasks to be done
};


/**
 * @brief Initialize threadpool.
 *
 * Initializes a threadpool. This includes initializing the number of specified 
 * threads. On failure, threadpool is set to THREADPOOL_UNINITIALIZED.
 *
 * @param th_pool: threadpool that will be initialized
 * @param num_threads: number of threads to be created in the threadpool
 * @return int:   0 on success,
 *                -1 on invalid arguments,
 *                -2 on memory allocation failure,
 *                -3 on thread creation failure,
 *                -4 on semaphore initialization failure,
 *                -5 on pthread condition initialization failure
 */
int th_pool_init(struct th_pool_t *th_pool, unsigned num_threads);

/**
 * @brief Add a task to the threadpool's task queue (thread safe).
 *
 * Takes a function of one argument and adds it to the threadpool's task queue.
 * The task will be taken up by any thread that is not currently busy with 
 * another task. This function is thread safe
 *
 * @param th_pool: threadpool to which the task will be added.
 * @param task: pointer to a function to be added as a task.
 * @param task_args: pointer to an argument for the task.
 * @return int:   0 on success,
 *                -1 on invalid arguments,
 *                -2 on memory allocation failure,
 *                -3 on mutex lock failure (task isn't added to task queue),
 *                -4 on mutex unlock failure (task is added to task queue),
 *                -5 on semaphore post failure (task is added to task queue)
 */
int th_pool_add_task(struct th_pool_t *th_pool, void *(*task)(void *), void *task_args);

/**
 * @brief Add a response to the threadpool's response queue (thread safe).
 *
 * NOTICE: This function is intended to be called within task functions. 
 * Therefore the response should ALWAYS be dynamically allocated
 *
 * @param th_pool: threadpool to which the response will be added.
 * @param response: pointer to a response (likely to the main thread).
 *
 * @return int:   0 on success,
 *                -1 on invalid arguments,
 *                -2 on memory allocation failure,
 *                -3 on mutex lock failure (response isn't added to response queue),
 *                -4 on mutex unlock failure (response is added to response queue)
 */
int th_pool_add_response(struct th_pool_t *th_pool, void *response);

/**
 * @brief Remove a response from the response queue (thread safe).
 *
 * NOTICE: the caller is responsible for freeing the returned response.
 *
 * @param th_pool: threadpool from which the response will be popped.
 * @return void pointer:   thread response on success,
 *                         NULL on failure (response is lost on mutex unlock failure. Potential memory leak)
 */
void *th_pool_pop_response(struct th_pool_t *th_pool);

/**
 * @brief Suspend the current thread until the task queue is empty and all 
 * threads have completed their tasks (thread safe).
 *
 * @param th_pool: threadpool which will govern the suspension release.
 * @return int:    0 on success,
 *                -1 on invalid arguments,
 *                -2 on mutex lock failure,
 *                -3 on mutex unlock failure,
 *                -4 on pthread condition wait failure
 */
int th_pool_join(struct th_pool_t *th_pool);

/**
 * @brief Free resources used by the threadpool.
 *
 * Free all resources used by the threadpool. If called when the response or 
 * task queues aren't empty, there may be memory leaks. It's the responsibility
 * of the caller to make sure lingering th_task_t->task, th_task_t->task_args
 * or th_response_t->data are freed beforehand.
 *
 * @param th_pool: threadpool whose resources will be freed.
 * @return int:    0 on success,
 *                -1 on invalid arguments,
 *                -2 on semaphore destruction failure,
 *                -3 on pthread condition destruction failure,
 *                -4 on both semaphore and pthread condition destruction failure
 */
int th_pool_free(struct th_pool_t *th_pool);

void th_pool_set_th_stack_limit(size_t bytes);


#endif // !__TPOOL_H__
