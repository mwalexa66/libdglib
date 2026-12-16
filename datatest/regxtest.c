#include <stdio.h>
#include <string.h>
#include "config.h"

static int print_token_match(const regexp_match *m, const char *subj, void *ctx)
{
    char key[64];
    char val[64];
    (void)ctx;

    regexp_group_copy(m, 1, subj, key, sizeof(key));
    regexp_group_copy(m, 2, subj, val, sizeof(val));
    printf("  found pair: %s => %s\n", key, val);
    return 0;
}

int regex_test(void)
{
    regexp_error err;
    regexp *re;
    regexp_match m;
    char user[64];
    char host[64];
    char *replaced;
    char **fields;
    size_t nfields;
    size_t i;

    /* 1. Named captures + lookahead + extended (?x) mode */
    re = regexp_compile(
        "(?x)                          # extended free-spacing mode\n"
        "(?<user>[a-z0-9._%+-]+)       # local-part\n"
        "@                             # literal at-sign\n"
        "(?<host>[a-z0-9.-]+\\.[a-z]{2,}) # domain\n"
        "(?=\\s|$)                     # positive lookahead\n",
        REGEXP_CASELESS, &err);

    if (re == NULL) {
        fprintf(stderr, "Compile error at %lu: %s\n",
                (unsigned long)err.offset, err.msg);
        return 1;
    }

    if (regexp_search_cstr(re, "Contact Admin.Ops@Example.ORG for access", &m) == REGEXP_OK) {
        regexp_group_copy(&m, regexp_named_group(re, "user"),
                          "Contact Admin.Ops@Example.ORG for access",
                          user, sizeof(user));
        regexp_group_copy(&m, regexp_named_group(re, "host"),
                          "Contact Admin.Ops@Example.ORG for access",
                          host, sizeof(host));
        printf("Matched email -> user='%s', host='%s'\n", user, host);
    }
    regexp_kill(re);

    /* 2. Global Perl substitution with named & numbered backreferences */
    re = regexp_compile("(?<k>[a-z_]+)=(\"[^\"]*\"|\\S+)", REGEXP_CASELESS, &err);
    printf("\nIterating all key=value pairs:\n");
    regexp_find_all(re, "host=db01 port=5432 role=\"primary node\"", REGEXP_NT,
                    REGEXP_EXEC_DEFAULT, print_token_match, NULL);

    replaced = regexp_replace(re, "host=db01 port=5432 role=\"primary node\"", REGEXP_NT,
                              "[${k} => $2]", 1, REGEXP_EXEC_DEFAULT, NULL);
    printf("\nReplaced: %s\n", replaced);
    regexp_strfree(replaced);
    regexp_kill(re);

    /* 3. Lookbehind + splitting */
    re = regexp_compile("(?<=\\S)\\s*,\\s*", REGEXP_OPT_DEFAULT, &err);
    fields = regexp_split(re, "alpha,  beta ,gamma, delta", REGEXP_NT, 0,
                          REGEXP_EXEC_DEFAULT, &nfields);
    printf("\nSplit (%lu items):", (unsigned long)nfields);
    for (i = 0; i < nfields; i++) {
        printf(" [%s]", fields[i]);
    }
    printf("\n");
    regexp_split_free(fields, nfields);
    regexp_kill(re);

    return 0;
}