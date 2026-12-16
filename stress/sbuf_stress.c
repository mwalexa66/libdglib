/******************************************************************************
 * sbuf_stress.c - Stress test for Dogging God's 1989 dynamic string buffer
 * Compile: gcc -g -O0 -Wall -Wextra -I../src sbuf_stress.c ../src/sbuf.c -o sbuf_stress
 * Valgrind: valgrind --leak-check=full --show-leak-kinds=all ./sbuf_stress
 * Call sbuf_pool_shutdown() at the end.
 *****************************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "libdglib.h"

int main(void)
{
    sbuf *sb, *other, *tok;
    size_t cursor;
    int rc;

    printf("=== Dogging God SBuf Stress (1989 string buffer + pool) ===\n");

    sb = sbuf_init(0);
    assert(sb);
    assert(sbuf_is_empty(sb));
    assert(sbuf_is_pooled(sb) || sbuf_capacity(sb) > 0);

    assert(sbuf_append_cstr(sb, "Hello") == 0);
    assert(sbuf_append_char(sb, ' ') == 0);
    assert(sbuf_append_cstr(sb, "Thailand") == 0);
    assert(strcmp(sbuf_cstr(sb), "Hello Thailand") == 0);

    assert(sbuf_append_fmt(sb, " %d %s", 1989, "Dogging God") == 0);
    assert(sbuf_starts_with(sb, "Hello"));
    assert(sbuf_ends_with(sb, "God"));

    printf("Insert / erase / replace...\n");
    assert(sbuf_insert(sb, 0, "VTBS ") == 0);
    assert(sbuf_erase(sb, 0, 5) == 0);
    rc = sbuf_replace(sb, "Thailand", "Bangkok");
    assert(rc >= 0);

    printf("Trim / case...\n");
    sbuf_append_cstr(sb, "  \t");
    sbuf_trim(sb);
    sbuf_to_upper(sb);
    sbuf_to_lower(sb);

    printf("Tokenize...\n");
    tok = sbuf_init(32);
    cursor = 0;
    while (sbuf_next_token(sb, " ", &cursor, tok) == 1) {
        assert(sbuf_len(tok) > 0);
    }

    printf("Clone / substr / shrink...\n");
    other = sbuf_clone(sb);
    assert(other && sbuf_cmp(sb, other) == 0);
    sbuf_kill(other);

    other = sbuf_substr(sb, 0, 5);
    assert(other);
    sbuf_kill(other);

    assert(sbuf_shrink_to_fit(sb) == 0);

    printf("Large append (force heap)...\n");
    {
        char big[512];
        memset(big, 'X', sizeof(big)-1);
        big[sizeof(big)-1] = 0;
        assert(sbuf_append_cstr(sb, big) == 0);
        assert(!sbuf_is_pooled(sb) || sbuf_capacity(sb) >= 512);
    }

    sbuf_clear(sb);
    assert(sbuf_is_empty(sb));

    sbuf_kill(sb);
    sbuf_kill(NULL);
    sbuf_kill(tok);

    sbuf_pool_shutdown();

    printf("ALL SBUF STRESS PASSED - pool, append, mutate, tokenize clean. Dogging God rulez 🇹🇭\n");
    return 0;
}
