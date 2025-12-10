#ifndef __DYN_ARR_H__
#define __DYN_ARR_H__

#define _DEFAULT_SOURCE  // for reallocarray

#include <stdlib.h>

#define DYNARR_DEFAULT_CAPACITY 16
#define DYNARR_CAPACITY_GROWTH_MULT 2

struct dynarr_t {
        void *elements;
        size_t element_byte_size; 
        size_t size;
        size_t capacity;
        size_t max_capacity;

        void (*element_free)(void *element);
};

// Returns -1 on invalid arguments, -2 on failed calloc. Sets errno
int dynarr_init(struct dynarr_t *arr,
                size_t element_byte_size,
                size_t starting_capacity,
                size_t max_capacity,
                void (*element_free)(void *element));

// Return -1 on invalid arguments, -2 on realloc failiure, -3 if new_capacity
// exceeds max_capacity. Sets errno
// static int dynarr_resize(struct dynarr_t *arr, size_t new_capacity);

// Return NULL when index out of bounds. Sets errno
void *dynarr_get(struct dynarr_t *arr, size_t index);

// Return -1 on invalid arguments. Sets errno
int dynarr_set(struct dynarr_t *arr, size_t index, const void *new_element);

// Return -1 on invalid arguments, -2 on realloc failiure. Sets errno
int dynarr_append(struct dynarr_t *arr, const void *new_element);

// Return -1 on invalid arguments. Sets errno
int dynarr_remove_last(struct dynarr_t *arr);

// Frees elements. Attempts to call element_free on all elements if set.
void dynarr_free(struct dynarr_t *arr);

// Returns 0 if no more elements can be added
int dynarr_is_full(struct dynarr_t *arr);

#endif // !__DYN_ARR_H__
