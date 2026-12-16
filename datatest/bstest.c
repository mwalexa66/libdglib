#include "config.h"
int do_bitset_test(void)
{
    bitset *visited;
    bitset *allowed;
    size_t bit;

    visited = bitset_init(128);
    allowed = bitset_init(128);

    /* Mark a range and individual node IDs */
    bitset_set_range(visited, 10, 15);
    bitset_set_grow(visited, 300); /* automatically resizes past inline buffer */

    bitset_set(allowed, 12);
    bitset_set(allowed, 14);
    bitset_set(allowed, 99);

    /* Word-level intersection: visited &= allowed */
    bitset_and(visited, allowed);
    printf("Matching count: %lu\n", (unsigned long)bitset_count(visited));

    /* Iterate only set bits in O(set_bits) time */
    for (bit = bitset_find_first(visited);
         bit != BITSET_NPOS;
         bit = bitset_find_next(visited, bit)) {
        printf("Active bit: %lu\n", (unsigned long)bit); /* 12, 14 */
    }

    bitset_kill(visited);
    bitset_kill(allowed);
    return 0;
}