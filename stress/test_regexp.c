#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "config_pcre2_fallback.h"

/* ========================================================================= */
/* Leak-tracking allocator hooks                                             */
/* ========================================================================= */
static long g_live_allocs = 0;
static long g_total_allocs = 0;

void *dbg_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (p != NULL) {
        g_live_allocs++;
        g_total_allocs++;
    }
    return p;
}

void *dbg_calloc(size_t n, size_t sz)
{
    void *p = calloc(n, sz);
    if (p != NULL) {
        g_live_allocs++;
        g_total_allocs++;
    }
    return p;
}

void *dbg_realloc(void *oldp, size_t sz)
{
    void *p = realloc(oldp, sz);
    if (p != NULL && oldp == NULL) {
        g_live_allocs++;
        g_total_allocs++;
    }
    return p;
}

void dbg_free(void *p)
{
    if (p != NULL) {
        g_live_allocs--;
        free(p);
    }
}

static long g_custom_live = 0;
static void *custom_alloc(PCRE2_SIZE sz, void *ud)
{
    int *tag = (int *)ud;
    void *p = malloc(sz);
    if (p != NULL) {
        g_custom_live++;
        if (tag) (*tag)++;
    }
    return p;
}
static void custom_free(void *ptr, void *ud)
{
    (void)ud;
    if (ptr != NULL) {
        g_custom_live--;
        free(ptr);
    }
}

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL [line %d]: %s\n", __LINE__, (msg)); } \
} while (0)

static int iter_counter(const dg_regexp_match *m, const char *subj, void *ctx)
{
    int *cnt = (int *)ctx;
    (void)m;
    (void)subj;
    (*cnt)++;
    return 0;
}

static char *upper_cb(const dg_regexp_match *m, const char *subj,
                      size_t *out_len, void *ctx)
{
    size_t n = m->end[0] - m->start[0];
    char *buf = (char *)dbg_malloc(n + 1);
    size_t i;
    (void)ctx;
    if (buf == NULL) return NULL;
    for (i = 0; i < n; i++) {
        char c = subj[m->start[0] + i];
        buf[i] = (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
    }
    buf[n] = '\0';
    *out_len = n;
    return buf;
}

int main(void)
{
    int errcode;
    PCRE2_SIZE erroff;

    /* 1. Standard PCRE2 API via config.h fallback macros */
    {
        pcre2_code *re;
        pcre2_match_data *md;
        PCRE2_SIZE *ov;
        PCRE2_UCHAR buf[64];
        PCRE2_SIZE blen;
        PCRE2_UCHAR *dyn_s = NULL;
        PCRE2_SIZE dlen = 0;
        dg_pcre2_uint32 cap_cnt = 0, name_cnt = 0, entry_sz = 0, min_len = 0, max_lb = 0;
        size_t code_sz = 0;
        PCRE2_SPTR ntbl = NULL;
        int rc;

        re = pcre2_compile((PCRE2_SPTR)"(?<year>\\d{4})-(?<month>\\d{2})-(?<day>\\d{2})",
                           PCRE2_ZERO_TERMINATED, 0, &errcode, &erroff, NULL);
        CHECK(re != NULL && errcode == 100, "pcre2_compile named groups");

        CHECK(pcre2_pattern_info(re, PCRE2_INFO_CAPTURECOUNT, &cap_cnt) == 0 && cap_cnt == 3,
              "pattern_info CAPTURECOUNT");
        CHECK(pcre2_pattern_info(re, PCRE2_INFO_NAMECOUNT, &name_cnt) == 0 && name_cnt == 3,
              "pattern_info NAMECOUNT");
        CHECK(pcre2_pattern_info(re, PCRE2_INFO_NAMEENTRYSIZE, &entry_sz) == 0 && entry_sz == 8,
              "pattern_info NAMEENTRYSIZE");
        CHECK(pcre2_pattern_info(re, PCRE2_INFO_MINLENGTH, &min_len) == 0 && min_len == 10,
              "pattern_info MINLENGTH");
        CHECK(pcre2_pattern_info(re, PCRE2_INFO_MAXLOOKBEHIND, &max_lb) == 0 && max_lb == 0,
              "pattern_info MAXLOOKBEHIND");
        CHECK(pcre2_pattern_info(re, PCRE2_INFO_NAMETABLE, &ntbl) == 0 && ntbl != NULL &&
              strcmp((const char *)(ntbl + 2), "day") == 0,
              "pattern_info NAMETABLE sorted alphabetically");
        CHECK(pcre2_pattern_info(re, PCRE2_INFO_SIZE, &code_sz) == 0 && code_sz > 0,
              "pattern_info SIZE");

        CHECK(pcre2_substring_number_from_name(re, (PCRE2_SPTR)"year") == 1, "name year == 1");
        CHECK(pcre2_substring_number_from_name(re, (PCRE2_SPTR)"month") == 2, "name month == 2");
        CHECK(pcre2_substring_number_from_name(re, (PCRE2_SPTR)"day") == 3, "name day == 3");
        CHECK(pcre2_substring_number_from_name(re, (PCRE2_SPTR)"nope") == PCRE2_ERROR_NOSUBSTRING,
              "unknown name returns NOSUBSTRING");

        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(md != NULL && pcre2_get_ovector_count(md) == 4, "match_data_create_from_pattern");

        rc = pcre2_match(re, (PCRE2_SPTR)"Date: 2026-12-10!", PCRE2_ZERO_TERMINATED,
                         0, PCRE2_COPY_MATCHED_SUBJECT, md, NULL);
        CHECK(rc == 4, "pcre2_match returned 4");
        ov = pcre2_get_ovector_pointer(md);
        CHECK(ov[0] == 6 && ov[1] == 16, "ovector[0..1]");
        CHECK(pcre2_get_startchar(md) == 6, "get_startchar");

        blen = sizeof(buf);
        CHECK(pcre2_substring_copy_byname(md, (PCRE2_SPTR)"month", buf, &blen) == 0 &&
              blen == 2 && strcmp((const char *)buf, "12") == 0, "substring_copy_byname");

        CHECK(pcre2_substring_get_bynumber(md, 1, &dyn_s, &dlen) == 0 &&
              dlen == 4 && strcmp((const char *)dyn_s, "2026") == 0, "substring_get_bynumber");
        pcre2_substring_free(dyn_s);

        /* pcre2_code_copy */
        {
            pcre2_code *re2 = pcre2_code_copy(re);
            CHECK(re2 != NULL, "pcre2_code_copy");
            CHECK(pcre2_substring_number_from_name(re2, (PCRE2_SPTR)"day") == 3, "copy hash lookup");
            pcre2_code_free(re2);
        }

        pcre2_match_data_free(md);
        pcre2_code_free(re);
    }

    /* 2. pcre2_substitute with OVERFLOW_LENGTH, GLOBAL, LITERAL, REPLACEMENT_ONLY, empty match */
    {
        pcre2_code *re = pcre2_compile((PCRE2_SPTR)"(?<k>[a-z]+)=(\\d+)",
                                       PCRE2_ZERO_TERMINATED, 0, &errcode, &erroff, NULL);
        PCRE2_UCHAR out[128];
        PCRE2_SIZE olen = 5;
        int rc;

        rc = pcre2_substitute(re, (PCRE2_SPTR)"a=1 b=22", PCRE2_ZERO_TERMINATED, 0,
                              PCRE2_SUBSTITUTE_GLOBAL | PCRE2_SUBSTITUTE_OVERFLOW_LENGTH,
                              NULL, NULL, (PCRE2_SPTR)"[${k}:$2]", PCRE2_ZERO_TERMINATED,
                              out, &olen);
        CHECK(rc == PCRE2_ERROR_NOMEMORY && olen == 13, "substitute overflow reports needed size");

        olen = sizeof(out);
        rc = pcre2_substitute(re, (PCRE2_SPTR)"a=1 b=22", PCRE2_ZERO_TERMINATED, 0,
                              PCRE2_SUBSTITUTE_GLOBAL, NULL, NULL,
                              (PCRE2_SPTR)"[${k}:$2]", PCRE2_ZERO_TERMINATED, out, &olen);
        CHECK(rc == 2 && olen == 12 && strcmp((const char *)out, "[a:1] [b:22]") == 0,
              "substitute global named+numbered");

        olen = sizeof(out);
        rc = pcre2_substitute(re, (PCRE2_SPTR)"a=1 b=22", PCRE2_ZERO_TERMINATED, 0,
                              PCRE2_SUBSTITUTE_LITERAL, NULL, NULL,
                              (PCRE2_SPTR)"$1", PCRE2_ZERO_TERMINATED, out, &olen);
        CHECK(rc == 1 && strcmp((const char *)out, "$1 b=22") == 0, "substitute literal");

        olen = sizeof(out);
        rc = pcre2_substitute(re, (PCRE2_SPTR)"xx a=1 yy", PCRE2_ZERO_TERMINATED, 0,
                              PCRE2_SUBSTITUTE_REPLACEMENT_ONLY, NULL, NULL,
                              (PCRE2_SPTR)"$1:$2", PCRE2_ZERO_TERMINATED, out, &olen);
        CHECK(rc == 1 && strcmp((const char *)out, "a:1") == 0, "substitute replacement only");

        pcre2_code_free(re);

        /* Empty-match global substitution with NOTEMPTY_ATSTART retry */
        re = pcre2_compile((PCRE2_SPTR)"a*", PCRE2_ZERO_TERMINATED, 0, &errcode, &erroff, NULL);
        olen = sizeof(out);
        rc = pcre2_substitute(re, (PCRE2_SPTR)"ab", PCRE2_ZERO_TERMINATED, 0,
                              PCRE2_SUBSTITUTE_GLOBAL, NULL, NULL,
                              (PCRE2_SPTR)"X", PCRE2_ZERO_TERMINATED, out, &olen);
        CHECK(rc == 3 && strcmp((const char *)out, "XXbX") == 0, "empty-match global substitute");
        pcre2_code_free(re);
    }

    /* 3. DUPNAMES, NO_AUTO_CAPTURE, ALLOW_EMPTY_CLASS, ENDANCHORED, embedded NUL */
    {
        pcre2_code *re;
        pcre2_match_data *md;
        PCRE2_UCHAR buf[32];
        PCRE2_SIZE blen;
        dg_pcre2_uint32 cap_cnt = 0;

        re = pcre2_compile((PCRE2_SPTR)"(?<v>foo)|(?<v>bar)", PCRE2_ZERO_TERMINATED,
                           PCRE2_DUPNAMES, &errcode, &erroff, NULL);
        CHECK(re != NULL, "DUPNAMES compiles");
        CHECK(pcre2_substring_number_from_name(re, (PCRE2_SPTR)"v") == PCRE2_ERROR_NOUNIQUESUBSTRING,
              "DUPNAMES number_from_name returns NOUNIQUESUBSTRING");
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(pcre2_match(re, (PCRE2_SPTR)"bar", 3, 0, 0, md, NULL) > 0, "DUPNAMES matches bar");
        blen = sizeof(buf);
        CHECK(pcre2_substring_copy_byname(md, (PCRE2_SPTR)"v", buf, &blen) == 0 &&
              strcmp((const char *)buf, "bar") == 0, "DUPNAMES copy_byname resolves active branch");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        re = pcre2_compile((PCRE2_SPTR)"(a)(?<x>b)", PCRE2_ZERO_TERMINATED,
                           PCRE2_NO_AUTO_CAPTURE, &errcode, &erroff, NULL);
        CHECK(re != NULL && pcre2_pattern_info(re, PCRE2_INFO_CAPTURECOUNT, &cap_cnt) == 0 &&
              cap_cnt == 1 && pcre2_substring_number_from_name(re, (PCRE2_SPTR)"x") == 1,
              "NO_AUTO_CAPTURE skips bare group");
        pcre2_code_free(re);

        re = pcre2_compile((PCRE2_SPTR)"[]", PCRE2_ZERO_TERMINATED,
                           PCRE2_ALLOW_EMPTY_CLASS, &errcode, &erroff, NULL);
        CHECK(re != NULL, "ALLOW_EMPTY_CLASS compiles");
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(pcre2_match(re, (PCRE2_SPTR)"abc", 3, 0, 0, md, NULL) == PCRE2_ERROR_NOMATCH,
              "empty class matches nothing");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        re = pcre2_compile((PCRE2_SPTR)"abc", PCRE2_ZERO_TERMINATED,
                           PCRE2_ENDANCHORED, &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(pcre2_match(re, (PCRE2_SPTR)"xxabc", 5, 0, 0, md, NULL) == 1, "ENDANCHORED matches end");
        CHECK(pcre2_match(re, (PCRE2_SPTR)"xxabcy", 6, 0, 0, md, NULL) == PCRE2_ERROR_NOMATCH,
              "ENDANCHORED rejects trailing char");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        /* Embedded NUL bytes in binary pattern and subject */
        re = pcre2_compile((PCRE2_SPTR)"a\0b", 3, 0, &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(re != NULL && pcre2_match(re, (PCRE2_SPTR)"x\0a\0by", 6, 0, 0, md, NULL) == 1 &&
              pcre2_get_ovector_pointer(md)[0] == 2 && pcre2_get_ovector_pointer(md)[1] == 5,
              "embedded NUL byte matching");
        pcre2_match_data_free(md);
        pcre2_code_free(re);
    }

    /* 4. Custom allocator + compile/match contexts + heap-spill VM stress */
    {
        int calls = 0;
        pcre2_general_context *gc = pcre2_general_context_create(custom_alloc, custom_free, &calls);
        pcre2_compile_context *cc = pcre2_compile_context_create(gc);
        pcre2_match_context *mc = pcre2_match_context_create(gc);
        pcre2_code *re;
        pcre2_match_data *md;
        int rc;

        CHECK(pcre2_set_parens_nest_limit(cc, 4) == 0, "set_parens_nest_limit");
        re = pcre2_compile((PCRE2_SPTR)"((((((a))))))", PCRE2_ZERO_TERMINATED, 0,
                           &errcode, &erroff, cc);
        CHECK(re == NULL && errcode == DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP,
              "parens nest limit enforced");

        re = pcre2_compile((PCRE2_SPTR)"(a+)+b", PCRE2_ZERO_TERMINATED, 0,
                           &errcode, &erroff, cc);
        CHECK(re != NULL, "compile with custom cc");
        pcre2_set_match_limit(mc, 200);
        md = pcre2_match_data_create_from_pattern(re, gc);
        rc = pcre2_match(re, (PCRE2_SPTR)"aaaaaaaaaaaaaaaaaaaaaaaaac", PCRE2_ZERO_TERMINATED,
                         0, 0, md, mc);
        CHECK(rc == PCRE2_ERROR_MATCHLIMIT, "match limit triggered");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        /* Heap spill of backtrack stack (>64 frames) + state slab (>256 words) */
        re = pcre2_compile((PCRE2_SPTR)"(a|b){80}z", PCRE2_ZERO_TERMINATED, 0,
                           &errcode, &erroff, cc);
        CHECK(re != NULL, "heap-spill pattern compiles");
        md = pcre2_match_data_create_from_pattern(re, gc);
        {
            char subj[90];
            memset(subj, 'a', 80);
            subj[80] = 'z';
            subj[81] = '\0';
            rc = pcre2_match(re, (PCRE2_SPTR)subj, 81, 0, 0, md, NULL);
            CHECK(rc == 2, "heap-spill VM matches cleanly");
        }
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        pcre2_match_context_free(mc);
        pcre2_compile_context_free(cc);
        pcre2_general_context_free(gc);
        CHECK(calls > 0 && g_custom_live == 0, "custom allocator zero leaks");
    }

    /* 5. Bug-fix regression tests */
    {
        dg_pcre2_code *re;
        dg_regexp_error err;
        dg_regexp_match m;
        char *res;
        size_t rlen;

        /* Bug fix: empty subject replace must NOT return NULL */
        re = dg_regcompile("foo", 0, &err);
        res = dg_regreplace(re, "", DG_REGEXP_NT, "bar", 1, 0, &rlen);
        CHECK(res != NULL && rlen == 0 && res[0] == '\0', "empty subject replace returns empty string");
        dg_regstrfree(res);
        dg_regfree(re);

        /* Bug fix: NOTEMPTY must reject mid-string empty matches AND allow empty lookahead */
        re = dg_regcompile("a*", 0, &err);
        CHECK(dg_regsearch(re, "bba", 3, 0, DG_PCRE2_NOTEMPTY, &m) == 1 &&
              m.start[0] == 2 && m.end[0] == 3, "NOTEMPTY skips mid-string empty matches");
        dg_regfree(re);

        re = dg_regcompile("(?=)abc", 0, &err);
        CHECK(dg_regsearch(re, "abc", 3, 0, DG_PCRE2_NOTEMPTY, &m) == 1 &&
              m.start[0] == 0 && m.end[0] == 3, "NOTEMPTY does not break empty lookahead");
        dg_regfree(re);

        /* Bug fix: multiline ^ must NOT match after trailing newline */
        re = dg_regcompile("^", DG_PCRE2_MULTILINE, &err);
        {
            int hits = 0;
            int rc = dg_regfind_all(re, "abc\n", 4, 0, iter_counter, &hits);
            CHECK(rc == 1 && hits == 1, "multiline ^ does not match at trailing EOF after \\n");
        }
        dg_regfree(re);

        /* Bug fix: possessive quantifier (a|ab){2}+ == (?>(a|ab){2}) */
        re = dg_regcompile("(a|ab){2}+c", 0, &err);
        CHECK(dg_regsearch_cstr(re, "aabc", &m) == 0,
              "possessive {2}+ locks in 'aa' and does NOT backtrack after {2} succeeds");
        CHECK(dg_regsearch_cstr(re, "abac", &m) == 1 && m.start[0] == 0 && m.end[0] == 4,
              "possessive {2}+ backtracks internally during {2} to match abac");
        dg_regfree(re);

        re = dg_regcompile("(a|ab){2}c", 0, &err);
        CHECK(dg_regsearch_cstr(re, "aabc", &m) == 1 && m.start[0] == 0 && m.end[0] == 4,
              "non-possessive {2} backtracks to match aabc");
        dg_regfree(re);

        /* Bug fix: [\b] is backspace 0x08 inside character class */
        re = dg_regcompile("[\\b]+", 0, &err);
        CHECK(re != NULL, "[\\b] compiles inside class");
        CHECK(dg_regsearch(re, "x\x08\x08y", 4, 0, 0, &m) == 1 &&
              m.start[0] == 1 && m.end[0] == 3, "[\\b] matches 0x08");
        dg_regfree(re);

        /* Bug fix: \K reset match start + get_startchar */
        {
            pcre2_code *pk = pcre2_compile((PCRE2_SPTR)"foo\\Kbar", PCRE2_ZERO_TERMINATED,
                                           0, &errcode, &erroff, NULL);
            pcre2_match_data *md = pcre2_match_data_create_from_pattern(pk, NULL);
            int rc = pcre2_match(pk, (PCRE2_SPTR)"xxfoobar", PCRE2_ZERO_TERMINATED, 0, 0, md, NULL);
            PCRE2_SIZE *ov = pcre2_get_ovector_pointer(md);
            CHECK(rc == 1 && ov[0] == 5 && ov[1] == 8 && pcre2_get_startchar(md) == 2,
                  "\\K resets capture 0 start while preserving startchar");
            pcre2_match_data_free(md);
            pcre2_code_free(pk);
        }

        /* Compile error paths (also verifies zero leaks on error) */
        CHECK(dg_regcompile("a{9999999999}", 0, &err) == NULL &&
              err.code == DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG, "quantifier overflow rejected");
        CHECK(dg_regcompile("[z-a]", 0, &err) == NULL &&
              err.code == DG_PCRE2_ERROR_CLASS_RANGE_ORDER, "bad class range");
        CHECK(dg_regcompile("[[:bogus:]]", 0, &err) == NULL &&
              err.code == DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS, "unknown POSIX class");
        CHECK(dg_regcompile("(a)\\9", 0, &err) == NULL &&
              err.code == DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, "bad backref rejected");
        CHECK(dg_regcompile("(?<=a+)b", 0, &err) == NULL &&
              err.code == DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED, "unbounded lookbehind rejected");
        CHECK(dg_regcompile("(?<a1>x)(?<a1>y)", 0, &err) == NULL &&
              err.code == DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME, "dup name rejected without DUPNAMES");

        /* Bug fix: transparent (?#comment) before quantifier */
        re = dg_regcompile("a(?#comment)+", 0, &err);
        CHECK(re != NULL && dg_regsearch_cstr(re, "baaa", &m) == 1 &&
              m.start[0] == 1 && m.end[0] == 4, "comment before quantifier");
        dg_regfree(re);

        /* Bug fix: (?P=name) named backreference */
        re = dg_regcompile("(?P<tag>[a-z]+):(?P=tag)", 0, &err);
        CHECK(re != NULL && dg_regsearch_cstr(re, "abc:abc", &m) == 1, "(?P=name) backref");
        CHECK(dg_regsearch_cstr(re, "abc:abd", &m) == 0, "(?P=name) mismatch");
        dg_regfree(re);

        /* Bug fix: (a|\1)+ open capture backref */
        re = dg_regcompile("(a|\\1)+", 0, &err);
        CHECK(re != NULL && dg_regsearch_cstr(re, "aaa", &m) == 1 &&
              m.start[0] == 0 && m.end[0] == 3, "(a|\\1)+ open capture preserves previous");
        dg_regfree(re);

        /* Bug fix: lazy single-byte repeat OP_REPEAT_ANY */
        re = dg_regcompile("a.*?b", 0, &err);
        CHECK(re != NULL && dg_regsearch_cstr(re, "axxxbxxxb", &m) == 1 &&
              m.start[0] == 0 && m.end[0] == 5, "lazy .*? stops at first b");
        dg_regfree(re);

        /* Bug fix: POSIX classes via iterative binary search */
        re = dg_regcompile("^[[:xdigit:]]+$", 0, &err);
        CHECK(re != NULL && dg_regsearch_cstr(re, "DEADBEEF09", &m) == 1, "POSIX [:xdigit:]");
        CHECK(dg_regsearch_cstr(re, "DEADBEEFG", &m) == 0, "POSIX [:xdigit:] rejects G");
        dg_regfree(re);

        /* Bug fix: lookbehind positive & negative */
        re = dg_regcompile("(?<=foo|foobar)baz", 0, &err);
        CHECK(re != NULL && dg_regsearch_cstr(re, "foobarbaz", &m) == 1 &&
              m.start[0] == 6 && m.end[0] == 9, "variable bounded lookbehind");
        dg_regfree(re);

        /* High-level helpers: dg_regreplace_cb, dg_regsplit, dg_regescape */
        re = dg_regcompile("[a-z]+", 0, &err);
        res = dg_regreplace_cb(re, "ab 12 cd", DG_REGEXP_NT, upper_cb, NULL, 1, 0, &rlen);
        CHECK(res != NULL && strcmp(res, "AB 12 CD") == 0, "dg_regreplace_cb");
        dg_regstrfree(res);
        dg_regfree(re);

        re = dg_regcompile(",\\s*", 0, &err);
        {
            size_t cnt = 0;
            char **parts = dg_regsplit(re, "one, two,  three", DG_REGEXP_NT, 0, 0, &cnt);
            CHECK(parts != NULL && cnt == 3 &&
                  strcmp(parts[0], "one") == 0 &&
                  strcmp(parts[1], "two") == 0 &&
                  strcmp(parts[2], "three") == 0, "dg_regsplit");
            dg_regsplit_free(parts, cnt);
        }
        dg_regfree(re);

        res = dg_regescape("a+b*(c)?", DG_REGEXP_NT, &rlen);
        CHECK(res != NULL && strcmp(res, "a\\+b\\*\\(c\\)\\?") == 0, "dg_regescape");
        dg_regstrfree(res);

        /* Error message binary search & pcre2_config */
        {
            PCRE2_UCHAR ebuf[128];
            char vbuf[64];
            dg_pcre2_uint32 jit = 99;
            int elen = pcre2_get_error_message(PCRE2_ERROR_NOMATCH, ebuf, sizeof(ebuf));
            CHECK(elen > 0 && strcmp((const char *)ebuf, "no match") == 0, "error msg binary search");
            CHECK(pcre2_get_error_message(99999, ebuf, sizeof(ebuf)) == PCRE2_ERROR_BADDATA,
                  "unknown error code returns BADDATA");
            CHECK(pcre2_config(PCRE2_CONFIG_JIT, &jit) == 0 && jit == 0, "pcre2_config JIT");
            CHECK(pcre2_config(PCRE2_CONFIG_VERSION, vbuf) > 0 && strstr(vbuf, "dg") != NULL,
                  "pcre2_config VERSION");
        }
    }

    /* 6. Prefilter + OP_REPEAT speed sanity benchmark on 100 KB buffer */
    {
        size_t big_len = 100000;
        char *big = (char *)dbg_malloc(big_len + 1);
        dg_pcre2_code *re;
        dg_regexp_match m;
        clock_t t0, t1;
        int iter;

        memset(big, 'x', big_len);
        memcpy(big + 95000, "NEEDLE_1234567890_END", 21);
        big[big_len] = '\0';

        re = dg_regcompile("NEEDLE_\\d+_END", 0, NULL);
        t0 = clock();
        for (iter = 0; iter < 500; iter++) {
            int rc = dg_regsearch(re, big, big_len, 0, 0, &m);
            if (rc != 1 || m.start[0] != 95000 || m.end[0] != 95021) {
                g_fail++;
                break;
            }
        }
        t1 = clock();
        CHECK(m.start[0] == 95000 && m.end[0] == 95021, "100KB prefilter + repeat match");
        printf("Benchmark (500 x 100KB search): %.1f ms\n",
               (double)(t1 - t0) * 1000.0 / (double)CLOCKS_PER_SEC);

        dg_regfree(re);
        dbg_free(big);
    }

    /* 7. Standalone UTF-8 / UTF-16 / UTF-32 / wchar_t codec & validation tests */
    {
        /* "a" + U+00E9 (e-acute) + U+1F600 (grinning face emoji) + "z" */
        const unsigned char u8_sample[] = {
            'a', 0xC3, 0xA9, 0xF0, 0x9F, 0x98, 0x80, 'z', 0x00
        };
        const dg_pcre2_uchar16 u16_expected[] = {
            'a', 0x00E9U, 0xD83DU, 0xDE00U, 'z', 0x0000U
        };
        const dg_pcre2_uchar32 u32_expected[] = {
            'a', 0x00E9UL, 0x1F600UL, 'z', 0x0000UL
        };
        const unsigned char bad_overlong[] = { 0xC0, 0xAF, 0x00 };
        const unsigned char bad_surrogate[] = { 0xED, 0xA0, 0x80, 0x00 };
        const dg_pcre2_uchar16 bad_u16[] = { 'a', 0xD83DU, 'b', 0x0000U };
        size_t eoff = 99;
        dg_pcre2_uchar16 *u16_dyn;
        unsigned char *u8_back;
        dg_pcre2_uchar32 u32_buf[16];
        dg_pcre2_uchar16 u16_from_32[16];
        size_t len16 = 0, len8 = 0, len32 = 16, len16b = 16;
        wchar_t *wstr;
        char *wback;
        size_t wlen = 0, wblen = 0;

        CHECK(dg_utf8_validate(u8_sample, DG_PCRE2_ZERO_TERMINATED, NULL) == 0,
              "valid UTF-8 with BMP + 4-byte emoji");
        CHECK(dg_utf8_validate(bad_overlong, 2, &eoff) == DG_PCRE2_ERROR_UTF8_ERR && eoff == 0,
              "reject overlong UTF-8");
        CHECK(dg_utf8_validate(bad_surrogate, 3, &eoff) == DG_PCRE2_ERROR_UTF8_ERR && eoff == 0,
              "reject UTF-8 surrogate");
        CHECK(dg_utf16_validate(u16_expected, 5, NULL) == 0, "valid UTF-16 with surrogate pair");
        CHECK(dg_utf16_validate(bad_u16, 3, &eoff) == DG_PCRE2_ERROR_UTF16_ERR && eoff == 1,
              "reject lone UTF-16 high surrogate");

        u16_dyn = dg_utf8_to_utf16_alloc(u8_sample, DG_PCRE2_ZERO_TERMINATED, &len16, DG_UTF_STRICT);
        CHECK(u16_dyn != NULL && len16 == 5 &&
              memcmp(u16_dyn, u16_expected, 6 * sizeof(dg_pcre2_uchar16)) == 0,
              "dg_utf8_to_utf16_alloc exact match");

        /* Endian swap roundtrip */
        dg_utf16_swap_endian(u16_dyn, len16);
        u8_back = dg_utf16_to_utf8_alloc(u16_dyn, len16, &len8, DG_UTF_SWAP_ENDIAN);
        CHECK(u8_back != NULL && len8 == 8 && memcmp(u8_back, u8_sample, 9) == 0,
              "dg_utf16_to_utf8_alloc with SWAP_ENDIAN roundtrip");
        dg_utf_free(u8_back);
        dg_utf_free(u16_dyn);

        /* UTF-8 -> UTF-32 -> UTF-16 roundtrip */
        CHECK(dg_utf8_to_utf32(u8_sample, 8, u32_buf, &len32, DG_UTF_STRICT) == 0 &&
              len32 == 4 && memcmp(u32_buf, u32_expected, 5 * sizeof(dg_pcre2_uchar32)) == 0,
              "dg_utf8_to_utf32 exact match");
        CHECK(dg_utf32_to_utf16(u32_buf, len32, u16_from_32, &len16b, DG_UTF_STRICT) == 0 &&
              len16b == 5 && memcmp(u16_from_32, u16_expected, 6 * sizeof(dg_pcre2_uchar16)) == 0,
              "dg_utf32_to_utf16 exact match");

        /* Invalid UTF-8 replacement with U+FFFD */
        len16b = 16;
        CHECK(dg_utf8_to_utf16(bad_overlong, 2, u16_from_32, &len16b, DG_UTF_REPLACE_INVALID) == 0 &&
              len16b == 2 && u16_from_32[0] == 0xFFFDU && u16_from_32[1] == 0xFFFDU,
              "DG_UTF_REPLACE_INVALID emits U+FFFD");

        /* Cross-platform wchar_t roundtrip */
        wstr = dg_utf8_to_wstr_alloc((const char *)u8_sample, DG_PCRE2_ZERO_TERMINATED,
                                     &wlen, DG_UTF_STRICT);
        CHECK(wstr != NULL && wlen > 0, "dg_utf8_to_wstr_alloc");
        wback = dg_wstr_to_utf8_alloc(wstr, wlen, &wblen, DG_UTF_STRICT);
        CHECK(wback != NULL && wblen == 8 && memcmp(wback, u8_sample, 9) == 0,
              "dg_wstr_to_utf8_alloc roundtrip");
        dg_utf_free(wback);
        dg_utf_free(wstr);
    }

    /* 8. Native UTF-8 regex matching (PCRE2_UTF) */
    {
        pcre2_code *re;
        pcre2_match_data *md;
        PCRE2_SIZE *ov;
        int rc;
        /* "a" + e-acute (2B) + emoji U+1F600 (4B) + "b" = 4 codepoints, 8 bytes */
        const unsigned char subj_u8[] = {
            'a', 0xC3, 0xA9, 0xF0, 0x9F, 0x98, 0x80, 'b', 0x00
        };
        /* "Caf\xC3\xA9" vs "CAF\xC3\x89" */
        const unsigned char cafe_lo[] = { 'C', 'a', 'f', 0xC3, 0xA9, 0x00 };
        const unsigned char cafe_hi[] = { 'C', 'A', 'F', 0xC3, 0x89, 0x00 };
        /* Greek: Alpha-Lambda-Phi-Alpha vs alpha-lambda-phi-alpha */
        const unsigned char grk_hi[] = { 0xCE,0x91, 0xCE,0x9B, 0xCE,0xA6, 0xCE,0x91, 0x00 };
        const unsigned char grk_lo[] = { 0xCE,0xB1, 0xCE,0xBB, 0xCF,0x86, 0xCE,0xB1, 0x00 };
        /* Cyrillic: Privet upper vs lower */
        const unsigned char cyr_hi[] = { 0xD0,0x9F, 0xD0,0xA0, 0xD0,0x98, 0x00 };
        const unsigned char cyr_lo[] = { 0xD0,0xBF, 0xD1,0x80, 0xD0,0xB8, 0x00 };
        dg_pcre2_uint32 uni = 0;

        CHECK(pcre2_config(PCRE2_CONFIG_UNICODE, &uni) == 0 && uni == 1,
              "pcre2_config UNICODE == 1");

        /* Codepoint-aware .{4} matches 4 codepoints (8 bytes) */
        re = pcre2_compile((PCRE2_SPTR)"^.{4}$", PCRE2_ZERO_TERMINATED,
                           PCRE2_UTF, &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(re != NULL && pcre2_match(re, subj_u8, 8, 0, 0, md, NULL) == 1,
              "UTF-8 ^.{4}$ matches 4 multi-byte codepoints");
        /* Mid-codepoint startoffset must return BADUTFOFFSET */
        CHECK(pcre2_match(re, subj_u8, 8, 2, 0, md, NULL) == PCRE2_ERROR_BADUTFOFFSET,
              "UTF-8 mid-char startoffset returns BADUTFOFFSET");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        /* \x{1F600} + Unicode class range [\x{1F600}-\x{1F64F}] */
        re = pcre2_compile((PCRE2_SPTR)"[\\x{1F600}-\\x{1F64F}]", PCRE2_ZERO_TERMINATED,
                           PCRE2_UTF, &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        rc = pcre2_match(re, subj_u8, 8, 0, 0, md, NULL);
        ov = pcre2_get_ovector_pointer(md);
        CHECK(rc == 1 && ov[0] == 3 && ov[1] == 7, "UTF-8 Unicode range matches 4-byte emoji");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        /* Negated Unicode class [^e-acute]+ stops at e-acute */
        {
            const unsigned char pat_neg[] = { '[', '^', 0xC3, 0xA9, ']', '+', 0x00 };
            re = pcre2_compile(pat_neg, PCRE2_ZERO_TERMINATED, PCRE2_UTF, &errcode, &erroff, NULL);
            md = pcre2_match_data_create_from_pattern(re, NULL);
            rc = pcre2_match(re, subj_u8, 8, 0, 0, md, NULL);
            ov = pcre2_get_ovector_pointer(md);
            CHECK(rc == 1 && ov[0] == 0 && ov[1] == 1, "UTF-8 negated class stops at U+00E9");
            rc = pcre2_match(re, subj_u8, 8, 3, 0, md, NULL);
            CHECK(rc == 1 && ov[0] == 3 && ov[1] == 8, "UTF-8 negated class matches emoji + ASCII");
            pcre2_match_data_free(md);
            pcre2_code_free(re);
        }

        /* Unicode case folding: Latin-1, Greek, Cyrillic */
        re = pcre2_compile(cafe_lo, PCRE2_ZERO_TERMINATED, PCRE2_UTF | PCRE2_CASELESS,
                           &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(re != NULL && pcre2_match(re, cafe_hi, 5, 0, 0, md, NULL) == 1,
              "UTF-8 caseless Latin-1 Cafe");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        re = pcre2_compile(grk_lo, PCRE2_ZERO_TERMINATED, PCRE2_UTF | PCRE2_CASELESS,
                           &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(re != NULL && pcre2_match(re, grk_hi, 8, 0, 0, md, NULL) == 1,
              "UTF-8 caseless Greek Alpha");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        re = pcre2_compile(cyr_lo, PCRE2_ZERO_TERMINATED, PCRE2_UTF | PCRE2_CASELESS,
                           &errcode, &erroff, NULL);
        md = pcre2_match_data_create_from_pattern(re, NULL);
        CHECK(re != NULL && pcre2_match(re, cyr_hi, 6, 0, 0, md, NULL) == 1,
              "UTF-8 caseless Cyrillic");
        pcre2_match_data_free(md);
        pcre2_code_free(re);

        /* UTF-8 lookbehind with multi-byte character */
        {
            const unsigned char pat_lb[] = { '(', '?', '<', '=', 'a', 0xC3, 0xA9, ')', '.', 0x00 };
            re = pcre2_compile(pat_lb, PCRE2_ZERO_TERMINATED, PCRE2_UTF, &errcode, &erroff, NULL);
            md = pcre2_match_data_create_from_pattern(re, NULL);
            rc = pcre2_match(re, subj_u8, 8, 0, 0, md, NULL);
            ov = pcre2_get_ovector_pointer(md);
            CHECK(rc == 1 && ov[0] == 3 && ov[1] == 7, "UTF-8 lookbehind matches emoji after U+00E9");
            pcre2_match_data_free(md);
            pcre2_code_free(re);
        }

        /* UTF-8 caseless backreference */
        {
            const unsigned char subj_br[] = {
                0xCE,0xB1, 0xCE,0xBB, ':', 0xCE,0x91, 0xCE,0x9B, 0x00
            };
            re = pcre2_compile((PCRE2_SPTR)"([\\x{03B1}-\\x{03C9}]+):\\1", PCRE2_ZERO_TERMINATED,
                               PCRE2_UTF | PCRE2_CASELESS, &errcode, &erroff, NULL);
            md = pcre2_match_data_create_from_pattern(re, NULL);
            CHECK(re != NULL && pcre2_match(re, subj_br, 9, 0, 0, md, NULL) == 2,
                  "UTF-8 caseless Greek backreference");
            pcre2_match_data_free(md);
            pcre2_code_free(re);
        }
    }

    /* 9. PCRE2-16 API (UTF-16 patterns, surrogate-pair code-unit offsets, substitute_16) */
    {
        /* Pattern: "(?<emj>\\x{1F600})(?<word>[a-z]+)" in UTF-16 */
        dg_pcre2_uchar16 *pat16 = dg_utf8_to_utf16_alloc(
            (const unsigned char *)"(?<emj>\\x{1F600})(?<word>[a-z]+)",
            DG_PCRE2_ZERO_TERMINATED, NULL, DG_UTF_STRICT);
        /* Subject: "X" + U+00E9 + U+1F600 (2 u16 units!) + "hello!" */
        const dg_pcre2_uchar16 subj16[] = {
            'X', 0x00E9U, 0xD83DU, 0xDE00U, 'h', 'e', 'l', 'l', 'o', '!', 0x0000U
        };
        const dg_pcre2_uchar16 name_word[] = { 'w', 'o', 'r', 'd', 0x0000U };
        const dg_pcre2_uchar16 repl16[] = { '[', '$', '{', 'w', 'o', 'r', 'd', '}', ']', 0x0000U };
        dg_pcre2_uchar16 sub_buf[32];
        dg_pcre2_uchar16 out16[64];
        dg_pcre2_uchar16 err16[64];
        dg_pcre2_size slen, olen;
        pcre2_code_16 *re16;
        pcre2_code_16 *re16_copy;
        pcre2_match_data_16 *md16;
        PCRE2_SIZE *ov16;
        int rc;

        re16 = pcre2_compile_16(pat16, PCRE2_ZERO_TERMINATED, 0, &errcode, &erroff, NULL);
        CHECK(re16 != NULL && errcode == 100, "pcre2_compile_16");
        dg_utf_free(pat16);

        CHECK(pcre2_substring_number_from_name_16(re16, name_word) == 2,
              "pcre2_substring_number_from_name_16");

        md16 = pcre2_match_data_create_from_pattern_16(re16, NULL);
        CHECK(md16 != NULL && pcre2_get_ovector_count_16(md16) == 3,
              "pcre2_match_data_create_from_pattern_16");

        /* Start offset 3 lands on low surrogate 0xDE00 -> must return BADUTFOFFSET */
        CHECK(pcre2_match_16(re16, subj16, 10, 3, 0, md16, NULL) == PCRE2_ERROR_BADUTFOFFSET,
              "pcre2_match_16 rejects low-surrogate startoffset");

        rc = pcre2_match_16(re16, subj16, PCRE2_ZERO_TERMINATED, 0,
                            PCRE2_COPY_MATCHED_SUBJECT, md16, NULL);
        ov16 = pcre2_get_ovector_pointer_16(md16);
        /* Match starts at u16 offset 2 (after 'X' and U+00E9); emoji is [2..4), "hello" is [4..9) */
        CHECK(rc == 3 && ov16[0] == 2 && ov16[1] == 9 &&
              ov16[2] == 2 && ov16[3] == 4 &&
              ov16[4] == 4 && ov16[5] == 9 &&
              pcre2_get_startchar_16(md16) == 2,
              "pcre2_match_16 exact UTF-16 code-unit offsets across surrogate pair");

        slen = 32;
        CHECK(pcre2_substring_copy_byname_16(md16, name_word, sub_buf, &slen) == 0 &&
              slen == 5 && sub_buf[0] == 'h' && sub_buf[4] == 'o' && sub_buf[5] == 0,
              "pcre2_substring_copy_byname_16");

        /* pcre2_substitute_16 with overflow check + actual substitution */
        olen = 4;
        rc = pcre2_substitute_16(re16, subj16, 10, 0, PCRE2_SUBSTITUTE_OVERFLOW_LENGTH,
                                 NULL, NULL, repl16, PCRE2_ZERO_TERMINATED, out16, &olen);
        CHECK(rc == PCRE2_ERROR_NOMEMORY && olen == 11,
              "pcre2_substitute_16 overflow reports required UTF-16 units");

        olen = 64;
        rc = pcre2_substitute_16(re16, subj16, 10, 0, 0,
                                 NULL, NULL, repl16, PCRE2_ZERO_TERMINATED, out16, &olen);
        /* Result: "X" + U+00E9 + "[hello]!" = 10 UTF-16 code units */
        CHECK(rc == 1 && olen == 10 &&
              out16[0] == 'X' && out16[1] == 0x00E9U && out16[2] == '[' &&
              out16[3] == 'h' && out16[8] == ']' && out16[9] == '!' && out16[10] == 0,
              "pcre2_substitute_16 produces exact UTF-16 result");

        re16_copy = pcre2_code_copy_16(re16);
        CHECK(re16_copy != NULL && pcre2_substring_number_from_name_16(re16_copy, name_word) == 2,
              "pcre2_code_copy_16");
        pcre2_code_free_16(re16_copy);

        CHECK(pcre2_get_error_message_16(PCRE2_ERROR_NOMATCH, err16, 64) == 8 &&
              err16[0] == 'n' && err16[7] == 'h' && err16[8] == 0,
              "pcre2_get_error_message_16");

        pcre2_match_data_free_16(md16);
        pcre2_code_free_16(re16);
    }

    printf("Passed: %d, Failed: %d, Live allocs: %ld (total: %ld)\n",
           g_pass, g_fail, g_live_allocs, g_total_allocs);

    return (g_fail == 0 && g_live_allocs == 0 && g_custom_live == 0) ? 0 : 1;
}
