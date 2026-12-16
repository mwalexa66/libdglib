/******************************************************************************
 * stress_json.c — Valgrind-ready stress / regression harness for the JSON
 * SAX + DOM parser. Build with the real sbuf/dom or the audit stubs.
 *
 *   gcc -std=c89 -Wall -O0 -g -I. stress_json.c sbuf.c dom.c json.c -o stress_json
 *   valgrind --leak-check=full --show-leak-kinds=all ./stress_json
 ******************************************************************************/
#include "libdglib.h"
#include "json.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>

static int g_failures = 0;
static int g_sax_events = 0;

#define CHECK(cond, msg) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL: %s\n", msg); \
        g_failures++; \
    } \
} while (0)

static int on_any(void *ctx) { (void)ctx; g_sax_events++; return 0; }
static int on_key(void *ctx, const char *k, size_t n) { (void)ctx; (void)k; (void)n; g_sax_events++; return 0; }
static int on_str(void *ctx, const char *v, size_t n) { (void)ctx; (void)v; (void)n; g_sax_events++; return 0; }
static int on_num(void *ctx, const char *r, size_t n, double d, long i, int is_int) {
    (void)ctx; (void)r; (void)n; (void)d; (void)i; (void)is_int; g_sax_events++; return 0;
}
static int on_bool(void *ctx, int v) { (void)ctx; (void)v; g_sax_events++; return 0; }

static void test_sax(const char *json, int enc, int expect_ok)
{
    json_sax_callbacks cb;
    int rc;
    memset(&cb, 0, sizeof(cb));
    cb.on_object_start = on_any;
    cb.on_object_end   = on_any;
    cb.on_array_start  = on_any;
    cb.on_array_end    = on_any;
    cb.on_key          = on_key;
    cb.on_string       = on_str;
    cb.on_number       = on_num;
    cb.on_bool         = on_bool;
    cb.on_null         = on_any;

    g_sax_events = 0;
    rc = json_sax_parse_str(json, strlen(json), &cb, NULL, enc);
    if (expect_ok) {
        CHECK(rc == JSON_OK, json);
    } else {
        CHECK(rc < 0, json);
    }
}

static void test_dom(const char *json, int enc, int expect_ok)
{
    json_error err;
    dom_tree *doc;
    memset(&err, 0, sizeof(err));
    doc = json_parse_str(json, strlen(json), enc, &err);
    if (expect_ok) {
        CHECK(doc != NULL, json);
        if (doc) json_kill(doc);
    } else {
        CHECK(doc == NULL, json);
    }
}

int main(void)
{
    /* ---------- happy paths ---------- */
    test_sax("null", JSON_ENC_UTF8, 1);
    test_sax("true", JSON_ENC_UTF8, 1);
    test_sax("false", JSON_ENC_UTF8, 1);
    test_sax("0", JSON_ENC_UTF8, 1);
    test_sax("-0", JSON_ENC_UTF8, 1);
    test_sax("42", JSON_ENC_UTF8, 1);
    test_sax("-42", JSON_ENC_UTF8, 1);
    test_sax("3.14159", JSON_ENC_UTF8, 1);
    test_sax("1e10", JSON_ENC_UTF8, 1);
    test_sax("1E-5", JSON_ENC_UTF8, 1);
    test_sax("\"hello\"", JSON_ENC_UTF8, 1);
    test_sax("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", JSON_ENC_UTF8, 1);
    test_sax("\"\\u0041\\u00e9\"", JSON_ENC_UTF8, 1);
    test_sax("\"\\uD83D\\uDE00\"", JSON_ENC_UTF8, 1); /* emoji surrogate pair */
    test_sax("[]", JSON_ENC_UTF8, 1);
    test_sax("{}", JSON_ENC_UTF8, 1);
    test_sax("[1,2,3]", JSON_ENC_UTF8, 1);
    test_sax("{\"a\":1,\"b\":[true,null,\"x\"]}", JSON_ENC_UTF8, 1);
    test_sax("  \n\t { \"k\" : \"v\" }  ", JSON_ENC_UTF8, 1);

    /* UTF-8 */
    test_sax("\"café\"", JSON_ENC_UTF8, 1);
    test_sax("\"\xE2\x82\xAC\"", JSON_ENC_UTF8, 1); /* euro sign UTF-8 */

    /* AUTO mode with mixed / invalid sequences (the bug we fixed) */
    test_sax("\"\x80\"", JSON_ENC_AUTO, 1);          /* lone high byte → ANSI */
    test_sax("\"\xC3\x28\"", JSON_ENC_AUTO, 1);      /* invalid UTF-8, fallback */
    test_sax("\"\xE0\x80\x80\"", JSON_ENC_AUTO, 1);  /* overlong, fallback */

    /* ANSI / CP1252 */
    test_sax("\"\x80\"", JSON_ENC_ANSI, 1);          /* euro in CP1252 */
    test_sax("\"\x9F\"", JSON_ENC_ANSI, 1);

    /* ---------- error paths ---------- */
    test_sax("", JSON_ENC_UTF8, 0);
    test_sax("nul", JSON_ENC_UTF8, 0);
    test_sax("tru", JSON_ENC_UTF8, 0);
    test_sax("[1,2,]", JSON_ENC_UTF8, 0);
    test_sax("{\"a\"}", JSON_ENC_UTF8, 0);
    test_sax("{\"a\":}", JSON_ENC_UTF8, 0);
    test_sax("[1 2]", JSON_ENC_UTF8, 0);
    test_sax("01", JSON_ENC_UTF8, 0);
    test_sax("-01", JSON_ENC_UTF8, 0);
    test_sax("1.", JSON_ENC_UTF8, 0);
    test_sax("1e", JSON_ENC_UTF8, 0);
    test_sax("\"unterminated", JSON_ENC_UTF8, 0);
    test_sax("\"\\u12\"", JSON_ENC_UTF8, 0);
    test_sax("\"\\uD800\"", JSON_ENC_UTF8, 0);       /* lone high surrogate */
    test_sax("\"\\uDC00\"", JSON_ENC_UTF8, 0);       /* lone low surrogate */
    test_sax("\"\x01\"", JSON_ENC_UTF8, 0);          /* raw control */
    test_sax("{\"a\":1} extra", JSON_ENC_UTF8, 0);   /* trailing */
    test_sax("\"\xC3\"", JSON_ENC_UTF8, 0);          /* truncated UTF-8 strict */
    test_sax("\"\xE0\x80\x80\"", JSON_ENC_UTF8, 0);  /* overlong strict */

    /* DOM round-trips (basic; full tree fidelity needs real dom) */
    test_dom("null", JSON_ENC_UTF8, 1);
    test_dom("{\"x\":[1,2,3]}", JSON_ENC_UTF8, 1);
    test_dom("[true,false,null]", JSON_ENC_UTF8, 1);
    test_dom("bad", JSON_ENC_UTF8, 0);

    /* Deep nesting (stack growth) */
    {
        char deep[4096];
        size_t i, n = 200;
        for (i = 0; i < n; i++) deep[i] = '[';
        for (i = 0; i < n; i++) deep[n + i] = ']';
        deep[n*2] = 0;
        test_sax(deep, JSON_ENC_UTF8, 1);
    }

    /* Large string */
    {
        char *big = malloc(100000 + 3);
        if (big) {
            big[0] = '"';
            memset(big + 1, 'A', 100000);
            big[100001] = '"';
            big[100002] = 0;
            test_sax(big, JSON_ENC_UTF8, 1);
            free(big);
        }
    }

    printf("SAX/DOM stress finished. Failures: %d\n", g_failures);
    return g_failures ? 1 : 0;
}
