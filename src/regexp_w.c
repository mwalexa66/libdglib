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
 * @file regexp_w.c
 * @brief Native wide-character (@c wchar_t) Unicode regular expression engine
 *        (Windows NT UTF-16 & POSIX UTF-32, zero UTF-8 conversion overhead).
 *
 * Strictly compliant with ANSI C (C89/C90).
 */

#include "libdglib.h"
#include "regexp_w.h"

#include <stdlib.h>
#include <string.h>
#include <wctype.h>

/* ========================================================================= */
/* Constants & Limits                                                        */
/* ========================================================================= */

#define REW_MAX_NAME_LEN      64
#define REW_MAX_PREFIX_LEN    32
#define REW_MAX_PARENS_DEPTH  128
#define REW_MAX_LOOKAROUND    16
#define REW_DEFAULT_MATCH_LIM 10000000UL
#define REW_DEFAULT_DFA_LIM   4096UL
#define REW_MAX_REPEAT_UNROLL 64
#define REW_STACK_PROG_CAP    256

/* ========================================================================= */
/* Native wchar_t Unicode Code Point Decoding & Case Folding                 */
/* (16-bit UTF-16 on Windows NT; 32-bit UTF-32 on POSIX)                     */
/* ========================================================================= */

static size_t rew_wstrlen(const wchar_t *s)
{
    const wchar_t *p = s;
    if (s == NULL) {
        return 0;
    }
    while (*p != (wchar_t)0) {
        ++p;
    }
    return (size_t)(p - s);
}

/*
 * Decode one Unicode scalar value starting at s[pos].
 * Returns number of wchar_t code units consumed (1 or 2 on UTF-16; 1 on UTF-32).
 */
static size_t rew_decode_cp(const wchar_t *s, size_t len, size_t pos,
                            dg_pcre2_uint32 *out_cp)
{
    dg_pcre2_uint32 w;

    if (pos >= len) {
        *out_cp = 0;
        return 0;
    }

    w = (dg_pcre2_uint32)(unsigned long)s[pos];
    if (sizeof(wchar_t) == 2) {
        w &= 0xFFFFUL;
        if (w >= 0xD800UL && w <= 0xDBFFUL && pos + 1 < len) {
            dg_pcre2_uint32 lo = ((dg_pcre2_uint32)(unsigned long)s[pos + 1]) & 0xFFFFUL;
            if (lo >= 0xDC00UL && lo <= 0xDFFFUL) {
                *out_cp = 0x10000UL + (((w - 0xD800UL) << 10) | (lo - 0xDC00UL));
                return 2;
            }
        }
        *out_cp = w;
        return 1;
    } else {
        *out_cp = w;
        return 1;
    }
}

/*
 * Decode the Unicode scalar value immediately preceding s[pos] (pos > 0).
 * Returns number of wchar_t code units stepped back (1 or 2 on UTF-16; 1 on UTF-32).
 */
static size_t rew_decode_prev_cp(const wchar_t *s, size_t pos,
                                 dg_pcre2_uint32 *out_cp)
{
    dg_pcre2_uint32 w;

    if (pos == 0) {
        *out_cp = 0;
        return 0;
    }

    w = (dg_pcre2_uint32)(unsigned long)s[pos - 1];
    if (sizeof(wchar_t) == 2) {
        w &= 0xFFFFUL;
        if (w >= 0xDC00UL && w <= 0xDFFFUL && pos >= 2) {
            dg_pcre2_uint32 hi = ((dg_pcre2_uint32)(unsigned long)s[pos - 2]) & 0xFFFFUL;
            if (hi >= 0xD800UL && hi <= 0xDBFFUL) {
                *out_cp = 0x10000UL + (((hi - 0xD800UL) << 10) | (w - 0xDC00UL));
                return 2;
            }
        }
        *out_cp = w;
        return 1;
    } else {
        *out_cp = w;
        return 1;
    }
}

/*
 * Unicode case folding (locale-independent fast tables for ASCII, Latin-1,
 * Latin Extended-A, Greek, Cyrillic, plus towlower() fallback for other BMP).
 */
static dg_pcre2_uint32 rew_fold_cp(dg_pcre2_uint32 cp)
{
    if (cp < 0x80UL) {
        return (cp >= (dg_pcre2_uint32)'A' && cp <= (dg_pcre2_uint32)'Z')
               ? (cp + 32UL) : cp;
    }
    /* Latin-1 Supplement */
    if ((cp >= 0x00C0UL && cp <= 0x00D6UL) || (cp >= 0x00D8UL && cp <= 0x00DEUL)) {
        return cp + 0x20UL;
    }
    /* Greek uppercase */
    if ((cp >= 0x0391UL && cp <= 0x03A1UL) || (cp >= 0x03A3UL && cp <= 0x03ABUL)) {
        return cp + 0x20UL;
    }
    if (cp == 0x0386UL) return 0x03ACUL;
    if (cp >= 0x0388UL && cp <= 0x038AUL) return cp + 0x25UL;
    if (cp == 0x038CUL) return 0x03CCUL;
    if (cp == 0x038EUL) return 0x03CDUL;
    if (cp == 0x038FUL) return 0x03CEUL;
    /* Cyrillic uppercase */
    if (cp >= 0x0410UL && cp <= 0x042FUL) {
        return cp + 0x20UL;
    }
    if (cp >= 0x0400UL && cp <= 0x040FUL) {
        return cp + 0x50UL;
    }
    if (cp <= 0xFFFFUL) {
        wint_t lc = towlower((wint_t)cp);
        if (lc != WEOF && (dg_pcre2_uint32)lc != 0UL) {
            return (dg_pcre2_uint32)lc;
        }
    }
    return cp;
}

/* ========================================================================= */
/* Unicode Character Classification Helpers                                  */
/* ========================================================================= */

static int rew_is_digit(dg_pcre2_uint32 cp)
{
    return (cp >= '0' && cp <= '9');
}

static int rew_is_space(dg_pcre2_uint32 cp)
{
    if (cp <= 0x20UL) {
        return (cp == ' ' || cp == '\t' || cp == '\n' ||
                cp == '\r' || cp == '\f' || cp == '\v');
    }
    return (cp == 0x00A0UL || cp == 0x1680UL ||
            (cp >= 0x2000UL && cp <= 0x200AUL) ||
            cp == 0x2028UL || cp == 0x2029UL ||
            cp == 0x202FUL || cp == 0x205FUL || cp == 0x3000UL);
}

static int rew_is_alpha(dg_pcre2_uint32 cp)
{
    if (cp < 0x80UL) {
        return ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z'));
    }
    if ((cp >= 0x00C0UL && cp <= 0x024FUL && cp != 0x00D7UL && cp != 0x00F7UL) ||
        (cp >= 0x0370UL && cp <= 0x052FUL) ||
        (cp >= 0x0E01UL && cp <= 0x0E3AUL) || /* Thai letters */
        (cp >= 0x0E40UL && cp <= 0x0E4EUL) ||
        (cp >= 0x3040UL && cp <= 0x30FFUL) || /* Hiragana/Katakana */
        (cp >= 0x4E00UL && cp <= 0x9FFFUL)) { /* CJK Unified */
        return 1;
    }
    if (cp <= 0xFFFFUL) {
        return iswalpha((wint_t)cp) ? 1 : 0;
    }
    return 0;
}

static int rew_is_word(dg_pcre2_uint32 cp)
{
    if (cp < 0x80UL) {
        return ((cp >= 'A' && cp <= 'Z') ||
                (cp >= 'a' && cp <= 'z') ||
                (cp >= '0' && cp <= '9') ||
                cp == '_');
    }
    return rew_is_alpha(cp) || rew_is_digit(cp);
}

static int rew_is_newline(dg_pcre2_uint32 cp)
{
    return (cp == '\n' || cp == '\r');
}

/* ========================================================================= */
/* Character Class Representation                                            */
/* ========================================================================= */

#define REW_CLS_DIGIT     0x01U
#define REW_CLS_NOT_DIGIT 0x02U
#define REW_CLS_WORD      0x04U
#define REW_CLS_NOT_WORD  0x08U
#define REW_CLS_SPACE     0x10U
#define REW_CLS_NOT_SPACE 0x20U

typedef struct rew_range {
    dg_pcre2_uint32 lo;
    dg_pcre2_uint32 hi;
} rew_range;

typedef struct rew_class {
    dg_pcre2_uint32 ascii_bits[4]; /* 128-bit fast lookup for cp < 128 */
    rew_range      *ranges;        /* Unicode ranges (cp >= 128 or full) */
    size_t          range_count;
    size_t          range_cap;
    unsigned int    shorthands;    /* REW_CLS_* bitmask */
    unsigned char   negated;
    unsigned char   caseless;
} rew_class;

static void rew_class_set_ascii(rew_class *cls, dg_pcre2_uint32 cp)
{
    if (cp < 128UL) {
        cls->ascii_bits[cp >> 5] |= (1UL << (cp & 31UL));
    }
}

static int rew_class_add_range(rew_class *cls, dg_pcre2_uint32 lo,
                               dg_pcre2_uint32 hi, int caseless)
{
    dg_pcre2_uint32 c;

    if (lo > hi) {
        return -1;
    }

    /* Populate fast ASCII bitset for [lo..min(hi, 127)] */
    if (lo < 128UL) {
        dg_pcre2_uint32 top = (hi < 127UL) ? hi : 127UL;
        for (c = lo; c <= top; ++c) {
            rew_class_set_ascii(cls, c);
            if (caseless) {
                if (c >= 'A' && c <= 'Z') {
                    rew_class_set_ascii(cls, c + 32UL);
                } else if (c >= 'a' && c <= 'z') {
                    rew_class_set_ascii(cls, c - 32UL);
                }
            }
        }
    }

    /* Store non-ASCII portion in range array */
    if (hi >= 128UL) {
        dg_pcre2_uint32 rlo = (lo < 128UL) ? 128UL : lo;
        if (cls->range_count >= cls->range_cap) {
            size_t ncap = (cls->range_cap == 0) ? 8 : (cls->range_cap * 2);
            rew_range *nr = (rew_range *)g_dg_alloc.realloc_fn(cls->ranges, ncap * sizeof(rew_range));
            if (nr == NULL) {
                return -2;
            }
            cls->ranges = nr;
            cls->range_cap = ncap;
        }
        cls->ranges[cls->range_count].lo = rlo;
        cls->ranges[cls->range_count].hi = hi;
        cls->range_count++;
    }

    return 0;
}

static int rew_class_match(const rew_class *cls, dg_pcre2_uint32 cp)
{
    int hit = 0;
    size_t i;

    if (cp < 128UL) {
        if ((cls->ascii_bits[cp >> 5] & (1UL << (cp & 31UL))) != 0UL) {
            hit = 1;
        }
    }

    if (!hit && cls->shorthands != 0U) {
        if ((cls->shorthands & REW_CLS_DIGIT)     &&  rew_is_digit(cp)) hit = 1;
        else if ((cls->shorthands & REW_CLS_NOT_DIGIT) && !rew_is_digit(cp)) hit = 1;
        else if ((cls->shorthands & REW_CLS_WORD)      &&  rew_is_word(cp))  hit = 1;
        else if ((cls->shorthands & REW_CLS_NOT_WORD)  && !rew_is_word(cp))  hit = 1;
        else if ((cls->shorthands & REW_CLS_SPACE)     &&  rew_is_space(cp)) hit = 1;
        else if ((cls->shorthands & REW_CLS_NOT_SPACE) && !rew_is_space(cp)) hit = 1;
    }

    if (!hit && cp >= 128UL && cls->range_count > 0) {
        dg_pcre2_uint32 fcp = cls->caseless ? rew_fold_cp(cp) : cp;
        for (i = 0; i < cls->range_count; ++i) {
            dg_pcre2_uint32 lo = cls->ranges[i].lo;
            dg_pcre2_uint32 hi = cls->ranges[i].hi;
            if (cp >= lo && cp <= hi) {
                hit = 1;
                break;
            }
            if (cls->caseless) {
                dg_pcre2_uint32 flo = rew_fold_cp(lo);
                dg_pcre2_uint32 fhi = rew_fold_cp(hi);
                if (flo <= fhi && fcp >= flo && fcp <= fhi) {
                    hit = 1;
                    break;
                }
            }
        }
    }

    return cls->negated ? (!hit) : hit;
}

/* ========================================================================= */
/* Bytecode Instruction Set & Compiled Pattern Handle                        */
/* ========================================================================= */

typedef enum rew_opcode {
    REW_OP_MATCH = 0,
    REW_OP_CHAR,            /* cp = arg_cp, flags & 1 = caseless */
    REW_OP_ANY,             /* flags & 1 = dotall */
    REW_OP_CLASS,           /* idx = arg_u32 (index in re->classes[]) */
    REW_OP_ANCHOR,          /* kind = arg_u32 */
    REW_OP_SPLIT,           /* branch to out1 first, then out2 */
    REW_OP_JMP,             /* jump to out1 */
    REW_OP_SAVE,            /* save pos into capture slot arg_u32 */
    REW_OP_BACKREF,         /* backref to group arg_u32, flags & 1 = caseless */
    REW_OP_ATOMIC,          /* subprogram index arg_u32 (possessive / atomic group) */
    REW_OP_LOOKAHEAD,       /* subprogram index arg_u32 (flags & 1 = negative) */
    REW_OP_LOOKBEHIND,      /* subprogram index arg_u32 (flags & 1 = negative) */
    REW_OP_LOOP_CHK         /* empty-match loop guard id = arg_u32 */
} rew_opcode;

#define REW_ANC_BOL          1U /* ^ (respects MULTILINE) */
#define REW_ANC_EOL          2U /* $ (respects MULTILINE / DOLLAR_ENDONLY) */
#define REW_ANC_START        3U /* \A */
#define REW_ANC_END          4U /* \z */
#define REW_ANC_END_NL       5U /* \Z */
#define REW_ANC_WORD_BOUND   6U /* \b */
#define REW_ANC_NOT_WORD_BND 7U /* \B */

typedef struct rew_inst {
    unsigned char   op;
    unsigned char   flags;
    dg_pcre2_uint32 arg;   /* cp, class idx, slot, group, subprog idx, anchor kind */
    int             out1;
    int             out2;
} rew_inst;

typedef struct rew_subprog {
    rew_inst *code;
    size_t    code_len;
    size_t    code_cap;
    size_t    max_lb_units; /* max lookbehind width in wchar_t units */
    int       min_len;      /* min characters matched */
    int       max_len;      /* max characters matched (-1 = unbounded) */
} rew_subprog;

typedef struct rew_named_group {
    wchar_t name[REW_MAX_NAME_LEN];
    int     group;
} rew_named_group;

struct dg_regexp_w {
    rew_inst        *code;
    size_t           code_len;
    size_t           code_cap;

    rew_class       *classes;
    size_t           class_count;
    size_t           class_cap;

    rew_subprog     *subprogs;
    size_t           subprog_count;
    size_t           subprog_cap;

    rew_named_group *names;
    size_t           name_count;
    size_t           name_cap;

    dg_pcre2_uint32  compile_opts;
    int              num_captures;     /* >= 1 (includes group 0) */
    int              num_loop_guards;
    int              dfa_eligible;
    int              is_anchored_start;
    unsigned long    match_limit;
    unsigned long    dfa_cache_limit;

    /* Fast literal prefix acceleration */
    dg_pcre2_uint32  prefix[REW_MAX_PREFIX_LEN];
    size_t           prefix_len;
    int              prefix_caseless;
};

/* ========================================================================= */
/* Error Messages (Wide)                                                     */
/* ========================================================================= */

static const char *rew_error_cstr(int code)
{
    switch (code) {
        case DG_PCRE2_ERROR_NONE:                    return "no error";
        case DG_PCRE2_ERROR_END_BACKSLASH:           return "\\ at end of pattern";
        case DG_PCRE2_ERROR_QUANTIFIER_OUT_OF_ORDER: return "numbers out of order in {} quantifier";
        case DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG:      return "number too big in {} quantifier";
        case DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET:  return "missing terminating ] for character class";
        case DG_PCRE2_ERROR_CLASS_RANGE_ORDER:       return "range out of order in character class";
        case DG_PCRE2_ERROR_QUANTIFIER_INVALID:      return "quantifier does not follow a repeatable item";
        case DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q:    return "unrecognized character after (? or (?-";
        case DG_PCRE2_ERROR_MISSING_CLOSING_PAREN:   return "missing closing parenthesis";
        case DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN: return "reference to non-existent subpattern";
        case DG_PCRE2_ERROR_MISSING_COMMENT_CLOSING: return "missing ) after (?# comment";
        case DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP: return "parentheses are too deeply nested";
        case DG_PCRE2_ERROR_HEAP_FAILED:             return "failed to allocate memory";
        case DG_PCRE2_ERROR_UNMATCHED_CLOSING_PAREN: return "unmatched closing parenthesis";
        case DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED:    return "lookbehind assertion is not bounded length";
        case DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS:     return "unknown POSIX class name";
        case DG_PCRE2_ERROR_HEX_CODE_TOO_BIG:        return "hexadecimal code too big";
        case DG_PCRE2_ERROR_INVALID_ESCAPE:          return "unrecognized or invalid escape sequence";
        case DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED: return "subpattern name expected";
        case DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME: return "two named subpatterns have the same name";
        case DG_PCRE2_ERROR_SUBPATTERN_NAME_TOO_LONG: return "subpattern name is too long";
        case DG_PCRE2_ERROR_TOO_MANY_CAPTURES:       return "too many capturing subpatterns";
        case DG_PCRE2_ERROR_MISSING_HEX_BRACE:       return "missing } in \\x{...}";
        case DG_PCRE2_ERROR_COMPILE_NULL:            return "pattern pointer is NULL";
        case DG_PCRE2_ERROR_NOMATCH:                 return "no match";
        case DG_PCRE2_ERROR_BADOFFSET:               return "bad start offset";
        case DG_PCRE2_ERROR_BADOPTION:               return "bad option";
        case DG_PCRE2_ERROR_BADREPLACEMENT:          return "invalid replacement syntax";
        case DG_PCRE2_ERROR_DEPTHLIMIT:              return "recursion/lookaround depth limit exceeded";
        case DG_PCRE2_ERROR_MATCHLIMIT:              return "backtracking match limit exceeded";
        case DG_PCRE2_ERROR_NOMEMORY:                return "out of memory or buffer too small";
        case DG_PCRE2_ERROR_NOSUBSTRING:             return "substring not found";
        case DG_PCRE2_ERROR_NULL:                    return "NULL argument";
        case DG_PCRE2_ERROR_UNSET:                   return "capture group unset";
        default:                                     return NULL;
    }
}

static void rew_copy_ascii_to_w(wchar_t *dst, size_t dst_cap, const char *src)
{
    size_t i = 0;
    if (dst == NULL || dst_cap == 0) {
        return;
    }
    if (src != NULL) {
        while (src[i] != '\0' && i + 1 < dst_cap) {
            dst[i] = (wchar_t)(unsigned char)src[i];
            ++i;
        }
    }
    dst[i] = (wchar_t)0;
}

int EXPORT dg_regerror_msg_w(int errorcode, wchar_t *buffer, size_t bufflen)
{
    const char *msg = rew_error_cstr(errorcode);
    size_t len;

    if (buffer == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (msg == NULL) {
        if (bufflen > 0) buffer[0] = (wchar_t)0;
        return DG_PCRE2_ERROR_BADDATA;
    }
    len = strlen(msg);
    if (bufflen == 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    rew_copy_ascii_to_w(buffer, bufflen, msg);
    if (len + 1 > bufflen) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    return (int)len;
}

/* ========================================================================= */
/* Pattern Compiler (Wide Recursive Descent -> Flat Bytecode)                */
/* ========================================================================= */

typedef struct rew_compiler {
    dg_regexp_w     *re;
    const wchar_t   *pat;
    size_t           pat_len;
    size_t           pos;
    dg_pcre2_uint32  flags;
    int              depth;
    int              err_code;
    size_t           err_offset;

    /* Active code buffer (points to re->code or a subprogram buffer) */
    rew_inst       **code_ptr;
    size_t          *len_ptr;
    size_t          *cap_ptr;
} rew_compiler;

static int rew_fail(rew_compiler *c, int code, size_t off)
{
    if (c->err_code == DG_PCRE2_ERROR_NONE) {
        c->err_code = code;
        c->err_offset = off;
    }
    return -1;
}

static int rew_emit(rew_compiler *c, unsigned char op, unsigned char flags,
                    dg_pcre2_uint32 arg, int out1, int out2)
{
    rew_inst *arr;
    size_t len = *c->len_ptr;
    size_t cap = *c->cap_ptr;

    if (len >= cap) {
        size_t ncap = (cap == 0) ? 32 : (cap * 2);
        arr = (rew_inst *)g_dg_alloc.realloc_fn(*c->code_ptr, ncap * sizeof(rew_inst));
        if (arr == NULL) {
            return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
        }
        *c->code_ptr = arr;
        *c->cap_ptr = ncap;
    }

    arr = *c->code_ptr;
    arr[len].op = op;
    arr[len].flags = flags;
    arr[len].arg = arg;
    arr[len].out1 = out1;
    arr[len].out2 = out2;
    *c->len_ptr = len + 1;
    return (int)len;
}

static int rew_add_class(rew_compiler *c, rew_class **out_cls)
{
    dg_regexp_w *re = c->re;
    if (re->class_count >= re->class_cap) {
        size_t ncap = (re->class_cap == 0) ? 8 : (re->class_cap * 2);
        rew_class *nc = (rew_class *)g_dg_alloc.realloc_fn(re->classes, ncap * sizeof(rew_class));
        if (nc == NULL) {
            return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
        }
        re->classes = nc;
        re->class_cap = ncap;
    }
    memset(&re->classes[re->class_count], 0, sizeof(rew_class));
    *out_cls = &re->classes[re->class_count];
    return (int)(re->class_count++);
}

static int rew_add_subprog(rew_compiler *c)
{
    dg_regexp_w *re = c->re;
    if (re->subprog_count >= re->subprog_cap) {
        size_t ncap = (re->subprog_cap == 0) ? 4 : (re->subprog_cap * 2);
        rew_subprog *ns = (rew_subprog *)g_dg_alloc.realloc_fn(re->subprogs, ncap * sizeof(rew_subprog));
        if (ns == NULL) {
            return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
        }
        re->subprogs = ns;
        re->subprog_cap = ncap;
    }
    memset(&re->subprogs[re->subprog_count], 0, sizeof(rew_subprog));
    return (int)(re->subprog_count++);
}

static int rew_add_named_group(rew_compiler *c, const wchar_t *name, size_t nlen, int group)
{
    dg_regexp_w *re = c->re;
    size_t i;

    if (nlen == 0) {
        return rew_fail(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, c->pos);
    }
    if (nlen >= REW_MAX_NAME_LEN) {
        return rew_fail(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_TOO_LONG, c->pos);
    }

    if ((re->compile_opts & DG_PCRE2_DUPNAMES) == 0UL) {
        for (i = 0; i < re->name_count; ++i) {
            if (rew_wstrlen(re->names[i].name) == nlen &&
                memcmp(re->names[i].name, name, nlen * sizeof(wchar_t)) == 0) {
                return rew_fail(c, DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME, c->pos);
            }
        }
    }

    if (re->name_count >= re->name_cap) {
        size_t ncap = (re->name_cap == 0) ? 8 : (re->name_cap * 2);
        rew_named_group *nn = (rew_named_group *)g_dg_alloc.realloc_fn(re->names, ncap * sizeof(rew_named_group));
        if (nn == NULL) {
            return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
        }
        re->names = nn;
        re->name_cap = ncap;
    }

    memcpy(re->names[re->name_count].name, name, nlen * sizeof(wchar_t));
    re->names[re->name_count].name[nlen] = (wchar_t)0;
    re->names[re->name_count].group = group;
    re->name_count++;
    return 0;
}

static int rew_find_named_group_len(const dg_regexp_w *re, const wchar_t *name, size_t nlen)
{
    size_t i;
    if (re == NULL || name == NULL || nlen == 0) {
        return -1;
    }
    for (i = 0; i < re->name_count; ++i) {
        if (rew_wstrlen(re->names[i].name) == nlen &&
            memcmp(re->names[i].name, name, nlen * sizeof(wchar_t)) == 0) {
            return re->names[i].group;
        }
    }
    return -1;
}

static void rew_skip_extended(rew_compiler *c)
{
    if ((c->flags & DG_PCRE2_EXTENDED) == 0UL) {
        return;
    }
    while (c->pos < c->pat_len) {
        dg_pcre2_uint32 ch = (dg_pcre2_uint32)(unsigned long)c->pat[c->pos];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n' || ch == '\f' || ch == '\v') {
            c->pos++;
        } else if (ch == '#') {
            c->pos++;
            while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)'\n') {
                c->pos++;
            }
        } else {
            break;
        }
    }
}

static int rew_hex_val(dg_pcre2_uint32 ch)
{
    if (ch >= '0' && ch <= '9') return (int)(ch - '0');
    if (ch >= 'a' && ch <= 'f') return (int)(ch - 'a' + 10);
    if (ch >= 'A' && ch <= 'F') return (int)(ch - 'A' + 10);
    return -1;
}

/*
 * Parse \xHH, \x{H...}, \uHHHH, \n, \r, \t, \f, \v, \a, \e, \0, or literal char.
 */
static int rew_parse_escape_cp(rew_compiler *c, dg_pcre2_uint32 *out_cp)
{
    dg_pcre2_uint32 ch;
    size_t step;

    if (c->pos >= c->pat_len) {
        return rew_fail(c, DG_PCRE2_ERROR_END_BACKSLASH, c->pos);
    }

    step = rew_decode_cp(c->pat, c->pat_len, c->pos, &ch);
    c->pos += step;

    switch (ch) {
        case 'n': *out_cp = '\n'; return 0;
        case 'r': *out_cp = '\r'; return 0;
        case 't': *out_cp = '\t'; return 0;
        case 'f': *out_cp = '\f'; return 0;
        case 'v': *out_cp = '\v'; return 0;
        case 'a': *out_cp = 0x07UL; return 0;
        case 'e': *out_cp = 0x1BUL; return 0;
        case '0': *out_cp = 0x00UL; return 0;
        case 'x': {
            dg_pcre2_uint32 val = 0;
            if (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'{') {
                int digits = 0;
                c->pos++;
                while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)'}') {
                    int hv = rew_hex_val((dg_pcre2_uint32)(unsigned long)c->pat[c->pos]);
                    if (hv < 0) {
                        return rew_fail(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos);
                    }
                    if (val > 0x10FFFFUL) {
                        return rew_fail(c, DG_PCRE2_ERROR_HEX_CODE_TOO_BIG, c->pos);
                    }
                    val = (val << 4) | (dg_pcre2_uint32)hv;
                    digits++;
                    c->pos++;
                }
                if (c->pos >= c->pat_len || c->pat[c->pos] != (wchar_t)'}') {
                    return rew_fail(c, DG_PCRE2_ERROR_MISSING_HEX_BRACE, c->pos);
                }
                c->pos++;
                if (digits == 0 || val > 0x10FFFFUL) {
                    return rew_fail(c, DG_PCRE2_ERROR_HEX_CODE_TOO_BIG, c->pos);
                }
                *out_cp = val;
                return 0;
            } else {
                int k;
                for (k = 0; k < 2 && c->pos < c->pat_len; ++k) {
                    int hv = rew_hex_val((dg_pcre2_uint32)(unsigned long)c->pat[c->pos]);
                    if (hv < 0) break;
                    val = (val << 4) | (dg_pcre2_uint32)hv;
                    c->pos++;
                }
                *out_cp = val;
                return 0;
            }
        }
        case 'u': {
            dg_pcre2_uint32 val = 0;
            int k;
            for (k = 0; k < 4; ++k) {
                int hv;
                if (c->pos >= c->pat_len) {
                    return rew_fail(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos);
                }
                hv = rew_hex_val((dg_pcre2_uint32)(unsigned long)c->pat[c->pos]);
                if (hv < 0) {
                    return rew_fail(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos);
                }
                val = (val << 4) | (dg_pcre2_uint32)hv;
                c->pos++;
            }
            *out_cp = val;
            return 0;
        }
        default:
            *out_cp = ch;
            return 0;
    }
}

static int rew_match_ascii_tag(const wchar_t *s, size_t len, size_t pos, const char *tag)
{
    size_t i = 0;
    while (tag[i] != '\0') {
        if (pos + i >= len || s[pos + i] != (wchar_t)(unsigned char)tag[i]) {
            return 0;
        }
        ++i;
    }
    return 1;
}

static int rew_parse_posix_class(rew_compiler *c, rew_class *cls)
{
    /* Called positioned at '[' of "[:name:]" */
    size_t start = c->pos;
    size_t name_start = c->pos + 2;
    size_t name_end;
    int neg = 0;
    size_t p;

    if (name_start >= c->pat_len) {
        return 0;
    }
    if (c->pat[name_start] == (wchar_t)'^') {
        neg = 1;
        name_start++;
    }
    p = name_start;
    while (p + 1 < c->pat_len && !(c->pat[p] == (wchar_t)':' && c->pat[p + 1] == (wchar_t)']')) {
        p++;
    }
    if (p + 1 >= c->pat_len) {
        return 0; /* not a POSIX class */
    }
    name_end = p;
    c->pos = p + 2;

    if (neg) {
        /* Negated POSIX class like [:^digit:] */
        if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "digit")) {
            cls->shorthands |= REW_CLS_NOT_DIGIT;
            return 1;
        }
        if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "space")) {
            cls->shorthands |= REW_CLS_NOT_SPACE;
            return 1;
        }
        if (name_end - name_start == 4 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "word")) {
            cls->shorthands |= REW_CLS_NOT_WORD;
            return 1;
        }
        c->pos = start;
        return rew_fail(c, DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS, start);
    }

    if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "digit")) {
        cls->shorthands |= REW_CLS_DIGIT;
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "space")) {
        cls->shorthands |= REW_CLS_SPACE;
    } else if (name_end - name_start == 4 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "word")) {
        cls->shorthands |= REW_CLS_WORD;
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "alpha")) {
        rew_class_add_range(cls, 'A', 'Z', 0);
        rew_class_add_range(cls, 'a', 'z', 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "alnum")) {
        rew_class_add_range(cls, 'A', 'Z', 0);
        rew_class_add_range(cls, 'a', 'z', 0);
        rew_class_add_range(cls, '0', '9', 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "upper")) {
        rew_class_add_range(cls, 'A', 'Z', (c->flags & DG_PCRE2_CASELESS) ? 1 : 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "lower")) {
        rew_class_add_range(cls, 'a', 'z', (c->flags & DG_PCRE2_CASELESS) ? 1 : 0);
    } else if (name_end - name_start == 6 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "xdigit")) {
        rew_class_add_range(cls, '0', '9', 0);
        rew_class_add_range(cls, 'A', 'F', 0);
        rew_class_add_range(cls, 'a', 'f', 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "blank")) {
        rew_class_set_ascii(cls, ' ');
        rew_class_set_ascii(cls, '\t');
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "cntrl")) {
        rew_class_add_range(cls, 0x00, 0x1F, 0);
        rew_class_set_ascii(cls, 0x7F);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "print")) {
        rew_class_add_range(cls, 0x20, 0x7E, 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "graph")) {
        rew_class_add_range(cls, 0x21, 0x7E, 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "ascii")) {
        rew_class_add_range(cls, 0x00, 0x7F, 0);
    } else if (name_end - name_start == 5 && rew_match_ascii_tag(c->pat, c->pat_len, name_start, "punct")) {
        rew_class_add_range(cls, 0x21, 0x2F, 0);
        rew_class_add_range(cls, 0x3A, 0x40, 0);
        rew_class_add_range(cls, 0x5B, 0x60, 0);
        rew_class_add_range(cls, 0x7B, 0x7E, 0);
    } else {
        c->pos = start;
        return rew_fail(c, DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS, start);
    }

    return 1;
}

static int rew_parse_char_class(rew_compiler *c)
{
    rew_class *cls = NULL;
    int cls_idx;
    int first = 1;
    int caseless = (c->flags & DG_PCRE2_CASELESS) ? 1 : 0;

    cls_idx = rew_add_class(c, &cls);
    if (cls_idx < 0) {
        return -1;
    }
    cls->caseless = (unsigned char)caseless;

    if (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'^') {
        cls->negated = 1;
        c->pos++;
    }

    if (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)']' &&
        (c->re->compile_opts & DG_PCRE2_ALLOW_EMPTY_CLASS)) {
        c->pos++;
        return rew_emit(c, REW_OP_CLASS, 0, (dg_pcre2_uint32)cls_idx, -1, -1);
    }

    while (c->pos < c->pat_len) {
        dg_pcre2_uint32 cp = 0;
        int is_shorthand = 0;

        if (!first && c->pat[c->pos] == (wchar_t)']') {
            c->pos++;
            return rew_emit(c, REW_OP_CLASS, 0, (dg_pcre2_uint32)cls_idx, -1, -1);
        }
        first = 0;

        /* POSIX bracket class [:...:] */
        if (c->pat[c->pos] == (wchar_t)'[' && c->pos + 1 < c->pat_len &&
            c->pat[c->pos + 1] == (wchar_t)':') {
            int prc = rew_parse_posix_class(c, cls);
            if (prc < 0) return -1;
            if (prc > 0) continue;
        }

        if (c->pat[c->pos] == (wchar_t)'\\') {
            c->pos++;
            if (c->pos >= c->pat_len) {
                return rew_fail(c, DG_PCRE2_ERROR_END_BACKSLASH, c->pos);
            }
            switch (c->pat[c->pos]) {
                case 'd': cls->shorthands |= REW_CLS_DIGIT;     is_shorthand = 1; c->pos++; break;
                case 'D': cls->shorthands |= REW_CLS_NOT_DIGIT; is_shorthand = 1; c->pos++; break;
                case 'w': cls->shorthands |= REW_CLS_WORD;      is_shorthand = 1; c->pos++; break;
                case 'W': cls->shorthands |= REW_CLS_NOT_WORD;  is_shorthand = 1; c->pos++; break;
                case 's': cls->shorthands |= REW_CLS_SPACE;     is_shorthand = 1; c->pos++; break;
                case 'S': cls->shorthands |= REW_CLS_NOT_SPACE; is_shorthand = 1; c->pos++; break;
                default:
                    if (rew_parse_escape_cp(c, &cp) != 0) return -1;
                    break;
            }
        } else {
            c->pos += rew_decode_cp(c->pat, c->pat_len, c->pos, &cp);
        }

        if (is_shorthand) {
            continue;
        }

        /* Range a-z */
        if (c->pos + 1 < c->pat_len && c->pat[c->pos] == (wchar_t)'-' &&
            c->pat[c->pos + 1] != (wchar_t)']') {
            dg_pcre2_uint32 hi = 0;
            c->pos++; /* consume '-' */
            if (c->pat[c->pos] == (wchar_t)'\\') {
                c->pos++;
                if (rew_parse_escape_cp(c, &hi) != 0) return -1;
            } else {
                c->pos += rew_decode_cp(c->pat, c->pat_len, c->pos, &hi);
            }
            if (cp > hi) {
                return rew_fail(c, DG_PCRE2_ERROR_CLASS_RANGE_ORDER, c->pos);
            }
            if (rew_class_add_range(cls, cp, hi, caseless) != 0) {
                return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
            }
        } else {
            if (rew_class_add_range(cls, cp, cp, caseless) != 0) {
                return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
            }
        }
    }

    return rew_fail(c, DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET, c->pos);
}

static int rew_parse_alt(rew_compiler *c);

/*
 * Compile a subexpression into an isolated rew_subprog (used by lookahead,
 * lookbehind, atomic groups, and possessive quantifiers).
 */
static int rew_compile_subprog_from_slice(rew_compiler *c, int slice_start, int slice_end)
{
    int sp_idx = rew_add_subprog(c);
    rew_subprog *sp;
    int count;
    int i;

    if (sp_idx < 0) {
        return -1;
    }
    sp = &c->re->subprogs[sp_idx];
    count = slice_end - slice_start;
    sp->code = (rew_inst *)g_dg_alloc.malloc_fn((size_t)(count + 1) * sizeof(rew_inst));
    if (sp->code == NULL) {
        return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
    }
    sp->code_cap = (size_t)(count + 1);
    sp->code_len = (size_t)(count + 1);

    for (i = 0; i < count; ++i) {
        rew_inst inst = (*c->code_ptr)[slice_start + i];
        if (inst.out1 >= slice_start && inst.out1 <= slice_end) {
            inst.out1 -= slice_start;
        }
        if (inst.out2 >= slice_start && inst.out2 <= slice_end) {
            inst.out2 -= slice_start;
        }
        sp->code[i] = inst;
    }
    sp->code[count].op = REW_OP_MATCH;
    sp->code[count].flags = 0;
    sp->code[count].arg = 0;
    sp->code[count].out1 = -1;
    sp->code[count].out2 = -1;

    /* Truncate caller buffer back to slice_start */
    *c->len_ptr = (size_t)slice_start;
    return sp_idx;
}

/*
 * Compute static max code-unit span of a compiled subprogram for lookbehind.
 * Returns max wchar_t units (<= 256), or -1 if unbounded.
 */
static int rew_subprog_max_units(const rew_subprog *sp)
{
    size_t i;
    int total = 0;

    for (i = 0; i < sp->code_len; ++i) {
        rew_opcode op = (rew_opcode)sp->code[i].op;
        if (op == REW_OP_SPLIT) {
            /* Backward jump means unbounded quantifier (* or +) */
            if (sp->code[i].out1 <= (int)i || sp->code[i].out2 <= (int)i) {
                return -1;
            }
        } else if (op == REW_OP_JMP) {
            if (sp->code[i].out1 <= (int)i) {
                return -1;
            }
        } else if (op == REW_OP_CHAR || op == REW_OP_ANY || op == REW_OP_CLASS) {
            total += (sizeof(wchar_t) == 2) ? 2 : 1;
        } else if (op == REW_OP_BACKREF) {
            return -1;
        }
    }
    if (total > 256) {
        total = 256;
    }
    return total;
}

static int rew_parse_group(rew_compiler *c)
{
    dg_pcre2_uint32 saved_flags = c->flags;
    int capturing = ((c->flags & DG_PCRE2_NO_AUTO_CAPTURE) == 0UL);
    int group_num = 0;
    int is_atomic = 0;
    int is_lookahead = 0;
    int is_lookbehind = 0;
    int is_neg = 0;
    int start_pc;

    if (++c->depth > REW_MAX_PARENS_DEPTH) {
        return rew_fail(c, DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP, c->pos);
    }

    if (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'?') {
        c->pos++;
        if (c->pos >= c->pat_len) {
            return rew_fail(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
        }

        if (c->pat[c->pos] == (wchar_t)'#') {
            /* Comment (?#...) */
            c->pos++;
            while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)')') {
                c->pos++;
            }
            if (c->pos >= c->pat_len) {
                return rew_fail(c, DG_PCRE2_ERROR_MISSING_COMMENT_CLOSING, c->pos);
            }
            c->pos++;
            c->depth--;
            return 0;
        } else if (c->pat[c->pos] == (wchar_t)':') {
            capturing = 0;
            c->pos++;
        } else if (c->pat[c->pos] == (wchar_t)'>') {
            capturing = 0;
            is_atomic = 1;
            c->re->dfa_eligible = 0;
            c->pos++;
        } else if (c->pat[c->pos] == (wchar_t)'=') {
            capturing = 0;
            is_lookahead = 1;
            is_neg = 0;
            c->re->dfa_eligible = 0;
            c->pos++;
        } else if (c->pat[c->pos] == (wchar_t)'!') {
            capturing = 0;
            is_lookahead = 1;
            is_neg = 1;
            c->re->dfa_eligible = 0;
            c->pos++;
        } else if (c->pat[c->pos] == (wchar_t)'<') {
            c->pos++;
            if (c->pos >= c->pat_len) {
                return rew_fail(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
            }
            if (c->pat[c->pos] == (wchar_t)'=') {
                capturing = 0;
                is_lookbehind = 1;
                is_neg = 0;
                c->re->dfa_eligible = 0;
                c->pos++;
            } else if (c->pat[c->pos] == (wchar_t)'!') {
                capturing = 0;
                is_lookbehind = 1;
                is_neg = 1;
                c->re->dfa_eligible = 0;
                c->pos++;
            } else {
                /* Named capturing group (?<name>...) */
                size_t nstart = c->pos;
                while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)'>') {
                    c->pos++;
                }
                if (c->pos >= c->pat_len) {
                    return rew_fail(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, nstart);
                }
                capturing = 1;
                if (c->re->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                    return rew_fail(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, nstart);
                }
                group_num = c->re->num_captures++;
                if (rew_add_named_group(c, c->pat + nstart, c->pos - nstart, group_num) != 0) {
                    return -1;
                }
                c->pos++; /* consume '>' */
            }
        } else if (c->pat[c->pos] == (wchar_t)'\'') {
            /* Named capturing group (?'name'...) */
            size_t nstart;
            c->pos++;
            nstart = c->pos;
            while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)'\'') {
                c->pos++;
            }
            if (c->pos >= c->pat_len) {
                return rew_fail(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, nstart);
            }
            capturing = 1;
            if (c->re->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                return rew_fail(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, nstart);
            }
            group_num = c->re->num_captures++;
            if (rew_add_named_group(c, c->pat + nstart, c->pos - nstart, group_num) != 0) {
                return -1;
            }
            c->pos++; /* consume '\'' */
        } else if (c->pat[c->pos] == (wchar_t)'P') {
            c->pos++;
            if (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'<') {
                /* (?P<name>...) */
                size_t nstart;
                c->pos++;
                nstart = c->pos;
                while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)'>') {
                    c->pos++;
                }
                if (c->pos >= c->pat_len) {
                    return rew_fail(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, nstart);
                }
                capturing = 1;
                if (c->re->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                    return rew_fail(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, nstart);
                }
                group_num = c->re->num_captures++;
                if (rew_add_named_group(c, c->pat + nstart, c->pos - nstart, group_num) != 0) {
                    return -1;
                }
                c->pos++;
            } else if (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'=') {
                /* (?P=name) named backreference */
                size_t nstart;
                int g;
                c->pos++;
                nstart = c->pos;
                while (c->pos < c->pat_len && c->pat[c->pos] != (wchar_t)')') {
                    c->pos++;
                }
                if (c->pos >= c->pat_len) {
                    return rew_fail(c, DG_PCRE2_ERROR_MISSING_CLOSING_PAREN, nstart);
                }
                g = rew_find_named_group_len(c->re, c->pat + nstart, c->pos - nstart);
                if (g <= 0) {
                    return rew_fail(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, nstart);
                }
                c->pos++; /* consume ')' */
                c->re->dfa_eligible = 0;
                c->depth--;
                return rew_emit(c, REW_OP_BACKREF,
                                (unsigned char)((c->flags & DG_PCRE2_CASELESS) ? 1 : 0),
                                (dg_pcre2_uint32)g, -1, -1);
            } else {
                return rew_fail(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
            }
        } else {
            /* Inline modifiers (?imsxU-imsxU) or (?imsxU:...) */
            int clear_mode = 0;
            dg_pcre2_uint32 new_flags = c->flags;
            int saw_any = 0;

            while (c->pos < c->pat_len) {
                wchar_t fc = c->pat[c->pos];
                dg_pcre2_uint32 bit = 0;
                if (fc == (wchar_t)'-') {
                    clear_mode = 1;
                    saw_any = 1;
                    c->pos++;
                    continue;
                }
                if (fc == (wchar_t)'i') bit = DG_PCRE2_CASELESS;
                else if (fc == (wchar_t)'m') bit = DG_PCRE2_MULTILINE;
                else if (fc == (wchar_t)'s') bit = DG_PCRE2_DOTALL;
                else if (fc == (wchar_t)'x') bit = DG_PCRE2_EXTENDED;
                else if (fc == (wchar_t)'U') bit = DG_PCRE2_UNGREEDY;
                else break;

                saw_any = 1;
                if (clear_mode) new_flags &= ~bit;
                else new_flags |= bit;
                c->pos++;
            }

            if (!saw_any || c->pos >= c->pat_len) {
                return rew_fail(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
            }
            if (c->pat[c->pos] == (wchar_t)')') {
                /* Standalone modifier (?i) affects remainder of current scope */
                c->flags = new_flags;
                c->pos++;
                c->depth--;
                return 0;
            } else if (c->pat[c->pos] == (wchar_t)':') {
                capturing = 0;
                c->flags = new_flags;
                c->pos++;
            } else {
                return rew_fail(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
            }
        }
    } else if (capturing) {
        if (c->re->num_captures >= DG_REGEXP_MAX_CAPTURES) {
            return rew_fail(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, c->pos);
        }
        group_num = c->re->num_captures++;
    }

    start_pc = (int)(*c->len_ptr);

    if (capturing) {
        if (rew_emit(c, REW_OP_SAVE, 0, (dg_pcre2_uint32)(group_num * 2), -1, -1) < 0) {
            return -1;
        }
    }

    if (rew_parse_alt(c) < 0) {
        return -1;
    }

    if (c->pos >= c->pat_len || c->pat[c->pos] != (wchar_t)')') {
        return rew_fail(c, DG_PCRE2_ERROR_MISSING_CLOSING_PAREN, c->pos);
    }
    c->pos++;

    if (capturing) {
        if (rew_emit(c, REW_OP_SAVE, 0, (dg_pcre2_uint32)(group_num * 2 + 1), -1, -1) < 0) {
            return -1;
        }
    }

    if (is_atomic || is_lookahead || is_lookbehind) {
        int end_pc = (int)(*c->len_ptr);
        int sp_idx = rew_compile_subprog_from_slice(c, start_pc, end_pc);
        if (sp_idx < 0) {
            return -1;
        }
        if (is_lookbehind) {
            int max_u = rew_subprog_max_units(&c->re->subprogs[sp_idx]);
            if (max_u < 0) {
                return rew_fail(c, DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED, c->pos);
            }
            c->re->subprogs[sp_idx].max_lb_units = (size_t)max_u;
            if (rew_emit(c, REW_OP_LOOKBEHIND, (unsigned char)is_neg,
                         (dg_pcre2_uint32)sp_idx, -1, -1) < 0) {
                return -1;
            }
        } else if (is_lookahead) {
            if (rew_emit(c, REW_OP_LOOKAHEAD, (unsigned char)is_neg,
                         (dg_pcre2_uint32)sp_idx, -1, -1) < 0) {
                return -1;
            }
        } else {
            if (rew_emit(c, REW_OP_ATOMIC, 0, (dg_pcre2_uint32)sp_idx, -1, -1) < 0) {
                return -1;
            }
        }
    }

    c->flags = saved_flags;
    c->depth--;
    return 0;
}

static int rew_parse_atom(rew_compiler *c, int *can_quantify)
{
    wchar_t ch;
    *can_quantify = 1;

    rew_skip_extended(c);
    if (c->pos >= c->pat_len) {
        *can_quantify = 0;
        return 0;
    }

    ch = c->pat[c->pos];

    if (ch == (wchar_t)'(') {
        int before = (int)(*c->len_ptr);
        c->pos++;
        if (rew_parse_group(c) < 0) return -1;
        if ((int)(*c->len_ptr) == before) {
            *can_quantify = 0; /* (?i) or (?#...) emitted nothing */
        }
        return 0;
    }

    if (ch == (wchar_t)'[') {
        c->pos++;
        return (rew_parse_char_class(c) < 0) ? -1 : 0;
    }

    if (ch == (wchar_t)'.') {
        c->pos++;
        return (rew_emit(c, REW_OP_ANY,
                         (unsigned char)((c->flags & DG_PCRE2_DOTALL) ? 1 : 0),
                         0, -1, -1) < 0) ? -1 : 0;
    }

    if (ch == (wchar_t)'^') {
        unsigned char fl = (unsigned char)((c->flags & DG_PCRE2_MULTILINE) ? 1 : 0);
        c->pos++;
        *can_quantify = 0;
        return (rew_emit(c, REW_OP_ANCHOR, fl, REW_ANC_BOL, -1, -1) < 0) ? -1 : 0;
    }

    if (ch == (wchar_t)'$') {
        unsigned char fl = 0;
        if (c->flags & DG_PCRE2_MULTILINE) fl |= 1;
        if (c->flags & DG_PCRE2_DOLLAR_ENDONLY) fl |= 2;
        c->pos++;
        *can_quantify = 0;
        return (rew_emit(c, REW_OP_ANCHOR, fl, REW_ANC_EOL, -1, -1) < 0) ? -1 : 0;
    }

    if (ch == (wchar_t)'*' || ch == (wchar_t)'+' || ch == (wchar_t)'?') {
        return rew_fail(c, DG_PCRE2_ERROR_QUANTIFIER_INVALID, c->pos);
    }

    if (ch == (wchar_t)'\\') {
        wchar_t esc;
        c->pos++;
        if (c->pos >= c->pat_len) {
            return rew_fail(c, DG_PCRE2_ERROR_END_BACKSLASH, c->pos);
        }
        esc = c->pat[c->pos];

        /* Anchors */
        if (esc == (wchar_t)'A') { c->pos++; *can_quantify = 0; return (rew_emit(c, REW_OP_ANCHOR, 0, REW_ANC_START, -1, -1) < 0) ? -1 : 0; }
        if (esc == (wchar_t)'z') { c->pos++; *can_quantify = 0; return (rew_emit(c, REW_OP_ANCHOR, 0, REW_ANC_END, -1, -1) < 0) ? -1 : 0; }
        if (esc == (wchar_t)'Z') { c->pos++; *can_quantify = 0; return (rew_emit(c, REW_OP_ANCHOR, 0, REW_ANC_END_NL, -1, -1) < 0) ? -1 : 0; }
        if (esc == (wchar_t)'b') { c->pos++; *can_quantify = 0; return (rew_emit(c, REW_OP_ANCHOR, 0, REW_ANC_WORD_BOUND, -1, -1) < 0) ? -1 : 0; }
        if (esc == (wchar_t)'B') { c->pos++; *can_quantify = 0; return (rew_emit(c, REW_OP_ANCHOR, 0, REW_ANC_NOT_WORD_BND, -1, -1) < 0) ? -1 : 0; }

        /* Literal quote \Q...\E */
        if (esc == (wchar_t)'Q') {
            int any = 0;
            c->pos++;
            while (c->pos < c->pat_len) {
                dg_pcre2_uint32 qcp;
                if (c->pat[c->pos] == (wchar_t)'\\' && c->pos + 1 < c->pat_len &&
                    c->pat[c->pos + 1] == (wchar_t)'E') {
                    c->pos += 2;
                    break;
                }
                c->pos += rew_decode_cp(c->pat, c->pat_len, c->pos, &qcp);
                if (rew_emit(c, REW_OP_CHAR,
                             (unsigned char)((c->flags & DG_PCRE2_CASELESS) ? 1 : 0),
                             (c->flags & DG_PCRE2_CASELESS) ? rew_fold_cp(qcp) : qcp,
                             -1, -1) < 0) {
                    return -1;
                }
                any = 1;
            }
            *can_quantify = any;
            return 0;
        }

        /* Shorthand character classes */
        if (esc == (wchar_t)'d' || esc == (wchar_t)'D' ||
            esc == (wchar_t)'w' || esc == (wchar_t)'W' ||
            esc == (wchar_t)'s' || esc == (wchar_t)'S') {
            rew_class *cls = NULL;
            int idx = rew_add_class(c, &cls);
            if (idx < 0) return -1;
            if (esc == (wchar_t)'d') cls->shorthands = REW_CLS_DIGIT;
            else if (esc == (wchar_t)'D') cls->shorthands = REW_CLS_NOT_DIGIT;
            else if (esc == (wchar_t)'w') cls->shorthands = REW_CLS_WORD;
            else if (esc == (wchar_t)'W') cls->shorthands = REW_CLS_NOT_WORD;
            else if (esc == (wchar_t)'s') cls->shorthands = REW_CLS_SPACE;
            else cls->shorthands = REW_CLS_NOT_SPACE;
            c->pos++;
            return (rew_emit(c, REW_OP_CLASS, 0, (dg_pcre2_uint32)idx, -1, -1) < 0) ? -1 : 0;
        }

        /* Numbered backreference \1..\9 */
        if (esc >= (wchar_t)'1' && esc <= (wchar_t)'9') {
            int g = (int)(esc - (wchar_t)'0');
            c->pos++;
            if (g >= c->re->num_captures) {
                return rew_fail(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, c->pos - 1);
            }
            c->re->dfa_eligible = 0;
            return (rew_emit(c, REW_OP_BACKREF,
                             (unsigned char)((c->flags & DG_PCRE2_CASELESS) ? 1 : 0),
                             (dg_pcre2_uint32)g, -1, -1) < 0) ? -1 : 0;
        }

        /* Named backreference \k<name> or \k'name' or \g<name> or \g{n} */
        if ((esc == (wchar_t)'k' || esc == (wchar_t)'g') && c->pos + 1 < c->pat_len) {
            wchar_t open = c->pat[c->pos + 1];
            wchar_t close = (open == (wchar_t)'<') ? (wchar_t)'>'
                          : (open == (wchar_t)'\'') ? (wchar_t)'\''
                          : (open == (wchar_t)'{') ? (wchar_t)'}' : (wchar_t)0;
            if (close != (wchar_t)0) {
                size_t nstart = c->pos + 2;
                size_t p = nstart;
                int g = -1;
                while (p < c->pat_len && c->pat[p] != close) p++;
                if (p >= c->pat_len) {
                    return rew_fail(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos);
                }
                if (open == (wchar_t)'{' && nstart < p &&
                    c->pat[nstart] >= (wchar_t)'0' && c->pat[nstart] <= (wchar_t)'9') {
                    size_t k;
                    g = 0;
                    for (k = nstart; k < p; ++k) {
                        if (c->pat[k] < (wchar_t)'0' || c->pat[k] > (wchar_t)'9') {
                            g = -1;
                            break;
                        }
                        g = g * 10 + (int)(c->pat[k] - (wchar_t)'0');
                    }
                } else {
                    g = rew_find_named_group_len(c->re, c->pat + nstart, p - nstart);
                }
                if (g <= 0 || g >= c->re->num_captures) {
                    return rew_fail(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, nstart);
                }
                c->pos = p + 1;
                c->re->dfa_eligible = 0;
                return (rew_emit(c, REW_OP_BACKREF,
                                 (unsigned char)((c->flags & DG_PCRE2_CASELESS) ? 1 : 0),
                                 (dg_pcre2_uint32)g, -1, -1) < 0) ? -1 : 0;
            }
        }

        /* Escaped code point */
        {
            dg_pcre2_uint32 cp = 0;
            if (rew_parse_escape_cp(c, &cp) != 0) return -1;
            return (rew_emit(c, REW_OP_CHAR,
                             (unsigned char)((c->flags & DG_PCRE2_CASELESS) ? 1 : 0),
                             (c->flags & DG_PCRE2_CASELESS) ? rew_fold_cp(cp) : cp,
                             -1, -1) < 0) ? -1 : 0;
        }
    }

    /* Plain literal wide code point */
    {
        dg_pcre2_uint32 cp = 0;
        c->pos += rew_decode_cp(c->pat, c->pat_len, c->pos, &cp);
        return (rew_emit(c, REW_OP_CHAR,
                         (unsigned char)((c->flags & DG_PCRE2_CASELESS) ? 1 : 0),
                         (c->flags & DG_PCRE2_CASELESS) ? rew_fold_cp(cp) : cp,
                         -1, -1) < 0) ? -1 : 0;
    }
}

/*
 * Parse optional quantifier (*, +, ?, {m}, {m,}, {m,n}) with lazy (?) or possessive (+).
 */
static int rew_try_parse_quantifier(rew_compiler *c, int *has_q,
                                    int *min_rep, int *max_rep,
                                    int *lazy, int *possessive)
{
    size_t saved;
    wchar_t ch;

    *has_q = 0;
    *min_rep = 1;
    *max_rep = 1;
    *lazy = (c->flags & DG_PCRE2_UNGREEDY) ? 1 : 0;
    *possessive = 0;

    rew_skip_extended(c);
    if (c->pos >= c->pat_len) {
        return 0;
    }

    ch = c->pat[c->pos];
    if (ch == (wchar_t)'*') {
        *has_q = 1; *min_rep = 0; *max_rep = -1; c->pos++;
    } else if (ch == (wchar_t)'+') {
        *has_q = 1; *min_rep = 1; *max_rep = -1; c->pos++;
    } else if (ch == (wchar_t)'?') {
        *has_q = 1; *min_rep = 0; *max_rep = 1; c->pos++;
    } else if (ch == (wchar_t)'{') {
        int m = 0, n = -1;
        int has_m = 0, has_comma = 0, has_n = 0;
        saved = c->pos;
        c->pos++;
        while (c->pos < c->pat_len && c->pat[c->pos] >= (wchar_t)'0' && c->pat[c->pos] <= (wchar_t)'9') {
            has_m = 1;
            if (m > 65535) return rew_fail(c, DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG, c->pos);
            m = m * 10 + (int)(c->pat[c->pos] - (wchar_t)'0');
            c->pos++;
        }
        if (has_m && c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)',') {
            has_comma = 1;
            c->pos++;
            n = 0;
            while (c->pos < c->pat_len && c->pat[c->pos] >= (wchar_t)'0' && c->pat[c->pos] <= (wchar_t)'9') {
                has_n = 1;
                if (n > 65535) return rew_fail(c, DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG, c->pos);
                n = n * 10 + (int)(c->pat[c->pos] - (wchar_t)'0');
                c->pos++;
            }
            if (!has_n) n = -1;
        }
        if (has_m && c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'}') {
            c->pos++;
            if (!has_comma) n = m;
            if (n >= 0 && n < m) {
                return rew_fail(c, DG_PCRE2_ERROR_QUANTIFIER_OUT_OF_ORDER, saved);
            }
            *has_q = 1;
            *min_rep = m;
            *max_rep = n;
        } else {
            /* Literal '{' when not a valid {m,n} quantifier */
            c->pos = saved;
            return 0;
        }
    } else {
        return 0;
    }

    if (c->pos < c->pat_len) {
        if (c->pat[c->pos] == (wchar_t)'?') {
            *lazy = !(*lazy);
            c->pos++;
        } else if (c->pat[c->pos] == (wchar_t)'+') {
            *possessive = 1;
            *lazy = 0;
            c->re->dfa_eligible = 0;
            c->pos++;
        }
    }
    return 0;
}

static int rew_parse_seq(rew_compiler *c)
{
    for (;;) {
        int atom_start;
        int atom_end;
        int can_q = 0;
        int has_q = 0, min_rep = 1, max_rep = 1, lazy = 0, possessive = 0;

        rew_skip_extended(c);
        if (c->pos >= c->pat_len ||
            c->pat[c->pos] == (wchar_t)'|' ||
            c->pat[c->pos] == (wchar_t)')') {
            break;
        }

        atom_start = (int)(*c->len_ptr);
        if (rew_parse_atom(c, &can_q) < 0) {
            return -1;
        }
        atom_end = (int)(*c->len_ptr);

        if (rew_try_parse_quantifier(c, &has_q, &min_rep, &max_rep, &lazy, &possessive) < 0) {
            return -1;
        }
        if (!has_q) {
            continue;
        }
        if (!can_q || atom_end <= atom_start) {
            return rew_fail(c, DG_PCRE2_ERROR_QUANTIFIER_INVALID, c->pos);
        }

        /* Apply quantifier over [atom_start .. atom_end) */
        {
            int atom_len = atom_end - atom_start;
            rew_inst *saved_atom = (rew_inst *)g_dg_alloc.malloc_fn((size_t)atom_len * sizeof(rew_inst));
            int k;
            int wrap_start = atom_start;

            if (saved_atom == NULL) {
                return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
            }
            memcpy(saved_atom, (*c->code_ptr) + atom_start, (size_t)atom_len * sizeof(rew_inst));
            *c->len_ptr = (size_t)atom_start;

            if (min_rep > REW_MAX_REPEAT_UNROLL ||
                (max_rep > 0 && max_rep > REW_MAX_REPEAT_UNROLL)) {
                g_dg_alloc.free_fn(saved_atom);
                return rew_fail(c, DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG, c->pos);
            }

            /* 1. Emit min_rep mandatory copies */
            for (k = 0; k < min_rep; ++k) {
                int dst = (int)(*c->len_ptr);
                int delta = dst - atom_start;
                int i;
                for (i = 0; i < atom_len; ++i) {
                    rew_inst ins = saved_atom[i];
                    if (ins.out1 >= atom_start && ins.out1 <= atom_end) ins.out1 += delta;
                    if (ins.out2 >= atom_start && ins.out2 <= atom_end) ins.out2 += delta;
                    if (rew_emit(c, ins.op, ins.flags, ins.arg, ins.out1, ins.out2) < 0) {
                        g_dg_alloc.free_fn(saved_atom);
                        return -1;
                    }
                }
            }

            /* 2. Emit optional bounded copies (max_rep - min_rep) */
            if (max_rep >= 0) {
                int opt_cnt = max_rep - min_rep;
                for (k = 0; k < opt_cnt; ++k) {
                    int sp_pc = rew_emit(c, REW_OP_SPLIT, 0, 0, -1, -1);
                    int body_pc;
                    int after_pc;
                    int delta;
                    int i;
                    if (sp_pc < 0) { g_dg_alloc.free_fn(saved_atom); return -1; }
                    body_pc = (int)(*c->len_ptr);
                    delta = body_pc - atom_start;
                    for (i = 0; i < atom_len; ++i) {
                        rew_inst ins = saved_atom[i];
                        if (ins.out1 >= atom_start && ins.out1 <= atom_end) ins.out1 += delta;
                        if (ins.out2 >= atom_start && ins.out2 <= atom_end) ins.out2 += delta;
                        if (rew_emit(c, ins.op, ins.flags, ins.arg, ins.out1, ins.out2) < 0) {
                            g_dg_alloc.free_fn(saved_atom);
                            return -1;
                        }
                    }
                    after_pc = (int)(*c->len_ptr);
                    (*c->code_ptr)[sp_pc].out1 = lazy ? after_pc : body_pc;
                    (*c->code_ptr)[sp_pc].out2 = lazy ? body_pc : after_pc;
                }
            } else {
                /* 3. Unbounded tail: 0 or more repetitions with empty-match loop guard */
                int sp_pc = rew_emit(c, REW_OP_SPLIT, 0, 0, -1, -1);
                int guard_pc;
                int body_pc;
                int jmp_pc;
                int after_pc;
                int delta;
                int i;
                int gid = c->re->num_loop_guards++;

                if (sp_pc < 0) { g_dg_alloc.free_fn(saved_atom); return -1; }
                guard_pc = rew_emit(c, REW_OP_LOOP_CHK, 0, (dg_pcre2_uint32)gid, -1, -1);
                if (guard_pc < 0) { g_dg_alloc.free_fn(saved_atom); return -1; }

                body_pc = (int)(*c->len_ptr);
                delta = body_pc - atom_start;
                for (i = 0; i < atom_len; ++i) {
                    rew_inst ins = saved_atom[i];
                    if (ins.out1 >= atom_start && ins.out1 <= atom_end) ins.out1 += delta;
                    if (ins.out2 >= atom_start && ins.out2 <= atom_end) ins.out2 += delta;
                    if (rew_emit(c, ins.op, ins.flags, ins.arg, ins.out1, ins.out2) < 0) {
                        g_dg_alloc.free_fn(saved_atom);
                        return -1;
                    }
                }
                jmp_pc = rew_emit(c, REW_OP_JMP, 0, 0, sp_pc, -1);
                if (jmp_pc < 0) { g_dg_alloc.free_fn(saved_atom); return -1; }
                after_pc = (int)(*c->len_ptr);
                (*c->code_ptr)[sp_pc].out1 = lazy ? after_pc : guard_pc;
                (*c->code_ptr)[sp_pc].out2 = lazy ? guard_pc : after_pc;
            }

            g_dg_alloc.free_fn(saved_atom);

            /* Possessive quantifier wraps the entire quantified sequence in an atomic group */
            if (possessive) {
                int end_pc = (int)(*c->len_ptr);
                int sp_idx = rew_compile_subprog_from_slice(c, wrap_start, end_pc);
                if (sp_idx < 0) return -1;
                if (rew_emit(c, REW_OP_ATOMIC, 0, (dg_pcre2_uint32)sp_idx, -1, -1) < 0) {
                    return -1;
                }
            }
        }
    }

    return 0;
}

static int rew_parse_alt(rew_compiler *c)
{
    int first_start = (int)(*c->len_ptr);
    int branch_jmps[64];
    int *dyn_jmps = NULL;
    size_t jmp_count = 0;
    size_t jmp_cap = 64;
    int split_pc = -1;
    size_t i;

    if (rew_parse_seq(c) < 0) {
        return -1;
    }

    while (c->pos < c->pat_len && c->pat[c->pos] == (wchar_t)'|') {
        int b1_end = (int)(*c->len_ptr);
        int b1_len = b1_end - first_start;
        rew_inst *tmp = NULL;
        int jmp_pc;
        int b2_start;
        int j;

        c->pos++; /* consume '|' */

        /* Insert SPLIT before first_start by shifting [first_start .. b1_end) right by 1 */
        if (b1_len > 0) {
            tmp = (rew_inst *)g_dg_alloc.malloc_fn((size_t)b1_len * sizeof(rew_inst));
            if (tmp == NULL) {
                g_dg_alloc.free_fn(dyn_jmps);
                return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
            }
            memcpy(tmp, (*c->code_ptr) + first_start, (size_t)b1_len * sizeof(rew_inst));
        }

        *c->len_ptr = (size_t)first_start;
        split_pc = rew_emit(c, REW_OP_SPLIT, 0, 0, first_start + 1, -1);
        if (split_pc < 0) {
            g_dg_alloc.free_fn(tmp);
            g_dg_alloc.free_fn(dyn_jmps);
            return -1;
        }
        for (j = 0; j < b1_len; ++j) {
            rew_inst ins = tmp[j];
            if (ins.out1 >= first_start && ins.out1 <= b1_end) ins.out1 += 1;
            if (ins.out2 >= first_start && ins.out2 <= b1_end) ins.out2 += 1;
            if (rew_emit(c, ins.op, ins.flags, ins.arg, ins.out1, ins.out2) < 0) {
                g_dg_alloc.free_fn(tmp);
                g_dg_alloc.free_fn(dyn_jmps);
                return -1;
            }
        }
        g_dg_alloc.free_fn(tmp);

        /* Adjust previously recorded branch JMP PCs shifted by +1 */
        for (i = 0; i < jmp_count; ++i) {
            int *arr = (dyn_jmps != NULL) ? dyn_jmps : branch_jmps;
            arr[i] += 1;
        }

        jmp_pc = rew_emit(c, REW_OP_JMP, 0, 0, -1, -1);
        if (jmp_pc < 0) {
            g_dg_alloc.free_fn(dyn_jmps);
            return -1;
        }
        if (jmp_count >= jmp_cap) {
            size_t ncap = jmp_cap * 2;
            int *nj = (int *)g_dg_alloc.malloc_fn(ncap * sizeof(int));
            if (nj == NULL) {
                g_dg_alloc.free_fn(dyn_jmps);
                return rew_fail(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
            }
            memcpy(nj, (dyn_jmps != NULL) ? dyn_jmps : branch_jmps, jmp_count * sizeof(int));
            g_dg_alloc.free_fn(dyn_jmps);
            dyn_jmps = nj;
            jmp_cap = ncap;
        }
        ((dyn_jmps != NULL) ? dyn_jmps : branch_jmps)[jmp_count++] = jmp_pc;

        b2_start = (int)(*c->len_ptr);
        (*c->code_ptr)[split_pc].out2 = b2_start;
        first_start = b2_start;

        if (rew_parse_seq(c) < 0) {
            g_dg_alloc.free_fn(dyn_jmps);
            return -1;
        }
    }

    /* Patch all branch-end JMPs to current PC */
    {
        int end_pc = (int)(*c->len_ptr);
        int *arr = (dyn_jmps != NULL) ? dyn_jmps : branch_jmps;
        for (i = 0; i < jmp_count; ++i) {
            (*c->code_ptr)[arr[i]].out1 = end_pc;
        }
    }

    g_dg_alloc.free_fn(dyn_jmps);
    return 0;
}

/*
 * Analyze compiled bytecode for leading literal prefix & start-anchor hints.
 */
static void rew_analyze_program(dg_regexp_w *re)
{
    size_t pc = 0;
    int saw_prefix_case = -1;

    re->prefix_len = 0;
    re->prefix_caseless = 0;
    re->is_anchored_start = ((re->compile_opts & DG_PCRE2_ANCHORED) != 0UL) ? 1 : 0;

    while (pc < re->code_len) {
        const rew_inst *ins = &re->code[pc];
        if (ins->op == REW_OP_SAVE) {
            pc++;
            continue;
        }
        if (ins->op == REW_OP_ANCHOR) {
            if (re->prefix_len == 0 &&
                (ins->arg == REW_ANC_START ||
                 (ins->arg == REW_ANC_BOL && (ins->flags & 1) == 0))) {
                re->is_anchored_start = 1;
            }
            pc++;
            continue;
        }
        if (ins->op == REW_OP_CHAR && re->prefix_len < REW_MAX_PREFIX_LEN) {
            int ic = (ins->flags & 1) ? 1 : 0;
            if (saw_prefix_case < 0) {
                saw_prefix_case = ic;
                re->prefix_caseless = ic;
            } else if (saw_prefix_case != ic) {
                break;
            }
            re->prefix[re->prefix_len++] = ins->arg;
            pc++;
            continue;
        }
        break;
    }
}

/* ========================================================================= */
/* Compile & Lifecycle API                                                   */
/* ========================================================================= */

dg_regexp_w EXPORT *dg_regcompile_len_w(
    const wchar_t *pattern,
    size_t pattern_len,
    dg_pcre2_uint32 options,
    dg_regexp_error_w *err)
{
    dg_regexp_w *re;
    rew_compiler comp;

    if (err != NULL) {
        err->code = DG_PCRE2_ERROR_NONE;
        err->offset = 0;
        err->msg[0] = (wchar_t)0;
    }

    if (pattern == NULL) {
        if (err != NULL) {
            err->code = DG_PCRE2_ERROR_COMPILE_NULL;
            dg_regerror_msg_w(err->code, err->msg, 128);
        }
        return NULL;
    }

    if (pattern_len == DG_REGEXP_W_NT) {
        pattern_len = rew_wstrlen(pattern);
    }

    re = (dg_regexp_w *)g_dg_alloc.malloc_fn(sizeof(dg_regexp_w));
    if (re == NULL) {
        if (err != NULL) {
            err->code = DG_PCRE2_ERROR_HEAP_FAILED;
            dg_regerror_msg_w(err->code, err->msg, 128);
        }
        return NULL;
    }
    memset(re, 0, sizeof(dg_regexp_w));
    re->compile_opts = options;
    re->num_captures = 1;
    re->dfa_eligible = 1;
    re->match_limit = REW_DEFAULT_MATCH_LIM;
    re->dfa_cache_limit = REW_DEFAULT_DFA_LIM;

    memset(&comp, 0, sizeof(comp));
    comp.re = re;
    comp.pat = pattern;
    comp.pat_len = pattern_len;
    comp.flags = options;
    comp.err_code = DG_PCRE2_ERROR_NONE;
    comp.code_ptr = &re->code;
    comp.len_ptr  = &re->code_len;
    comp.cap_ptr  = &re->code_cap;

    /* Wrap entire pattern in SAVE 0 .. SAVE 1 */
    if (rew_emit(&comp, REW_OP_SAVE, 0, 0, -1, -1) < 0 ||
        rew_parse_alt(&comp) < 0) {
        goto fail;
    }

    if (comp.pos < comp.pat_len) {
        if (comp.pat[comp.pos] == (wchar_t)')') {
            rew_fail(&comp, DG_PCRE2_ERROR_UNMATCHED_CLOSING_PAREN, comp.pos);
        } else {
            rew_fail(&comp, DG_PCRE2_ERROR_INVALID_ESCAPE, comp.pos);
        }
        goto fail;
    }

    if (rew_emit(&comp, REW_OP_SAVE, 0, 1, -1, -1) < 0 ||
        rew_emit(&comp, REW_OP_MATCH, 0, 0, -1, -1) < 0) {
        goto fail;
    }

    rew_analyze_program(re);
    return re;

fail:
    if (err != NULL) {
        err->code = comp.err_code;
        err->offset = comp.err_offset;
        dg_regerror_msg_w(err->code, err->msg, 128);
    }
    dg_regfree_w(re);
    return NULL;
}

dg_regexp_w EXPORT *dg_regcompile_w(
    const wchar_t *pattern,
    dg_pcre2_uint32 options,
    dg_regexp_error_w *err)
{
    return dg_regcompile_len_w(pattern, DG_REGEXP_W_NT, options, err);
}

void EXPORT dg_regfree_w(dg_regexp_w *re)
{
    size_t i;

    if (re == NULL) {
        return;
    }
    for (i = 0; i < re->class_count; ++i) {
        g_dg_alloc.free_fn(re->classes[i].ranges);
    }
    g_dg_alloc.free_fn(re->classes);
    for (i = 0; i < re->subprog_count; ++i) {
        g_dg_alloc.free_fn(re->subprogs[i].code);
    }
    g_dg_alloc.free_fn(re->subprogs);
    g_dg_alloc.free_fn(re->names);
    g_dg_alloc.free_fn(re->code);
    g_dg_alloc.free_fn(re);
}

int EXPORT dg_regcapture_count_w(const dg_regexp_w *re)
{
    return (re != NULL) ? re->num_captures : 0;
}

int EXPORT dg_regnamed_group_w(const dg_regexp_w *re, const wchar_t *name)
{
    if (re == NULL || name == NULL) {
        return -1;
    }
    return rew_find_named_group_len(re, name, rew_wstrlen(name));
}

void EXPORT dg_regset_match_limit_w(dg_regexp_w *re, unsigned long max_steps)
{
    if (re != NULL) {
        re->match_limit = max_steps;
    }
}

void EXPORT dg_regset_dfa_cache_limit_w(dg_regexp_w *re, unsigned long max_states)
{
    if (re != NULL) {
        re->dfa_cache_limit = max_states;
    }
}

int EXPORT dg_regis_dfa_eligible_w(const dg_regexp_w *re)
{
    return (re != NULL) ? re->dfa_eligible : 0;
}

/* ========================================================================= */
/* Anchor Evaluation (Shared by PikeVM and Backtracking VM)                  */
/* ========================================================================= */

static int rew_check_anchor(const wchar_t *subj, size_t len, size_t pos,
                            dg_pcre2_uint32 kind, unsigned char flags,
                            dg_pcre2_uint32 exec_opts)
{
    dg_pcre2_uint32 prev_cp = 0;
    dg_pcre2_uint32 curr_cp = 0;
    int prev_w, curr_w;

    switch (kind) {
        case REW_ANC_START:
            return (pos == 0) ? 1 : 0;

        case REW_ANC_END:
            return (pos == len) ? 1 : 0;

        case REW_ANC_END_NL:
            if (pos == len) return 1;
            if (pos + 1 == len && subj[pos] == (wchar_t)'\n') return 1;
            return 0;

        case REW_ANC_BOL:
            if (pos == 0) {
                return ((exec_opts & DG_PCRE2_NOTBOL) == 0UL) ? 1 : 0;
            }
            if (flags & 1) { /* MULTILINE */
                return (subj[pos - 1] == (wchar_t)'\n') ? 1 : 0;
            }
            return 0;

        case REW_ANC_EOL:
            if (pos == len) {
                return ((exec_opts & DG_PCRE2_NOTEOL) == 0UL) ? 1 : 0;
            }
            if (flags & 1) { /* MULTILINE */
                return (subj[pos] == (wchar_t)'\n') ? 1 : 0;
            }
            if ((flags & 2) == 0) { /* !DOLLAR_ENDONLY */
                if (pos + 1 == len && subj[pos] == (wchar_t)'\n') return 1;
            }
            return 0;

        case REW_ANC_WORD_BOUND:
        case REW_ANC_NOT_WORD_BND:
            prev_w = 0;
            curr_w = 0;
            if (pos > 0) {
                rew_decode_prev_cp(subj, pos, &prev_cp);
                prev_w = rew_is_word(prev_cp);
            }
            if (pos < len) {
                rew_decode_cp(subj, len, pos, &curr_cp);
                curr_w = rew_is_word(curr_cp);
            }
            if (kind == REW_ANC_WORD_BOUND) {
                return (prev_w != curr_w) ? 1 : 0;
            }
            return (prev_w == curr_w) ? 1 : 0;

        default:
            return 0;
    }
}

/* ========================================================================= */
/* Fast Literal Wide Prefix Finder                                           */
/* ========================================================================= */

static int rew_prefix_matches_at(const dg_regexp_w *re, const wchar_t *subj,
                                 size_t len, size_t pos)
{
    size_t i;
    size_t p = pos;

    for (i = 0; i < re->prefix_len; ++i) {
        dg_pcre2_uint32 cp;
        size_t step;
        if (p >= len) return 0;
        step = rew_decode_cp(subj, len, p, &cp);
        if (re->prefix_caseless) {
            cp = rew_fold_cp(cp);
        }
        if (cp != re->prefix[i]) {
            return 0;
        }
        p += step;
    }
    return 1;
}

static size_t rew_find_prefix(const dg_regexp_w *re, const wchar_t *subj,
                              size_t len, size_t start_pos)
{
    size_t p = start_pos;
    dg_pcre2_uint32 first = re->prefix[0];

    if (re->prefix_len == 0) {
        return start_pos;
    }

    /* Ultra-fast BMP exact first-wchar scan */
    if (!re->prefix_caseless && first <= 0xFFFFUL &&
        !(first >= 0xD800UL && first <= 0xDFFFUL)) {
        wchar_t target = (wchar_t)first;
        while (p < len) {
            const wchar_t *hit = wmemchr(subj + p, target, len - p);
            if (hit == NULL) {
                return len + 1;
            }
            p = (size_t)(hit - subj);
            if (re->prefix_len == 1 || rew_prefix_matches_at(re, subj, len, p)) {
                return p;
            }
            p++;
        }
        return len + 1;
    }

    while (p < len) {
        dg_pcre2_uint32 cp;
        size_t step = rew_decode_cp(subj, len, p, &cp);
        if (re->prefix_caseless) cp = rew_fold_cp(cp);
        if (cp == first && rew_prefix_matches_at(re, subj, len, p)) {
            return p;
        }
        p += (step > 0) ? step : 1;
    }
    return len + 1;
}

/* ========================================================================= */
/* Engine A: O(n) Linear-Time Thompson PikeVM (ReDoS-Safe Native wchar_t)    */
/* Uses zero-malloc stack buffers for typical patterns (<= 128 instructions) */
/* ========================================================================= */

typedef struct rew_pike_thread {
    int    pc;
    size_t start_pos;
} rew_pike_thread;

typedef struct rew_pike_list {
    rew_pike_thread *items;
    size_t          *caps_pool;  /* NULL when span-only; cap * num_slots when capturing */
    size_t           num_slots;
    size_t           count;
    size_t           cap;
    unsigned long   *gen;
    unsigned long    cur_gen;
} rew_pike_list;

static int rew_pike_add_thread(const dg_regexp_w *re, rew_pike_list *lst,
                               int pc, size_t start_pos,
                               const size_t *caps,
                               const wchar_t *subj, size_t len, size_t pos,
                               dg_pcre2_uint32 exec_opts)
{
    int stack_pc[64];
    int *dyn_pc = NULL;
    size_t sp = 0;
    size_t scap = 64;
    int *st = stack_pc;
    int need_caps = (lst->caps_pool != NULL);

    st[sp++] = pc;

    while (sp > 0) {
        int cur = st[--sp];
        const rew_inst *ins;

        if (cur < 0 || (size_t)cur >= re->code_len) {
            continue;
        }
        if (lst->gen[cur] == lst->cur_gen) {
            continue;
        }
        lst->gen[cur] = lst->cur_gen;
        ins = &re->code[cur];

        switch (ins->op) {
            case REW_OP_JMP:
                st[sp++] = ins->out1;
                break;

            case REW_OP_LOOP_CHK:
                st[sp++] = cur + 1;
                break;

            case REW_OP_SPLIT:
                /* Push out2 first so out1 pops first (preserves leftmost-first priority) */
                if (sp + 2 > scap) {
                    size_t ncap = scap * 2;
                    int *nst = (int *)g_dg_alloc.malloc_fn(ncap * sizeof(int));
                    if (nst == NULL) { g_dg_alloc.free_fn(dyn_pc); return -1; }
                    memcpy(nst, st, sp * sizeof(int));
                    g_dg_alloc.free_fn(dyn_pc);
                    dyn_pc = nst;
                    st = dyn_pc;
                    scap = ncap;
                }
                st[sp++] = ins->out2;
                st[sp++] = ins->out1;
                break;

            case REW_OP_ANCHOR:
                if (rew_check_anchor(subj, len, pos, ins->arg, ins->flags, exec_opts)) {
                    st[sp++] = cur + 1;
                }
                break;

            case REW_OP_SAVE:
                if (!need_caps) {
                    st[sp++] = cur + 1;
                } else {
                    size_t ncaps[DG_REGEXP_MAX_CAPTURES * 2];
                    int rc;
                    memcpy(ncaps, caps, lst->num_slots * sizeof(size_t));
                    if ((size_t)ins->arg < lst->num_slots) {
                        ncaps[ins->arg] = pos;
                    }
                    rc = rew_pike_add_thread(re, lst, cur + 1, start_pos, ncaps,
                                             subj, len, pos, exec_opts);
                    if (rc < 0) { g_dg_alloc.free_fn(dyn_pc); return -1; }
                }
                break;

            default:
                /* Consuming op (CHAR, ANY, CLASS) or MATCH */
                if (lst->count < lst->cap) {
                    size_t idx = lst->count++;
                    lst->items[idx].pc = cur;
                    lst->items[idx].start_pos = start_pos;
                    if (need_caps && caps != NULL) {
                        memcpy(lst->caps_pool + idx * lst->num_slots,
                               caps, lst->num_slots * sizeof(size_t));
                    }
                }
                break;
        }
    }

    g_dg_alloc.free_fn(dyn_pc);
    return 0;
}

#define REW_PIKE_STACK_PROG 128
#define REW_PIKE_STACK_CAPS 2048

/*
 * Fast O(n) PikeVM search (used by dg_regmatch_dfa_w and eligible dg_regsearch_w).
 * Guaranteed linear time with zero exponential backtracking and zero heap
 * allocations on typical patterns.
 */
static int rew_exec_pikevm(const dg_regexp_w *re,
                           const wchar_t *subj, size_t len, size_t start_offset,
                           dg_pcre2_uint32 exec_opts, int want_caps,
                           dg_regexp_match_w *out_match,
                           size_t *out_start, size_t *out_end)
{
    int anchored = (re->is_anchored_start ||
                    ((exec_opts & DG_PCRE2_ANCHORED) != 0UL)) ? 1 : 0;
    int end_anchored = (((re->compile_opts | exec_opts) & DG_PCRE2_ENDANCHORED) != 0UL) ? 1 : 0;
    int shortest = ((exec_opts & DG_PCRE2_DFA_SHORTEST) != 0UL) ? 1 : 0;
    size_t num_slots = want_caps ? (size_t)(re->num_captures * 2) : 0;
    size_t prog_len = re->code_len;
    rew_pike_list cur_l, nxt_l;

    rew_pike_thread stack_th[REW_PIKE_STACK_PROG * 2];
    unsigned long   stack_gen[REW_PIKE_STACK_PROG * 2];
    size_t          stack_caps[REW_PIKE_STACK_CAPS];
    rew_pike_thread *th_buf = stack_th;
    unsigned long   *gen_buf = stack_gen;
    size_t          *caps_buf = NULL;
    int heap_th = 0;
    int heap_caps = 0;

    size_t pos;
    int matched = 0;
    size_t best_start = DG_PCRE2_UNSET;
    size_t best_end   = DG_PCRE2_UNSET;
    size_t best_caps[DG_REGEXP_MAX_CAPTURES * 2];
    size_t init_caps[DG_REGEXP_MAX_CAPTURES * 2];
    int i;

    if (prog_len == 0) {
        return 0;
    }

    /* Fast literal prefix jump when unanchored */
    pos = start_offset;
    if (!anchored && re->prefix_len > 0) {
        size_t hit = rew_find_prefix(re, subj, len, start_offset);
        if (hit > len) {
            return 0;
        }
        pos = hit;
    }

    if (prog_len <= REW_PIKE_STACK_PROG) {
        memset(stack_gen, 0, prog_len * 2 * sizeof(unsigned long));
    } else {
        th_buf = (rew_pike_thread *)g_dg_alloc.malloc_fn(prog_len * 2 * sizeof(rew_pike_thread));
        gen_buf = (unsigned long *)g_dg_alloc.calloc_fn(prog_len * 2, sizeof(unsigned long));
        if (th_buf == NULL || gen_buf == NULL) {
            g_dg_alloc.free_fn(th_buf);
            g_dg_alloc.free_fn(gen_buf);
            return DG_PCRE2_ERROR_NOMEMORY;
        }
        heap_th = 1;
    }

    if (want_caps && num_slots > 0) {
        size_t total_cap_slots = prog_len * 2 * num_slots;
        if (total_cap_slots <= REW_PIKE_STACK_CAPS) {
            caps_buf = stack_caps;
        } else {
            caps_buf = (size_t *)g_dg_alloc.malloc_fn(total_cap_slots * sizeof(size_t));
            if (caps_buf == NULL) {
                if (heap_th) { g_dg_alloc.free_fn(th_buf); g_dg_alloc.free_fn(gen_buf); }
                return DG_PCRE2_ERROR_NOMEMORY;
            }
            heap_caps = 1;
        }
    }

    cur_l.items = th_buf;
    cur_l.caps_pool = caps_buf;
    cur_l.num_slots = num_slots;
    cur_l.cap = prog_len;
    cur_l.count = 0;
    cur_l.gen = gen_buf;
    cur_l.cur_gen = 1;

    nxt_l.items = th_buf + prog_len;
    nxt_l.caps_pool = (caps_buf != NULL) ? (caps_buf + prog_len * num_slots) : NULL;
    nxt_l.num_slots = num_slots;
    nxt_l.cap = prog_len;
    nxt_l.count = 0;
    nxt_l.gen = gen_buf + prog_len;
    nxt_l.cur_gen = 1;

    for (i = 0; i < (int)num_slots; ++i) {
        init_caps[i] = DG_PCRE2_UNSET;
        best_caps[i] = DG_PCRE2_UNSET;
    }

    for (;;) {
        dg_pcre2_uint32 cp = 0;
        size_t step = 0;
        size_t ti;

        if (!matched && (!anchored || pos == start_offset)) {
            if (cur_l.count == 0 && !anchored && re->prefix_len > 0 && pos > start_offset) {
                size_t hit = rew_find_prefix(re, subj, len, pos);
                if (hit > len) {
                    break;
                }
                pos = hit;
            }
            if (rew_pike_add_thread(re, &cur_l, 0, pos, init_caps,
                                    subj, len, pos, exec_opts) < 0) {
                if (heap_caps) g_dg_alloc.free_fn(caps_buf);
                if (heap_th) { g_dg_alloc.free_fn(th_buf); g_dg_alloc.free_fn(gen_buf); }
                return DG_PCRE2_ERROR_NOMEMORY;
            }
        }

        if (cur_l.count == 0) {
            break;
        }

        if (pos < len) {
            step = rew_decode_cp(subj, len, pos, &cp);
        }

        nxt_l.count = 0;
        nxt_l.cur_gen++;
        if (nxt_l.cur_gen == 0UL) {
            memset(nxt_l.gen, 0, prog_len * sizeof(unsigned long));
            nxt_l.cur_gen = 1;
        }

        for (ti = 0; ti < cur_l.count; ++ti) {
            const rew_pike_thread *th = &cur_l.items[ti];
            const size_t *th_caps = (cur_l.caps_pool != NULL)
                                    ? (cur_l.caps_pool + ti * num_slots) : NULL;
            const rew_inst *ins = &re->code[th->pc];

            if (ins->op == REW_OP_MATCH) {
                int reject = 0;
                if (end_anchored && pos != len) reject = 1;
                if ((exec_opts & DG_PCRE2_NOTEMPTY) && pos == th->start_pos) reject = 1;
                if ((exec_opts & DG_PCRE2_NOTEMPTY_ATSTART) &&
                    pos == th->start_pos && pos == start_offset) reject = 1;

                if (!reject) {
                    matched = 1;
                    best_start = th->start_pos;
                    best_end   = pos;
                    if (want_caps && th_caps != NULL) {
                        memcpy(best_caps, th_caps, num_slots * sizeof(size_t));
                        best_caps[0] = th->start_pos;
                        best_caps[1] = pos;
                    }
                    if (shortest) {
                        nxt_l.count = 0;
                    }
                    break;
                }
                continue;
            }

            if (pos >= len) {
                continue;
            }

            if (ins->op == REW_OP_CHAR) {
                dg_pcre2_uint32 cmp = (ins->flags & 1) ? rew_fold_cp(cp) : cp;
                if (cmp == ins->arg) {
                    if (rew_pike_add_thread(re, &nxt_l, th->pc + 1, th->start_pos,
                                            th_caps, subj, len, pos + step, exec_opts) < 0) {
                        if (heap_caps) g_dg_alloc.free_fn(caps_buf);
                        if (heap_th) { g_dg_alloc.free_fn(th_buf); g_dg_alloc.free_fn(gen_buf); }
                        return DG_PCRE2_ERROR_NOMEMORY;
                    }
                }
            } else if (ins->op == REW_OP_ANY) {
                if ((ins->flags & 1) || !rew_is_newline(cp)) {
                    if (rew_pike_add_thread(re, &nxt_l, th->pc + 1, th->start_pos,
                                            th_caps, subj, len, pos + step, exec_opts) < 0) {
                        if (heap_caps) g_dg_alloc.free_fn(caps_buf);
                        if (heap_th) { g_dg_alloc.free_fn(th_buf); g_dg_alloc.free_fn(gen_buf); }
                        return DG_PCRE2_ERROR_NOMEMORY;
                    }
                }
            } else if (ins->op == REW_OP_CLASS) {
                if (rew_class_match(&re->classes[ins->arg], cp)) {
                    if (rew_pike_add_thread(re, &nxt_l, th->pc + 1, th->start_pos,
                                            th_caps, subj, len, pos + step, exec_opts) < 0) {
                        if (heap_caps) g_dg_alloc.free_fn(caps_buf);
                        if (heap_th) { g_dg_alloc.free_fn(th_buf); g_dg_alloc.free_fn(gen_buf); }
                        return DG_PCRE2_ERROR_NOMEMORY;
                    }
                }
            }
        }

        {
            rew_pike_list tmp = cur_l;
            cur_l = nxt_l;
            nxt_l = tmp;
        }

        if (pos >= len) {
            break;
        }
        pos += (step > 0) ? step : 1;
    }

    if (heap_caps) g_dg_alloc.free_fn(caps_buf);
    if (heap_th) { g_dg_alloc.free_fn(th_buf); g_dg_alloc.free_fn(gen_buf); }

    if (!matched) {
        return 0;
    }

    if (out_start != NULL) *out_start = best_start;
    if (out_end   != NULL) *out_end   = best_end;
    if (out_match != NULL) {
        out_match->count = re->num_captures;
        for (i = 0; i < re->num_captures; ++i) {
            if (i == 0) {
                out_match->start[0] = best_start;
                out_match->end[0]   = best_end;
            } else if (want_caps) {
                out_match->start[i] = best_caps[i * 2];
                out_match->end[i]   = best_caps[i * 2 + 1];
            } else {
                out_match->start[i] = DG_PCRE2_UNSET;
                out_match->end[i]   = DG_PCRE2_UNSET;
            }
        }
    }
    return 1;
}

/* ========================================================================= */
/* Engine B: Backtracking NFA VM (Backrefs, Lookaround, Atomic/Possessive)   */
/* ========================================================================= */

typedef struct rew_bt_ctx {
    const dg_regexp_w *re;
    const wchar_t     *subj;
    size_t             len;
    size_t             start_offset;
    dg_pcre2_uint32    exec_opts;
    unsigned long      steps;
    unsigned long      step_limit;
    int                depth;
    int                err_code;
    size_t             caps[DG_REGEXP_MAX_CAPTURES * 2];
    size_t             loop_pos[64];
} rew_bt_ctx;

static int rew_bt_run(rew_bt_ctx *ctx, const rew_inst *code, size_t code_len,
                      int pc, size_t pos, size_t *out_end_pos, int check_end_opts);

static int rew_bt_lookahead(rew_bt_ctx *ctx, const rew_inst *ins, size_t pos)
{
    const rew_subprog *sp = &ctx->re->subprogs[ins->arg];
    int is_neg = (ins->flags & 1) ? 1 : 0;
    size_t saved_caps[DG_REGEXP_MAX_CAPTURES * 2];
    int rc;

    if (++ctx->depth > REW_MAX_LOOKAROUND * 8) {
        ctx->err_code = DG_PCRE2_ERROR_DEPTHLIMIT;
        ctx->depth--;
        return -1;
    }
    memcpy(saved_caps, ctx->caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));
    rc = rew_bt_run(ctx, sp->code, sp->code_len, 0, pos, NULL, 0);
    ctx->depth--;
    if (rc < 0) return -1;
    if (is_neg) {
        memcpy(ctx->caps, saved_caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));
        return (rc > 0) ? 0 : 1;
    }
    if (rc == 0) {
        memcpy(ctx->caps, saved_caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));
        return 0;
    }
    return 1;
}

static int rew_bt_lookbehind(rew_bt_ctx *ctx, const rew_inst *ins, size_t pos)
{
    const rew_subprog *sp = &ctx->re->subprogs[ins->arg];
    int is_neg = (ins->flags & 1) ? 1 : 0;
    size_t max_back = sp->max_lb_units;
    size_t lo = (pos > max_back) ? (pos - max_back) : 0;
    size_t try_pos;
    int found = 0;
    size_t saved_caps[DG_REGEXP_MAX_CAPTURES * 2];

    if (++ctx->depth > REW_MAX_LOOKAROUND * 8) {
        ctx->err_code = DG_PCRE2_ERROR_DEPTHLIMIT;
        ctx->depth--;
        return -1;
    }
    memcpy(saved_caps, ctx->caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));

    /* Try starting positions from pos down to lo; must end exactly at pos */
    for (try_pos = pos + 1; try_pos-- > lo; ) {
        size_t sub_end = 0;
        int rc;
        /* On UTF-16 skip low-surrogate mid-character offsets */
        if (sizeof(wchar_t) == 2 && try_pos > 0 && try_pos < ctx->len) {
            dg_pcre2_uint32 u = ((dg_pcre2_uint32)(unsigned long)ctx->subj[try_pos]) & 0xFFFFUL;
            if (u >= 0xDC00UL && u <= 0xDFFFUL) continue;
        }
        rc = rew_bt_run(ctx, sp->code, sp->code_len, 0, try_pos, &sub_end, 0);
        if (rc < 0) { ctx->depth--; return -1; }
        if (rc > 0 && sub_end == pos) {
            found = 1;
            break;
        }
        memcpy(ctx->caps, saved_caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));
    }
    ctx->depth--;

    if (is_neg) {
        memcpy(ctx->caps, saved_caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));
        return found ? 0 : 1;
    }
    if (!found) {
        memcpy(ctx->caps, saved_caps, (size_t)(ctx->re->num_captures * 2) * sizeof(size_t));
        return 0;
    }
    return 1;
}

static int rew_bt_run(rew_bt_ctx *ctx, const rew_inst *code, size_t code_len,
                      int pc, size_t pos, size_t *out_end_pos, int check_end_opts)
{
    for (;;) {
        const rew_inst *ins;

        if (ctx->step_limit > 0UL && ++ctx->steps > ctx->step_limit) {
            ctx->err_code = DG_PCRE2_ERROR_MATCHLIMIT;
            return -1;
        }
        if (pc < 0 || (size_t)pc >= code_len) {
            return 0;
        }

        ins = &code[pc];
        switch (ins->op) {
            case REW_OP_MATCH:
                if (check_end_opts) {
                    if (((ctx->re->compile_opts | ctx->exec_opts) & DG_PCRE2_ENDANCHORED) &&
                        pos != ctx->len) {
                        return 0;
                    }
                    if ((ctx->exec_opts & DG_PCRE2_NOTEMPTY) && pos == ctx->caps[0]) {
                        return 0;
                    }
                    if ((ctx->exec_opts & DG_PCRE2_NOTEMPTY_ATSTART) &&
                        pos == ctx->caps[0] && pos == ctx->start_offset) {
                        return 0;
                    }
                }
                if (out_end_pos != NULL) *out_end_pos = pos;
                return 1;

            case REW_OP_CHAR: {
                dg_pcre2_uint32 cp;
                size_t step;
                if (pos >= ctx->len) return 0;
                step = rew_decode_cp(ctx->subj, ctx->len, pos, &cp);
                if (ins->flags & 1) cp = rew_fold_cp(cp);
                if (cp != ins->arg) return 0;
                pos += step;
                pc++;
                break;
            }

            case REW_OP_ANY: {
                dg_pcre2_uint32 cp;
                size_t step;
                if (pos >= ctx->len) return 0;
                step = rew_decode_cp(ctx->subj, ctx->len, pos, &cp);
                if ((ins->flags & 1) == 0 && rew_is_newline(cp)) return 0;
                pos += step;
                pc++;
                break;
            }

            case REW_OP_CLASS: {
                dg_pcre2_uint32 cp;
                size_t step;
                if (pos >= ctx->len) return 0;
                step = rew_decode_cp(ctx->subj, ctx->len, pos, &cp);
                if (!rew_class_match(&ctx->re->classes[ins->arg], cp)) return 0;
                pos += step;
                pc++;
                break;
            }

            case REW_OP_ANCHOR:
                if (!rew_check_anchor(ctx->subj, ctx->len, pos,
                                      ins->arg, ins->flags, ctx->exec_opts)) {
                    return 0;
                }
                pc++;
                break;

            case REW_OP_JMP:
                pc = ins->out1;
                break;

            case REW_OP_LOOP_CHK: {
                unsigned int gid = ins->arg & 63U;
                size_t prev = ctx->loop_pos[gid];
                int rc;
                if (prev == pos) {
                    return 0; /* zero-width repetition guard */
                }
                ctx->loop_pos[gid] = pos;
                rc = rew_bt_run(ctx, code, code_len, pc + 1, pos, out_end_pos, check_end_opts);
                ctx->loop_pos[gid] = prev;
                return rc;
            }

            case REW_OP_SAVE: {
                size_t slot = (size_t)ins->arg;
                size_t saved = (slot < DG_REGEXP_MAX_CAPTURES * 2) ? ctx->caps[slot] : DG_PCRE2_UNSET;
                int rc;
                if (slot < DG_REGEXP_MAX_CAPTURES * 2) {
                    ctx->caps[slot] = pos;
                }
                rc = rew_bt_run(ctx, code, code_len, pc + 1, pos, out_end_pos, check_end_opts);
                if (rc <= 0 && slot < DG_REGEXP_MAX_CAPTURES * 2) {
                    ctx->caps[slot] = saved;
                }
                return rc;
            }

            case REW_OP_SPLIT: {
                int rc;
                if (++ctx->depth > 2048) {
                    ctx->err_code = DG_PCRE2_ERROR_DEPTHLIMIT;
                    ctx->depth--;
                    return -1;
                }
                rc = rew_bt_run(ctx, code, code_len, ins->out1, pos, out_end_pos, check_end_opts);
                ctx->depth--;
                if (rc != 0) {
                    return rc;
                }
                pc = ins->out2;
                break;
            }

            case REW_OP_BACKREF: {
                int g = (int)ins->arg;
                size_t gs = ctx->caps[g * 2];
                size_t ge = ctx->caps[g * 2 + 1];
                size_t gl;
                if (gs == DG_PCRE2_UNSET || ge == DG_PCRE2_UNSET) {
                    return 0;
                }
                gl = ge - gs;
                if (pos + gl > ctx->len) {
                    return 0;
                }
                if ((ins->flags & 1) == 0) {
                    if (gl > 0 && memcmp(ctx->subj + pos, ctx->subj + gs, gl * sizeof(wchar_t)) != 0) {
                        return 0;
                    }
                    pos += gl;
                } else {
                    size_t p1 = gs;
                    size_t p2 = pos;
                    while (p1 < ge) {
                        dg_pcre2_uint32 c1, c2;
                        size_t s1, s2;
                        if (p2 >= ctx->len) return 0;
                        s1 = rew_decode_cp(ctx->subj, ge, p1, &c1);
                        s2 = rew_decode_cp(ctx->subj, ctx->len, p2, &c2);
                        if (rew_fold_cp(c1) != rew_fold_cp(c2)) return 0;
                        p1 += s1;
                        p2 += s2;
                    }
                    pos = p2;
                }
                pc++;
                break;
            }

            case REW_OP_ATOMIC: {
                const rew_subprog *sp = &ctx->re->subprogs[ins->arg];
                size_t sub_end = pos;
                int rc;
                if (++ctx->depth > REW_MAX_LOOKAROUND * 8) {
                    ctx->err_code = DG_PCRE2_ERROR_DEPTHLIMIT;
                    ctx->depth--;
                    return -1;
                }
                rc = rew_bt_run(ctx, sp->code, sp->code_len, 0, pos, &sub_end, 0);
                ctx->depth--;
                if (rc <= 0) {
                    return rc;
                }
                /* Atomic commit: advance to sub_end without backtracking into sp */
                pos = sub_end;
                pc++;
                break;
            }

            case REW_OP_LOOKAHEAD: {
                int rc = rew_bt_lookahead(ctx, ins, pos);
                if (rc <= 0) return rc;
                pc++;
                break;
            }

            case REW_OP_LOOKBEHIND: {
                int rc = rew_bt_lookbehind(ctx, ins, pos);
                if (rc <= 0) return rc;
                pc++;
                break;
            }

            default:
                return 0;
        }
    }
}

static int rew_exec_bt_budget(const dg_regexp_w *re,
                              const wchar_t *subj, size_t len, size_t start_offset,
                              dg_pcre2_uint32 exec_opts, unsigned long step_budget,
                              dg_regexp_match_w *out_match,
                              size_t *out_start, size_t *out_end)
{
    rew_bt_ctx ctx;
    int anchored = (re->is_anchored_start ||
                    ((exec_opts & DG_PCRE2_ANCHORED) != 0UL)) ? 1 : 0;
    size_t pos;
    int i;
    int cap_slots = re->num_captures * 2;
    int guard_cnt = (re->num_loop_guards < 64) ? re->num_loop_guards : 64;
    unsigned long saved_limit = re->match_limit;

    ctx.re = re;
    if (step_budget > 0UL && (saved_limit == 0UL || step_budget < saved_limit)) {
        ctx.step_limit = step_budget;
    } else {
        ctx.step_limit = saved_limit;
    }

    ctx.subj = subj;
    ctx.len = len;
    ctx.start_offset = start_offset;
    ctx.exec_opts = exec_opts;
    ctx.steps = 0;
    ctx.depth = 0;
    ctx.err_code = DG_PCRE2_ERROR_NONE;

    pos = start_offset;
    for (;;) {
        int rc;
        size_t end_pos = 0;

        if (!anchored && re->prefix_len > 0) {
            size_t hit = rew_find_prefix(re, subj, len, pos);
            if (hit > len) {
                return 0;
            }
            pos = hit;
        }

        for (i = 0; i < cap_slots; ++i) {
            ctx.caps[i] = DG_PCRE2_UNSET;
        }
        for (i = 0; i < guard_cnt; ++i) {
            ctx.loop_pos[i] = DG_PCRE2_UNSET;
        }

        rc = rew_bt_run(&ctx, re->code, re->code_len, 0, pos, &end_pos, 1);
        if (rc < 0) {
            return ctx.err_code;
        }
        if (rc > 0) {
            if (out_start != NULL) *out_start = ctx.caps[0];
            if (out_end   != NULL) *out_end   = ctx.caps[1];
            if (out_match != NULL) {
                out_match->count = re->num_captures;
                for (i = 0; i < re->num_captures; ++i) {
                    out_match->start[i] = ctx.caps[i * 2];
                    out_match->end[i]   = ctx.caps[i * 2 + 1];
                }
            }
            return 1;
        }

        if (anchored || pos >= len) {
            break;
        }
        {
            dg_pcre2_uint32 dummy;
            size_t step = rew_decode_cp(subj, len, pos, &dummy);
            pos += (step > 0) ? step : 1;
        }
    }

    return 0;
}

static int rew_exec_bt(const dg_regexp_w *re,
                       const wchar_t *subj, size_t len, size_t start_offset,
                       dg_pcre2_uint32 exec_opts,
                       dg_regexp_match_w *out_match,
                       size_t *out_start, size_t *out_end)
{
    return rew_exec_bt_budget(re, subj, len, start_offset, exec_opts, 0UL,
                              out_match, out_start, out_end);
}

/* ========================================================================= */
/* Public Matching & Search API (_w)                                         */
/* ========================================================================= */

int EXPORT dg_regmatch_dfa_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    size_t start_offset,
    dg_pcre2_uint32 exec_opts,
    size_t *out_start,
    size_t *out_end)
{
    if (re == NULL || subject == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(subject);
    }
    if (start_offset > len) {
        return DG_PCRE2_ERROR_BADOFFSET;
    }

    if (re->dfa_eligible && re->dfa_cache_limit > 0UL &&
        (exec_opts & DG_PCRE2_NO_DFA) == 0UL) {
        return rew_exec_pikevm(re, subject, len, start_offset, exec_opts,
                               0, NULL, out_start, out_end);
    }

    return rew_exec_bt(re, subject, len, start_offset, exec_opts,
                       NULL, out_start, out_end);
}

int EXPORT dg_regsearch_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    size_t start_offset,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_match_w *match)
{
    if (re == NULL || subject == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(subject);
    }
    if (start_offset > len) {
        return DG_PCRE2_ERROR_BADOFFSET;
    }

    /*
     * Hybrid speculative execution:
     * Try zero-allocation linear backtracking with a tight 512-step budget
     * first (blazing fast on native wchar_t buffers). If the pattern exhibits
     * backtracking ambiguity and is DFA-eligible, seamlessly hand off to the
     * guaranteed O(n) PikeVM so ReDoS is impossible.
     */
    if (re->dfa_eligible && re->dfa_cache_limit > 0UL &&
        (exec_opts & DG_PCRE2_NO_DFA) == 0UL) {
        int rc = rew_exec_bt_budget(re, subject, len, start_offset, exec_opts,
                                    512UL, match, NULL, NULL);
        if (rc != DG_PCRE2_ERROR_MATCHLIMIT) {
            return rc;
        }
        return rew_exec_pikevm(re, subject, len, start_offset, exec_opts,
                               (match != NULL && re->num_captures > 1) ? 1 : 0,
                               match, NULL, NULL);
    }

    return rew_exec_bt(re, subject, len, start_offset, exec_opts,
                       match, NULL, NULL);
}

int EXPORT dg_regsearch_cstr_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    dg_regexp_match_w *match)
{
    return dg_regsearch_w(re, subject, DG_REGEXP_W_NT, 0, 0, match);
}

int EXPORT dg_regmatch_start_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_match_w *match)
{
    return dg_regsearch_w(re, subject, len, 0, exec_opts | DG_PCRE2_ANCHORED, match);
}

int EXPORT dg_regfind_all_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    dg_pcre2_uint32 exec_opts,
    dg_regexp_iter_fn_w cb,
    void *user_ctx)
{
    dg_regexp_match_w m;
    size_t offset = 0;
    int count = 0;
    dg_pcre2_uint32 step_opts = exec_opts;

    if (re == NULL || subject == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(subject);
    }

    while (offset <= len) {
        int rc = dg_regsearch_w(re, subject, len, offset, step_opts, &m);
        if (rc < 0) {
            return rc;
        }
        if (rc == 0) {
            break;
        }
        count++;
        if (cb != NULL && cb(&m, subject, user_ctx) != 0) {
            break;
        }
        if (m.end[0] > m.start[0]) {
            offset = m.end[0];
            step_opts = exec_opts;
        } else {
            /* Zero-length match: advance by 1 full Unicode char */
            if (m.end[0] >= len) {
                break;
            }
            {
                dg_pcre2_uint32 dummy;
                size_t adv = rew_decode_cp(subject, len, m.end[0], &dummy);
                offset = m.end[0] + ((adv > 0) ? adv : 1);
            }
            step_opts = exec_opts;
        }
    }

    return count;
}

/* ========================================================================= */
/* Group Extraction Helpers (_w)                                             */
/* ========================================================================= */

int EXPORT dg_reggroup_slice_w(
    const dg_regexp_match_w *match,
    int group,
    const wchar_t *subject,
    const wchar_t **out_ptr,
    size_t *out_len)
{
    if (match == NULL || subject == NULL || group < 0 || group >= match->count) {
        return -1;
    }
    if (match->start[group] == DG_PCRE2_UNSET || match->end[group] == DG_PCRE2_UNSET) {
        return -1;
    }
    if (out_ptr != NULL) {
        *out_ptr = subject + match->start[group];
    }
    if (out_len != NULL) {
        *out_len = match->end[group] - match->start[group];
    }
    return 0;
}

int EXPORT dg_reggroup_copy_w(
    const dg_regexp_match_w *match,
    int group,
    const wchar_t *subject,
    wchar_t *dst,
    size_t dst_size)
{
    const wchar_t *ptr = NULL;
    size_t slen = 0;
    size_t copy_len;

    if (dst == NULL || dst_size == 0) {
        return -1;
    }
    if (dg_reggroup_slice_w(match, group, subject, &ptr, &slen) != 0) {
        dst[0] = (wchar_t)0;
        return -1;
    }
    copy_len = (slen < dst_size - 1) ? slen : (dst_size - 1);
    if (copy_len > 0) {
        memcpy(dst, ptr, copy_len * sizeof(wchar_t));
    }
    dst[copy_len] = (wchar_t)0;
    return (int)copy_len;
}

/* ========================================================================= */
/* Wide Output Buffer, Replacement, Split, and Escape (_w)                   */
/* ========================================================================= */

typedef struct rew_wbuf {
    wchar_t *data;
    size_t   len;
    size_t   cap;
} rew_wbuf;

static int rew_wbuf_init(rew_wbuf *wb, size_t init_cap)
{
    if (init_cap < 16) init_cap = 16;
    wb->data = (wchar_t *)g_dg_alloc.malloc_fn(init_cap * sizeof(wchar_t));
    if (wb->data == NULL) {
        wb->len = 0;
        wb->cap = 0;
        return -1;
    }
    wb->data[0] = (wchar_t)0;
    wb->len = 0;
    wb->cap = init_cap;
    return 0;
}

static int rew_wbuf_append(rew_wbuf *wb, const wchar_t *src, size_t n)
{
    if (n == 0) return 0;
    if (wb->len + n + 1 > wb->cap) {
        size_t ncap = wb->cap;
        wchar_t *nd;
        while (ncap < wb->len + n + 1) {
            ncap *= 2;
        }
        nd = (wchar_t *)g_dg_alloc.realloc_fn(wb->data, ncap * sizeof(wchar_t));
        if (nd == NULL) return -1;
        wb->data = nd;
        wb->cap = ncap;
    }
    memcpy(wb->data + wb->len, src, n * sizeof(wchar_t));
    wb->len += n;
    wb->data[wb->len] = (wchar_t)0;
    return 0;
}

static int rew_wbuf_append_ch(rew_wbuf *wb, wchar_t ch)
{
    return rew_wbuf_append(wb, &ch, 1);
}

static int rew_expand_repl_w(rew_wbuf *wb, const dg_regexp_w *re,
                             const dg_regexp_match_w *m,
                             const wchar_t *subj, size_t subj_len,
                             const wchar_t *repl, size_t repl_len)
{
    size_t i = 0;

    while (i < repl_len) {
        wchar_t ch = repl[i];

        if (ch == (wchar_t)'\\' && i + 1 < repl_len) {
            wchar_t nx = repl[i + 1];
            if (nx >= (wchar_t)'1' && nx <= (wchar_t)'9') {
                int g = (int)(nx - (wchar_t)'0');
                const wchar_t *gp = NULL;
                size_t gl = 0;
                if (dg_reggroup_slice_w(m, g, subj, &gp, &gl) == 0) {
                    if (rew_wbuf_append(wb, gp, gl) != 0) return -1;
                }
                i += 2;
                continue;
            }
            if (nx == (wchar_t)'n') { if (rew_wbuf_append_ch(wb, (wchar_t)'\n') != 0) return -1; i += 2; continue; }
            if (nx == (wchar_t)'r') { if (rew_wbuf_append_ch(wb, (wchar_t)'\r') != 0) return -1; i += 2; continue; }
            if (nx == (wchar_t)'t') { if (rew_wbuf_append_ch(wb, (wchar_t)'\t') != 0) return -1; i += 2; continue; }
            if (nx == (wchar_t)'f') { if (rew_wbuf_append_ch(wb, (wchar_t)'\f') != 0) return -1; i += 2; continue; }
            if (nx == (wchar_t)'v') { if (rew_wbuf_append_ch(wb, (wchar_t)'\v') != 0) return -1; i += 2; continue; }
            if (nx == (wchar_t)'\\' || nx == (wchar_t)'$') {
                if (rew_wbuf_append_ch(wb, nx) != 0) return -1;
                i += 2;
                continue;
            }
        }

        if (ch == (wchar_t)'$' && i + 1 < repl_len) {
            wchar_t nx = repl[i + 1];
            if (nx == (wchar_t)'$') {
                if (rew_wbuf_append_ch(wb, (wchar_t)'$') != 0) return -1;
                i += 2;
                continue;
            }
            if (nx == (wchar_t)'&') {
                const wchar_t *gp = NULL; size_t gl = 0;
                if (dg_reggroup_slice_w(m, 0, subj, &gp, &gl) == 0) {
                    if (rew_wbuf_append(wb, gp, gl) != 0) return -1;
                }
                i += 2;
                continue;
            }
            if (nx == (wchar_t)'`') {
                if (rew_wbuf_append(wb, subj, m->start[0]) != 0) return -1;
                i += 2;
                continue;
            }
            if (nx == (wchar_t)'\'') {
                if (rew_wbuf_append(wb, subj + m->end[0], subj_len - m->end[0]) != 0) return -1;
                i += 2;
                continue;
            }
            if (nx >= (wchar_t)'0' && nx <= (wchar_t)'9') {
                int g = (int)(nx - (wchar_t)'0');
                const wchar_t *gp = NULL; size_t gl = 0;
                i += 2;
                if (i < repl_len && repl[i] >= (wchar_t)'0' && repl[i] <= (wchar_t)'9') {
                    int g2 = g * 10 + (int)(repl[i] - (wchar_t)'0');
                    if (g2 < m->count) {
                        g = g2;
                        i++;
                    }
                }
                if (dg_reggroup_slice_w(m, g, subj, &gp, &gl) == 0) {
                    if (rew_wbuf_append(wb, gp, gl) != 0) return -1;
                }
                continue;
            }
            if (nx == (wchar_t)'{' || (nx == (wchar_t)'+' && i + 2 < repl_len && repl[i + 2] == (wchar_t)'{')) {
                size_t nstart = (nx == (wchar_t)'{') ? (i + 2) : (i + 3);
                size_t p = nstart;
                while (p < repl_len && repl[p] != (wchar_t)'}') p++;
                if (p < repl_len) {
                    int g = -1;
                    if (nstart < p && repl[nstart] >= (wchar_t)'0' && repl[nstart] <= (wchar_t)'9') {
                        size_t k;
                        g = 0;
                        for (k = nstart; k < p; ++k) {
                            if (repl[k] < (wchar_t)'0' || repl[k] > (wchar_t)'9') { g = -1; break; }
                            g = g * 10 + (int)(repl[k] - (wchar_t)'0');
                        }
                    } else {
                        g = rew_find_named_group_len(re, repl + nstart, p - nstart);
                    }
                    if (g >= 0) {
                        const wchar_t *gp = NULL; size_t gl = 0;
                        if (dg_reggroup_slice_w(m, g, subj, &gp, &gl) == 0) {
                            if (rew_wbuf_append(wb, gp, gl) != 0) return -1;
                        }
                    }
                    i = p + 1;
                    continue;
                }
            }
        }

        if (rew_wbuf_append_ch(wb, ch) != 0) return -1;
        i++;
    }

    return 0;
}

wchar_t EXPORT *dg_regreplace_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    const wchar_t *replacement,
    int global,
    dg_pcre2_uint32 exec_opts,
    size_t *out_len)
{
    rew_wbuf wb;
    size_t repl_len;
    size_t pos = 0;
    size_t last_copy = 0;
    dg_regexp_match_w m;

    if (re == NULL || subject == NULL || replacement == NULL) {
        return NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(subject);
    }
    repl_len = rew_wstrlen(replacement);

    if (rew_wbuf_init(&wb, len + 32) != 0) {
        return NULL;
    }

    while (pos <= len) {
        int rc = dg_regsearch_w(re, subject, len, pos, exec_opts, &m);
        if (rc < 0) {
            g_dg_alloc.free_fn(wb.data);
            return NULL;
        }
        if (rc == 0) {
            break;
        }
        if (rew_wbuf_append(&wb, subject + last_copy, m.start[0] - last_copy) != 0 ||
            rew_expand_repl_w(&wb, re, &m, subject, len, replacement, repl_len) != 0) {
            g_dg_alloc.free_fn(wb.data);
            return NULL;
        }
        last_copy = m.end[0];
        if (!global) {
            break;
        }
        if (m.end[0] > m.start[0]) {
            pos = m.end[0];
        } else {
            if (m.end[0] >= len) break;
            {
                dg_pcre2_uint32 dummy;
                size_t adv = rew_decode_cp(subject, len, m.end[0], &dummy);
                if (adv == 0) adv = 1;
                if (rew_wbuf_append(&wb, subject + m.end[0], adv) != 0) {
                    g_dg_alloc.free_fn(wb.data);
                    return NULL;
                }
                last_copy = m.end[0] + adv;
                pos = last_copy;
            }
        }
    }

    if (rew_wbuf_append(&wb, subject + last_copy, len - last_copy) != 0) {
        g_dg_alloc.free_fn(wb.data);
        return NULL;
    }
    if (out_len != NULL) {
        *out_len = wb.len;
    }
    return wb.data;
}

wchar_t EXPORT *dg_regreplace_cb_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    dg_regexp_replace_fn_w cb,
    void *user_ctx,
    int global,
    dg_pcre2_uint32 exec_opts,
    size_t *out_len)
{
    rew_wbuf wb;
    size_t pos = 0;
    size_t last_copy = 0;
    dg_regexp_match_w m;

    if (re == NULL || subject == NULL || cb == NULL) {
        return NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(subject);
    }

    if (rew_wbuf_init(&wb, len + 32) != 0) {
        return NULL;
    }

    while (pos <= len) {
        int rc = dg_regsearch_w(re, subject, len, pos, exec_opts, &m);
        wchar_t *rep;
        size_t rlen = DG_REGEXP_W_NT;

        if (rc < 0) {
            g_dg_alloc.free_fn(wb.data);
            return NULL;
        }
        if (rc == 0) {
            break;
        }
        if (rew_wbuf_append(&wb, subject + last_copy, m.start[0] - last_copy) != 0) {
            g_dg_alloc.free_fn(wb.data);
            return NULL;
        }

        rep = cb(&m, subject, &rlen, user_ctx);
        if (rep != NULL) {
            if (rlen == DG_REGEXP_W_NT) {
                rlen = rew_wstrlen(rep);
            }
            if (rew_wbuf_append(&wb, rep, rlen) != 0) {
                g_dg_alloc.free_fn(rep);
                g_dg_alloc.free_fn(wb.data);
                return NULL;
            }
            g_dg_alloc.free_fn(rep);
        }

        last_copy = m.end[0];
        if (!global) {
            break;
        }
        if (m.end[0] > m.start[0]) {
            pos = m.end[0];
        } else {
            if (m.end[0] >= len) break;
            {
                dg_pcre2_uint32 dummy;
                size_t adv = rew_decode_cp(subject, len, m.end[0], &dummy);
                if (adv == 0) adv = 1;
                if (rew_wbuf_append(&wb, subject + m.end[0], adv) != 0) {
                    g_dg_alloc.free_fn(wb.data);
                    return NULL;
                }
                last_copy = m.end[0] + adv;
                pos = last_copy;
            }
        }
    }

    if (rew_wbuf_append(&wb, subject + last_copy, len - last_copy) != 0) {
        g_dg_alloc.free_fn(wb.data);
        return NULL;
    }
    if (out_len != NULL) {
        *out_len = wb.len;
    }
    return wb.data;
}

static int rew_push_part(wchar_t ***arr, size_t *cnt, size_t *cap,
                         const wchar_t *src, size_t slen)
{
    wchar_t *copy;

    if (*cnt >= *cap) {
        size_t ncap = (*cap == 0) ? 8 : (*cap * 2);
        wchar_t **na = (wchar_t **)g_dg_alloc.realloc_fn(*arr, ncap * sizeof(wchar_t *));
        if (na == NULL) return -1;
        *arr = na;
        *cap = ncap;
    }
    copy = (wchar_t *)g_dg_alloc.malloc_fn((slen + 1) * sizeof(wchar_t));
    if (copy == NULL) return -1;
    if (slen > 0) {
        memcpy(copy, src, slen * sizeof(wchar_t));
    }
    copy[slen] = (wchar_t)0;
    (*arr)[(*cnt)++] = copy;
    return 0;
}

wchar_t EXPORT **dg_regsplit_w(
    const dg_regexp_w *re,
    const wchar_t *subject,
    size_t len,
    size_t max_splits,
    dg_pcre2_uint32 exec_opts,
    size_t *out_count)
{
    wchar_t **parts = NULL;
    size_t cnt = 0;
    size_t cap = 0;
    size_t pos = 0;
    size_t last_copy = 0;
    size_t splits = 0;
    dg_regexp_match_w m;

    if (out_count != NULL) *out_count = 0;
    if (re == NULL || subject == NULL) {
        return NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(subject);
    }

    while (pos <= len && (max_splits == 0 || splits < max_splits)) {
        int rc = dg_regsearch_w(re, subject, len, pos, exec_opts, &m);
        if (rc < 0) {
            dg_regsplit_free_w(parts, cnt);
            return NULL;
        }
        if (rc == 0) {
            break;
        }
        if (rew_push_part(&parts, &cnt, &cap, subject + last_copy, m.start[0] - last_copy) != 0) {
            dg_regsplit_free_w(parts, cnt);
            return NULL;
        }
        splits++;
        last_copy = m.end[0];
        if (m.end[0] > m.start[0]) {
            pos = m.end[0];
        } else {
            if (m.end[0] >= len) break;
            {
                dg_pcre2_uint32 dummy;
                size_t adv = rew_decode_cp(subject, len, m.end[0], &dummy);
                pos = m.end[0] + ((adv > 0) ? adv : 1);
            }
        }
    }

    if (rew_push_part(&parts, &cnt, &cap, subject + last_copy, len - last_copy) != 0) {
        dg_regsplit_free_w(parts, cnt);
        return NULL;
    }

    if (out_count != NULL) *out_count = cnt;
    return parts;
}

void EXPORT dg_regsplit_free_w(wchar_t **parts, size_t count)
{
    size_t i;
    if (parts == NULL) return;
    for (i = 0; i < count; ++i) {
        g_dg_alloc.free_fn(parts[i]);
    }
    g_dg_alloc.free_fn(parts);
}

wchar_t EXPORT *dg_regescape_w(const wchar_t *literal, size_t len, size_t *out_len)
{
    rew_wbuf wb;
    size_t i;

    if (literal == NULL) {
        return NULL;
    }
    if (len == DG_REGEXP_W_NT) {
        len = rew_wstrlen(literal);
    }
    if (rew_wbuf_init(&wb, len * 2 + 1) != 0) {
        return NULL;
    }

    for (i = 0; i < len; ++i) {
        wchar_t ch = literal[i];
        switch (ch) {
            case (wchar_t)'\\': case (wchar_t)'^': case (wchar_t)'$':
            case (wchar_t)'.':  case (wchar_t)'|': case (wchar_t)'?':
            case (wchar_t)'*':  case (wchar_t)'+': case (wchar_t)'(':
            case (wchar_t)')':  case (wchar_t)'[': case (wchar_t)']':
            case (wchar_t)'{':  case (wchar_t)'}':
                if (rew_wbuf_append_ch(&wb, (wchar_t)'\\') != 0) {
                    g_dg_alloc.free_fn(wb.data);
                    return NULL;
                }
                break;
            default:
                break;
        }
        if (rew_wbuf_append_ch(&wb, ch) != 0) {
            g_dg_alloc.free_fn(wb.data);
            return NULL;
        }
    }

    if (out_len != NULL) {
        *out_len = wb.len;
    }
    return wb.data;
}

void EXPORT dg_regstrfree_w(wchar_t *str)
{
    g_dg_alloc.free_fn(str);
}
