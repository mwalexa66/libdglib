#include "config.h"

typedef struct token {
    int kind;
    const char *lexeme;
} token;

static void arena_noop_free(void *ptr)
{
    (void)ptr;
}

static void *arena_dlist_newnode(arena *a, size_t payload_size)
{
    dlist_node *hdr;

    hdr = (dlist_node *)arena_calloc(a, 1, sizeof(dlist_node) + payload_size);
    return DLST_USERSPACE(hdr);
}

int arena_test(void)
{
    arena *a;
    arena_mark scratch;
    arena_stats st;
    dlist *tokens;
    token *tok;
    int *nums;
    void *simd_buf;
    int i;

    /* 4 KiB region blocks with geometric auto-growth */
    a = arena_init_ex(4096, 1);
    if (a == NULL) {
        return 1;
    }

    /* 1. Back an intrusive dlist directly from the arena */
    tokens = dlist_init();
    for (i = 0; i < 5; i++) {
        tok = (token *)arena_dlist_newnode(a, sizeof(token));
        tok->kind = 100 + i;
        tok->lexeme = arena_strdup(a, "identifier");
        dlist_push_back(tokens, tok);
    }

    /* 2. Tip allocation + in-place arena_realloc (zero copy) */
    nums = (int *)arena_alloc(a, 4 * sizeof(int));
    for (i = 0; i < 4; i++) {
        nums[i] = (i + 1) * 10;
    }
    nums = (int *)arena_realloc_zero(a, nums, 4 * sizeof(int), 8 * sizeof(int));
    printf("Reallocated tip array: [0]=%d, [3]=%d, [7]=%d\n",
           nums[0], nums[3], nums[7]);

    /* 3. Scoped scratch checkpoint & rewind */
    scratch = arena_save(a);
    simd_buf = arena_alloc_aligned(a, 2048, 64);
    printf("Inside scratch scope: allocated=%lu bytes (aligned64=%d)\n",
           (unsigned long)arena_allocated(a),
           (((size_t)simd_buf & 63) == 0) ? 1 : 0);
    arena_restore(a, scratch);
    printf("After arena_restore:  allocated=%lu bytes\n",
           (unsigned long)arena_allocated(a));

    /* 4. O(1) bulk teardown of the dlist + warm arena reset */
    dlist_kill(tokens, arena_noop_free);
    arena_clear(a);

    arena_get_stats(a, &st);
    printf("After arena_clear:    allocated=%lu, warm_capacity=%lu, peak=%lu\n",
           (unsigned long)st.total_allocated,
           (unsigned long)st.total_capacity,
           (unsigned long)st.peak_allocated);

    arena_kill(a);
    return 0;
}