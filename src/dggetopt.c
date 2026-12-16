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
 *
 ******************************************************************************/

/**
 * @file dggetopt.c
 * @brief Portable ANSI C89 GNU-compatible command-line parser implementation.
 *
 * Zero heap allocations, zero dependency on <wchar.h> or POSIX extensions,
 * ignores POSIXLY_CORRECT, and supports both narrow (char) and wide (wchar_t)
 * argv parsing in global and reentrant (_r) modes.
 */

#define DG_GETOPT_NO_GNU_COMPAT
#include "libdglib.h"
#include "dggetopt.h"
#include <string.h>

/****************************************************************************
 * Default global parser states (accessed via DLL-safe accessor functions)
 ****************************************************************************/
static dg_getopt_data   g_dg_getopt_state;
static dg_getopt_data_w g_dg_getopt_state_w;

dg_getopt_data EXPORT *dg_getopt_global_state(void)
{
    if (!g_dg_getopt_state.initialized) {
        dg_getopt_init(&g_dg_getopt_state);
    }
    return &g_dg_getopt_state;
}

dg_getopt_data_w EXPORT *dg_getopt_global_state_w(void)
{
    if (!g_dg_getopt_state_w.initialized) {
        dg_getopt_init_w(&g_dg_getopt_state_w);
    }
    return &g_dg_getopt_state_w;
}

void EXPORT dg_getopt_init(dg_getopt_data *d)
{
    if (d == NULL) {
        d = &g_dg_getopt_state;
    }
    d->dg_optarg       = NULL;
    d->dg_optind       = 1;
    d->dg_opterr       = 1;
    d->dg_optopt       = 0;
    d->initialized  = 1;
    d->nextchar     = NULL;
    d->first_nonopt = 1;
    d->last_nonopt  = 1;
}

void EXPORT dg_getopt_init_w(dg_getopt_data_w *d)
{
    if (d == NULL) {
        d = &g_dg_getopt_state_w;
    }
    d->dg_optarg       = NULL;
    d->dg_optind       = 1;
    d->dg_opterr       = 1;
    d->dg_optopt       = 0;
    d->initialized  = 1;
    d->nextchar     = NULL;
    d->first_nonopt = 1;
    d->last_nonopt  = 1;
}

/****************************************************************************
 * Shared classification & pure C89 wide-string helpers
 ****************************************************************************/
static int dg_is_shortopt_char(int val)
{
    return (val >= 0x21 && val <= 0x7E && val != ':' && val != '?') ? 1 : 0;
}

static size_t dg_getopt_wcslen(const wchar_t *s)
{
    size_t n;
    n = 0;
    while (s[n] != (wchar_t)0) {
        n++;
    }
    return n;
}

static int dg_wcsncmp_c(const wchar_t *a, const wchar_t *b, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++) {
        if (a[i] != b[i]) {
            return (a[i] < b[i]) ? -1 : 1;
        }
        if (a[i] == (wchar_t)0) {
            return 0;
        }
    }
    return 0;
}

/* Emit a Unicode scalar as UTF-8 bytes to a byte-oriented FILE stream */
static void dg_fput_utf8_cp(FILE *fp, unsigned long cp)
{
    if (cp <= 0x7FUL) {
        fputc((int)cp, fp);
    } else if (cp <= 0x7FFUL) {
        fputc((int)(0xC0UL | (cp >> 6)), fp);
        fputc((int)(0x80UL | (cp & 0x3FUL)), fp);
    } else if (cp <= 0xFFFFUL) {
        fputc((int)(0xE0UL | (cp >> 12)), fp);
        fputc((int)(0x80UL | ((cp >> 6) & 0x3FUL)), fp);
        fputc((int)(0x80UL | (cp & 0x3FUL)), fp);
    } else if (cp <= 0x10FFFFUL) {
        fputc((int)(0xF0UL | (cp >> 18)), fp);
        fputc((int)(0x80UL | ((cp >> 12) & 0x3FUL)), fp);
        fputc((int)(0x80UL | ((cp >> 6) & 0x3FUL)), fp);
        fputc((int)(0x80UL | (cp & 0x3FUL)), fp);
    } else {
        fputc('?', fp);
    }
}

/* Write up to max_units (or until NUL if max_units == (size_t)-1) of wchar_t as UTF-8 */
static void dg_fput_wstr_n(FILE *fp, const wchar_t *s, size_t max_units)
{
    size_t i;
    unsigned long cp;
    unsigned long lo;

    if (s == NULL) {
        return;
    }
    i = 0;
    while (i < max_units && s[i] != (wchar_t)0) {
        cp = (unsigned long)s[i];
        /* Handle UTF-16 surrogate pairs on 16-bit wchar_t platforms (Windows) */
        if (sizeof(wchar_t) == 2 && cp >= 0xD800UL && cp <= 0xDBFFUL &&
            (i + 1) < max_units && s[i + 1] != (wchar_t)0) {
            lo = (unsigned long)s[i + 1];
            if (lo >= 0xDC00UL && lo <= 0xDFFFUL) {
                cp = 0x10000UL + (((cp - 0xD800UL) << 10) | (lo - 0xDC00UL));
                i++;
            }
        }
        dg_fput_utf8_cp(fp, cp);
        i++;
    }
}

/****************************************************************************
 * NARROW (char) ENGINE
 ****************************************************************************/
static void dg_reverse_argv_a(char **argv, int left, int right)
{
    char *tmp;
    while (left < right) {
        tmp = argv[left];
        argv[left] = argv[right];
        argv[right] = tmp;
        left++;
        right--;
    }
}

/* O(N) time, O(1) space in-place block rotation preserving relative order */
static void dg_exchange_a(char **argv, dg_getopt_data *d)
{
    int bottom;
    int middle;
    int top;

    bottom = d->first_nonopt;
    middle = d->last_nonopt;
    top    = d->dg_optind;

    if (bottom < middle && middle < top) {
        dg_reverse_argv_a(argv, bottom, middle - 1);
        dg_reverse_argv_a(argv, middle, top - 1);
        dg_reverse_argv_a(argv, bottom, top - 1);
        d->first_nonopt += (top - middle);
        d->last_nonopt = top;
    }
}

static int dg_is_nonopt_a(const char *arg)
{
    return (arg == NULL || arg[0] != '-' || arg[1] == '\0') ? 1 : 0;
}

/* Search optstring for short option character ch; sets *out_has_arg if found */
static int dg_find_shortopt_a(const char *optstring, int ch, int *out_has_arg)
{
    const char *p;
    unsigned char target;

    if (optstring == NULL || ch <= 0 || ch > 255 || ch == ':') {
        return 0;
    }
    target = (unsigned char)ch;
    p = optstring;
    /* Skip leading modifier characters if present */
    if (*p == ':' || *p == '+' || *p == '-') {
        p++;
    }

    while (*p != '\0') {
        if ((unsigned char)*p == target) {
            if (out_has_arg != NULL) {
                if (p[1] == ':') {
                    *out_has_arg = (p[2] == ':') ? DG_OPTIONAL_ARGUMENT : DG_REQUIRED_ARGUMENT;
                } else {
                    *out_has_arg = DG_NO_ARGUMENT;
                }
            }
            return 1;
        }
        p++;
        while (*p == ':') {
            p++;
        }
    }
    return 0;
}

static int dg_find_long_by_val_a(const dgoption *longopts, int val)
{
    int i;
    if (longopts == NULL) {
        return -1;
    }
    for (i = 0; longopts[i].name != NULL; i++) {
        if (longopts[i].val == val) {
            return i;
        }
    }
    return -1;
}

/* Core narrow parser shared by dg_getopt_r, dg_getopt_long_r, dg_getopt_long_only_r */
static int dg_getopt_internal_a(int argc, char * const argv[],
                                const char *optstring,
                                const dgoption *longopts, int *longindex,
                                int long_only, dg_getopt_data *d)
{
    int print_errors;
    const char *prog;
    char **mut_argv;

    if (d == NULL) {
        return -1;
    }

    if (!d->initialized) {
        dg_getopt_init(d);
    } else if (d->dg_optind == 0) {
        /* GNU reset convention: preserve caller's d->dg_opterr */
        d->dg_optarg       = NULL;
        d->dg_optind       = 1;
        d->dg_optopt       = 0;
        d->nextchar     = NULL;
        d->first_nonopt = 1;
        d->last_nonopt  = 1;
    }

    d->dg_optarg = NULL;

    if (argc < 1 || argv == NULL || optstring == NULL) {
        return -1;
    }

    prog = (argv[0] != NULL) ? argv[0] : "program";
    print_errors = (d->dg_opterr != 0 && optstring[0] != ':') ? 1 : 0;
    mut_argv = (char **)argv;

    /* Advance to next argv element if no clustered short options remain */
    if (d->nextchar == NULL || *d->nextchar == '\0') {
        if (d->last_nonopt > d->dg_optind) {
            d->last_nonopt = d->dg_optind;
        }
        if (d->first_nonopt > d->dg_optind) {
            d->first_nonopt = d->dg_optind;
        }

        if (d->first_nonopt != d->last_nonopt && d->last_nonopt != d->dg_optind) {
            dg_exchange_a(mut_argv, d);
        } else if (d->last_nonopt != d->dg_optind) {
            d->first_nonopt = d->dg_optind;
            d->last_nonopt  = d->dg_optind;
        }

        /* Skip non-option elements (GCC-style permutation; POSIXLY_CORRECT ignored) */
        while (d->dg_optind < argc && dg_is_nonopt_a(argv[d->dg_optind])) {
            d->dg_optind++;
        }
        d->last_nonopt = d->dg_optind;

        /* Special "--" terminates option scanning */
        if (d->dg_optind < argc && argv[d->dg_optind] != NULL &&
            strcmp(argv[d->dg_optind], "--") == 0) {
            d->dg_optind++;
            if (d->first_nonopt != d->last_nonopt && d->last_nonopt != d->dg_optind) {
                dg_exchange_a(mut_argv, d);
            } else if (d->first_nonopt == d->last_nonopt) {
                d->first_nonopt = d->dg_optind;
            }
            d->last_nonopt = argc;
            d->dg_optind = d->first_nonopt;
            d->nextchar = NULL;
            return -1;
        }

        /* End of argument vector */
        if (d->dg_optind >= argc) {
            if (d->first_nonopt != d->last_nonopt) {
                d->dg_optind = d->first_nonopt;
            }
            d->nextchar = NULL;
            return -1;
        }

        d->nextchar = argv[d->dg_optind] + 1 +
                      ((longopts != NULL && argv[d->dg_optind][1] == '-') ? 1 : 0);
    }

    /* Long option matching (--name, or -name in long_only mode at token start) */
    if (longopts != NULL &&
        ((argv[d->dg_optind][1] == '-' && d->nextchar == argv[d->dg_optind] + 2) ||
         (long_only && d->nextchar == argv[d->dg_optind] + 1 &&
          (argv[d->dg_optind][2] != '\0' ||
           !dg_find_shortopt_a(optstring, (unsigned char)argv[d->dg_optind][1], NULL))))) {
        const char *nameend;
        size_t namelen;
        int i;
        int exact_idx;
        int ambig_idx;
        int ambig_count;
        int match_idx;
        const dgoption *pfound;
        int is_double_dash;

        is_double_dash = (argv[d->dg_optind][1] == '-') ? 1 : 0;
        nameend = d->nextchar;
        while (*nameend != '\0' && *nameend != '=') {
            nameend++;
        }
        namelen = (size_t)(nameend - d->nextchar);

        exact_idx   = -1;
        ambig_idx   = -1;
        ambig_count = 0;

        if (namelen > 0) {
            for (i = 0; longopts[i].name != NULL; i++) {
                if (strncmp(longopts[i].name, d->nextchar, namelen) == 0) {
                    if (strlen(longopts[i].name) == namelen) {
                        exact_idx = i;
                        break;
                    }
                    if (ambig_count == 0) {
                        ambig_idx = i;
                    }
                    ambig_count++;
                }
            }
        }

        if (exact_idx >= 0) {
            match_idx = exact_idx;
        } else if (ambig_count == 1) {
            match_idx = ambig_idx;
        } else if (ambig_count > 1) {
            if (print_errors) {
                fprintf(stderr, "%s: option '%s' is ambiguous\n", prog, argv[d->dg_optind]);
            }
            d->nextchar = NULL;
            d->dg_optind++;
            d->dg_optopt = 0;
            return '?';
        } else {
            /* No long-option match */
            if (!long_only || is_double_dash ||
                !dg_find_shortopt_a(optstring, (unsigned char)argv[d->dg_optind][1], NULL)) {
                if (print_errors) {
                    if (is_double_dash) {
                        fprintf(stderr, "%s: unrecognized option '--%s'\n", prog, d->nextchar);
                    } else {
                        fprintf(stderr, "%s: unrecognized option '-%s'\n", prog, d->nextchar);
                    }
                }
                d->nextchar = NULL;
                d->dg_optind++;
                d->dg_optopt = 0;
                return '?';
            }
            /* In long_only mode, fall through to short-option parsing */
            match_idx = -1;
        }

        if (match_idx >= 0) {
            pfound = &longopts[match_idx];
            d->dg_optind++;
            d->nextchar = NULL;

            /* Enforce short-option consistency when val holds a short-option character */
            if (dg_is_shortopt_char(pfound->val) &&
                !dg_find_shortopt_a(optstring, pfound->val, NULL)) {
                if (print_errors) {
                    fprintf(stderr, "%s: invalid option '--%s' (short option '-%c' missing in optstring)\n",
                            prog, pfound->name, (char)pfound->val);
                }
                d->dg_optopt = pfound->val;
                return '?';
            }

            if (*nameend == '=') {
                if (pfound->has_arg != DG_NO_ARGUMENT) {
                    d->dg_optarg = (char *)(nameend + 1);
                } else {
                    if (print_errors) {
                        fprintf(stderr, "%s: option '%s%s' doesn't allow an argument\n",
                                prog, is_double_dash ? "--" : "-", pfound->name);
                    }
                    d->dg_optopt = pfound->val;
                    return '?';
                }
            } else if (pfound->has_arg == DG_REQUIRED_ARGUMENT) {
                if (d->dg_optind < argc) {
                    d->dg_optarg = mut_argv[d->dg_optind++];
                } else {
                    if (print_errors) {
                        fprintf(stderr, "%s: option '%s%s' requires an argument\n",
                                prog, is_double_dash ? "--" : "-", pfound->name);
                    }
                    d->dg_optopt = pfound->val;
                    return (optstring[0] == ':') ? ':' : '?';
                }
            }

            if (longindex != NULL) {
                *longindex = match_idx;
            }
            if (pfound->flag != NULL) {
                if (pfound->val == 0) {
                    *(pfound->flag) = 1;
                    return 0;
                }
                *(pfound->flag) = dg_is_shortopt_char(pfound->val) ? 1 : pfound->val;
                return 1;
            }
            return pfound->val;
        }
    }

    /* Short option parsing (handles concatenated clusters like -stf filename) */
    {
        unsigned char c;
        int has_arg;
        int lidx;

        c = (unsigned char)(*d->nextchar++);
        if (*d->nextchar == '\0') {
            d->dg_optind++;
            d->nextchar = NULL;
        }

        if (!dg_find_shortopt_a(optstring, (int)c, &has_arg)) {
            if (print_errors) {
                fprintf(stderr, "%s: invalid option -- '%c'\n", prog, (char)c);
            }
            d->dg_optopt = (int)c;
            return '?';
        }

        if (has_arg == DG_OPTIONAL_ARGUMENT) {
            if (d->nextchar != NULL && *d->nextchar != '\0') {
                d->dg_optarg = (char *)d->nextchar;
                d->dg_optind++;
                d->nextchar = NULL;
            } else {
                d->dg_optarg = NULL;
            }
        } else if (has_arg == DG_REQUIRED_ARGUMENT) {
            if (d->nextchar != NULL && *d->nextchar != '\0') {
                d->dg_optarg = (char *)d->nextchar;
                d->dg_optind++;
                d->nextchar = NULL;
            } else if (d->dg_optind < argc) {
                d->dg_optarg = mut_argv[d->dg_optind++];
            } else {
                if (print_errors) {
                    fprintf(stderr, "%s: option requires an argument -- '%c'\n", prog, (char)c);
                }
                d->dg_optopt = (int)c;
                return (optstring[0] == ':') ? ':' : '?';
            }
        }

        /* Sync with matching longopts entry so flag != NULL works for -val too */
        lidx = dg_find_long_by_val_a(longopts, (int)c);
        if (lidx >= 0) {
            if (longindex != NULL) {
                *longindex = lidx;
            }
            if (longopts[lidx].flag != NULL) {
                *(longopts[lidx].flag) = 1;
                return 1;
            }
        }

        return (int)c;
    }
}

int EXPORT dg_getopt_r(int argc, char * const argv[],
                       const char *optstring, dg_getopt_data *d)
{
    return dg_getopt_internal_a(argc, argv, optstring, NULL, NULL, 0, d);
}

int EXPORT dg_getopt_long_r(int argc, char * const argv[],
                            const char *optstring,
                            const dgoption *longopts, int *longindex,
                            dg_getopt_data *d)
{
    return dg_getopt_internal_a(argc, argv, optstring, longopts, longindex, 0, d);
}

int EXPORT dg_getopt_long_only_r(int argc, char * const argv[],
                                 const char *optstring,
                                 const dgoption *longopts, int *longindex,
                                 dg_getopt_data *d)
{
    return dg_getopt_internal_a(argc, argv, optstring, longopts, longindex, 1, d);
}

int EXPORT dg_getopt(int argc, char * const argv[], const char *optstring)
{
    return dg_getopt_internal_a(argc, argv, optstring, NULL, NULL, 0,
                                dg_getopt_global_state());
}

int EXPORT dg_getopt_long(int argc, char * const argv[],
                          const char *optstring,
                          const dgoption *longopts, int *longindex)
{
    return dg_getopt_internal_a(argc, argv, optstring, longopts, longindex, 0,
                                dg_getopt_global_state());
}

int EXPORT dg_getopt_long_only(int argc, char * const argv[],
                               const char *optstring,
                               const dgoption *longopts, int *longindex)
{
    return dg_getopt_internal_a(argc, argv, optstring, longopts, longindex, 1,
                                dg_getopt_global_state());
}

/****************************************************************************
 * WIDE (wchar_t) ENGINE
 ****************************************************************************/
static void dg_reverse_argv_w(wchar_t **argv, int left, int right)
{
    wchar_t *tmp;
    while (left < right) {
        tmp = argv[left];
        argv[left] = argv[right];
        argv[right] = tmp;
        left++;
        right--;
    }
}

static void dg_exchange_w(wchar_t **argv, dg_getopt_data_w *d)
{
    int bottom;
    int middle;
    int top;

    bottom = d->first_nonopt;
    middle = d->last_nonopt;
    top    = d->dg_optind;

    if (bottom < middle && middle < top) {
        dg_reverse_argv_w(argv, bottom, middle - 1);
        dg_reverse_argv_w(argv, middle, top - 1);
        dg_reverse_argv_w(argv, bottom, top - 1);
        d->first_nonopt += (top - middle);
        d->last_nonopt = top;
    }
}

static int dg_is_nonopt_w(const wchar_t *arg)
{
    return (arg == NULL || arg[0] != (wchar_t)'-' || arg[1] == (wchar_t)0) ? 1 : 0;
}

static int dg_find_shortopt_w(const wchar_t *optstring, int ch, int *out_has_arg)
{
    const wchar_t *p;
    wchar_t target;

    if (optstring == NULL || ch <= 0 || ch == (int)':') {
        return 0;
    }
    target = (wchar_t)ch;
    p = optstring;
    if (*p == (wchar_t)':' || *p == (wchar_t)'+' || *p == (wchar_t)'-') {
        p++;
    }

    while (*p != (wchar_t)0) {
        if (*p == target) {
            if (out_has_arg != NULL) {
                if (p[1] == (wchar_t)':') {
                    *out_has_arg = (p[2] == (wchar_t)':')
                                   ? DG_OPTIONAL_ARGUMENT : DG_REQUIRED_ARGUMENT;
                } else {
                    *out_has_arg = DG_NO_ARGUMENT;
                }
            }
            return 1;
        }
        p++;
        while (*p == (wchar_t)':') {
            p++;
        }
    }
    return 0;
}

static int dg_find_long_by_val_w(const dgoption_w *longopts, int val)
{
    int i;
    if (longopts == NULL) {
        return -1;
    }
    for (i = 0; longopts[i].name != NULL; i++) {
        if (longopts[i].val == val) {
            return i;
        }
    }
    return -1;
}

static int dg_getopt_internal_w(int argc, wchar_t * const argv[],
                                const wchar_t *optstring,
                                const dgoption_w *longopts, int *longindex,
                                int long_only, dg_getopt_data_w *d)
{
    int print_errors;
    const wchar_t *prog;
    wchar_t **mut_argv;

    if (d == NULL) {
        return -1;
    }

    if (!d->initialized) {
        dg_getopt_init_w(d);
    } else if (d->dg_optind == 0) {
        d->dg_optarg       = NULL;
        d->dg_optind       = 1;
        d->dg_optopt       = 0;
        d->nextchar     = NULL;
        d->first_nonopt = 1;
        d->last_nonopt  = 1;
    }

    d->dg_optarg = NULL;

    if (argc < 1 || argv == NULL || optstring == NULL) {
        return -1;
    }

    prog = (argv[0] != NULL) ? argv[0] : L"program";
    print_errors = (d->dg_opterr != 0 && optstring[0] != (wchar_t)':') ? 1 : 0;
    mut_argv = (wchar_t **)argv;

    if (d->nextchar == NULL || *d->nextchar == (wchar_t)0) {
        if (d->last_nonopt > d->dg_optind) {
            d->last_nonopt = d->dg_optind;
        }
        if (d->first_nonopt > d->dg_optind) {
            d->first_nonopt = d->dg_optind;
        }

        if (d->first_nonopt != d->last_nonopt && d->last_nonopt != d->dg_optind) {
            dg_exchange_w(mut_argv, d);
        } else if (d->last_nonopt != d->dg_optind) {
            d->first_nonopt = d->dg_optind;
            d->last_nonopt  = d->dg_optind;
        }

        while (d->dg_optind < argc && dg_is_nonopt_w(argv[d->dg_optind])) {
            d->dg_optind++;
        }
        d->last_nonopt = d->dg_optind;

        /* Special L"--" terminates option scanning */
        if (d->dg_optind < argc && argv[d->dg_optind] != NULL &&
            argv[d->dg_optind][0] == (wchar_t)'-' &&
            argv[d->dg_optind][1] == (wchar_t)'-' &&
            argv[d->dg_optind][2] == (wchar_t)0) {
            d->dg_optind++;
            if (d->first_nonopt != d->last_nonopt && d->last_nonopt != d->dg_optind) {
                dg_exchange_w(mut_argv, d);
            } else if (d->first_nonopt == d->last_nonopt) {
                d->first_nonopt = d->dg_optind;
            }
            d->last_nonopt = argc;
            d->dg_optind = d->first_nonopt;
            d->nextchar = NULL;
            return -1;
        }

        if (d->dg_optind >= argc) {
            if (d->first_nonopt != d->last_nonopt) {
                d->dg_optind = d->first_nonopt;
            }
            d->nextchar = NULL;
            return -1;
        }

        d->nextchar = argv[d->dg_optind] + 1 +
                      ((longopts != NULL && argv[d->dg_optind][1] == (wchar_t)'-') ? 1 : 0);
    }

    /* Wide long-option matching (--name, or -name in long_only mode at token start) */
    if (longopts != NULL &&
        ((argv[d->dg_optind][1] == (wchar_t)'-' && d->nextchar == argv[d->dg_optind] + 2) ||
         (long_only && d->nextchar == argv[d->dg_optind] + 1 &&
          (argv[d->dg_optind][2] != (wchar_t)0 ||
           !dg_find_shortopt_w(optstring, (int)argv[d->dg_optind][1], NULL))))) {
        const wchar_t *nameend;
        size_t namelen;
        int i;
        int exact_idx;
        int ambig_idx;
        int ambig_count;
        int match_idx;
        const dgoption_w *pfound;
        int is_double_dash;

        is_double_dash = (argv[d->dg_optind][1] == (wchar_t)'-') ? 1 : 0;
        nameend = d->nextchar;
        while (*nameend != (wchar_t)0 && *nameend != (wchar_t)'=') {
            nameend++;
        }
        namelen = (size_t)(nameend - d->nextchar);

        exact_idx   = -1;
        ambig_idx   = -1;
        ambig_count = 0;

        if (namelen > 0) {
            for (i = 0; longopts[i].name != NULL; i++) {
                if (dg_wcsncmp_c(longopts[i].name, d->nextchar, namelen) == 0) {
                    if (dg_getopt_wcslen(longopts[i].name) == namelen) {
                        exact_idx = i;
                        break;
                    }
                    if (ambig_count == 0) {
                        ambig_idx = i;
                    }
                    ambig_count++;
                }
            }
        }

        if (exact_idx >= 0) {
            match_idx = exact_idx;
        } else if (ambig_count == 1) {
            match_idx = ambig_idx;
        } else if (ambig_count > 1) {
            if (print_errors) {
                dg_fput_wstr_n(stderr, prog, (size_t)-1);
                fputs(": option '", stderr);
                dg_fput_wstr_n(stderr, argv[d->dg_optind], (size_t)-1);
                fputs("' is ambiguous\n", stderr);
            }
            d->nextchar = NULL;
            d->dg_optind++;
            d->dg_optopt = 0;
            return '?';
        } else {
            if (!long_only || is_double_dash ||
                !dg_find_shortopt_w(optstring, (int)argv[d->dg_optind][1], NULL)) {
                if (print_errors) {
                    dg_fput_wstr_n(stderr, prog, (size_t)-1);
                    fputs(is_double_dash ? ": unrecognized option '--" : ": unrecognized option '-", stderr);
                    dg_fput_wstr_n(stderr, d->nextchar, (size_t)-1);
                    fputs("'\n", stderr);
                }
                d->nextchar = NULL;
                d->dg_optind++;
                d->dg_optopt = 0;
                return '?';
            }
            match_idx = -1;
        }

        if (match_idx >= 0) {
            pfound = &longopts[match_idx];
            d->dg_optind++;
            d->nextchar = NULL;

            if (dg_is_shortopt_char(pfound->val) &&
                !dg_find_shortopt_w(optstring, pfound->val, NULL)) {
                if (print_errors) {
                    dg_fput_wstr_n(stderr, prog, (size_t)-1);
                    fputs(": invalid option '--", stderr);
                    dg_fput_wstr_n(stderr, pfound->name, (size_t)-1);
                    fprintf(stderr, "' (short option '-%c' missing in optstring)\n",
                            (char)pfound->val);
                }
                d->dg_optopt = pfound->val;
                return '?';
            }

            if (*nameend == (wchar_t)'=') {
                if (pfound->has_arg != DG_NO_ARGUMENT) {
                    d->dg_optarg = (wchar_t *)(nameend + 1);
                } else {
                    if (print_errors) {
                        dg_fput_wstr_n(stderr, prog, (size_t)-1);
                        fputs(is_double_dash ? ": option '--" : ": option '-", stderr);
                        dg_fput_wstr_n(stderr, pfound->name, (size_t)-1);
                        fputs("' doesn't allow an argument\n", stderr);
                    }
                    d->dg_optopt = pfound->val;
                    return '?';
                }
            } else if (pfound->has_arg == DG_REQUIRED_ARGUMENT) {
                if (d->dg_optind < argc) {
                    d->dg_optarg = mut_argv[d->dg_optind++];
                } else {
                    if (print_errors) {
                        dg_fput_wstr_n(stderr, prog, (size_t)-1);
                        fputs(is_double_dash ? ": option '--" : ": option '-", stderr);
                        dg_fput_wstr_n(stderr, pfound->name, (size_t)-1);
                        fputs("' requires an argument\n", stderr);
                    }
                    d->dg_optopt = pfound->val;
                    return (optstring[0] == (wchar_t)':') ? ':' : '?';
                }
            }

            if (longindex != NULL) {
                *longindex = match_idx;
            }
            if (pfound->flag != NULL) {
                if (pfound->val == 0) {
                    *(pfound->flag) = 1;
                    return 0;
                }
                *(pfound->flag) = dg_is_shortopt_char(pfound->val) ? 1 : pfound->val;
                return 1;
            }
            return pfound->val;
        }
    }

    /* Wide short-option parsing */
    {
        wchar_t wc;
        int has_arg;
        int lidx;

        wc = *d->nextchar++;
        if (*d->nextchar == (wchar_t)0) {
            d->dg_optind++;
            d->nextchar = NULL;
        }

        if (!dg_find_shortopt_w(optstring, (int)wc, &has_arg)) {
            if (print_errors) {
                dg_fput_wstr_n(stderr, prog, (size_t)-1);
                fputs(": invalid option -- '", stderr);
                dg_fput_utf8_cp(stderr, (unsigned long)wc);
                fputs("'\n", stderr);
            }
            d->dg_optopt = (int)wc;
            return '?';
        }

        if (has_arg == DG_OPTIONAL_ARGUMENT) {
            if (d->nextchar != NULL && *d->nextchar != (wchar_t)0) {
                d->dg_optarg = (wchar_t *)d->nextchar;
                d->dg_optind++;
                d->nextchar = NULL;
            } else {
                d->dg_optarg = NULL;
            }
        } else if (has_arg == DG_REQUIRED_ARGUMENT) {
            if (d->nextchar != NULL && *d->nextchar != (wchar_t)0) {
                d->dg_optarg = (wchar_t *)d->nextchar;
                d->dg_optind++;
                d->nextchar = NULL;
            } else if (d->dg_optind < argc) {
                d->dg_optarg = mut_argv[d->dg_optind++];
            } else {
                if (print_errors) {
                    dg_fput_wstr_n(stderr, prog, (size_t)-1);
                    fputs(": option requires an argument -- '", stderr);
                    dg_fput_utf8_cp(stderr, (unsigned long)wc);
                    fputs("'\n", stderr);
                }
                d->dg_optopt = (int)wc;
                return (optstring[0] == (wchar_t)':') ? ':' : '?';
            }
        }

        lidx = dg_find_long_by_val_w(longopts, (int)wc);
        if (lidx >= 0) {
            if (longindex != NULL) {
                *longindex = lidx;
            }
            if (longopts[lidx].flag != NULL) {
                *(longopts[lidx].flag) = 1;
                return 1;
            }
        }

        return (int)wc;
    }
}

int EXPORT dg_getopt_r_w(int argc, wchar_t * const argv[],
                         const wchar_t *optstring, dg_getopt_data_w *d)
{
    return dg_getopt_internal_w(argc, argv, optstring, NULL, NULL, 0, d);
}

int EXPORT dg_getopt_long_r_w(int argc, wchar_t * const argv[],
                              const wchar_t *optstring,
                              const dgoption_w *longopts, int *longindex,
                              dg_getopt_data_w *d)
{
    return dg_getopt_internal_w(argc, argv, optstring, longopts, longindex, 0, d);
}

int EXPORT dg_getopt_long_only_r_w(int argc, wchar_t * const argv[],
                                   const wchar_t *optstring,
                                   const dgoption_w *longopts, int *longindex,
                                   dg_getopt_data_w *d)
{
    return dg_getopt_internal_w(argc, argv, optstring, longopts, longindex, 1, d);
}

int EXPORT dg_getopt_w(int argc, wchar_t * const argv[],
                       const wchar_t *optstring)
{
    return dg_getopt_internal_w(argc, argv, optstring, NULL, NULL, 0,
                                dg_getopt_global_state_w());
}

int EXPORT dg_getopt_long_w(int argc, wchar_t * const argv[],
                            const wchar_t *optstring,
                            const dgoption_w *longopts, int *longindex)
{
    return dg_getopt_internal_w(argc, argv, optstring, longopts, longindex, 0,
                                dg_getopt_global_state_w());
}

int EXPORT dg_getopt_long_only_w(int argc, wchar_t * const argv[],
                                 const wchar_t *optstring,
                                 const dgoption_w *longopts, int *longindex)
{
    return dg_getopt_internal_w(argc, argv, optstring, longopts, longindex, 1,
                                dg_getopt_global_state_w());
}

/****************************************************************************
 * Auto-generated Help Printers & Wide Buffer Formatter
 ****************************************************************************/
static size_t dg_opt_left_width_a(const dgoption *opt)
{
    size_t w;
    /* "  -x, --" or "      --" is always 8 chars before name */
    w = 8 + strlen(opt->name);
    if (opt->has_arg == DG_REQUIRED_ARGUMENT) {
        w += 6; /* " <arg>" */
    } else if (opt->has_arg == DG_OPTIONAL_ARGUMENT) {
        w += 6; /* "[=arg]" */
    }
    return w;
}

void EXPORT dg_getopt_print_help(FILE *stream, const char *prog_name,
                                 const char *usage_suffix,
                                 const dgoption *longopts)
{
    size_t i;
    size_t max_w;
    size_t cur_w;
    size_t pad;
    const char *p;

    if (stream == NULL) {
        stream = stdout;
    }

    if (prog_name != NULL) {
        if (usage_suffix != NULL && usage_suffix[0] != '\0') {
            fprintf(stream, "Usage: %s %s\n\n", prog_name, usage_suffix);
        } else {
            fprintf(stream, "Usage: %s [OPTIONS]\n\n", prog_name);
        }
    }

    if (longopts == NULL) {
        return;
    }

    max_w = 0;
    for (i = 0; longopts[i].name != NULL; i++) {
        cur_w = dg_opt_left_width_a(&longopts[i]);
        if (cur_w > max_w && cur_w <= 34) {
            max_w = cur_w;
        }
    }
    if (max_w < 16) {
        max_w = 16;
    }

    fputs("Options:\n", stream);
    for (i = 0; longopts[i].name != NULL; i++) {
        cur_w = dg_opt_left_width_a(&longopts[i]);
        if (dg_is_shortopt_char(longopts[i].val)) {
            fprintf(stream, "  -%c, --%s", (char)longopts[i].val, longopts[i].name);
        } else {
            fprintf(stream, "      --%s", longopts[i].name);
        }
        if (longopts[i].has_arg == DG_REQUIRED_ARGUMENT) {
            fputs(" <arg>", stream);
        } else if (longopts[i].has_arg == DG_OPTIONAL_ARGUMENT) {
            fputs("[=arg]", stream);
        }

        if (longopts[i].desc != NULL && longopts[i].desc[0] != '\0') {
            if (cur_w > max_w) {
                fputc('\n', stream);
                pad = max_w + 2;
            } else {
                pad = (max_w - cur_w) + 2;
            }
            while (pad > 0) {
                fputc(' ', stream);
                pad--;
            }
            for (p = longopts[i].desc; *p != '\0'; p++) {
                fputc(*p, stream);
                if (*p == '\n' && p[1] != '\0') {
                    pad = max_w + 2;
                    while (pad > 0) {
                        fputc(' ', stream);
                        pad--;
                    }
                }
            }
        }
        fputc('\n', stream);
    }
}

/* Helper for writing into a wide buffer (or measuring when buf == NULL) */
typedef struct dg_wbuf_writer {
    wchar_t *buf;
    size_t   cap;
    size_t   pos;
} dg_wbuf_writer;

static void dg_wbuf_putc(dg_wbuf_writer *w, wchar_t ch)
{
    if (w->buf != NULL && w->cap > 0 && w->pos + 1 < w->cap) {
        w->buf[w->pos] = ch;
    }
    w->pos++;
}

static void dg_wbuf_puts_ascii(dg_wbuf_writer *w, const char *s)
{
    while (*s != '\0') {
        dg_wbuf_putc(w, (wchar_t)(unsigned char)(*s));
        s++;
    }
}

static void dg_wbuf_puts_w(dg_wbuf_writer *w, const wchar_t *s)
{
    if (s == NULL) {
        return;
    }
    while (*s != (wchar_t)0) {
        dg_wbuf_putc(w, *s);
        s++;
    }
}

static size_t dg_opt_left_width_w(const dgoption_w *opt)
{
    size_t w;
    w = 8 + dg_getopt_wcslen(opt->name);
    if (opt->has_arg == DG_REQUIRED_ARGUMENT) {
        w += 6;
    } else if (opt->has_arg == DG_OPTIONAL_ARGUMENT) {
        w += 6;
    }
    return w;
}

size_t EXPORT dg_getopt_format_help_w(wchar_t *buf, size_t cap,
                                      const wchar_t *prog_name,
                                      const wchar_t *usage_suffix,
                                      const dgoption_w *longopts)
{
    dg_wbuf_writer w;
    size_t i;
    size_t max_w;
    size_t cur_w;
    size_t pad;
    const wchar_t *p;

    w.buf = buf;
    w.cap = cap;
    w.pos = 0;

    if (prog_name != NULL) {
        dg_wbuf_puts_ascii(&w, "Usage: ");
        dg_wbuf_puts_w(&w, prog_name);
        if (usage_suffix != NULL && usage_suffix[0] != (wchar_t)0) {
            dg_wbuf_putc(&w, (wchar_t)' ');
            dg_wbuf_puts_w(&w, usage_suffix);
        } else {
            dg_wbuf_puts_ascii(&w, " [OPTIONS]");
        }
        dg_wbuf_puts_ascii(&w, "\n\n");
    }

    if (longopts != NULL) {
        max_w = 0;
        for (i = 0; longopts[i].name != NULL; i++) {
            cur_w = dg_opt_left_width_w(&longopts[i]);
            if (cur_w > max_w && cur_w <= 34) {
                max_w = cur_w;
            }
        }
        if (max_w < 16) {
            max_w = 16;
        }

        dg_wbuf_puts_ascii(&w, "Options:\n");
        for (i = 0; longopts[i].name != NULL; i++) {
            cur_w = dg_opt_left_width_w(&longopts[i]);
            if (dg_is_shortopt_char(longopts[i].val)) {
                dg_wbuf_puts_ascii(&w, "  -");
                dg_wbuf_putc(&w, (wchar_t)longopts[i].val);
                dg_wbuf_puts_ascii(&w, ", --");
            } else {
                dg_wbuf_puts_ascii(&w, "      --");
            }
            dg_wbuf_puts_w(&w, longopts[i].name);

            if (longopts[i].has_arg == DG_REQUIRED_ARGUMENT) {
                dg_wbuf_puts_ascii(&w, " <arg>");
            } else if (longopts[i].has_arg == DG_OPTIONAL_ARGUMENT) {
                dg_wbuf_puts_ascii(&w, "[=arg]");
            }

            if (longopts[i].desc != NULL && longopts[i].desc[0] != (wchar_t)0) {
                if (cur_w > max_w) {
                    dg_wbuf_putc(&w, (wchar_t)'\n');
                    pad = max_w + 2;
                } else {
                    pad = (max_w - cur_w) + 2;
                }
                while (pad > 0) {
                    dg_wbuf_putc(&w, (wchar_t)' ');
                    pad--;
                }
                for (p = longopts[i].desc; *p != (wchar_t)0; p++) {
                    dg_wbuf_putc(&w, *p);
                    if (*p == (wchar_t)'\n' && p[1] != (wchar_t)0) {
                        pad = max_w + 2;
                        while (pad > 0) {
                            dg_wbuf_putc(&w, (wchar_t)' ');
                            pad--;
                        }
                    }
                }
            }
            dg_wbuf_putc(&w, (wchar_t)'\n');
        }
    }

    if (buf != NULL && cap > 0) {
        buf[(w.pos < cap) ? w.pos : (cap - 1)] = (wchar_t)0;
    }

    return w.pos;
}

void EXPORT dg_getopt_print_help_w(FILE *stream, const wchar_t *prog_name,
                                   const wchar_t *usage_suffix,
                                   const dgoption_w *longopts)
{
    size_t i;
    size_t max_w;
    size_t cur_w;
    size_t pad;
    const wchar_t *p;

    if (stream == NULL) {
        stream = stdout;
    }

    if (prog_name != NULL) {
        fputs("Usage: ", stream);
        dg_fput_wstr_n(stream, prog_name, (size_t)-1);
        if (usage_suffix != NULL && usage_suffix[0] != (wchar_t)0) {
            fputc(' ', stream);
            dg_fput_wstr_n(stream, usage_suffix, (size_t)-1);
        } else {
            fputs(" [OPTIONS]", stream);
        }
        fputs("\n\n", stream);
    }

    if (longopts == NULL) {
        return;
    }

    max_w = 0;
    for (i = 0; longopts[i].name != NULL; i++) {
        cur_w = dg_opt_left_width_w(&longopts[i]);
        if (cur_w > max_w && cur_w <= 34) {
            max_w = cur_w;
        }
    }
    if (max_w < 16) {
        max_w = 16;
    }

    fputs("Options:\n", stream);
    for (i = 0; longopts[i].name != NULL; i++) {
        cur_w = dg_opt_left_width_w(&longopts[i]);
        if (dg_is_shortopt_char(longopts[i].val)) {
            fprintf(stream, "  -%c, --", (char)longopts[i].val);
        } else {
            fputs("      --", stream);
        }
        dg_fput_wstr_n(stream, longopts[i].name, (size_t)-1);

        if (longopts[i].has_arg == DG_REQUIRED_ARGUMENT) {
            fputs(" <arg>", stream);
        } else if (longopts[i].has_arg == DG_OPTIONAL_ARGUMENT) {
            fputs("[=arg]", stream);
        }

        if (longopts[i].desc != NULL && longopts[i].desc[0] != (wchar_t)0) {
            if (cur_w > max_w) {
                fputc('\n', stream);
                pad = max_w + 2;
            } else {
                pad = (max_w - cur_w) + 2;
            }
            while (pad > 0) {
                fputc(' ', stream);
                pad--;
            }
            p = longopts[i].desc;
            while (*p != (wchar_t)0) {
                const wchar_t *seg = p;
                while (*p != (wchar_t)0 && *p != (wchar_t)'\n') {
                    p++;
                }
                if (p > seg) {
                    dg_fput_wstr_n(stream, seg, (size_t)(p - seg));
                }
                if (*p == (wchar_t)'\n') {
                    fputc('\n', stream);
                    p++;
                    if (*p != (wchar_t)0) {
                        pad = max_w + 2;
                        while (pad > 0) {
                            fputc(' ', stream);
                            pad--;
                        }
                    }
                }
            }
        }
        fputc('\n', stream);
    }
}
