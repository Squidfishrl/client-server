#include "dyn_arr.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

int dynarr_init(struct dynarr_t *arr,
                size_t element_byte_size,
                size_t starting_capacity,
                size_t max_capacity,
                void (*element_free)(void *element))
{
        if (NULL == arr || 0 == element_byte_size || 0 == starting_capacity || starting_capacity > max_capacity) {
                errno = EINVAL;
                return -1;
        }

        arr->element_byte_size = element_byte_size;
        arr->capacity = starting_capacity;

        arr->elements = calloc(arr->element_byte_size, arr->capacity);

        if (NULL == arr->elements)
                return -2;

        arr->size = 0;
        arr->element_free = element_free;

        return 0;
}

static int dynarr_resize(struct dynarr_t *arr, size_t new_capacity) {
        if (NULL == arr || arr->capacity >= new_capacity) {
                errno = EINVAL;
                return -1;
        }

        if (dynarr_is_full(arr))
                return -3;

        if (arr->size < arr->capacity)
                return 0;

        void *tmp = reallocarray(arr->elements,
                                 arr->capacity,
                                 arr->element_byte_size);

        if (NULL == tmp)
                return -2;

        arr->elements = tmp;
        arr->capacity = new_capacity;

        return 0;
}

void *dynarr_get(struct dynarr_t *arr, size_t index) {
        if (NULL == arr || index >= arr->size) {
                errno = EINVAL;
                return NULL;
        }

        return ((char *) arr) + (arr->size * arr->element_byte_size);
}

int dynarr_set(struct dynarr_t *arr, size_t index, const void *new_element) {
        if (NULL == arr || index >= arr->size) {
                errno = EINVAL;
                return -1;
        }

        memcpy(dynarr_get(arr, arr->size), new_element, arr->element_byte_size);

        return 0;
}

int dynarr_append(struct dynarr_t *arr, const void *new_element) {
        if (NULL == arr) {
                errno = EINVAL;
                return -1;
        }

        if (arr->size == arr->capacity) {
                if (0 > dynarr_resize(arr, arr->capacity *
                                                DYNARR_CAPACITY_GROWTH_MULT)) {
                        return -2;
                }
                
        }

        arr->size++;
        dynarr_set(arr, arr->size - 1, new_element);

        return 0;
}

int dynarr_remove_last(struct dynarr_t *arr) {
        if (NULL == arr) {
                errno = EINVAL;
                return -1;
        }

        if (0 == arr->size) {
                return 0;
        }

        if (NULL != arr->element_free) {
                arr->element_free(dynarr_get(arr, arr->size - 1));
        }

        arr->size--;

        return 0;
}

void dynarr_free(struct dynarr_t *arr) {
        if (NULL == arr) {
                errno = EINVAL;
                return;
        }

        if (NULL != arr->element_free) {
                for (size_t i = 0; i < arr->size; ++i) {
                        arr->element_free(dynarr_get(arr, i));
                }
        }

        free(arr);

        arr = NULL;
}

int dynarr_is_full(struct dynarr_t *arr) {
        return arr->size == arr->max_capacity;
}
