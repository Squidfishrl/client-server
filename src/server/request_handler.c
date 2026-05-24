#define _POSIX_C_SOURCE 199309L

#include <bits/time.h>
#include <err.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <time.h>

#include "request_handler.h"
#include "lib/th_pool.h"

#define BILLION 1e9

static bool is_valid_sorting_request(struct sorting_meta_t *meta);
static int handle_array_data(struct client_thread_args_t *data,
                             struct server_response_t *response);

static void *th_merge_sort(void *arg);
static void merge(int *output_arr, const int *arr1, size_t size1, const int *arr2, size_t size2);

static double get_wall_time();

// sorted_width should be 1 unless merging sorted arrays
struct merge_sort_args_t {
        int *input_arr;
        int *output_arr;
        size_t size;
        size_t sorted_width; 

        double *global_cpu_time;
        pthread_mutex_t *cpu_time_mutex;
};

void *handle_data(void *args) {
        struct client_thread_args_t *data = args;

        if (NULL == data) {
                return NULL;
                errno = EINVAL;
        }

        struct server_response_t *response = malloc(sizeof(struct server_response_t));

        if (NULL == response) {
                warn("malloc");
                return NULL;
        }

        switch(data->header.type) {
                case MSG_TYPE_SORTING_REQUEST:
                        if (is_valid_sorting_request((struct sorting_meta_t *)data->payload)) {
                                response->header.type = MSG_TYPE_ACCEPT_SORTING;
                                response->header.length = 0;
                        } else {
                                response->header.type = MSG_TYPE_REFUSE_SORTING;
                                response->header.length = 0;
                        }
                        
                        response->payload = NULL;
                        break;
                case MSG_TYPE_ARRAY_DATA:
                        handle_array_data(data, response);
                        break;
                default:
                        warn("Invalid message type received");
                        break;
        }


        response->sock_fd = data->conn->fd;

        if (0 != th_pool_add_response(data->th_pool, (void *)response)) {
                warn("th_pool_add_response");
                free(data->payload);
                free(data);
                return NULL;
        }

        // Don't care about what the actual event count of eventfd is. That is,
        // it's not necessary to avoid race conditions here.
        uint64_t event_cnt = 1;
        if (sizeof(event_cnt) != write(data->eventfd, &event_cnt, sizeof(event_cnt))) {
                warn("write");
        }

        free(data->payload);
        free(data);

        return NULL;
}

static bool is_valid_sorting_request(struct sorting_meta_t *meta) {
        if (meta->array_type >= ARRAY_TYPE_COUNT) {
                // don't grant permission
                return false;
        }

        // TODO: support other types
        if (meta->array_type != ARR_TYPE_INT32) {
                return false;
        }

        if (meta->worker_threads > MAX_WORKER_THREADS) {
                return false;
        }
        

        // grant permission
        return true;
}

static int handle_array_data(struct client_thread_args_t *data,
                             struct server_response_t *response) {

        double start = get_wall_time();

        struct sorting_meta_t *meta = (struct sorting_meta_t *)data->payload;
        void *_arr = data->payload + sizeof(struct sorting_meta_t);
        
        if (!is_valid_sorting_request(meta)) {
                response->header.type = MSG_TYPE_REFUSE_SORTING;
                response->header.length = 0;
                response->payload = NULL;
                return 0;
        }

        // this is the only supported array type currently
        int32_t *arr = _arr;

        printf("Sorting ");

        //for (int i = 0; i < meta->array_size; ++i) {
        //        printf("%d ", arr[i]);
        //}

        printf("\n");

        struct th_pool_t th_pool = {0};
        // TODO: error check
        if (0 != th_pool_init(&th_pool, meta->worker_threads)) {
                warn("th_pool_init");
                return -1;
        }

        struct merge_sort_args_t *args = malloc(meta->worker_threads * sizeof(struct merge_sort_args_t));

        if (NULL == args) {
                warn("malloc");
               return -1; 
        }

        // TODO: determine element size based on array type
        // TODO: write in response
        int32_t *output_arr = calloc(meta->array_size, sizeof(int32_t));

        if (NULL == output_arr) {
                warn("calloc");
                return -1;
        }

        double total_cpu_time = 0;
        pthread_mutex_t cpu_time_mut = PTHREAD_MUTEX_INITIALIZER;


        size_t partition_size = round((float) meta->array_size / meta->worker_threads);
        size_t partition_start_index = 0;

        for (int i = 0; i < meta->worker_threads - 1; ++i) {
                args[i].global_cpu_time = &total_cpu_time;
                args[i].cpu_time_mutex = &cpu_time_mut;

                args[i].size = partition_size;
                args[i].sorted_width = 1;
                args[i].input_arr = arr + partition_start_index;
                args[i].output_arr = output_arr + partition_start_index;
                partition_start_index += partition_size;

                if (0 != th_pool_add_task(&th_pool, th_merge_sort, &args[i])) {
                        warn("th_pool_add_task");
                        th_pool_free(&th_pool);
                        return -1;
                }
        }

        // handle last partition
        args[meta->worker_threads - 1].input_arr = arr + partition_start_index;
        args[meta->worker_threads - 1].output_arr = output_arr + partition_start_index;
        args[meta->worker_threads - 1].size = meta->array_size - partition_start_index;
        args[meta->worker_threads - 1].sorted_width = 1;
        args[meta->worker_threads - 1].global_cpu_time = &total_cpu_time;
        args[meta->worker_threads - 1].cpu_time_mutex = &cpu_time_mut;

        if (0 != th_pool_add_task(&th_pool, th_merge_sort, &args[meta->worker_threads - 1])) {
                warn("th_pool_add_task");
                th_pool_free(&th_pool);
                return -1;
        }

        // wait for all tasks to be completed
        th_pool_join(&th_pool);

        size_t arr_half_width = ceil((float) meta->array_size / 2);

        for (size_t arr_width = partition_size; arr_width <= arr_half_width; arr_width *= 2) {
                // reuse args
                size_t arg_index = 0;

                for (size_t i = 0; i < meta->array_size; i += 2 * arr_width) {
                        // everything else remains unchanged. Input and output 
                        // array alignment remains correct

                        args[arg_index].sorted_width = arr_width;
                        args[arg_index].size = args[arg_index].size + args[arg_index + 1].size;

                        arg_index += 2;

                        if (0 != th_pool_add_task(&th_pool, th_merge_sort, &args[i])) {
                                warn("th_pool_add_task");
                                th_pool_free(&th_pool);
                                return -1;
                        }

                }

                // wait for all arrays of current width to be merged
                if (0 != th_pool_join(&th_pool)) {
                        warn("th_pool_join");
                        th_pool_free(&th_pool);
                        return -1;
                };
        }

        double time_elapsed = get_wall_time() - start;


        //for (int i = 0; i < args->size; ++i) {
        //        printf("%d ", output_arr[i]);
        //}

        //printf("\n\n");

        //printf("total cpu time: %f\n",  total_cpu_time );
        //printf("total perceived time: %f\n", time_elapsed);

        // NOTE: arr must be freed when sending
        struct sorted_arr_t *payload = malloc(sizeof(struct sorted_arr_t));
        if (NULL == payload) {
                warn("malloc");
                return -1;
        }

        payload->meta = *meta;
        payload->time = (struct sort_time_t){
                .cpu_time = total_cpu_time,
                .perceived_time = time_elapsed
        };
        payload->arr = output_arr;

        response->payload = payload;
        response->header.type = MSG_TYPE_SORTED_ARRAY_DATA;
        response->header.length = meta->array_size * sizeof(int32_t) + sizeof(struct sorting_meta_t) + sizeof(struct sort_time_t);

        // TODO: error check
        pthread_mutex_destroy(&cpu_time_mut);
        th_pool_free(&th_pool);
        free(args);

        return 0;
}

// output array's size must be at least size1 + size2
static void merge(int *output_arr, const int *arr1, size_t size1, const int *arr2, size_t size2) {
        size_t i1, i2;
        i1 = i2 = 0;

        while (i1 < size1 && i2 < size2) {
                if (arr1[i1] >= arr2[i2]) {
                        output_arr[i1 + i2] = arr1[i1];
                        ++i1;
                } else {
                        output_arr[i1 + i2] = arr2[i2];
                        ++i2;
                }
        }

        while (i1 < size1) {
                output_arr[i1 + i2] = arr1[i1];
                ++i1;
        }

        while (i2 < size2) {
                output_arr[i1 + i2] = arr2[i2];
                ++i2;
        }
}

static void *th_merge_sort(void *arg) {

        struct timespec start, end;

        // TODO: errorcheck
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &start);

        struct merge_sort_args_t *sort_args = arg;

        // points to last element
        const int *arr_end = sort_args->input_arr + sort_args->size - 1;

        // rounding up is necessary for nearly all array sizes (except ones
        // that are a power of two)
        size_t arr_half_width = ceil((float) sort_args->size / 2);

        // arr_width is the size of the arrays being merged
        // 1 2 3 4 5 6 7 8
        // 1-2 3-4 5-6
        // [1-2] [3-4]
        //
        for (size_t arr_width = sort_args->sorted_width; arr_width <= arr_half_width; arr_width *= 2) {
                for (size_t i = 0; i < sort_args->size; i += 2 * arr_width) {
                        const int *arr1 = sort_args->input_arr + i;
                        size_t arr1_size = arr_width;

                        const int *arr1_end = arr1 + arr1_size - 1;
                        if (arr1_end > arr_end) {
                                // this should never happen. If it does, it 
                                // means the outer loop is set up incorrectly
                                //printf("ERROR: outer loop is set up incorrectly\n");
                                break;
                        } else if (arr1_end == arr_end) {
                                // if there's no second arr (this array is 
                                // considered sorted), just copy this array to
                                // output
                                merge(sort_args->output_arr + i,
                                       arr1,
                                       arr1_size,
                                       NULL,
                                       0
                                );

                                break;
                        }

                        const int *arr2 = arr1_end + 1;

                        // remaining elements after arr1 will never be 0 due
                        // to previous arr1_end == arr_end check
                        size_t remaining_elements = arr_end - arr2 + 1;
                        size_t arr2_size = arr_width < remaining_elements ? arr_width : remaining_elements;

                        merge(sort_args->output_arr + i,
                               arr1,
                               arr1_size,
                               arr2, arr2_size
                        );
                }

                // TODO: instead of this, change the arr1 and arr2 pointers to 
                // point to the output array every second round. There should 
                // be logic to handle odd and even outer loop iteration. For 
                // example, copy input to output and start from output in one case.
                memcpy(sort_args->input_arr, sort_args->output_arr, sort_args->size * sizeof(int32_t));

                //printf("\nRound Result: "); 
                //for (int j = 0; j < sort_args->size; ++j) {
                //        printf("%d ", sort_args->output_arr[j]);
                //}

                //printf("\n\n"); 
        }

        // TODO: error check
        clock_gettime(CLOCK_THREAD_CPUTIME_ID, &end);

        uint64_t cpu_ns = 
                (end.tv_sec - start.tv_sec) * BILLION 
                + (end.tv_nsec - start.tv_nsec);


        if (0 != pthread_mutex_lock(sort_args->cpu_time_mutex)) {
                err(EXIT_FAILURE, "pthread_mutex_lock");
        }
        
        *sort_args->global_cpu_time += (double) cpu_ns / BILLION;
        if (0 != pthread_mutex_unlock(sort_args->cpu_time_mutex)) {
                err(EXIT_FAILURE, "pthread_mutex_unlock");
        }

        return NULL;
}

static double get_wall_time() {
        struct timespec time;
        clock_gettime(CLOCK_MONOTONIC_RAW, &time);
        return (double)time.tv_sec + (double)time.tv_nsec / BILLION;
}
