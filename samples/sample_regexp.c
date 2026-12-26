/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

/**
 * @file sample_regexp.c
 * @brief Beginner tutorial & PCRE2-comparable benchmark for @c dg_regexp.
 *
 * Demonstrates:
 *  - How to build a reusable compiled **regexp list** stored in a @c queue
 *    container with clean intrusive allocation and teardown.
 *  - Part 1: Single unified aviation Lat/Lon waypoint regex extracting two
 *            @c double coordinates `(lat, lon)` from all three Pascal/Delphi
 *            formats (PACOT `DDMM[NS]DDDMM[EW]`, short `DD[NS]DDD[EW]`, and
 *            NATrack `DD[MM]/DD`), verified across random generated pairs.
 *  - Part 2: Random email address list queued in a @c queue container,
 *            validated and split into `(user, domain, tld)` via regex.
 *  - Part 3: Random HTML link tags queued in a @c queue container, extracting
 *            `href`/`src` URLs and parsing RFC 3986 URI components
 *            `(scheme, host, port, path, query, fragment)` via regex.
 *  - Part 4: Head-to-head benchmark suite (compile with
 *            `-DUSE_SYSTEM_PCRE2 -lpcre2-8` on Linux to compare directly
 *            against system PCRE2 using the exact same source code!).
 */

#include "libdglib.h"
#include "queue.h"
#include "dgdatetime.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
 * Engine abstraction: default = libdglib dg_regexp; define USE_SYSTEM_PCRE2
 * to compile the exact same benchmark against system libpcre2-8!
 * ========================================================================== */
#ifdef USE_SYSTEM_PCRE2
#  define PCRE2_CODE_UNIT_WIDTH 8
#  include <pcre2.h>
#  define RE_ENGINE_NAME                     "system libpcre2-8"
#  define RE_CODE                            pcre2_code
#  define RE_MATCH_DATA                      pcre2_match_data
#  define RE_SPTR                            PCRE2_SPTR
#  define RE_UCHAR                           PCRE2_UCHAR
#  define RE_SIZE                            PCRE2_SIZE
#  define RE_UINT32                          uint32_t
#  define RE_ZERO_TERMINATED                 PCRE2_ZERO_TERMINATED
#  define RE_UNSET                           PCRE2_UNSET
#  define RE_ERROR_NOMATCH                   PCRE2_ERROR_NOMATCH
#  define RE_CASELESS                        PCRE2_CASELESS
#  define re_compile                         pcre2_compile
#  define re_code_free                       pcre2_code_free
#  define re_match_data_create_from_pattern  pcre2_match_data_create_from_pattern
#  define re_match_data_free                 pcre2_match_data_free
#  define re_match                           pcre2_match
#  define re_dfa_match                       pcre2_dfa_match
#  define re_get_ovector_pointer             pcre2_get_ovector_pointer
#  define re_get_error_message               pcre2_get_error_message
#else
#  include "regexp.h"
#  define RE_ENGINE_NAME                     "libdglib dg_regexp (VM + Lazy DFA)"
#  define RE_CODE                            dg_pcre2_code
#  define RE_MATCH_DATA                      dg_pcre2_match_data
#  define RE_SPTR                            dg_pcre2_sptr
#  define RE_UCHAR                           dg_pcre2_uchar
#  define RE_SIZE                            dg_pcre2_size
#  define RE_UINT32                          dg_pcre2_uint32
#  define RE_ZERO_TERMINATED                 DG_PCRE2_ZERO_TERMINATED
#  define RE_UNSET                           DG_PCRE2_UNSET
#  define RE_ERROR_NOMATCH                   DG_PCRE2_ERROR_NOMATCH
#  define RE_CASELESS                        DG_PCRE2_CASELESS
#  define re_compile                         dg_pcre2_compile
#  define re_code_free                       dg_pcre2_code_free
#  define re_match_data_create_from_pattern  dg_pcre2_match_data_create_from_pattern
#  define re_match_data_free                 dg_pcre2_match_data_free
#  define re_match                           dg_pcre2_match
#  define re_dfa_match                       dg_pcre2_dfa_match
#  define re_get_ovector_pointer             dg_pcre2_get_ovector_pointer
#  define re_get_error_message               dg_pcre2_get_error_message
#endif

#define BENCH_LATLON_N  10000
#define BENCH_EMAIL_N   10000
#define BENCH_HTML_N    10000
#define DEMO_QUEUE_N    40

/* Deterministic fast PRNG so dg_regexp vs PCRE2 benchmarks run identical inputs */
static unsigned long g_rng = 0x19892026UL;

static unsigned long next_rand(void)
{
    g_rng = g_rng * 1664525UL + 1013904223UL;
    return (g_rng >> 8) & 0x7FFFFFFFUL;
}

/* Safely copy a regex capture group [ov[2*g], ov[2*g+1]) into dst */
static int copy_group(const char *subject, const RE_SIZE *ov, int rc, int grp,
                      char *dst, size_t dst_size)
{
    RE_SIZE s;
    RE_SIZE e;
    size_t n;

    if (dst == NULL || dst_size == 0) {
        return 0;
    }
    dst[0] = '\0';
    if (grp < 0 || grp >= rc) {
        return 0;
    }
    s = ov[2 * grp];
    e = ov[2 * grp + 1];
    if (s == RE_UNSET || e == RE_UNSET || e < s) {
        return 0;
    }
    n = (size_t)(e - s);
    if (n >= dst_size) {
        n = dst_size - 1;
    }
    if (n > 0) {
        memcpy(dst, subject + s, n);
    }
    dst[n] = '\0';
    return 1;
}

/* Parse a fixed-length ASCII decimal slice without allocating */
static int parse_uint_span(const char *s, RE_SIZE start, RE_SIZE end)
{
    int val = 0;
    RE_SIZE i;

    for (i = start; i < end; i++) {
        val = val * 10 + (s[i] - '0');
    }
    return val;
}

/* ==========================================================================
 * Reusable Compiled Regexp List stored in a libdglib queue container
 * ========================================================================== */

typedef struct re_rule_node {
    const char *name;
    RE_CODE *code;
    RE_MATCH_DATA *mdata;
} re_rule_node;

static void free_re_rule_cb(void *ptr, void *user_ctx)
{
    re_rule_node *r = (re_rule_node *)ptr;

    (void)user_ctx;
    if (r == NULL) {
        return;
    }
    if (r->mdata != NULL) {
        re_match_data_free(r->mdata);
    }
    if (r->code != NULL) {
        re_code_free(r->code);
    }
    queue_freenode(r);
}

static re_rule_node *regexp_list_add(queue *q, const char *name,
                                     const char *pattern, RE_UINT32 opts)
{
    int errcode = 0;
    RE_SIZE erroff = 0;
    RE_CODE *code;
    RE_MATCH_DATA *mdata;
    re_rule_node *node;

    code = re_compile((RE_SPTR)pattern, RE_ZERO_TERMINATED, opts,
                      &errcode, &erroff, NULL);
    if (code == NULL) {
        RE_UCHAR ebuf[128];
        re_get_error_message(errcode, ebuf, sizeof(ebuf));
        fprintf(stderr, "Regex compile failed [%s] at offset %lu: %s\n",
                name, (unsigned long)erroff, (const char *)ebuf);
        return NULL;
    }

    mdata = re_match_data_create_from_pattern(code, NULL);
    if (mdata == NULL) {
        re_code_free(code);
        return NULL;
    }

    node = (re_rule_node *)queue_newnode((int)sizeof(re_rule_node));
    if (node == NULL) {
        re_match_data_free(mdata);
        re_code_free(code);
        return NULL;
    }
    node->name  = name;
    node->code  = code;
    node->mdata = mdata;

    queue_push(q, node);
    return node;
}

static re_rule_node *regexp_list_find(queue *q, const char *name)
{
    re_rule_node *r;

    if (q == NULL || name == NULL) {
        return NULL;
    }
    for (r = (re_rule_node *)queue_first(q); r != NULL; r = (re_rule_node *)queue_next(r)) {
        if (r->name != NULL && strcmp(r->name, name) == 0) {
            return r;
        }
    }
    return NULL;
}

/* ==========================================================================
 * PART 1: UNIFIED AVIATION LAT/LON REGEX (Matches all 3 Pascal formats!)
 *
 * Single unified pattern:
 *   ^(?:(\d{2})(\d{2})([NS])(\d{3})(\d{2})([EW])   # Case 0: PACOT DDMMNDDDMMW
 *      |(\d{2})([NS])(\d{2,3})([EW])               # Case 3: Short DDNDDDW
 *      |(\d{1,4})/(\d{1,3}))$                      # Case 2: NATrack DD[MM]/DD
 * ========================================================================== */

static const char *g_pat_latlon =
    "^(?:(\\d{2})(\\d{2})([NS])(\\d{3})(\\d{2})([EW])"
    "|(\\d{2})([NS])(\\d{2,3})([EW])"
    "|(\\d{1,4})/(\\d{1,3}))$";

static const char *g_pat_email =
    "^([A-Za-z0-9._%+-]+)@([A-Za-z0-9.-]+)\\.([A-Za-z]{2,})$";

static const char *g_pat_html_link =
    "<(?:a|link|img|script)\\b[^>]*\\b(?:href|src)\\s*=\\s*[\"']([^\"']+)[\"']";

static const char *g_pat_uri =
    "^([A-Za-z][A-Za-z0-9+.-]*):(?://([^/?#:]+)(?::(\\d+))?)?([^?#]*)(?:\\?([^#]*))?(?:#(.*))?$";

/* Extract (lat, lon) in decimal degrees using the single unified regex */
static int extract_latlon(re_rule_node *rule, const char *token, size_t len,
                          double *out_lat, double *out_lon, int *out_fmt)
{
    int rc;
    const RE_SIZE *ov;

    rc = re_match(rule->code, (RE_SPTR)token, (RE_SIZE)len, 0, 0, rule->mdata, NULL);
    if (rc < 0) {
        return 0;
    }
    ov = re_get_ovector_pointer(rule->mdata);

    /* Branch 1 (Case 0): DDMM[NS]DDDMM[EW] */
    if (rc > 6 && ov[2 * 1] != RE_UNSET) {
        int lat_d = parse_uint_span(token, ov[2 * 1], ov[2 * 1 + 1]);
        int lat_m = parse_uint_span(token, ov[2 * 2], ov[2 * 2 + 1]);
        char lat_s = token[ov[2 * 3]];
        int lon_d = parse_uint_span(token, ov[2 * 4], ov[2 * 4 + 1]);
        int lon_m = parse_uint_span(token, ov[2 * 5], ov[2 * 5 + 1]);
        char lon_s = token[ov[2 * 6]];

        *out_lat = (double)lat_d + ((double)lat_m / 60.0);
        *out_lon = (double)lon_d + ((double)lon_m / 60.0);
        if (lat_s == 'S') {
            *out_lat = -(*out_lat);
        }
        if (lon_s == 'W') {
            *out_lon = -(*out_lon);
        }
        if (out_fmt != NULL) {
            *out_fmt = 0;
        }
        return 1;
    }

    /* Branch 2 (Case 3): DD[NS]DDD[EW] */
    if (rc > 10 && ov[2 * 7] != RE_UNSET) {
        int lat_d = parse_uint_span(token, ov[2 * 7], ov[2 * 7 + 1]);
        char lat_s = token[ov[2 * 8]];
        int lon_d = parse_uint_span(token, ov[2 * 9], ov[2 * 9 + 1]);
        char lon_s = token[ov[2 * 10]];

        *out_lat = (lat_s == 'S') ? -(double)lat_d : (double)lat_d;
        *out_lon = (lon_s == 'W') ? -(double)lon_d : (double)lon_d;
        if (out_fmt != NULL) {
            *out_fmt = 3;
        }
        return 1;
    }

    /* Branch 3 (Case 2): NATrack DD[MM]/DD (West longitude convention) */
    if (rc > 12 && ov[2 * 11] != RE_UNSET) {
        RE_SIZE ls = ov[2 * 11];
        RE_SIZE le = ov[2 * 11 + 1];
        int lat_d;
        int lat_m = 0;
        int lon_d = parse_uint_span(token, ov[2 * 12], ov[2 * 12 + 1]);

        if ((le - ls) > 2) {
            lat_d = parse_uint_span(token, ls, ls + 2);
            lat_m = parse_uint_span(token, ls + 2, le);
        } else {
            lat_d = parse_uint_span(token, ls, le);
        }
        *out_lat = (double)lat_d + ((double)lat_m / 60.0);
        *out_lon = -(double)lon_d;
        if (out_fmt != NULL) {
            *out_fmt = 2;
        }
        return 1;
    }

    return 0;
}

typedef struct latlon_sample {
    char text[32];
    size_t len;
    double exp_lat;
    double exp_lon;
} latlon_sample;

static void gen_random_latlon(latlon_sample *out)
{
    unsigned long kind = next_rand() % 3UL;

    if (kind == 0) {
        /* Case 0: PACOT DDMM[NS]DDDMM[EW] */
        int ld = (int)(next_rand() % 89UL);
        int lm = (int)(next_rand() % 60UL);
        char ls = (next_rand() & 1UL) ? 'S' : 'N';
        int od = (int)(next_rand() % 179UL);
        int om = (int)(next_rand() % 60UL);
        char os = (next_rand() & 1UL) ? 'W' : 'E';

        sprintf(out->text, "%02d%02d%c%03d%02d%c", ld, lm, ls, od, om, os);
        out->exp_lat = (double)ld + ((double)lm / 60.0);
        out->exp_lon = (double)od + ((double)om / 60.0);
        if (ls == 'S') {
            out->exp_lat = -out->exp_lat;
        }
        if (os == 'W') {
            out->exp_lon = -out->exp_lon;
        }
    } else if (kind == 1) {
        /* Case 2: NATrack DD/DD or DDMM/DD */
        int ld = 10 + (int)(next_rand() % 70UL);
        int od = 10 + (int)(next_rand() % 60UL);
        if (next_rand() & 1UL) {
            int lm = (int)(next_rand() % 60UL);
            sprintf(out->text, "%02d%02d/%02d", ld, lm, od);
            out->exp_lat = (double)ld + ((double)lm / 60.0);
        } else {
            sprintf(out->text, "%02d/%02d", ld, od);
            out->exp_lat = (double)ld;
        }
        out->exp_lon = -(double)od;
    } else {
        /* Case 3: Short DD[NS]DDD[EW] */
        int ld = (int)(next_rand() % 89UL);
        char ls = (next_rand() & 1UL) ? 'S' : 'N';
        int od = (int)(next_rand() % 179UL);
        char os = (next_rand() & 1UL) ? 'W' : 'E';

        sprintf(out->text, "%02d%c%03d%c", ld, ls, od, os);
        out->exp_lat = (ls == 'S') ? -(double)ld : (double)ld;
        out->exp_lon = (os == 'W') ? -(double)od : (double)od;
    }
    out->len = strlen(out->text);
}

/* ==========================================================================
 * PART 2 & 3: RANDOM EMAIL & HTML LINK GENERATORS (stored in queue nodes)
 * ========================================================================== */

static void gen_random_email(char *buf, size_t cap, int force_valid)
{
    static const char *users[] = {
        "alex", "pilot.bkk", "ops_2026", "dev+ci", "nav.data", "admin99"
    };
    static const char *hosts[] = {
        "example", "airways.co", "libdglib", "mail.thai", "cloud-nav"
    };
    static const char *tlds[] = { "com", "org", "net", "th", "io", "aero" };

    (void)cap;
    if (force_valid || (next_rand() % 5UL) != 0UL) {
        sprintf(buf, "%s%lu@%s.%s",
                users[next_rand() % 6UL],
                next_rand() % 100UL,
                hosts[next_rand() % 5UL],
                tlds[next_rand() % 6UL]);
    } else {
        /* Deliberately invalid email formats */
        switch (next_rand() % 3UL) {
            case 0: sprintf(buf, "broken@@example.com"); break;
            case 1: sprintf(buf, "missing-tld@localhost"); break;
            default: sprintf(buf, "@nouser.org"); break;
        }
    }
}

static void gen_random_html_link(char *buf, size_t cap)
{
    static const char *schemes[] = { "https", "http" };
    static const char *hosts[]   = { "docs.example.com", "api.libdglib.org", "cdn.navdata.th", "files.local" };
    static const char *paths[]   = { "/guide/index.html", "/v2/route/vtbs", "/img/logo.png", "/css/theme.css" };
    static const char *queries[] = { "", "?lang=en&v=2", "?format=json", "?page=7" };
    static const char *frags[]   = { "", "#top", "#section-3", "#uri" };
    const char *sch = schemes[next_rand() % 2UL];
    const char *hst = hosts[next_rand() % 4UL];
    const char *pth = paths[next_rand() % 4UL];
    const char *qry = queries[next_rand() % 4UL];
    const char *frg = frags[next_rand() % 4UL];
    char port_str[16];
    unsigned long tag_kind = next_rand() % 4UL;

    (void)cap;
    if ((next_rand() % 3UL) == 0UL) {
        sprintf(port_str, ":%lu", 8000UL + (next_rand() % 900UL));
    } else {
        port_str[0] = '\0';
    }

    switch (tag_kind) {
        case 0:
            sprintf(buf, "<a class=\"nav\" href=\"%s://%s%s%s%s%s\">Go</a>",
                    sch, hst, port_str, pth, qry, frg);
            break;
        case 1:
            sprintf(buf, "<IMG src='%s://%s%s%s%s%s' alt='pic'>",
                    sch, hst, port_str, pth, qry, frg);
            break;
        case 2:
            sprintf(buf, "<link rel=\"stylesheet\" href=\"%s://%s%s%s%s%s\">",
                    sch, hst, port_str, pth, qry, frg);
            break;
        default:
            sprintf(buf, "<script src=\"%s://%s%s%s%s%s\"></script>",
                    sch, hst, port_str, pth, qry, frg);
            break;
    }
}

/* Helper to push a NUL-terminated string into an intrusive queue node */
static int queue_push_cstr(queue *q, const char *s)
{
    size_t len = strlen(s);
    char *node = (char *)queue_newnode((int)(len + 1));

    if (node == NULL) {
        return -1;
    }
    memcpy(node, s, len + 1);
    queue_push(q, node);
    return 0;
}

/* ==========================================================================
 * Public modular entry point
 * ========================================================================== */

int regexp_test(int argc, char *argv[])
{
    queue *re_list = NULL;
    queue *email_q = NULL;
    queue *html_q  = NULL;
    re_rule_node *re_latlon;
    re_rule_node *re_email;
    re_rule_node *re_hlink;
    re_rule_node *re_uri;

    dg_dt_u64 t0_ms, t0_us, dt_ms, dt_us;
    dg_dt_u64 b_t0_us;
    double ms_latlon   = 0.0;
    double ms_email    = 0.0;
    double ms_html     = 0.0;
    double ms_dfa_scan = 0.0;
    double ms_vm_scan  = 0.0;
    double ms_redos    = 0.0;
    int rc = 0;

    (void)argc;
    (void)argv;

    g_rng = 0x19892026UL;
    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    printf("Regex engine: %s\n\n", RE_ENGINE_NAME);

    /* Build a reusable compiled Regexp List inside a queue container */
    re_list = queue_init();
    if (re_list == NULL) {
        return -1;
    }
    re_latlon = regexp_list_add(re_list, "latlon",    g_pat_latlon,    0);
    re_email  = regexp_list_add(re_list, "email",     g_pat_email,     0);
    re_hlink  = regexp_list_add(re_list, "html_link", g_pat_html_link, RE_CASELESS);
    re_uri    = regexp_list_add(re_list, "uri",       g_pat_uri,       0);
    if (re_latlon == NULL || re_email == NULL || re_hlink == NULL || re_uri == NULL) {
        queue_kill(re_list, free_re_rule_cb, NULL);
        return -1;
    }
    printf("Compiled regexp list queued: %lu rules (lookup \"latlon\"=%s)\n\n",
           (unsigned long)re_list->count,
           regexp_list_find(re_list, "latlon") == re_latlon ? "OK" : "MISS");

    /* ======================================================================
     * PART 1: UNIFIED AVIATION LAT/LON REGEX (Random loop + accuracy check)
     * ====================================================================== */
    printf("=== Part 1: Unified Aviation Lat/Lon Waypoint Extractor ===\n");
    {
        latlon_sample *pool;
        size_t i;
        size_t ok_cnt = 0;
        size_t fail_cnt = 0;
        double lat = 0.0;
        double lon = 0.0;
        int fmt = -1;
        volatile double coord_sink = 0.0;

        pool = (latlon_sample *)malloc(BENCH_LATLON_N * sizeof(latlon_sample));
        if (pool == NULL) {
            rc = -1;
        } else {
            for (i = 0; i < BENCH_LATLON_N; i++) {
                gen_random_latlon(&pool[i]);
            }

            /* Show first 12 random waypoints & verify extracted (lat, lon) */
            for (i = 0; i < 12; i++) {
                int matched = extract_latlon(re_latlon, pool[i].text, pool[i].len,
                                             &lat, &lon, &fmt);
                printf("  [%2lu] %-13s (case %d) -> lat=%8.4f, lon=%9.4f (exp %8.4f, %9.4f) %s\n",
                       (unsigned long)(i + 1), pool[i].text, fmt,
                       lat, lon, pool[i].exp_lat, pool[i].exp_lon,
                       (matched && fabs(lat - pool[i].exp_lat) < 1e-6 &&
                        fabs(lon - pool[i].exp_lon) < 1e-6) ? "OK" : "FAIL");
            }

            /* Timed benchmark over all BENCH_LATLON_N random pairs */
            b_t0_us = dg_dt_tick_us64();
            for (i = 0; i < BENCH_LATLON_N; i++) {
                if (extract_latlon(re_latlon, pool[i].text, pool[i].len,
                                   &lat, &lon, NULL) &&
                    fabs(lat - pool[i].exp_lat) < 1e-6 &&
                    fabs(lon - pool[i].exp_lon) < 1e-6) {
                    ok_cnt++;
                    coord_sink += lat + lon;
                } else {
                    fail_cnt++;
                }
            }
            ms_latlon = (double)(dg_dt_tick_us64() - b_t0_us) / 1000.0;
            (void)coord_sink;
            free(pool);

            printf("Verified %lu/%d random Lat/Lon pairs (failures=%lu) in %.3f ms (%.0f matches/sec)\n\n",
                   (unsigned long)ok_cnt, BENCH_LATLON_N, (unsigned long)fail_cnt,
                   ms_latlon, ms_latlon > 0.0 ? ((double)BENCH_LATLON_N / (ms_latlon / 1000.0)) : 0.0);
            if (fail_cnt != 0) {
                rc = -1;
            }
        }
    }

    /* ======================================================================
     * PART 2: RANDOM EMAIL LIST IN QUEUE CONTAINER
     * ====================================================================== */
    if (rc == 0) {
        char buf[128];
        size_t i;
        size_t valid_cnt = 0;
        size_t invalid_cnt = 0;
        size_t shown = 0;
        char *item;
        char (*bench_emails)[64];

        printf("=== Part 2: Random Email Validation Queue ===\n");
        email_q = queue_init();
        if (email_q == NULL) {
            rc = -1;
        } else {
            for (i = 0; i < DEMO_QUEUE_N; i++) {
                gen_random_email(buf, sizeof(buf), 0);
                if (queue_push_cstr(email_q, buf) != 0) {
                    rc = -1;
                    break;
                }
            }
            while ((item = (char *)queue_pop(email_q)) != NULL) {
                int mrc = re_match(re_email->code, (RE_SPTR)item,
                                   (RE_SIZE)strlen(item), 0, 0, re_email->mdata, NULL);
                if (mrc >= 0) {
                    valid_cnt++;
                    if (shown < 10) {
                        const RE_SIZE *ov = re_get_ovector_pointer(re_email->mdata);
                        char usr[48], dom[48], tld[16];
                        copy_group(item, ov, mrc, 1, usr, sizeof(usr));
                        copy_group(item, ov, mrc, 2, dom, sizeof(dom));
                        copy_group(item, ov, mrc, 3, tld, sizeof(tld));
                        printf("  [VALID  ] %-30s -> user=\"%s\", host=\"%s\", tld=\"%s\"\n",
                               item, usr, dom, tld);
                        shown++;
                    }
                } else {
                    invalid_cnt++;
                    if (shown < 10) {
                        printf("  [INVALID] %-30s -> rejected\n", item);
                        shown++;
                    }
                }
                queue_freenode(item);
            }
            queue_kill(email_q, queue_freenode_cb, NULL);
            email_q = NULL;

            /* Email benchmark (BENCH_EMAIL_N pre-generated addresses) */
            bench_emails = (char (*)[64])malloc(BENCH_EMAIL_N * 64);
            if (bench_emails != NULL) {
                size_t b_valid = 0;
                for (i = 0; i < BENCH_EMAIL_N; i++) {
                    gen_random_email(bench_emails[i], 64, 0);
                }
                b_t0_us = dg_dt_tick_us64();
                for (i = 0; i < BENCH_EMAIL_N; i++) {
                    if (re_match(re_email->code, (RE_SPTR)bench_emails[i],
                                 (RE_SIZE)strlen(bench_emails[i]), 0, 0,
                                 re_email->mdata, NULL) >= 0) {
                        b_valid++;
                    }
                }
                ms_email = (double)(dg_dt_tick_us64() - b_t0_us) / 1000.0;
                free(bench_emails);
                printf("Queue demo: %lu valid, %lu invalid | Bench (%d emails, %lu valid): %.3f ms (%.0f matches/sec)\n\n",
                       (unsigned long)valid_cnt, (unsigned long)invalid_cnt,
                       BENCH_EMAIL_N, (unsigned long)b_valid, ms_email,
                       ms_email > 0.0 ? ((double)BENCH_EMAIL_N / (ms_email / 1000.0)) : 0.0);
            }
        }
    }

    /* ======================================================================
     * PART 3: RANDOM HTML LINKS QUEUE -> EXTRACT URL & PARSE URI COMPONENTS
     * ====================================================================== */
    if (rc == 0) {
        char buf[256];
        size_t i;
        size_t parsed_ok = 0;
        size_t shown = 0;
        char *tag;
        char (*bench_tags)[160];

        printf("=== Part 3: Random HTML Links Queue & Regex URI Parser ===\n");
        html_q = queue_init();
        if (html_q == NULL) {
            rc = -1;
        } else {
            for (i = 0; i < DEMO_QUEUE_N; i++) {
                gen_random_html_link(buf, sizeof(buf));
                if (queue_push_cstr(html_q, buf) != 0) {
                    rc = -1;
                    break;
                }
            }
            while ((tag = (char *)queue_pop(html_q)) != NULL) {
                int lrc = re_match(re_hlink->code, (RE_SPTR)tag,
                                   (RE_SIZE)strlen(tag), 0, 0, re_hlink->mdata, NULL);
                if (lrc >= 2) {
                    const RE_SIZE *lov = re_get_ovector_pointer(re_hlink->mdata);
                    char url[160];
                    if (copy_group(tag, lov, lrc, 1, url, sizeof(url))) {
                        int urc = re_match(re_uri->code, (RE_SPTR)url,
                                           (RE_SIZE)strlen(url), 0, 0, re_uri->mdata, NULL);
                        if (urc >= 0) {
                            parsed_ok++;
                            if (shown < 8) {
                                const RE_SIZE *uov = re_get_ovector_pointer(re_uri->mdata);
                                char sch[16], hst[48], prt[12], pth[48], qry[32], frg[24];
                                copy_group(url, uov, urc, 1, sch, sizeof(sch));
                                copy_group(url, uov, urc, 2, hst, sizeof(hst));
                                copy_group(url, uov, urc, 3, prt, sizeof(prt));
                                copy_group(url, uov, urc, 4, pth, sizeof(pth));
                                copy_group(url, uov, urc, 5, qry, sizeof(qry));
                                copy_group(url, uov, urc, 6, frg, sizeof(frg));
                                printf("  [%lu] %s\n", (unsigned long)(shown + 1), url);
                                printf("      scheme=%s host=%s port=%s path=%s query=%s frag=%s\n",
                                       sch, hst, prt[0] ? prt : "-", pth,
                                       qry[0] ? qry : "-", frg[0] ? frg : "-");
                                shown++;
                            }
                        }
                    }
                }
                queue_freenode(tag);
            }
            queue_kill(html_q, queue_freenode_cb, NULL);
            html_q = NULL;

            /* HTML link + URI benchmark (BENCH_HTML_N pairs = 20,000 regex execs) */
            bench_tags = (char (*)[160])malloc(BENCH_HTML_N * 160);
            if (bench_tags != NULL) {
                size_t b_uri_ok = 0;
                for (i = 0; i < BENCH_HTML_N; i++) {
                    gen_random_html_link(bench_tags[i], 160);
                }
                b_t0_us = dg_dt_tick_us64();
                for (i = 0; i < BENCH_HTML_N; i++) {
                    int lrc = re_match(re_hlink->code, (RE_SPTR)bench_tags[i],
                                       (RE_SIZE)strlen(bench_tags[i]), 0, 0,
                                       re_hlink->mdata, NULL);
                    if (lrc >= 2) {
                        const RE_SIZE *lov = re_get_ovector_pointer(re_hlink->mdata);
                        RE_SIZE us = lov[2];
                        RE_SIZE ue = lov[3];
                        if (us != RE_UNSET && ue != RE_UNSET && ue >= us) {
                            if (re_match(re_uri->code, (RE_SPTR)(bench_tags[i] + us),
                                         ue - us, 0, 0, re_uri->mdata, NULL) >= 0) {
                                b_uri_ok++;
                            }
                        }
                    }
                }
                ms_html = (double)(dg_dt_tick_us64() - b_t0_us) / 1000.0;
                free(bench_tags);
                printf("Queue demo: %lu/%d URIs parsed | Bench (%d tags -> %lu URIs): %.3f ms (%.0f pairs/sec)\n\n",
                       (unsigned long)parsed_ok, DEMO_QUEUE_N,
                       BENCH_HTML_N, (unsigned long)b_uri_ok, ms_html,
                       ms_html > 0.0 ? ((double)BENCH_HTML_N / (ms_html / 1000.0)) : 0.0);
            }
        }
    }

    /* Cleanly destroy the compiled regexp list queue */
    queue_kill(re_list, free_re_rule_cb, NULL);

    /* ======================================================================
     * PART 4: LAZY DFA ENGINE SHOWCASE (64 KB Multi-Alt Scan + ReDoS Proof)
     * ====================================================================== */
    if (rc == 0) {
        static const char *pat_log = "(?:ERROR|WARN|FATAL|CRITICAL)\\s*\\[[A-Z0-9_-]+\\]:\\s+\\d{3,5}";
        static const char *pat_redos1 = "^(a+)+b$";
        static const char *pat_redos2 =
            "a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?a?"
            "aaaaaaaaaaaaaaaaaaaaaaaaaaaa";
        int ec = 0;
        RE_SIZE eo = 0;
        RE_CODE *c_log;
        RE_CODE *c_r1;
        RE_CODE *c_r2;
        RE_MATCH_DATA *md_log;
        RE_MATCH_DATA *md_r1;
        RE_MATCH_DATA *md_r2;
        int ws[128];

        printf("=== Part 4: Lazy DFA State Engine (Large Scan & ReDoS Immunity) ===\n");
        c_log = re_compile((RE_SPTR)pat_log, RE_ZERO_TERMINATED, 0, &ec, &eo, NULL);
        c_r1  = re_compile((RE_SPTR)pat_redos1, RE_ZERO_TERMINATED, 0, &ec, &eo, NULL);
        c_r2  = re_compile((RE_SPTR)pat_redos2, RE_ZERO_TERMINATED, 0, &ec, &eo, NULL);
        if (c_log != NULL && c_r1 != NULL && c_r2 != NULL) {
            const size_t log_sz = 65536;
            char *logbuf = (char *)malloc(log_sz + 64);
            md_log = re_match_data_create_from_pattern(c_log, NULL);
            md_r1  = re_match_data_create_from_pattern(c_r1, NULL);
            md_r2  = re_match_data_create_from_pattern(c_r2, NULL);

            if (logbuf != NULL && md_log != NULL && md_r1 != NULL && md_r2 != NULL) {
                const char *needle = "CRITICAL [NAV-E6B]: 40412";
                size_t nlen = strlen(needle);
                size_t k;
                int iters = 200;
                int hits_dfa = 0;
                int hits_vm = 0;
                int r1_rc, r2_rc;
                char evil1[64];
                char evil2[40];

                /* Fill 64 KB buffer with realistic log lines (near-misses) and match near end */
                {
                    static const char *log_lines[] = {
                        "INFO [SYS-01]: ok\n",
                        "WARN [NET-02]: retry\n",
                        "ERROR [DISK-3]: busy\n",
                        "FATAL [MEM-04]: none\n",
                        "CRITICAL [CPU]: idle\n"
                    };
                    size_t off = 0;
                    size_t li = 0;
                    while (off < log_sz) {
                        const char *line = log_lines[li++ % 5];
                        size_t ll = strlen(line);
                        if (off + ll > log_sz) {
                            ll = log_sz - off;
                        }
                        memcpy(logbuf + off, line, ll);
                        off += ll;
                    }
                    memcpy(logbuf + (log_sz - 128), needle, nlen);
                    logbuf[log_sz] = '\0';
                }

                /* Warm up Lazy DFA states, then benchmark 200 x 64 KB = 12.8 MB scan */
                re_dfa_match(c_log, (RE_SPTR)logbuf, (RE_SIZE)log_sz, 0, 0, md_log, NULL, ws, 128);
                b_t0_us = dg_dt_tick_us64();
                for (k = 0; k < (size_t)iters; k++) {
                    if (re_dfa_match(c_log, (RE_SPTR)logbuf, (RE_SIZE)log_sz, 0, 0,
                                     md_log, NULL, ws, 128) >= 0) {
                        hits_dfa++;
                    }
                }
                ms_dfa_scan = (double)(dg_dt_tick_us64() - b_t0_us) / 1000.0;

                /* Compare against pure backtracking VM on the exact same 12.8 MB scan */
                b_t0_us = dg_dt_tick_us64();
                for (k = 0; k < (size_t)iters; k++) {
#ifdef USE_SYSTEM_PCRE2
                    if (re_match(c_log, (RE_SPTR)logbuf, (RE_SIZE)log_sz, 0, 0, md_log, NULL) >= 0) {
                        hits_vm++;
                    }
#else
                    if (re_match(c_log, (RE_SPTR)logbuf, (RE_SIZE)log_sz, 0,
                                 DG_PCRE2_NO_DFA, md_log, NULL) >= 0) {
                        hits_vm++;
                    }
#endif
                }
                ms_vm_scan = (double)(dg_dt_tick_us64() - b_t0_us) / 1000.0;

#ifndef USE_SYSTEM_PCRE2
                {
                    dg_pcre2_uint32 dfa_ok = 0, dfa_states = 0;
                    dg_pcre2_pattern_info(c_log, DG_PCRE2_INFO_DFA_ELIGIBLE, &dfa_ok);
                    dg_pcre2_pattern_info(c_log, DG_PCRE2_INFO_DFA_STATES, &dfa_states);
                    printf("  64 KB x %d multi-alt log scan (12.8 MB) | DFA eligible=%u, cached states=%u\n",
                           iters, (unsigned)dfa_ok, (unsigned)dfa_states);
                }
#endif
                printf("    Lazy DFA (%d/%d hits): %8.3f ms (%.1f MB/s)\n",
                       hits_dfa, iters, ms_dfa_scan,
                       ms_dfa_scan > 0.0 ? (((double)log_sz * iters / (1024.0 * 1024.0)) / (ms_dfa_scan / 1000.0)) : 0.0);
                printf("    VM only  (%d/%d hits): %8.3f ms (%.1f MB/s) | Speedup: %.2fx\n",
                       hits_vm, iters, ms_vm_scan,
                       ms_vm_scan > 0.0 ? (((double)log_sz * iters / (1024.0 * 1024.0)) / (ms_vm_scan / 1000.0)) : 0.0,
                       ms_dfa_scan > 0.0 ? (ms_vm_scan / ms_dfa_scan) : 0.0);

                /* ReDoS Torture 1: ^(a+)+b$ against 40 'a's + 'c' (would take 2^40 in naive VM!) */
                memset(evil1, 'a', 40);
                evil1[40] = 'c';
                evil1[41] = '\0';

                /* ReDoS Torture 2: a?^28 a^28 against 28 'a's (classic Cox/RE2 benchmark) */
                memset(evil2, 'a', 28);
                evil2[28] = '\0';

                b_t0_us = dg_dt_tick_us64();
                r1_rc = re_match(c_r1, (RE_SPTR)evil1, 41, 0, 0, md_r1, NULL);
                r2_rc = re_match(c_r2, (RE_SPTR)evil2, 28, 0, 0, md_r2, NULL);
                ms_redos = (double)(dg_dt_tick_us64() - b_t0_us) / 1000.0;

                printf("  ReDoS 1: ^(a+)+b$ on 'a'*40+'c' -> rc=%d (expected NOMATCH=%d) %s\n",
                       r1_rc, (int)RE_ERROR_NOMATCH,
                       (r1_rc == (int)RE_ERROR_NOMATCH) ? "OK" : "FAIL");
                printf("  ReDoS 2: a?^28 a^28 on 'a'*28   -> rc=%d (expected MATCH>=1)   %s | total=%.3f ms\n\n",
                       r2_rc, (r2_rc >= 1) ? "OK" : "FAIL", ms_redos);
                if (r1_rc != (int)RE_ERROR_NOMATCH || r2_rc < 1) {
                    rc = -1;
                }
            }
            free(logbuf);
            re_match_data_free(md_log);
            re_match_data_free(md_r1);
            re_match_data_free(md_r2);
        }
        re_code_free(c_log);
        re_code_free(c_r1);
        re_code_free(c_r2);
    }

    /* ======================================================================
     * PART 5: BENCHMARK SUMMARY (Directly comparable with -DUSE_SYSTEM_PCRE2)
     * ====================================================================== */
    printf("=== Part 5: Benchmark Summary (%s) ===\n", RE_ENGINE_NAME);
    printf("  1. Unified Lat/Lon (%d matches)  : %8.3f ms\n", BENCH_LATLON_N, ms_latlon);
    printf("  2. Email validator (%d matches)  : %8.3f ms\n", BENCH_EMAIL_N,  ms_email);
    printf("  3. HTML link + URI (%d pairs)    : %8.3f ms\n", BENCH_HTML_N,   ms_html);
    printf("  4. 12.8 MB Log Scan (Lazy DFA)      : %8.3f ms (vs VM %.3f ms)\n", ms_dfa_scan, ms_vm_scan);
    printf("  5. ReDoS Torture (a+)+b & a?^28a^28 : %8.3f ms\n", ms_redos);

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] regexp_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return regexp_test(argc, argv);
}
#endif
