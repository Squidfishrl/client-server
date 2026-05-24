#include <time.h>
#include <err.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include "cli.h"

#include "../shared/protocol.h"

static size_t parse_commmand(char *input, char **tokens, size_t max_tokens);
static int execute_command(int **arr, size_t *arr_size, char **tokens, size_t token_count, int server_fd);

int start_cli(int server_fd) {
        char cmd[MAX_INPUT_SIZE + 1];
        int *arr = NULL;
        size_t arr_size = 0;

        while(1) {
                printf("$ ");
                fflush(stdout);
                size_t bytes_read;
                if (-1 == (bytes_read = read(STDIN_FILENO, cmd, MAX_INPUT_SIZE))) {
                        warn("read");
                        return -1;
                }

                if (0 == bytes_read){
                        printf("Invalid command");
                        continue;
                }

                // Replace newline with '\0'
                if ('\n' == cmd[bytes_read - 1])
                        cmd[bytes_read - 1] = '\0';
                else
                        cmd[bytes_read] = '\0';

                char *tokens[MAX_COMMAND_TOKENS];
                size_t token_count = parse_commmand(cmd, tokens, MAX_COMMAND_TOKENS);

                if (0 < token_count) {
                        if (0 == strcmp(tokens[0], CMD_EXIT))
                                break;

                        if (-1 == execute_command(&arr, &arr_size, tokens, token_count, server_fd))
                                printf("An error occurred.\n");
                }

        }
        
        if (NULL != arr)
                free(arr);

        return 0;
}

static int execute_command(int **arr, size_t *arr_size, char **tokens, size_t token_count, int server_fd) {
        if (1 == token_count) {
                // handle 1 word commands
                if (0 == strcmp(tokens[0], CMD_PRINT_ARR)) {
                        if (-1 == print_arr(*arr, *arr_size))
                                return -1;
                } else if (0 == strcmp(tokens[0], CMD_HELP)) {
                        print_cli_help();
                } else {
                        printf("Invalid command\n");
                }
        } else if (2 == token_count) {
                if (0 == strcmp(tokens[0], CMD_SAVE_ARR)) {
                        if (-1 == save_arr(*arr, *arr_size, tokens[1]))
                                return -1;
                } else if (0 == strcmp(tokens[0], CMD_LOAD_ARR)) {
                        if (-1 == load_arr(arr, arr_size, tokens[1]))
                                return -1;
                } else if (0 == strcmp(tokens[0], CMD_SORT_ARR)) {
                        char *endptr;
                        long num_threads = strtol(tokens[1], &endptr, 10);
                        if (*endptr != '\0' || num_threads <= 0)
                                return -1;

                        if (-1 == sort_arr(server_fd, *arr, *arr_size, num_threads))
                                return -1;
                } else {
                        printf("Invalid command\n");
                }
        } else if (3 == token_count) {
                if (0 == strcmp(tokens[0], CMD_GEN_ARR)) {
                        char *endptr;
                        long gen_size = strtol(tokens[1], &endptr, 10);
                        if (*endptr != '\0' || gen_size <= 0) {
                                printf("Invalid array size\n");
                                return -1;
                        }

                        long max_num = strtol(tokens[2], &endptr, 10);

                        if (*endptr != '\0' || max_num <= 0) {
                                printf("Invalid max number\n");
                                return -1;
                        }

                        if (-1 == gen_arr(arr, gen_size, max_num)) {
                                *arr_size = 0;
                                return -1;
                        }

                        *arr_size = gen_size;
                } else {
                        printf("Invalid command\n");
                }
        } else {
                printf("Invalid command\n");
        }
        return 0;
}

static size_t parse_commmand(char *input, char **tokens, size_t max_tokens) {
        size_t count = 0;

        char *token = strtok(input, " ");
        tokens[count] = token;
        ++count;

        while (NULL != (token = strtok(NULL, " ")) && count < max_tokens) {
                tokens[count] = token;
                ++count;
        }

        return count;
}


void print_cli_help() {
        printf("List of commands:\n");
        printf("print - prints the currently loaded array\n");
        printf("sort <num_threads>  - sort the currently loaded array with <num_threads> threads\n");
        printf("help - prints this message\n\n");

        printf("gen <size> <max_num> - generates a random integer array of size <size> where each number is within the interval [0, max_num)\n");
        printf("save <file_name> - saves the currently loaded array to file <file_name>\n");
        printf("load <file_name> - loads an array from <file_name>\n");
}

int print_arr(int *arr, size_t arr_size) {
        if (NULL == arr || 0 == arr_size)
                return -1;

        for (size_t i = 0; i < arr_size; ++i) {
                if (i % 20 == 0)
                        printf("\n");

                printf("%d ", arr[i]);
        }

        printf("\n");

        return 0;
}

int gen_arr(int **arr, size_t gen_size, int max_num) {
        if (NULL != arr)
                free(*arr);

        *arr = malloc(gen_size * sizeof(int));
        if (NULL == arr) {
                warn("malloc");
                return -1;
        }

        srand(time(NULL));

        for (size_t i = 0; i < gen_size; ++i) {
                (*arr)[i]  = rand() % max_num;
        }

        return 0;
}

int save_arr(int *arr, size_t arr_size, char *fname) {
        int fd;
        if (-1 == (fd = open(fname, O_CREAT | O_TRUNC | O_WRONLY, 0644))) {
                warn("open");
                return -1;
        }

        if (sizeof(arr_size) != write(fd, &arr_size, sizeof(arr_size))) {
                warn("write");
                return -1;
        }

        if (arr_size * sizeof(int) != write(fd, arr, arr_size * sizeof(int))) {
                warn("write");
                return -1;
        }

        if (-1 == close(fd)) {
                warn("close");
                return 0;
        }

        return 0;
}

int load_arr(int **arr, size_t *arr_size, char *fname) {
        int fd;
        if (-1 == (fd = open(fname, O_RDONLY))) {
                warn("open");
                return -1;
        }

        if (sizeof(size_t) != read(fd, arr_size, sizeof(size_t))) {
                warn("read");
                return -1;
        }

        *arr = malloc(*arr_size * sizeof(int));
        if (NULL == arr) {
                warn("malloc");
                return -1;
        }

        if (*arr_size * sizeof(int) != read(fd, arr, *arr_size * sizeof(int))) {
                warn("read");
                return -1;
        }

        if (-1 == close(fd)) {
                warn("close");
                return 0;
        }

        return 0;
}

int sort_arr(int server_fd, int *arr, size_t arr_size, int num_threads) {

        if (NULL == arr || 0 >= arr_size || 0 >= num_threads)
                return -1;

        struct sorting_meta_t meta = {
                .array_type = ARR_TYPE_INT32,
                .worker_threads = num_threads,
                .ascending = true,
                .array_size = arr_size,
        };

        if (-1 == protocol_send_sort_request(server_fd, &meta)) {
                warn("protocol_send_sort_request");
                return -1;
        }

        struct protocol_header_t response_header;
        char *payload = protocol_receive_message(server_fd, &response_header);
        if (NULL == payload) {
                warn("protocol_receive_message");
                return -1;
        }

        if (response_header.type == MSG_TYPE_REFUSE_SORTING) {
                printf("Server: Sorting refused\n");
                return 0;
        } else if (response_header.type == MSG_TYPE_ACCEPT_SORTING) {
                printf("Server: Sorting accepted\n");
        }

        free(payload);
        payload = NULL;

        struct unsorted_arr_t sort_payload = {
                .arr = arr,
                .meta = &meta,
        };

        if (-1 == protocol_send_arr_data(server_fd, &sort_payload)) {
                warn("protocol_send_arr_data");
                return -1;
        }

        payload = protocol_receive_message(server_fd, &response_header);
        if (NULL == payload) {
                warn("protocol_receive_message");
                return -1;
        }

        if (response_header.type == MSG_TYPE_REFUSE_SORTING) {
                printf("Server: Sorting refused\n");
        } else if (response_header.type == MSG_TYPE_SORTED_ARRAY_DATA) {
                printf("Server: Sorting completed\n");

                struct sorted_arr_t *sorted_arr_data = (struct sorted_arr_t *) payload;
                int32_t *sorted_arr = (void *) (payload + sizeof(struct sorting_meta_t) + sizeof(struct sort_time_t));

                printf("CPU time: %f\nPerceived time: %f\n",
                       sorted_arr_data->time.cpu_time,
                       sorted_arr_data->time.perceived_time);

                printf("Copying array...\n");
                memcpy(arr, sorted_arr, arr_size * sizeof(int));
                free(payload);
        }

        return 0;
}
