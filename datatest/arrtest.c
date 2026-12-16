#include "config.h"

static int cmp_str(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

static int print_item(size_t index, void *item, void *user_ctx)
{
    (void)user_ctx;
    printf("  [%lu] %s\n", (unsigned long)index, (const char *)item);
    return 0;
}

int array_test(void)
{
    parray *arr;
    size_t idx;
    int rc;

    /* 1. Standard heap mode, unsorted: insert, reverse, shuffle, integrated QuickSort */
    arr = parray_init(cmp_str, PARRAY_DUP_ACCEPT);
    if (arr == NULL) {
        return 1;
    }

    parray_add(arr, (void *)"delta", NULL);
    parray_add(arr, (void *)"alpha", NULL);
    parray_add(arr, (void *)"charlie", NULL);
    parray_add(arr, (void *)"bravo", NULL);
    parray_add(arr, (void *)"alpha", NULL); /* duplicate allowed while unsorted */

    parray_seed(42UL);
    parray_shuffle(arr);
    printf("Shuffled (unsorted):\n");
    parray_foreach(arr, print_item, NULL);

    parray_sort(arr);
    parray_reverse(arr);
    printf("\nQuickSorted + Reversed:\n");
    parray_foreach(arr, print_item, NULL);

    /* 2. Switch to sorted mode with Delphi TStringList dupe rejection */
    parray_set_sorted(arr, 1); /* sorts and compacts duplicate "alpha" */
    printf("\nSorted + Dupes Rejected (count=%lu):\n",
           (unsigned long)parray_count(arr));
    parray_foreach(arr, print_item, NULL);

    rc = parray_add(arr, (void *)"charlie", &idx);
    printf("\nAdd duplicate 'charlie': rc=%d (existing index=%lu)\n",
           rc, (unsigned long)idx);

    rc = parray_shuffle(arr);
    printf("Shuffle while sorted: rc=%d (PARRAY_ESORTED)\n", rc);

    if (parray_bsearch(arr, "bravo", &idx) == 1) {
        printf("Iterative bsearch found 'bravo' at index %lu\n", (unsigned long)idx);
    }

    /* 3. Switch dynamically to memory pool, grow, then auto-shrink */
    parray_use_pool(arr, 1);
    printf("\nSwitched to pool (pooled=%d, cap=%lu)\n",
           parray_is_pooled(arr), (unsigned long)parray_capacity(arr));

    parray_reserve(arr, 64);
    printf("After reserve(64): cap=%lu\n", (unsigned long)parray_capacity(arr));

    parray_remove(arr, "alpha");
    parray_remove(arr, "bravo");
    printf("After deletions (auto-shrunk): count=%lu, cap=%lu\n",
           (unsigned long)parray_count(arr), (unsigned long)parray_capacity(arr));

    parray_kill(arr, NULL);
    parray_pool_shutdown();
    return 0;
}