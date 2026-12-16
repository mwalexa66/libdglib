/*
 * Strict ANSI C89 unit and Valgrind heap-bounded stress test suite
 * for dggetopt.h / dggetopt.c (narrow, wide, reentrant, and GNU macro wrappers).
 */
#include "libdglib.h"
#include "dggetopt.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

static int wc_eq(const wchar_t *a, const wchar_t *b)
{
    size_t i = 0;
    if (a == NULL || b == NULL) {
        return (a == b) ? 1 : 0;
    }
    while (a[i] != (wchar_t)0 && b[i] != (wchar_t)0) {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return (a[i] == b[i]) ? 1 : 0;
}

static size_t wc_len(const wchar_t *s)
{
    size_t n = 0;
    while (s[n] != (wchar_t)0) {
        n++;
    }
    return n;
}

/* Duplicate argv onto exact-sized heap blocks so Valgrind catches any 1-byte overrun */
static char **dup_argv_a(int argc, const char * const *src)
{
    char **out;
    int i;
    out = (char **)malloc((size_t)(argc + 1) * sizeof(char *));
    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < argc; i++) {
        size_t len = strlen(src[i]) + 1;
        out[i] = (char *)malloc(len);
        memcpy(out[i], src[i], len);
    }
    out[argc] = NULL;
    return out;
}

static void free_argv_a(int argc, char **argv)
{
    int i;
    if (argv == NULL) {
        return;
    }
    for (i = 0; i < argc; i++) {
        free(argv[i]);
    }
    free(argv);
}

static wchar_t **dup_argv_w(int argc, const wchar_t * const *src)
{
    wchar_t **out;
    int i;
    out = (wchar_t **)malloc((size_t)(argc + 1) * sizeof(wchar_t *));
    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < argc; i++) {
        size_t len = wc_len(src[i]) + 1;
        out[i] = (wchar_t *)malloc(len * sizeof(wchar_t));
        memcpy(out[i], src[i], len * sizeof(wchar_t));
    }
    out[argc] = NULL;
    return out;
}

static void free_argv_w(int argc, wchar_t **argv)
{
    int i;
    if (argv == NULL) {
        return;
    }
    for (i = 0; i < argc; i++) {
        free(argv[i]);
    }
    free(argv);
}

/* =========================================================================
 * 1. Flag + shortopt unification, GNU wrapper macros, and val validation
 * ========================================================================= */
static void test_flag_and_val_rules(void)
{
    static int stack_enabled = 0;
    static int long_only_flag = 0;
    option opts[] = {
        {"help",      no_argument, 0,               'h', "Display help"},
        {"stack",     no_argument, &stack_enabled,  'k', "Test stack structure"},
        {"queue",     no_argument, 0,               'q', "Test queue structure"},
        {"long-only", no_argument, &long_only_flag,  0,  "Long-only boolean flag"},
        {"ext-code",  no_argument, 0,               256, "Long-only enum return"},
        {0, 0, 0, 0, 0}
    };
    const char *raw1[] = { "prog", "--stack", "--queue", "-h", "--long-only", "--ext-code" };
    const char *raw2[] = { "prog", "-k", "-q" };
    const char *raw3[] = { "prog", "--stack", "-k" };
    char **av;
    int c;
    int lidx;

    /* Test --stack -> sets stack_enabled=1 and returns 1 */
    av = dup_argv_a(6, raw1);
    getopt_init();
    opterr = 0;
    lidx = -1;
    c = getopt_long(6, av, "hkq", opts, &lidx);
    CHECK(c == 1 && stack_enabled == 1 && lidx == 1, "--stack sets flag and returns 1");
    c = getopt_long(6, av, "hkq", opts, &lidx);
    CHECK(c == 'q' && lidx == 2, "--queue returns 'q'");
    c = getopt_long(6, av, "hkq", opts, &lidx);
    CHECK(c == 'h' && lidx == 0, "-h returns 'h'");
    c = getopt_long(6, av, "hkq", opts, &lidx);
    CHECK(c == 0 && long_only_flag == 1 && lidx == 3, "--long-only (flag!=NULL, val=0) sets flag=1 and returns 0");
    c = getopt_long(6, av, "hkq", opts, &lidx);
    CHECK(c == 256 && lidx == 4, "--ext-code (val=256) returns 256");
    c = getopt_long(6, av, "hkq", opts, &lidx);
    CHECK(c == -1 && optind == 6, "end of args");
    free_argv_a(6, av);

    /* Test -k -> ALSO sets stack_enabled=1 and returns 1 */
    stack_enabled = 0;
    av = dup_argv_a(3, raw2);
    getopt_init();
    opterr = 0;
    lidx = -1;
    c = getopt_long(3, av, "hkq", opts, &lidx);
    CHECK(c == 1 && stack_enabled == 1 && lidx == 1, "-k sets stack_enabled and returns 1");
    c = getopt_long(3, av, "hkq", opts, &lidx);
    CHECK(c == 'q' && lidx == 2, "-q returns 'q'");
    c = getopt_long(3, av, "hkq", opts, &lidx);
    CHECK(c == -1, "end of raw2");
    free_argv_a(3, av);

    /* Short option in val ('k') missing from optstring ("hq") -> MUST return '?' for BOTH --stack and -k */
    stack_enabled = 0;
    av = dup_argv_a(3, raw3);
    getopt_init();
    opterr = 0;
    c = getopt_long(3, av, "hq", opts, NULL);
    CHECK(c == '?' && stack_enabled == 0 && optopt == 'k',
          "--stack fails with '?' when 'k' missing from optstring");
    c = getopt_long(3, av, "hq", opts, NULL);
    CHECK(c == '?' && stack_enabled == 0 && optopt == 'k',
          "-k fails with '?' when 'k' missing from optstring");
    free_argv_a(3, av);
}

/* =========================================================================
 * 2. Concatenated short options, repeated -I, GCC-style permutation, --
 * ========================================================================= */
static void test_concat_repeat_permute(void)
{
    const char *raw_concat[] = { "app", "-stf", "filename.txt", "-stfattached.txt" };
    const char *raw_gcc[] = {
        "file.exe", "file0.txt", "-t", "-I", "../src", "file1.txt",
        "-I/data", "-v", "-o", "newfile1.txt", "-", "--", "-literal", "file2.txt"
    };
    const char *includes[4];
    int inc_count = 0;
    int got_t = 0, got_v = 0;
    const char *out_file = NULL;
    char **av;
    int c;

    /* Concatenated -stf filename.txt and -stfattached.txt */
    av = dup_argv_a(4, raw_concat);
    getopt_init();
    opterr = 0;
    CHECK(getopt(4, av, "stf:") == 's', "cluster1 -s");
    CHECK(getopt(4, av, "stf:") == 't', "cluster1 -t");
    c = getopt(4, av, "stf:");
    CHECK(c == 'f' && optarg != NULL && strcmp(optarg, "filename.txt") == 0,
          "cluster1 -f filename.txt");
    CHECK(getopt(4, av, "stf:") == 's', "cluster2 -s");
    CHECK(getopt(4, av, "stf:") == 't', "cluster2 -t");
    c = getopt(4, av, "stf:");
    CHECK(c == 'f' && optarg != NULL && strcmp(optarg, "attached.txt") == 0,
          "cluster2 -fattached.txt");
    CHECK(getopt(4, av, "stf:") == -1, "cluster end");
    free_argv_a(4, av);

    /* GCC-style permutation + repeated -I + bare '-' + '--' + '-literal' */
    av = dup_argv_a(14, raw_gcc);
    getopt_init();
    opterr = 0;
    while ((c = getopt(14, av, "tvI:o:")) != -1) {
        switch (c) {
            case 't': got_t++; break;
            case 'v': got_v++; break;
            case 'I': if (inc_count < 4) includes[inc_count++] = optarg; break;
            case 'o': out_file = optarg; break;
            default:  CHECK(0, "unexpected option in gcc test"); break;
        }
    }
    CHECK(got_t == 1 && got_v == 1, "gcc -t and -v parsed");
    CHECK(inc_count == 2 && strcmp(includes[0], "../src") == 0 &&
          strcmp(includes[1], "/data") == 0, "repeated -I ../src and -I/data");
    CHECK(out_file != NULL && strcmp(out_file, "newfile1.txt") == 0, "gcc -o newfile1.txt");
    CHECK(14 - optind == 5, "5 non-option operands preserved");
    if (14 - optind == 5) {
        CHECK(strcmp(av[optind + 0], "file0.txt") == 0 &&
              strcmp(av[optind + 1], "file1.txt") == 0 &&
              strcmp(av[optind + 2], "-") == 0 &&
              strcmp(av[optind + 3], "-literal") == 0 &&
              strcmp(av[optind + 4], "file2.txt") == 0,
              "exact non-option operand order after permutation + --");
    }
    free_argv_a(14, av);
}

/* =========================================================================
 * 3. Optional args, prefix matching, ambiguity, errors, silent ':', long_only
 * ========================================================================= */
static void test_long_edge_cases_and_long_only(void)
{
    static int flag_v = 0;
    option opts[] = {
        {"verb",    no_argument,       0,       'v', "Exact short verb"},
        {"verbose", no_argument,       &flag_v,  0,  "Long verbose"},
        {"stack",   no_argument,       0,       'k', "Stack"},
        {"stats",   no_argument,       0,       's', "Stats"},
        {"debug",   optional_argument, 0,       'd', "Debug level"},
        {"output",  required_argument, 0,       'o', "Output path"},
        {0, 0, 0, 0, 0}
    };
    const char *raw1[] = {
        "p", "--verb", "--verbo", "--st", "--sta",
        "--debug=3", "--debug=", "--debug", "nonopt",
        "-d9", "-d", "nonopt2", "--output", "a.out", "--help=1", "--=bad", "--output"
    };
    const char *raw2[] = { "p", "-stack", "-output=foo.bin", "-ks", "-o", "bar.bin", "-bogus" };
    char **av;
    int c;

    av = dup_argv_a(17, raw1);
    getopt_init();
    opterr = 0;
    /* Exact match --verb beats prefix of --verbose */
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == 'v', "exact --verb wins");
    /* Unique prefix --verbo matches --verbose (flag!=NULL, val=0 -> sets flag=1 and returns 0) */
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == 0 && flag_v == 1, "unique prefix --verbo returns 0 and sets flag");
    /* Ambiguous --st (stack vs stats) */
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == '?', "ambiguous --st");
    /* Ambiguous --sta (stack vs stats) */
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == '?', "ambiguous --sta");
    /* Optional args */
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == 'd' && optarg != NULL && strcmp(optarg, "3") == 0, "--debug=3");
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == 'd' && optarg != NULL && strcmp(optarg, "") == 0, "--debug= empty string");
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == 'd' && optarg == NULL, "--debug without = leaves optarg NULL");
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == 'd' && optarg != NULL && strcmp(optarg, "9") == 0, "-d9 attached optional");
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == 'd' && optarg == NULL, "-d without attached arg");
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == 'o' && optarg != NULL && strcmp(optarg, "a.out") == 0, "--output a.out");
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == '?', "--help=1 unrecognized");
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == '?', "--=bad zero-len name rejected");
    /* Missing required arg in silent ':' mode returns ':' */
    c = getopt_long(17, av, ":vksd::o:", opts, NULL);
    CHECK(c == ':' && optopt == 'o', "missing required --output returns ':' in silent mode");
    CHECK(getopt_long(17, av, ":vksd::o:", opts, NULL) == -1, "end of raw1");
    CHECK(17 - optind == 2 && strcmp(av[optind], "nonopt") == 0 &&
          strcmp(av[optind + 1], "nonopt2") == 0, "nonopts preserved around optional args");
    free_argv_a(17, av);

    /* Test getopt_long_only: single-dash long opts + fallback to short cluster -ks + single error on -bogus */
    av = dup_argv_a(7, raw2);
    getopt_init();
    opterr = 0;
    CHECK(getopt_long_only(7, av, "vksd::o:", opts, NULL) == 'k', "long_only -stack");
    c = getopt_long_only(7, av, "vksd::o:", opts, NULL);
    CHECK(c == 'o' && optarg != NULL && strcmp(optarg, "foo.bin") == 0, "long_only -output=foo.bin");
    CHECK(getopt_long_only(7, av, "vksd::o:", opts, NULL) == 'k', "long_only cluster fallback -k");
    CHECK(getopt_long_only(7, av, "vksd::o:", opts, NULL) == 's', "long_only cluster fallback -s");
    c = getopt_long_only(7, av, "vksd::o:", opts, NULL);
    CHECK(c == 'o' && optarg != NULL && strcmp(optarg, "bar.bin") == 0, "long_only -o bar.bin");
    CHECK(getopt_long_only(7, av, "vksd::o:", opts, NULL) == '?', "long_only -bogus single '?'");
    CHECK(getopt_long_only(7, av, "vksd::o:", opts, NULL) == -1, "long_only end");
    free_argv_a(7, av);
}

/* =========================================================================
 * 4. Interleaved reentrant (_r) parsers
 * ========================================================================= */
static void test_reentrant_interleaved(void)
{
    const char *raw_a[] = { "a", "-x", "1", "posA", "-y" };
    const char *raw_b[] = { "b", "posB", "-mn", "2" };
    char **av_a = dup_argv_a(5, raw_a);
    char **av_b = dup_argv_a(4, raw_b);
    dg_getopt_data da;
    dg_getopt_data db;

    dg_getopt_init(&da);
    dg_getopt_init(&db);
    da.dg_opterr = 0;
    db.dg_opterr = 0;

    CHECK(dg_getopt_r(5, av_a, "x:y", &da) == 'x' && strcmp(da.dg_optarg, "1") == 0, "reentrant A -x 1");
    CHECK(dg_getopt_r(4, av_b, "mn:", &db) == 'm', "reentrant B -m");
    CHECK(dg_getopt_r(5, av_a, "x:y", &da) == 'y', "reentrant A -y");
    CHECK(dg_getopt_r(4, av_b, "mn:", &db) == 'n' && strcmp(db.dg_optarg, "2") == 0, "reentrant B -n 2");
    CHECK(dg_getopt_r(5, av_a, "x:y", &da) == -1 && strcmp(av_a[da.dg_optind], "posA") == 0, "reentrant A done");
    CHECK(dg_getopt_r(4, av_b, "mn:", &db) == -1 && strcmp(av_b[db.dg_optind], "posB") == 0, "reentrant B done");

    /* Reset via optind = 0 must preserve opterr == 0 */
    da.dg_optind = 0;
    CHECK(dg_getopt_r(5, av_a, "x:y", &da) == 'x' && da.dg_opterr == 0, "optind=0 reset preserves opterr");

    free_argv_a(5, av_a);
    free_argv_a(4, av_b);
}

/* =========================================================================
 * 5. Wide (wchar_t) full API test (global + reentrant + long_only_w)
 * ========================================================================= */
static void test_wide_api(void)
{
    static int stack_w = 0;
    static int long_only_w = 0;
    option_w opts_w[] = {
        {L"help",      no_argument,       0,            'h', L"Display wide help"},
        {L"stack",     no_argument,       &stack_w,     'k', L"Test stack (wide)"},
        {L"long-only", no_argument,       &long_only_w,  0,  L"Long-only wide flag"},
        {L"include",   required_argument, 0,            'I', L"Include directory"},
        {L"output",    required_argument, 0,            'o', L"Output file"},
        {0, 0, 0, 0, 0}
    };
    const wchar_t *raw_w[] = {
        L"prog.exe", L"in1.txt", L"-k", L"--long-only", L"-I", L"../src",
        L"-I/data", L"--output=caf\x00e9.out", L"in2.txt", L"--", L"-dash"
    };
    wchar_t **av_w = dup_argv_w(11, raw_w);
    const wchar_t *incs[2];
    int inc_n = 0;
    const wchar_t *out_w = NULL;
    int c;
    int lidx;

    getopt_init_w();
    opterr_w = 0;

    lidx = -1;
    c = getopt_long_w(11, av_w, L"hkI:o:", opts_w, &lidx);
    CHECK(c == 1 && stack_w == 1 && lidx == 1, "wide -k sets flag and returns 1");

    c = getopt_long_w(11, av_w, L"hkI:o:", opts_w, &lidx);
    CHECK(c == 0 && long_only_w == 1 && lidx == 2, "wide --long-only (flag!=NULL, val=0) sets flag=1 and returns 0");

    while ((c = getopt_long_w(11, av_w, L"hkI:o:", opts_w, &lidx)) != -1) {
        if (c == 'I' && inc_n < 2) {
            incs[inc_n++] = optarg_w;
        } else if (c == 'o') {
            out_w = optarg_w;
        } else {
            CHECK(0, "unexpected wide option");
        }
    }
    CHECK(inc_n == 2 && wc_eq(incs[0], L"../src") && wc_eq(incs[1], L"/data"),
          "wide repeated -I");
    CHECK(out_w != NULL && wc_eq(out_w, L"caf\x00e9.out"), "wide --output=unicode");
    CHECK(11 - optind_w == 3 &&
          wc_eq(av_w[optind_w + 0], L"in1.txt") &&
          wc_eq(av_w[optind_w + 1], L"in2.txt") &&
          wc_eq(av_w[optind_w + 2], L"-dash"),
          "wide permutation + -- preserved");
    free_argv_w(11, av_w);

    /* Wide long_only_r_w + missing shortopt validation */
    {
        const wchar_t *raw2[] = { L"w", L"-stack", L"-output=x.w" };
        wchar_t **av2 = dup_argv_w(3, raw2);
        dg_getopt_data_w dw;
        dg_getopt_init_w(&dw);
        dw.dg_opterr = 0;
        stack_w = 0;
        CHECK(dg_getopt_long_only_r_w(3, av2, L"hI:o:", opts_w, NULL, &dw) == '?' &&
              stack_w == 0, "wide -stack rejected when 'k' missing from optstring");
        dw.dg_optind = 0;
        CHECK(dg_getopt_long_only_r_w(3, av2, L"hkI:o:", opts_w, NULL, &dw) == 1 &&
              stack_w == 1, "wide long_only -stack sets flag");
        c = dg_getopt_long_only_r_w(3, av2, L"hkI:o:", opts_w, NULL, &dw);
        CHECK(c == 'o' && wc_eq(dw.dg_optarg, L"x.w"), "wide long_only -output=x.w");
        free_argv_w(3, av2);
    }
}

/* =========================================================================
 * 6. Auto-help printer & wide buffer formatter tests
 * ========================================================================= */
static void test_help_printers(void)
{
    static int flag_s = 0;
    option opts[] = {
        {"help",      no_argument,       0,       'h', "Display help\nSecond line"},
        {"stack",     no_argument,       &flag_s, 'k', "Test stack structure"},
        {"output",    required_argument, 0,       'o', "Write output file"},
        {"debug",     optional_argument, 0,       'd', "Enable debug"},
        {"very-long-option-name-exceeding-col-width", required_argument, 0, 0, "Wraps cleanly"},
        {0, 0, 0, 0, 0}
    };
    option_w opts_w[] = {
        {L"help",   no_argument,       0,       'h', L"Display help\nLine 2"},
        {L"stack",  no_argument,       &flag_s, 'k', L"Test stack"},
        {L"output", required_argument, 0,       'o', L"Output caf\x00e9"},
        {0, 0, 0, 0, 0}
    };
    FILE *fp;
    long sz;
    size_t req;
    wchar_t *wbuf;
    wchar_t tiny[8];

    fp = tmpfile();
    CHECK(fp != NULL, "tmpfile created");
    if (fp != NULL) {
        dg_getopt_print_help(fp, "mytool", "[OPTIONS] FILE...", opts);
        sz = ftell(fp);
        CHECK(sz > 100, "dg_getopt_print_help wrote formatted text");
        dg_getopt_print_help_w(fp, L"mytool_w", L"[OPTIONS] FILE...", opts_w);
        CHECK(ftell(fp) > sz + 60, "dg_getopt_print_help_w wrote UTF-8 formatted text");
        fclose(fp);
    }

    req = dg_getopt_format_help_w(NULL, 0, L"mytool_w", L"[OPTIONS]", opts_w);
    CHECK(req > 50, "dg_getopt_format_help_w dry-run sizing");
    wbuf = (wchar_t *)malloc((req + 1) * sizeof(wchar_t));
    if (wbuf != NULL) {
        size_t got = dg_getopt_format_help_w(wbuf, req + 1, L"mytool_w", L"[OPTIONS]", opts_w);
        CHECK(got == req && wc_len(wbuf) == req, "dg_getopt_format_help_w exact fill");
        free(wbuf);
    }
    /* Small buffer truncation safety */
    (void)dg_getopt_format_help_w(tiny, sizeof(tiny) / sizeof(tiny[0]), L"mytool_w", NULL, opts_w);
    CHECK(tiny[7] == (wchar_t)0 && wc_len(tiny) == 7, "dg_getopt_format_help_w safe truncation");
}

/* =========================================================================
 * 7. Valgrind stress test (2,500 narrow + 2,500 wide heap-exact parses)
 * ========================================================================= */
static void test_valgrind_stress(void)
{
    static int f_k = 0;
    option opts[] = {
        {"help",    no_argument,       0,    'h', "Help"},
        {"stack",   no_argument,       &f_k, 'k', "Stack"},
        {"include", required_argument, 0,    'I', "Include"},
        {"debug",   optional_argument, 0,    'd', "Debug"},
        {"out",     required_argument, 0,    'o', "Output"},
        {0, 0, 0, 0, 0}
    };
    option_w opts_w[] = {
        {L"help",    no_argument,       0,    'h', L"Help"},
        {L"stack",   no_argument,       &f_k, 'k', L"Stack"},
        {L"include", required_argument, 0,    'I', L"Include"},
        {L"debug",   optional_argument, 0,    'd', L"Debug"},
        {L"out",     required_argument, 0,    'o', L"Output"},
        {0, 0, 0, 0, 0}
    };
    const char *tpl_a[] = {
        "stress", "a.c", "-hk", "b.c", "-I", "/inc1", "-I/inc2",
        "--debug=2", "--out", "res.o", "c.c", "--", "-tail"
    };
    const wchar_t *tpl_w[] = {
        L"stress", L"a.c", L"-hk", L"b.c", L"-I", L"/inc1", L"-I/inc2",
        L"--debug=2", L"--out", L"res.o", L"c.c", L"--", L"-tail"
    };
    int iter;
    int stress_ok = 1;

    for (iter = 0; iter < 2500; iter++) {
        char **av = dup_argv_a(13, tpl_a);
        dg_getopt_data d;
        int c, cnt = 0;
        dg_getopt_init(&d);
        d.dg_opterr = 0;
        f_k = 0;
        while ((c = dg_getopt_long_r(13, av, "hkI:d::o:", opts, NULL, &d)) != -1) {
            cnt++;
        }
        if (cnt != 6 || f_k != 1 || (13 - d.dg_optind) != 4 ||
            strcmp(av[d.dg_optind + 0], "a.c") != 0 ||
            strcmp(av[d.dg_optind + 3], "-tail") != 0) {
            stress_ok = 0;
            free_argv_a(13, av);
            break;
        }
        free_argv_a(13, av);
    }
    CHECK(stress_ok, "2500x narrow heap-bounded stress loop");

    stress_ok = 1;
    for (iter = 0; iter < 2500; iter++) {
        wchar_t **av = dup_argv_w(13, tpl_w);
        dg_getopt_data_w dw;
        int c, cnt = 0;
        dg_getopt_init_w(&dw);
        dw.dg_opterr = 0;
        f_k = 0;
        while ((c = dg_getopt_long_r_w(13, av, L"hkI:d::o:", opts_w, NULL, &dw)) != -1) {
            cnt++;
        }
        if (cnt != 6 || f_k != 1 || (13 - dw.dg_optind) != 4 ||
            !wc_eq(av[dw.dg_optind + 0], L"a.c") ||
            !wc_eq(av[dw.dg_optind + 3], L"-tail")) {
            stress_ok = 0;
            free_argv_w(13, av);
            break;
        }
        free_argv_w(13, av);
    }
    CHECK(stress_ok, "2500x wide heap-bounded stress loop");
}

int main(void)
{
    test_flag_and_val_rules();
    test_concat_repeat_permute();
    test_long_edge_cases_and_long_only();
    test_reentrant_interleaved();
    test_wide_api();
    test_help_printers();
    test_valgrind_stress();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
