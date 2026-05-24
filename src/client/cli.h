#ifndef __CLI_H__
#define __CLI_H__

#include <stdlib.h>

#define MAX_INPUT_SIZE 256
#define MAX_COMMAND_TOKENS 3

#define CMD_HELP "help"
#define CMD_EXIT "exit"
#define CMD_PRINT_ARR "print"
#define CMD_SORT_ARR "sort"
#define CMD_GEN_ARR "gen"
#define CMD_SAVE_ARR "save"
#define CMD_LOAD_ARR "load"

int start_cli(int server_fd);

void print_cli_help();
int print_arr(int *arr, size_t arr_size);
int sort_arr(int server_fd, int *arr, size_t arr_size, int num_threads);

int save_arr(int *arr, size_t arr_size, char *fname);
int load_arr(int **arr, size_t *arr_size, char *fname);

// **arr is pointer to pointer
int gen_arr(int **arr, size_t gen_size, int max_num);

#endif //!__CLI_H__
