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
 * Standalone Perl-compatible regular expression (PCRE2-compatible) engine
 * Bytecode compiler + iterative heap-backed backtracking VM
 * Strict ANSI C (C89/C90)
 ******************************************************************************/

#include "libdglib.h"
#include <stdlib.h>
#include <string.h>
#include "regexp.h"

#define REGEXP_VERSION_STR          "10.44-dg 2026-12-10"
#define REGEXP_DEFAULT_STEP_LIMIT   500000UL
#define REGEXP_DEFAULT_NEST_LIMIT   250U
#define REGEXP_DEFAULT_DEPTH_LIMIT  64U
#define REGEXP_MAX_NAME_LEN         64
#define REGEXP_MAX_QUANT            65535
#define REGEXP_MAX_LOOKBEHIND       65535
#define REGEXP_MAX_CODE_LEN         2000000UL
#define REGEXP_MAX_NODES            1000000

/* Inline stack capacities for zero-allocation common-case VM execution */
#define VM_INLINE_CAPS              64
#define VM_INLINE_LOOPS             16
#define VM_INLINE_BT                64
#define VM_INLINE_STATE             256

/* Lazy DFA & Thompson NFA / PikeVM constants */
#define RE_NFA_MAX_STATES           1024
#define RE_DFA_DEFAULT_MAX_STATES   4096UL
#define RE_VM_PIKE_THRESHOLD        4096UL
#define RE_VM_FALLBACK_DFA          (-999)
#define RE_DFA_WORD_BITS            (sizeof(unsigned long) * CHAR_BIT)
#define RE_NFA_MAX_WORDS            ((RE_NFA_MAX_STATES + 31) / 32)
#define RE_DFA_SYM_EOF              256
#define RE_DFA_SYM_FINAL_NL         257
#define RE_DFA_SYM_COUNT            258
#define RE_DFA_DEAD_ID              1UL
#define RE_DFA_STATE_MASK           0x0FFFFFFFUL
#define RE_DFA_FLAG_MATCH_BEFORE    0x40000000UL

#define RE_DFA_PREV_BOT             0x01U
#define RE_DFA_PREV_BOL             0x02U
#define RE_DFA_PREV_WORD            0x04U
#define RE_DFA_PREV_UNANCHORED      0x08U
#define RE_DFA_PREV_NOTBOL          0x10U
#define RE_DFA_PREV_NOTEOL          0x20U
#define RE_DFA_PREV_ENDANCHORED     0x40U

/****************************************************************************
 * Precomputed static ASCII lookup tables (locale-independent, branch-free)
 ****************************************************************************/
static const unsigned char re_lower_tbl[256] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,
    0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2A,0x2B,0x2C,0x2D,0x2E,0x2F,
    0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,
    0x40,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,
    0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x5B,0x5C,0x5D,0x5E,0x5F,
    0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,
    0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x7B,0x7C,0x7D,0x7E,0x7F,
    0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x8B,0x8C,0x8D,0x8E,0x8F,
    0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0x9B,0x9C,0x9D,0x9E,0x9F,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,
    0xC0,0xC1,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCD,0xCE,0xCF,
    0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,
    0xE0,0xE1,0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

static const unsigned char re_upper_tbl[256] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,
    0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2A,0x2B,0x2C,0x2D,0x2E,0x2F,
    0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,
    0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E,0x4F,
    0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5A,0x5B,0x5C,0x5D,0x5E,0x5F,
    0x60,0x41,0x42,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x4B,0x4C,0x4D,0x4E,0x4F,
    0x50,0x51,0x52,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5A,0x7B,0x7C,0x7D,0x7E,0x7F,
    0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x8B,0x8C,0x8D,0x8E,0x8F,
    0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0x9B,0x9C,0x9D,0x9E,0x9F,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,
    0xC0,0xC1,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCD,0xCE,0xCF,
    0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,
    0xE0,0xE1,0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

/* Bit 0: word [A-Za-z0-9_], Bit 1: digit [0-9], Bit 2: alpha [A-Za-z] */
static const unsigned char re_ctype_tbl[256] = {
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 3,3,3,3,3,3,3,3,3,3,0,0,0,0,0,0,
    0,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,0,0,0,0,1,
    0,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5, 5,5,5,5,5,5,5,5,5,5,5,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

static const signed char re_hex_tbl[256] = {
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
     0, 1, 2, 3, 4, 5, 6, 7, 8, 9,-1,-1,-1,-1,-1,-1,
    -1,10,11,12,13,14,15,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,10,11,12,13,14,15,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1
};

#define RE_IS_WORD(u)  ((re_ctype_tbl[(unsigned char)(u)] & 1) != 0)
#define RE_IS_DIGIT(u) ((re_ctype_tbl[(unsigned char)(u)] & 2) != 0)
#define RE_IS_ALPHA(u) ((re_ctype_tbl[(unsigned char)(u)] & 4) != 0)

/****************************************************************************
 * Sorted error message table (queried via iterative binary search)
 ****************************************************************************/
typedef struct re_err_entry {
    int code;
    const char *msg;
} re_err_entry;

static const re_err_entry re_error_table[] = {
    { DG_PCRE2_ERROR_BADSUBSPATTERN,          "invalid capture group reference in replacement" },
    { DG_PCRE2_ERROR_UNSET,                   "requested capture group is unset" },
    { DG_PCRE2_ERROR_UNAVAILABLE,             "requested feature or information is unavailable" },
    { DG_PCRE2_ERROR_DEPTHLIMIT,              "lookaround or recursion depth limit exceeded" },
    { DG_PCRE2_ERROR_NULL,                    "NULL argument passed where non-NULL required" },
    { DG_PCRE2_ERROR_NOUNIQUESUBSTRING,       "capture group name is not unique" },
    { DG_PCRE2_ERROR_NOSUBSTRING,             "requested capture group does not exist" },
    { DG_PCRE2_ERROR_NOMEMORY,                "out of memory or output buffer too small" },
    { DG_PCRE2_ERROR_MATCHLIMIT,              "match backtracking step limit exceeded" },
    { DG_PCRE2_ERROR_BADREPLACEMENT,          "invalid syntax in replacement string" },
    { DG_PCRE2_ERROR_BADOPTION,               "unrecognized option flag or selector" },
    { DG_PCRE2_ERROR_BADOFFSET,               "start offset exceeds subject length" },
    { DG_PCRE2_ERROR_BADDATA,                 "invalid value or unknown error code" },
    { DG_PCRE2_ERROR_BADUTFOFFSET,            "start offset falls inside a multi-unit UTF character" },
    { DG_PCRE2_ERROR_UTF16_ERR,               "malformed UTF-16 surrogate sequence" },
    { DG_PCRE2_ERROR_UTF8_ERR,                "malformed UTF-8 byte sequence" },
    { DG_PCRE2_ERROR_NOMATCH,                 "no match" },
    { DG_PCRE2_ERROR_NONE,                    "no error" },
    { DG_PCRE2_ERROR_END_BACKSLASH,           "trailing backslash at end of pattern" },
    { DG_PCRE2_ERROR_QUANTIFIER_OUT_OF_ORDER, "numbers out of order in {} quantifier" },
    { DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG,      "number too big in {} quantifier" },
    { DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET,  "missing terminating ] for character class" },
    { DG_PCRE2_ERROR_CLASS_RANGE_ORDER,       "range out of order in character class" },
    { DG_PCRE2_ERROR_QUANTIFIER_INVALID,      "quantifier does not follow a repeatable item" },
    { DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q,    "unrecognized character after (? or (?-" },
    { DG_PCRE2_ERROR_MISSING_CLOSING_PAREN,   "missing closing parenthesis" },
    { DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, "reference to non-existent subpattern" },
    { DG_PCRE2_ERROR_MISSING_COMMENT_CLOSING, "closing parenthesis for (?# comment missing" },
    { DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP, "parentheses are too deeply nested" },
    { DG_PCRE2_ERROR_HEAP_FAILED,             "out of memory during pattern compilation" },
    { DG_PCRE2_ERROR_UNMATCHED_CLOSING_PAREN, "unmatched closing parenthesis" },
    { DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED,    "lookbehind assertion is not fixed or bounded length" },
    { DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS,     "unknown POSIX character class name" },
    { DG_PCRE2_ERROR_HEX_CODE_TOO_BIG,        "hexadecimal character code too large" },
    { DG_PCRE2_ERROR_INVALID_ESCAPE,          "unrecognized or malformed escape sequence" },
    { DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, "subpattern name expected" },
    { DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME, "two named subpatterns have the same name" },
    { DG_PCRE2_ERROR_SUBPATTERN_NAME_TOO_LONG, "subpattern name is too long" },
    { DG_PCRE2_ERROR_TOO_MANY_CAPTURES,       "too many capturing subpatterns" },
    { DG_PCRE2_ERROR_MISSING_HEX_BRACE,       "missing closing } in \\x{...}" },
    { DG_PCRE2_ERROR_COMPILE_NULL,            "NULL regular expression pattern" }
};

#define RE_ERROR_TABLE_COUNT (sizeof(re_error_table) / sizeof(re_error_table[0]))

static const char *re_lookup_error_msg(int code)
{
    size_t lo = 0;
    size_t hi = RE_ERROR_TABLE_COUNT;

    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        int cur = re_error_table[mid].code;
        if (cur == code) {
            return re_error_table[mid].msg;
        }
        if (cur < code) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return NULL;
}

/****************************************************************************
 * Custom allocator & overflow-safe dynamic array helpers
 ****************************************************************************/
typedef struct re_alloc_fns {
    void *(*malloc_fn)(dg_pcre2_size, void *);
    void (*free_fn)(void *, void *);
    void *mem_data;
} re_alloc_fns;

struct dg_pcre2_general_context {
    re_alloc_fns alloc;
};

struct dg_pcre2_compile_context {
    re_alloc_fns alloc;
    dg_pcre2_uint32 newline;
    dg_pcre2_uint32 parens_nest_limit;
};

struct dg_pcre2_match_context {
    re_alloc_fns alloc;
    dg_pcre2_uint32 match_limit;
    dg_pcre2_uint32 depth_limit;
    int has_match_limit;
    int has_depth_limit;
};

static void *re_ctx_malloc(const re_alloc_fns *a, size_t sz)
{
    if (a != NULL && a->malloc_fn != NULL) {
        return a->malloc_fn(sz, a->mem_data);
    }
    return g_dg_alloc.malloc_fn(sz);
}

static void re_ctx_free(const re_alloc_fns *a, void *ptr)
{
    if (ptr == NULL) {
        return;
    }
    if (a != NULL && a->free_fn != NULL) {
        a->free_fn(ptr, a->mem_data);
        return;
    }
    g_dg_alloc.free_fn(ptr);
}

static void *re_grow_array(void *ptr, size_t elem_size, size_t *cap, size_t min_cap)
{
    size_t max_elems;
    size_t new_cap;
    void *new_ptr;

    if (elem_size == 0) {
        return NULL;
    }
    max_elems = ((size_t)-1) / elem_size;
    if (min_cap > max_elems) {
        return NULL;
    }

    new_cap = (*cap == 0) ? 16 : *cap;
    while (new_cap < min_cap) {
        if (new_cap > max_elems / 2) {
            new_cap = min_cap;
            break;
        }
        new_cap *= 2;
    }

    new_ptr = g_dg_alloc.realloc_fn(ptr, new_cap * elem_size);
    if (new_ptr == NULL) {
        return NULL;
    }
    *cap = new_cap;
    return new_ptr;
}

static unsigned long re_fnv1a(const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    unsigned long h = 2166136261UL;
    size_t i;

    for (i = 0; i < len; i++) {
        h ^= (unsigned long)p[i];
        h = (h * 16777619UL) & 0xFFFFFFFFUL;
    }
    return h;
}

/****************************************************************************
 * Bytecode opcodes and compiled pattern structure
 ****************************************************************************/
typedef enum re_opcode {
    OP_MATCH = 0,       /* accept match */
    OP_CHAR,            /* a1 = byte, a2 = caseless */
    OP_STR,             /* a1 = lit_off, a2 = lit_len, a3 = caseless */
    OP_ANY,             /* a1 = dotall */
    OP_CLASS,           /* a1 = class_idx (32-byte bitmap) */
    OP_GENERIC_NL,      /* \R: \r\n or [\n\r\v\f] */
    OP_ANCHOR,          /* a1 = anchor kind, a2 = flags */
    OP_RESET_START,     /* \K: reset capture 0 start to current sp */
    OP_BACKREF,         /* a1 = group_idx, a2 = caseless */
    OP_REPEAT_CHAR,     /* a1 = byte, a2 = caseless, a3 = min, a4 = max, a5 = mode */
    OP_REPEAT_ANY,      /* a1 = dotall, a2 = 0, a3 = min, a4 = max, a5 = mode */
    OP_REPEAT_CLASS,    /* a1 = class_idx, a2 = 0, a3 = min, a4 = max, a5 = mode */
    OP_JMP,             /* a1 = target pc */
    OP_SPLIT,           /* a1 = primary pc, a2 = fallback pc */
    OP_SAVE_START,      /* a1 = group_idx */
    OP_SAVE_END,        /* a1 = group_idx */
    OP_LOOP_INIT,       /* a1 = loop_slot */
    OP_LOOP_TEST,       /* a1 = loop_slot, a2 = min, a3 = max, a4 = mode, a5 = body_pc, a6 = exit_pc */
    OP_LOOP_NEXT,       /* a1 = loop_slot, a2 = min, a3 = mode, a4 = loop_pc, a5 = exit_pc */
    OP_ATOMIC_START,    /* push atomic boundary marker */
    OP_ATOMIC_END,      /* pop backtrack frames down to atomic marker */
    OP_LOOKAHEAD_POS,   /* a1 = body_pc, a2 = exit_pc */
    OP_LOOKAHEAD_NEG,   /* a1 = body_pc, a2 = exit_pc */
    OP_LOOKBEHIND_POS,  /* a1 = body_pc, a2 = exit_pc, a3 = min_len, a4 = max_len */
    OP_LOOKBEHIND_NEG   /* a1 = body_pc, a2 = exit_pc, a3 = min_len, a4 = max_len */
} re_opcode;

typedef enum re_anchor_kind {
    ANC_CIRCUMFLEX = 1, /* ^ */
    ANC_DOLLAR,         /* $ */
    ANC_STR_START,      /* \A */
    ANC_STR_END_NL,     /* \Z */
    ANC_STR_END,        /* \z */
    ANC_FIRST_POS,      /* \G */
    ANC_WORD_BOUND,     /* \b */
    ANC_NON_WORD_BOUND  /* \B */
} re_anchor_kind;

typedef enum re_quant_mode {
    QUANT_GREEDY = 0,
    QUANT_LAZY = 1,
    QUANT_POSSESSIVE = 2
} re_quant_mode;

typedef struct re_inst {
    int op;
    long a1;
    int a2;
    int a3;
    int a4;
    int a5;
    int a6;
} re_inst;

typedef struct re_cp_range {
    dg_pcre2_uint32 lo;
    dg_pcre2_uint32 hi;
} re_cp_range;

typedef struct re_cclass_bmp {
    unsigned char bits[32];
} re_cclass_bmp;

typedef struct re_cclass {
    unsigned char bits[32];
    re_cp_range *ranges;
    size_t range_len;
    size_t range_cap;
} re_cclass;

typedef struct re_named_group {
    char name[REGEXP_MAX_NAME_LEN];
    size_t name_len;
    unsigned long hash;
    int group_idx;
    int next_same;      /* next entry index with identical name (-1 if none) */
} re_named_group;

struct dg_pcre2_code {
    re_alloc_fns alloc;

    re_inst *code;
    size_t code_len;
    size_t code_cap;

    re_cclass *classes;
    size_t class_len;
    size_t class_cap;

    unsigned char *literals;
    size_t lit_len;
    size_t lit_cap;

    re_named_group *names;
    size_t name_len;
    size_t name_cap;

    /* Open-addressing hash table over names[] (indices into names, -1 = empty) */
    int *name_ht;
    size_t name_ht_cap;

    /* Sorted PCRE2-format name table for DG_PCRE2_INFO_NAMETABLE */
    unsigned char *name_table;
    dg_pcre2_uint32 name_entry_size;

    /* Search-acceleration prefilter metadata computed at compile time */
    int is_start_anchored;
    int has_start_set;
    re_cclass_bmp start_set;
    size_t prefix_off;
    size_t prefix_len;
    int prefix_caseless;
    dg_pcre2_uint32 min_match_len;
    dg_pcre2_uint32 max_lookbehind;

    int num_captures;
    int num_loops;
    dg_pcre2_uint32 arg_opts;
    dg_pcre2_uint32 compile_opts;
    dg_pcre2_uint32 newline_mode;
    unsigned long max_steps;

    /* Compiled Thompson NFA & lazy on-the-fly DFA state cache (NULL if VM-only) */
    struct re_dfa_engine *dfa;
};

struct dg_pcre2_match_data {
    re_alloc_fns alloc;
    const dg_pcre2_code *code;
    const unsigned char *subject;
    unsigned char *copied_subject;
    size_t subject_len;
    dg_pcre2_size startchar;
    dg_pcre2_uint32 ovec_count;
    int last_rc;
    dg_pcre2_size *ovector;
};

/****************************************************************************
 * Standalone UTF-8 / UTF-16 / UTF-32 / wchar_t Codecs & Unicode Case Folding
 ****************************************************************************/
static dg_pcre2_uchar16 re_bswap16(dg_pcre2_uchar16 v)
{
    return (dg_pcre2_uchar16)(((v & 0x00FFU) << 8) | ((v & 0xFF00U) >> 8));
}

static size_t re_utf16_strlen(const dg_pcre2_uchar16 *s)
{
    size_t n = 0;
    while (s[n] != 0) {
        n++;
    }
    return n;
}

static size_t re_utf32_strlen(const dg_pcre2_uchar32 *s)
{
    size_t n = 0;
    while (s[n] != 0) {
        n++;
    }
    return n;
}

static size_t re_wstr_strlen(const wchar_t *s)
{
    size_t n = 0;
    while (s[n] != 0) {
        n++;
    }
    return n;
}

/* Fast UTF-8 sequence length from validated lead byte */
static int re_utf8_lead_len(unsigned char b)
{
    if (b < 0x80) return 1;
    if ((b & 0xE0) == 0xC0) return 2;
    if ((b & 0xF0) == 0xE0) return 3;
    if ((b & 0xF8) == 0xF0) return 4;
    return 1;
}

static int re_utf8_cp_len(dg_pcre2_uint32 cp)
{
    if (cp <= 0x7FU) return 1;
    if (cp <= 0x7FFU) return 2;
    if (cp <= 0xFFFFU) return 3;
    return 4;
}

static size_t re_utf8_step(const unsigned char *s, size_t len, size_t pos)
{
    size_t step;
    if (pos >= len) {
        return 1;
    }
    step = (size_t)re_utf8_lead_len(s[pos]);
    if (pos + step > len) {
        step = len - pos;
    }
    return (step > 0) ? step : 1;
}

int EXPORT dg_utf8_decode_one(const unsigned char *src, size_t len, dg_pcre2_uint32 *out_cp)
{
    unsigned char b0;

    if (src == NULL || len == 0) {
        return DG_PCRE2_ERROR_UTF8_ERR;
    }
    b0 = src[0];
    if (b0 < 0x80) {
        if (out_cp != NULL) *out_cp = (dg_pcre2_uint32)b0;
        return 1;
    }
    if (b0 >= 0xC2 && b0 <= 0xDF) {
        if (len < 2 || (src[1] & 0xC0) != 0x80) {
            return DG_PCRE2_ERROR_UTF8_ERR;
        }
        if (out_cp != NULL) {
            *out_cp = ((dg_pcre2_uint32)(b0 & 0x1F) << 6) | (dg_pcre2_uint32)(src[1] & 0x3F);
        }
        return 2;
    }
    if (b0 >= 0xE0 && b0 <= 0xEF) {
        unsigned char b1, b2;
        if (len < 3) return DG_PCRE2_ERROR_UTF8_ERR;
        b1 = src[1];
        b2 = src[2];
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) return DG_PCRE2_ERROR_UTF8_ERR;
        if (b0 == 0xE0 && b1 < 0xA0) return DG_PCRE2_ERROR_UTF8_ERR; /* overlong */
        if (b0 == 0xED && b1 >= 0xA0) return DG_PCRE2_ERROR_UTF8_ERR; /* surrogate */
        if (out_cp != NULL) {
            *out_cp = ((dg_pcre2_uint32)(b0 & 0x0F) << 12) |
                      ((dg_pcre2_uint32)(b1 & 0x3F) << 6) |
                      (dg_pcre2_uint32)(b2 & 0x3F);
        }
        return 3;
    }
    if (b0 >= 0xF0 && b0 <= 0xF4) {
        unsigned char b1, b2, b3;
        if (len < 4) return DG_PCRE2_ERROR_UTF8_ERR;
        b1 = src[1];
        b2 = src[2];
        b3 = src[3];
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) {
            return DG_PCRE2_ERROR_UTF8_ERR;
        }
        if (b0 == 0xF0 && b1 < 0x90) return DG_PCRE2_ERROR_UTF8_ERR; /* overlong */
        if (b0 == 0xF4 && b1 > 0x8F) return DG_PCRE2_ERROR_UTF8_ERR; /* > U+10FFFF */
        if (out_cp != NULL) {
            *out_cp = ((dg_pcre2_uint32)(b0 & 0x07) << 18) |
                      ((dg_pcre2_uint32)(b1 & 0x3F) << 12) |
                      ((dg_pcre2_uint32)(b2 & 0x3F) << 6) |
                      (dg_pcre2_uint32)(b3 & 0x3F);
        }
        return 4;
    }
    return DG_PCRE2_ERROR_UTF8_ERR;
}

int EXPORT dg_utf8_encode_one(dg_pcre2_uint32 cp, unsigned char *dst)
{
    if (dst == NULL || cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
        return DG_PCRE2_ERROR_BADDATA;
    }
    if (cp <= 0x7FUL) {
        dst[0] = (unsigned char)cp;
        return 1;
    }
    if (cp <= 0x7FFUL) {
        dst[0] = (unsigned char)(0xC0U | (cp >> 6));
        dst[1] = (unsigned char)(0x80U | (cp & 0x3FU));
        return 2;
    }
    if (cp <= 0xFFFFUL) {
        dst[0] = (unsigned char)(0xE0U | (cp >> 12));
        dst[1] = (unsigned char)(0x80U | ((cp >> 6) & 0x3FU));
        dst[2] = (unsigned char)(0x80U | (cp & 0x3FU));
        return 3;
    }
    dst[0] = (unsigned char)(0xF0U | (cp >> 18));
    dst[1] = (unsigned char)(0x80U | ((cp >> 12) & 0x3FU));
    dst[2] = (unsigned char)(0x80U | ((cp >> 6) & 0x3FU));
    dst[3] = (unsigned char)(0x80U | (cp & 0x3FU));
    return 4;
}

int EXPORT dg_utf16_decode_one(const dg_pcre2_uchar16 *src, size_t len, dg_pcre2_uint32 *out_cp)
{
    dg_pcre2_uchar16 u0;

    if (src == NULL || len == 0) {
        return DG_PCRE2_ERROR_UTF16_ERR;
    }
    u0 = src[0];
    if (u0 < 0xD800U || u0 > 0xDFFFU) {
        if (out_cp != NULL) *out_cp = (dg_pcre2_uint32)u0;
        return 1;
    }
    if (u0 <= 0xDBFFU) {
        dg_pcre2_uchar16 u1;
        if (len < 2) return DG_PCRE2_ERROR_UTF16_ERR;
        u1 = src[1];
        if (u1 < 0xDC00U || u1 > 0xDFFFU) return DG_PCRE2_ERROR_UTF16_ERR;
        if (out_cp != NULL) {
            *out_cp = 0x10000UL + (((dg_pcre2_uint32)(u0 - 0xD800U)) << 10) +
                      (dg_pcre2_uint32)(u1 - 0xDC00U);
        }
        return 2;
    }
    return DG_PCRE2_ERROR_UTF16_ERR;
}

int EXPORT dg_utf16_encode_one(dg_pcre2_uint32 cp, dg_pcre2_uchar16 *dst)
{
    if (dst == NULL || cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
        return DG_PCRE2_ERROR_BADDATA;
    }
    if (cp <= 0xFFFFUL) {
        dst[0] = (dg_pcre2_uchar16)cp;
        return 1;
    }
    cp -= 0x10000UL;
    dst[0] = (dg_pcre2_uchar16)(0xD800UL + (cp >> 10));
    dst[1] = (dg_pcre2_uchar16)(0xDC00UL + (cp & 0x3FFUL));
    return 2;
}

int EXPORT dg_utf8_validate(const unsigned char *src, size_t len, size_t *err_offset)
{
    size_t i = 0;

    if (src == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_PCRE2_ZERO_TERMINATED) {
        len = strlen((const char *)src);
    }
    while (i < len) {
        if (src[i] < 0x80) {
            i++;
        } else {
            int n = dg_utf8_decode_one(src + i, len - i, NULL);
            if (n < 0) {
                if (err_offset != NULL) *err_offset = i;
                return DG_PCRE2_ERROR_UTF8_ERR;
            }
            i += (size_t)n;
        }
    }
    return 0;
}

int EXPORT dg_utf16_validate(const dg_pcre2_uchar16 *src, size_t len, size_t *err_offset)
{
    size_t i = 0;

    if (src == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_PCRE2_ZERO_TERMINATED) {
        len = re_utf16_strlen(src);
    }
    while (i < len) {
        dg_pcre2_uchar16 u = src[i];
        if (u < 0xD800U || u > 0xDFFFU) {
            i++;
        } else {
            int n = dg_utf16_decode_one(src + i, len - i, NULL);
            if (n < 0) {
                if (err_offset != NULL) *err_offset = i;
                return DG_PCRE2_ERROR_UTF16_ERR;
            }
            i += (size_t)n;
        }
    }
    return 0;
}

int EXPORT dg_utf8_to_utf16(const unsigned char *src, size_t src_len,
                            dg_pcre2_uchar16 *dst, size_t *dst_len,
                            dg_pcre2_uint32 flags)
{
    size_t i = 0;
    size_t out_n = 0;
    size_t cap;
    int swap = (flags & DG_UTF_SWAP_ENDIAN) ? 1 : 0;
    int replace = (flags & DG_UTF_REPLACE_INVALID) ? 1 : 0;
    int overflow = 0;

    if (src == NULL || dst_len == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = strlen((const char *)src);
    }
    cap = (dst != NULL) ? *dst_len : 0;

    while (i < src_len) {
        dg_pcre2_uint32 cp = 0;
        dg_pcre2_uchar16 tmp[2];
        int nb;
        int nu;

        if (src[i] < 0x80) {
            cp = (dg_pcre2_uint32)src[i++];
        } else {
            nb = dg_utf8_decode_one(src + i, src_len - i, &cp);
            if (nb < 0) {
                if (!replace) {
                    return DG_PCRE2_ERROR_UTF8_ERR;
                }
                cp = 0xFFFDUL;
                i++;
            } else {
                i += (size_t)nb;
            }
        }
        nu = dg_utf16_encode_one(cp, tmp);
        if (nu < 0) {
            return DG_PCRE2_ERROR_BADDATA;
        }
        if (dst != NULL && !overflow && out_n + (size_t)nu + 1 <= cap) {
            dst[out_n] = swap ? re_bswap16(tmp[0]) : tmp[0];
            if (nu == 2) {
                dst[out_n + 1] = swap ? re_bswap16(tmp[1]) : tmp[1];
            }
        } else if (dst != NULL) {
            overflow = 1;
        }
        out_n += (size_t)nu;
    }

    if (dst == NULL || overflow || out_n + 1 > cap) {
        *dst_len = out_n + 1;
        return (dst == NULL) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }
    dst[out_n] = 0;
    *dst_len = out_n;
    return 0;
}

int EXPORT dg_utf16_to_utf8(const dg_pcre2_uchar16 *src, size_t src_len,
                            unsigned char *dst, size_t *dst_len,
                            dg_pcre2_uint32 flags)
{
    size_t i = 0;
    size_t out_n = 0;
    size_t cap;
    int swap = (flags & DG_UTF_SWAP_ENDIAN) ? 1 : 0;
    int replace = (flags & DG_UTF_REPLACE_INVALID) ? 1 : 0;
    int overflow = 0;

    if (src == NULL || dst_len == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = re_utf16_strlen(src);
    }
    cap = (dst != NULL) ? *dst_len : 0;

    while (i < src_len) {
        dg_pcre2_uchar16 pair[2];
        dg_pcre2_uint32 cp = 0;
        unsigned char tmp[4];
        int nu;
        int nb;

        pair[0] = swap ? re_bswap16(src[i]) : src[i];
        if (pair[0] < 0x80U) {
            cp = (dg_pcre2_uint32)pair[0];
            i++;
        } else if (pair[0] < 0xD800U || pair[0] > 0xDFFFU) {
            cp = (dg_pcre2_uint32)pair[0];
            i++;
        } else {
            size_t avail = (src_len - i >= 2) ? 2 : 1;
            if (avail == 2) {
                pair[1] = swap ? re_bswap16(src[i + 1]) : src[i + 1];
            }
            nu = dg_utf16_decode_one(pair, avail, &cp);
            if (nu < 0) {
                if (!replace) {
                    return DG_PCRE2_ERROR_UTF16_ERR;
                }
                cp = 0xFFFDUL;
                i++;
            } else {
                i += (size_t)nu;
            }
        }
        nb = dg_utf8_encode_one(cp, tmp);
        if (nb < 0) {
            return DG_PCRE2_ERROR_BADDATA;
        }
        if (dst != NULL && !overflow && out_n + (size_t)nb + 1 <= cap) {
            memcpy(dst + out_n, tmp, (size_t)nb);
        } else if (dst != NULL) {
            overflow = 1;
        }
        out_n += (size_t)nb;
    }

    if (dst == NULL || overflow || out_n + 1 > cap) {
        *dst_len = out_n + 1;
        return (dst == NULL) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }
    dst[out_n] = '\0';
    *dst_len = out_n;
    return 0;
}

int EXPORT dg_utf8_to_utf32(const unsigned char *src, size_t src_len,
                            dg_pcre2_uchar32 *dst, size_t *dst_len,
                            dg_pcre2_uint32 flags)
{
    size_t i = 0;
    size_t out_n = 0;
    size_t cap;
    int replace = (flags & DG_UTF_REPLACE_INVALID) ? 1 : 0;
    int overflow = 0;

    if (src == NULL || dst_len == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = strlen((const char *)src);
    }
    cap = (dst != NULL) ? *dst_len : 0;

    while (i < src_len) {
        dg_pcre2_uint32 cp = 0;
        if (src[i] < 0x80) {
            cp = (dg_pcre2_uint32)src[i++];
        } else {
            int nb = dg_utf8_decode_one(src + i, src_len - i, &cp);
            if (nb < 0) {
                if (!replace) return DG_PCRE2_ERROR_UTF8_ERR;
                cp = 0xFFFDUL;
                i++;
            } else {
                i += (size_t)nb;
            }
        }
        if (dst != NULL && !overflow && out_n + 2 <= cap) {
            dst[out_n] = cp;
        } else if (dst != NULL) {
            overflow = 1;
        }
        out_n++;
    }

    if (dst == NULL || overflow || out_n + 1 > cap) {
        *dst_len = out_n + 1;
        return (dst == NULL) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }
    dst[out_n] = 0;
    *dst_len = out_n;
    return 0;
}

int EXPORT dg_utf32_to_utf8(const dg_pcre2_uchar32 *src, size_t src_len,
                            unsigned char *dst, size_t *dst_len,
                            dg_pcre2_uint32 flags)
{
    size_t i = 0;
    size_t out_n = 0;
    size_t cap;
    int replace = (flags & DG_UTF_REPLACE_INVALID) ? 1 : 0;
    int overflow = 0;

    if (src == NULL || dst_len == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = re_utf32_strlen(src);
    }
    cap = (dst != NULL) ? *dst_len : 0;

    for (i = 0; i < src_len; i++) {
        dg_pcre2_uint32 cp = src[i];
        unsigned char tmp[4];
        int nb;

        if (cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
            if (!replace) return DG_PCRE2_ERROR_BADDATA;
            cp = 0xFFFDUL;
        }
        nb = dg_utf8_encode_one(cp, tmp);
        if (dst != NULL && !overflow && out_n + (size_t)nb + 1 <= cap) {
            memcpy(dst + out_n, tmp, (size_t)nb);
        } else if (dst != NULL) {
            overflow = 1;
        }
        out_n += (size_t)nb;
    }

    if (dst == NULL || overflow || out_n + 1 > cap) {
        *dst_len = out_n + 1;
        return (dst == NULL) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }
    dst[out_n] = '\0';
    *dst_len = out_n;
    return 0;
}

int EXPORT dg_utf16_to_utf32(const dg_pcre2_uchar16 *src, size_t src_len,
                             dg_pcre2_uchar32 *dst, size_t *dst_len,
                             dg_pcre2_uint32 flags)
{
    size_t i = 0;
    size_t out_n = 0;
    size_t cap;
    int swap = (flags & DG_UTF_SWAP_ENDIAN) ? 1 : 0;
    int replace = (flags & DG_UTF_REPLACE_INVALID) ? 1 : 0;
    int overflow = 0;

    if (src == NULL || dst_len == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = re_utf16_strlen(src);
    }
    cap = (dst != NULL) ? *dst_len : 0;

    while (i < src_len) {
        dg_pcre2_uchar16 pair[2];
        dg_pcre2_uint32 cp = 0;
        size_t avail = (src_len - i >= 2) ? 2 : 1;
        int nu;

        pair[0] = swap ? re_bswap16(src[i]) : src[i];
        if (avail == 2) {
            pair[1] = swap ? re_bswap16(src[i + 1]) : src[i + 1];
        }
        nu = dg_utf16_decode_one(pair, avail, &cp);
        if (nu < 0) {
            if (!replace) return DG_PCRE2_ERROR_UTF16_ERR;
            cp = 0xFFFDUL;
            i++;
        } else {
            i += (size_t)nu;
        }
        if (dst != NULL && !overflow && out_n + 2 <= cap) {
            dst[out_n] = cp;
        } else if (dst != NULL) {
            overflow = 1;
        }
        out_n++;
    }

    if (dst == NULL || overflow || out_n + 1 > cap) {
        *dst_len = out_n + 1;
        return (dst == NULL) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }
    dst[out_n] = 0;
    *dst_len = out_n;
    return 0;
}

int EXPORT dg_utf32_to_utf16(const dg_pcre2_uchar32 *src, size_t src_len,
                             dg_pcre2_uchar16 *dst, size_t *dst_len,
                             dg_pcre2_uint32 flags)
{
    size_t i = 0;
    size_t out_n = 0;
    size_t cap;
    int swap = (flags & DG_UTF_SWAP_ENDIAN) ? 1 : 0;
    int replace = (flags & DG_UTF_REPLACE_INVALID) ? 1 : 0;
    int overflow = 0;

    if (src == NULL || dst_len == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = re_utf32_strlen(src);
    }
    cap = (dst != NULL) ? *dst_len : 0;

    for (i = 0; i < src_len; i++) {
        dg_pcre2_uint32 cp = src[i];
        dg_pcre2_uchar16 tmp[2];
        int nu;

        if (cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
            if (!replace) return DG_PCRE2_ERROR_BADDATA;
            cp = 0xFFFDUL;
        }
        nu = dg_utf16_encode_one(cp, tmp);
        if (dst != NULL && !overflow && out_n + (size_t)nu + 1 <= cap) {
            dst[out_n] = swap ? re_bswap16(tmp[0]) : tmp[0];
            if (nu == 2) {
                dst[out_n + 1] = swap ? re_bswap16(tmp[1]) : tmp[1];
            }
        } else if (dst != NULL) {
            overflow = 1;
        }
        out_n += (size_t)nu;
    }

    if (dst == NULL || overflow || out_n + 1 > cap) {
        *dst_len = out_n + 1;
        return (dst == NULL) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }
    dst[out_n] = 0;
    *dst_len = out_n;
    return 0;
}

dg_pcre2_uchar16 EXPORT *dg_utf8_to_utf16_alloc(const unsigned char *src, size_t src_len,
                                                size_t *out_len, dg_pcre2_uint32 flags)
{
    size_t needed = 0;
    dg_pcre2_uchar16 *buf;

    if (src == NULL) {
        return NULL;
    }
    if (dg_utf8_to_utf16(src, src_len, NULL, &needed, flags) != 0) {
        return NULL;
    }
    buf = (dg_pcre2_uchar16 *)g_dg_alloc.malloc_fn(needed * sizeof(dg_pcre2_uchar16));
    if (buf == NULL) {
        return NULL;
    }
    if (dg_utf8_to_utf16(src, src_len, buf, &needed, flags) != 0) {
        g_dg_alloc.free_fn(buf);
        return NULL;
    }
    if (out_len != NULL) {
        *out_len = needed;
    }
    return buf;
}

unsigned char EXPORT *dg_utf16_to_utf8_alloc(const dg_pcre2_uchar16 *src, size_t src_len,
                                             size_t *out_len, dg_pcre2_uint32 flags)
{
    size_t needed = 0;
    unsigned char *buf;

    if (src == NULL) {
        return NULL;
    }
    if (dg_utf16_to_utf8(src, src_len, NULL, &needed, flags) != 0) {
        return NULL;
    }
    buf = (unsigned char *)g_dg_alloc.malloc_fn(needed);
    if (buf == NULL) {
        return NULL;
    }
    if (dg_utf16_to_utf8(src, src_len, buf, &needed, flags) != 0) {
        g_dg_alloc.free_fn(buf);
        return NULL;
    }
    if (out_len != NULL) {
        *out_len = needed;
    }
    return buf;
}

wchar_t EXPORT *dg_utf8_to_wstr_alloc(const char *src, size_t src_len,
                                      size_t *out_len, dg_pcre2_uint32 flags)
{
    if (src == NULL) {
        return NULL;
    }
    if (sizeof(wchar_t) == sizeof(dg_pcre2_uchar16)) {
        return (wchar_t *)dg_utf8_to_utf16_alloc((const unsigned char *)src, src_len,
                                                 out_len, flags);
    }
    if (sizeof(wchar_t) == sizeof(dg_pcre2_uchar32)) {
        size_t needed = 0;
        dg_pcre2_uchar32 *buf;
        if (dg_utf8_to_utf32((const unsigned char *)src, src_len, NULL, &needed, flags) != 0) {
            return NULL;
        }
        buf = (dg_pcre2_uchar32 *)g_dg_alloc.malloc_fn(needed * sizeof(dg_pcre2_uchar32));
        if (buf == NULL) {
            return NULL;
        }
        if (dg_utf8_to_utf32((const unsigned char *)src, src_len, buf, &needed, flags) != 0) {
            g_dg_alloc.free_fn(buf);
            return NULL;
        }
        if (out_len != NULL) *out_len = needed;
        return (wchar_t *)buf;
    }
    return NULL;
}

char EXPORT *dg_wstr_to_utf8_alloc(const wchar_t *src, size_t src_len,
                                   size_t *out_len, dg_pcre2_uint32 flags)
{
    if (src == NULL) {
        return NULL;
    }
    if (src_len == DG_PCRE2_ZERO_TERMINATED) {
        src_len = re_wstr_strlen(src);
    }
    if (sizeof(wchar_t) == sizeof(dg_pcre2_uchar16)) {
        return (char *)dg_utf16_to_utf8_alloc((const dg_pcre2_uchar16 *)src, src_len,
                                              out_len, flags);
    }
    if (sizeof(wchar_t) == sizeof(dg_pcre2_uchar32)) {
        size_t needed = 0;
        unsigned char *buf;
        if (dg_utf32_to_utf8((const dg_pcre2_uchar32 *)src, src_len, NULL, &needed, flags) != 0) {
            return NULL;
        }
        buf = (unsigned char *)g_dg_alloc.malloc_fn(needed);
        if (buf == NULL) {
            return NULL;
        }
        if (dg_utf32_to_utf8((const dg_pcre2_uchar32 *)src, src_len, buf, &needed, flags) != 0) {
            g_dg_alloc.free_fn(buf);
            return NULL;
        }
        if (out_len != NULL) *out_len = needed;
        return (char *)buf;
    }
    return NULL;
}

void EXPORT dg_utf16_swap_endian(dg_pcre2_uchar16 *buf, size_t len)
{
    size_t i;
    if (buf == NULL) {
        return;
    }
    if (len == DG_PCRE2_ZERO_TERMINATED) {
        len = re_utf16_strlen(buf);
    }
    for (i = 0; i < len; i++) {
        buf[i] = re_bswap16(buf[i]);
    }
}

void EXPORT dg_utf_free(void *ptr)
{
    g_dg_alloc.free_fn(ptr);
}

/* Sorted irregular Unicode case-fold table (queried via iterative binary search) */
typedef struct re_fold_pair {
    dg_pcre2_uint32 upper;
    dg_pcre2_uint32 lower;
} re_fold_pair;

static const re_fold_pair re_unicode_fold_tbl[] = {
    { 0x0178UL, 0x00FFUL }, /* Y with diaeresis -> y with diaeresis */
    { 0x0386UL, 0x03ACUL }, /* Greek Alpha tonos */
    { 0x0388UL, 0x03ADUL }, /* Greek Epsilon tonos */
    { 0x0389UL, 0x03AEUL }, /* Greek Eta tonos */
    { 0x038AUL, 0x03AFUL }, /* Greek Iota tonos */
    { 0x038CUL, 0x03CCUL }, /* Greek Omicron tonos */
    { 0x038EUL, 0x03CDUL }, /* Greek Upsilon tonos */
    { 0x038FUL, 0x03CEUL }, /* Greek Omega tonos */
    { 0x03C2UL, 0x03C3UL }, /* Greek final sigma -> sigma */
    { 0x1E9EUL, 0x00DFUL }  /* Capital sharp S -> sharp s */
};

#define RE_UNICODE_FOLD_COUNT (sizeof(re_unicode_fold_tbl) / sizeof(re_unicode_fold_tbl[0]))

static dg_pcre2_uint32 re_fold_cp(dg_pcre2_uint32 cp)
{
    size_t lo, hi;

    if (cp < 0x80UL) {
        return (dg_pcre2_uint32)re_lower_tbl[cp];
    }
    /* Latin-1 Supplement */
    if ((cp >= 0x00C0UL && cp <= 0x00D6UL) || (cp >= 0x00D8UL && cp <= 0x00DEUL)) {
        return cp + 0x20UL;
    }
    /* Latin Extended-A alternating upper/lower pairs */
    if (cp >= 0x0100UL && cp <= 0x012EUL) return ((cp & 1UL) == 0) ? (cp + 1UL) : cp;
    if (cp >= 0x0132UL && cp <= 0x0136UL) return ((cp & 1UL) == 0) ? (cp + 1UL) : cp;
    if (cp >= 0x0139UL && cp <= 0x0147UL) return ((cp & 1UL) == 1) ? (cp + 1UL) : cp;
    if (cp >= 0x014AUL && cp <= 0x0176UL) return ((cp & 1UL) == 0) ? (cp + 1UL) : cp;
    if (cp >= 0x0179UL && cp <= 0x017DUL) return ((cp & 1UL) == 1) ? (cp + 1UL) : cp;
    /* Greek basic uppercase */
    if ((cp >= 0x0391UL && cp <= 0x03A1UL) || (cp >= 0x03A3UL && cp <= 0x03ABUL)) {
        return cp + 0x20UL;
    }
    /* Cyrillic uppercase */
    if (cp >= 0x0400UL && cp <= 0x040FUL) return cp + 0x50UL;
    if (cp >= 0x0410UL && cp <= 0x042FUL) return cp + 0x20UL;
    if (cp >= 0x0460UL && cp <= 0x0480UL) return ((cp & 1UL) == 0) ? (cp + 1UL) : cp;

    /* Iterative binary search in irregular fold table */
    lo = 0;
    hi = RE_UNICODE_FOLD_COUNT;
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        dg_pcre2_uint32 u = re_unicode_fold_tbl[mid].upper;
        if (u == cp) return re_unicode_fold_tbl[mid].lower;
        if (u < cp) lo = mid + 1;
        else hi = mid;
    }
    return cp;
}

static dg_pcre2_uint32 re_case_partner_cp(dg_pcre2_uint32 cp)
{
    size_t i;

    if (cp < 0x80UL) {
        unsigned char lo = re_lower_tbl[cp];
        unsigned char hi = re_upper_tbl[cp];
        return (lo != cp) ? (dg_pcre2_uint32)lo : (dg_pcre2_uint32)hi;
    }
    /* Latin-1 Supplement */
    if ((cp >= 0x00C0UL && cp <= 0x00D6UL) || (cp >= 0x00D8UL && cp <= 0x00DEUL)) return cp + 0x20UL;
    if ((cp >= 0x00E0UL && cp <= 0x00F6UL) || (cp >= 0x00F8UL && cp <= 0x00FEUL)) return cp - 0x20UL;
    /* Latin Extended-A */
    if (cp >= 0x0100UL && cp <= 0x012FUL) return cp ^ 1UL;
    if (cp >= 0x0132UL && cp <= 0x0137UL) return cp ^ 1UL;
    if (cp >= 0x0139UL && cp <= 0x0148UL) return ((cp & 1UL) == 1) ? (cp + 1UL) : (cp - 1UL);
    if (cp >= 0x014AUL && cp <= 0x0177UL) return cp ^ 1UL;
    if (cp >= 0x0179UL && cp <= 0x017EUL) return ((cp & 1UL) == 1) ? (cp + 1UL) : (cp - 1UL);
    /* Greek */
    if ((cp >= 0x0391UL && cp <= 0x03A1UL) || (cp >= 0x03A3UL && cp <= 0x03ABUL)) return cp + 0x20UL;
    if ((cp >= 0x03B1UL && cp <= 0x03C1UL) || (cp >= 0x03C3UL && cp <= 0x03CBUL)) return cp - 0x20UL;
    /* Cyrillic */
    if (cp >= 0x0400UL && cp <= 0x040FUL) return cp + 0x50UL;
    if (cp >= 0x0450UL && cp <= 0x045FUL) return cp - 0x50UL;
    if (cp >= 0x0410UL && cp <= 0x042FUL) return cp + 0x20UL;
    if (cp >= 0x0430UL && cp <= 0x044FUL) return cp - 0x20UL;
    if (cp >= 0x0460UL && cp <= 0x0481UL) return cp ^ 1UL;

    for (i = 0; i < RE_UNICODE_FOLD_COUNT; i++) {
        if (re_unicode_fold_tbl[i].upper == cp) return re_unicode_fold_tbl[i].lower;
        if (re_unicode_fold_tbl[i].lower == cp) return re_unicode_fold_tbl[i].upper;
    }
    return cp;
}

static int re_cp_eq(dg_pcre2_uint32 a, dg_pcre2_uint32 b, int caseless)
{
    if (a == b) return 1;
    if (caseless && re_fold_cp(a) == re_fold_cp(b)) return 1;
    return 0;
}

/****************************************************************************
 * 256-bit character class helpers + sorted Unicode ranges (binary search)
 ****************************************************************************/
static void cls_free(re_cclass *cls)
{
    g_dg_alloc.free_fn(cls->ranges);
    cls->ranges = NULL;
    cls->range_len = 0;
    cls->range_cap = 0;
}

static void cls_set(re_cclass *cls, unsigned char ch)
{
    cls->bits[ch >> 3] |= (unsigned char)(1U << (ch & 7));
}

static int cls_test(const re_cclass *cls, unsigned char ch)
{
    return (cls->bits[ch >> 3] & (unsigned char)(1U << (ch & 7))) ? 1 : 0;
}

static int cls_bmp_test(const re_cclass_bmp *bmp, unsigned char ch)
{
    return (bmp->bits[ch >> 3] & (unsigned char)(1U << (ch & 7))) ? 1 : 0;
}

static void cls_bmp_set(re_cclass_bmp *bmp, unsigned char ch)
{
    bmp->bits[ch >> 3] |= (unsigned char)(1U << (ch & 7));
}

static void cls_bmp_or(re_cclass_bmp *dst, const unsigned char src_bits[32])
{
    int i;
    for (i = 0; i < 32; i++) {
        dst->bits[i] |= src_bits[i];
    }
}

/* Inserts [lo, hi] (with lo >= 256) into sorted, merged disjoint ranges */
static int cls_add_hi_range(re_cclass *cls, dg_pcre2_uint32 lo, dg_pcre2_uint32 hi)
{
    size_t pos;
    size_t end;
    size_t lo_idx;
    size_t hi_idx;

    if (hi < 256UL || lo > hi) {
        return 0;
    }
    if (lo < 256UL) {
        lo = 256UL;
    }
    if (hi > 0x10FFFFUL) {
        hi = 0x10FFFFUL;
    }

    /* Binary search for first range whose hi + 1 >= lo */
    lo_idx = 0;
    hi_idx = cls->range_len;
    while (lo_idx < hi_idx) {
        size_t mid = lo_idx + ((hi_idx - lo_idx) >> 1);
        if (cls->ranges[mid].hi + 1UL < lo) {
            lo_idx = mid + 1;
        } else {
            hi_idx = mid;
        }
    }
    pos = lo_idx;

    /* Merge all overlapping/adjacent ranges starting at pos */
    end = pos;
    while (end < cls->range_len && cls->ranges[end].lo <= hi + 1UL) {
        if (cls->ranges[end].lo < lo) lo = cls->ranges[end].lo;
        if (cls->ranges[end].hi > hi) hi = cls->ranges[end].hi;
        end++;
    }

    if (end > pos) {
        cls->ranges[pos].lo = lo;
        cls->ranges[pos].hi = hi;
        if (end > pos + 1) {
            memmove(&cls->ranges[pos + 1], &cls->ranges[end],
                    (cls->range_len - end) * sizeof(re_cp_range));
            cls->range_len -= (end - pos - 1);
        }
        return 0;
    }

    if (cls->range_len + 1 > cls->range_cap) {
        re_cp_range *nr = (re_cp_range *)re_grow_array(cls->ranges, sizeof(re_cp_range),
                                                       &cls->range_cap, cls->range_len + 1);
        if (nr == NULL) {
            return -1;
        }
        cls->ranges = nr;
    }
    if (pos < cls->range_len) {
        memmove(&cls->ranges[pos + 1], &cls->ranges[pos],
                (cls->range_len - pos) * sizeof(re_cp_range));
    }
    cls->ranges[pos].lo = lo;
    cls->ranges[pos].hi = hi;
    cls->range_len++;
    return 0;
}

static int cls_set_cp(re_cclass *cls, dg_pcre2_uint32 cp)
{
    if (cp < 256UL) {
        cls_set(cls, (unsigned char)cp);
        return 0;
    }
    return cls_add_hi_range(cls, cp, cp);
}

static int cls_set_cp_caseless(re_cclass *cls, dg_pcre2_uint32 cp, int caseless, int utf_mode)
{
    if (cls_set_cp(cls, cp) != 0) {
        return -1;
    }
    if (caseless) {
        if (!utf_mode) {
            unsigned char u = (unsigned char)cp;
            if (re_lower_tbl[u] != u) cls_set(cls, re_lower_tbl[u]);
            if (re_upper_tbl[u] != u) cls_set(cls, re_upper_tbl[u]);
        } else {
            dg_pcre2_uint32 alt = re_case_partner_cp(cp);
            if (alt != cp && cls_set_cp(cls, alt) != 0) {
                return -1;
            }
            /* Greek sigma has 3-way fold: U+03A3 / U+03C3 / U+03C2 */
            if (cp == 0x03A3UL || cp == 0x03C3UL || cp == 0x03C2UL) {
                if (cls_set_cp(cls, 0x03A3UL) != 0 ||
                    cls_set_cp(cls, 0x03C3UL) != 0 ||
                    cls_set_cp(cls, 0x03C2UL) != 0) {
                    return -1;
                }
            }
        }
    }
    return 0;
}

/* O(1) for cp < 256; O(log R) iterative binary search for cp >= 256 */
static int cls_test_cp(const re_cclass *cls, dg_pcre2_uint32 cp)
{
    size_t lo;
    size_t hi;

    if (cp < 256UL) {
        return cls_test(cls, (unsigned char)cp);
    }
    lo = 0;
    hi = cls->range_len;
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        if (cp < cls->ranges[mid].lo) {
            hi = mid;
        } else if (cp > cls->ranges[mid].hi) {
            lo = mid + 1;
        } else {
            return 1;
        }
    }
    return 0;
}

static int cls_invert_utf(re_cclass *cls, int utf_mode)
{
    int i;
    for (i = 0; i < 32; i++) {
        cls->bits[i] = (unsigned char)(~cls->bits[i]);
    }
    if (!utf_mode) {
        return 0;
    }
    {
        re_cp_range *inv = NULL;
        size_t inv_len = 0;
        size_t inv_cap = 0;
        dg_pcre2_uint32 cur = 256UL;
        size_t k;

        for (k = 0; k < cls->range_len; k++) {
            dg_pcre2_uint32 rlo = cls->ranges[k].lo;
            dg_pcre2_uint32 rhi = cls->ranges[k].hi;
            if (rlo > cur) {
                if (inv_len + 1 > inv_cap) {
                    re_cp_range *nr = (re_cp_range *)re_grow_array(inv, sizeof(re_cp_range),
                                                                   &inv_cap, inv_len + 1);
                    if (nr == NULL) {
                        g_dg_alloc.free_fn(inv);
                        return -1;
                    }
                    inv = nr;
                }
                inv[inv_len].lo = cur;
                inv[inv_len].hi = rlo - 1UL;
                inv_len++;
            }
            if (rhi >= 0x10FFFFUL) {
                cur = 0x110000UL;
                break;
            }
            cur = rhi + 1UL;
        }
        if (cur <= 0x10FFFFUL) {
            if (inv_len + 1 > inv_cap) {
                re_cp_range *nr = (re_cp_range *)re_grow_array(inv, sizeof(re_cp_range),
                                                               &inv_cap, inv_len + 1);
                if (nr == NULL) {
                    g_dg_alloc.free_fn(inv);
                    return -1;
                }
                inv = nr;
            }
            inv[inv_len].lo = cur;
            inv[inv_len].hi = 0x10FFFFUL;
            inv_len++;
        }
        g_dg_alloc.free_fn(cls->ranges);
        cls->ranges = inv;
        cls->range_len = inv_len;
        cls->range_cap = inv_cap;
    }
    return 0;
}

static int cls_or_bmp(re_cclass *dst, const re_cclass_bmp *src, int negated, int utf_mode)
{
    int i;
    if (negated) {
        for (i = 0; i < 32; i++) {
            dst->bits[i] |= (unsigned char)(~src->bits[i]);
        }
        if (utf_mode) {
            return cls_add_hi_range(dst, 256UL, 0x10FFFFUL);
        }
    } else {
        for (i = 0; i < 32; i++) {
            dst->bits[i] |= src->bits[i];
        }
    }
    return 0;
}

static int cls_add_cp_range(re_cclass *cls, dg_pcre2_uint32 lo, dg_pcre2_uint32 hi,
                            int caseless, int utf_mode)
{
    if (!utf_mode) {
        dg_pcre2_uint32 ch;
        for (ch = lo; ch <= hi; ch++) {
            if (cls_set_cp_caseless(cls, ch, caseless, 0) != 0) return -1;
        }
        return 0;
    }
    /* Fast path for large Unicode ranges when case-sensitive */
    if (!caseless && lo >= 256UL) {
        return cls_add_hi_range(cls, lo, hi);
    }
    if (hi - lo <= 1024UL) {
        dg_pcre2_uint32 ch;
        for (ch = lo; ch <= hi; ch++) {
            if (cls_set_cp_caseless(cls, ch, caseless, 1) != 0) return -1;
        }
        return 0;
    }
    /* Split into 0..255 bitmap + bulk high range, folding known case ranges */
    {
        dg_pcre2_uint32 ch;
        dg_pcre2_uint32 lim = (hi < 255UL) ? hi : 255UL;
        for (ch = lo; ch <= lim; ch++) {
            if (cls_set_cp_caseless(cls, ch, caseless, 1) != 0) return -1;
        }
        if (hi >= 256UL) {
            dg_pcre2_uint32 hlo = (lo < 256UL) ? 256UL : lo;
            if (cls_add_hi_range(cls, hlo, hi) != 0) return -1;
            if (caseless && hlo <= 0x0481UL) {
                dg_pcre2_uint32 flim = (hi < 0x0481UL) ? hi : 0x0481UL;
                for (ch = hlo; ch <= flim; ch++) {
                    dg_pcre2_uint32 alt = re_case_partner_cp(ch);
                    if (alt != ch && cls_set_cp(cls, alt) != 0) return -1;
                }
            }
        }
    }
    return 0;
}

/* Precomputed 32-byte ASCII character class bitmaps */
static const re_cclass_bmp cls_bmp_alnum = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0xFF,0x03, 0xFE,0xFF,0xFF,0x07, 0xFE,0xFF,0xFF,0x07,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_alpha = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0xFE,0xFF,0xFF,0x07, 0xFE,0xFF,0xFF,0x07,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_ascii = {{
    0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_blank = {{
    0x00,0x02,0x00,0x00, 0x01,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_cntrl = {{
    0xFF,0xFF,0xFF,0xFF, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x80,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_digit = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0xFF,0x03, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_graph = {{
    0x00,0x00,0x00,0x00, 0xFE,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0x7F,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_lower = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0xFE,0xFF,0xFF,0x07,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_print = {{
    0x00,0x00,0x00,0x00, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0x7F,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_punct = {{
    0x00,0x00,0x00,0x00, 0xFE,0xFF,0x00,0xFC, 0x01,0x00,0x00,0xF8, 0x01,0x00,0x00,0x78,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_space = {{
    0x00,0x3E,0x00,0x00, 0x01,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_upper = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0xFE,0xFF,0xFF,0x07, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_word = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0xFF,0x03, 0xFE,0xFF,0xFF,0x87, 0xFE,0xFF,0xFF,0x07,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_xdigit = {{
    0x00,0x00,0x00,0x00, 0x00,0x00,0xFF,0x03, 0x7E,0x00,0x00,0x00, 0x7E,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_vspace = {{
    0x00,0x3C,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x00,0x00,0x00,0x00
}};
static const re_cclass_bmp cls_bmp_notnl = {{
    0xFF,0xFB,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF,
    0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF, 0xFF,0xFF,0xFF,0xFF
}};

typedef struct re_posix_entry {
    const char *name;
    size_t len;
    const re_cclass_bmp *bmp;
    const re_cclass_bmp *caseless_bmp;
} re_posix_entry;

/* Strictly lexicographically sorted for iterative binary search */
static const re_posix_entry re_posix_table[] = {
    { "alnum",  5, &cls_bmp_alnum,  &cls_bmp_alnum  },
    { "alpha",  5, &cls_bmp_alpha,  &cls_bmp_alpha  },
    { "ascii",  5, &cls_bmp_ascii,  &cls_bmp_ascii  },
    { "blank",  5, &cls_bmp_blank,  &cls_bmp_blank  },
    { "cntrl",  5, &cls_bmp_cntrl,  &cls_bmp_cntrl  },
    { "digit",  5, &cls_bmp_digit,  &cls_bmp_digit  },
    { "graph",  5, &cls_bmp_graph,  &cls_bmp_graph  },
    { "lower",  5, &cls_bmp_lower,  &cls_bmp_alpha  },
    { "print",  5, &cls_bmp_print,  &cls_bmp_print  },
    { "punct",  5, &cls_bmp_punct,  &cls_bmp_punct  },
    { "space",  5, &cls_bmp_space,  &cls_bmp_space  },
    { "upper",  5, &cls_bmp_upper,  &cls_bmp_alpha  },
    { "word",   4, &cls_bmp_word,   &cls_bmp_word   },
    { "xdigit", 6, &cls_bmp_xdigit, &cls_bmp_xdigit }
};

#define RE_POSIX_TABLE_COUNT (sizeof(re_posix_table) / sizeof(re_posix_table[0]))

static int cls_add_shorthand(re_cclass *cls, char code, int utf_mode)
{
    switch (code) {
        case 'd': return cls_or_bmp(cls, &cls_bmp_digit,  0, utf_mode);
        case 'D': return cls_or_bmp(cls, &cls_bmp_digit,  1, utf_mode);
        case 'w': return cls_or_bmp(cls, &cls_bmp_word,   0, utf_mode);
        case 'W': return cls_or_bmp(cls, &cls_bmp_word,   1, utf_mode);
        case 's': return cls_or_bmp(cls, &cls_bmp_space,  0, utf_mode);
        case 'S': return cls_or_bmp(cls, &cls_bmp_space,  1, utf_mode);
        case 'h': return cls_or_bmp(cls, &cls_bmp_blank,  0, utf_mode);
        case 'H': return cls_or_bmp(cls, &cls_bmp_blank,  1, utf_mode);
        case 'v': return cls_or_bmp(cls, &cls_bmp_vspace, 0, utf_mode);
        case 'V': return cls_or_bmp(cls, &cls_bmp_vspace, 1, utf_mode);
        case 'N':
            if (cls_or_bmp(cls, &cls_bmp_notnl, 0, utf_mode) != 0) return -1;
            return utf_mode ? cls_add_hi_range(cls, 256UL, 0x10FFFFUL) : 0;
        default: return 0;
    }
}

static int cls_add_posix(re_cclass *cls, const char *name, size_t len,
                         int negated, int caseless, int utf_mode)
{
    size_t lo = 0;
    size_t hi = RE_POSIX_TABLE_COUNT;

    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        const re_posix_entry *e = &re_posix_table[mid];
        size_t min_len = (len < e->len) ? len : e->len;
        int cmp = memcmp(name, e->name, min_len);
        if (cmp == 0) {
            if (len == e->len) {
                return cls_or_bmp(cls, caseless ? e->caseless_bmp : e->bmp, negated, utf_mode);
            }
            cmp = (len < e->len) ? -1 : 1;
        }
        if (cmp < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return -1;
}

/****************************************************************************
 * Named group open-addressing hash table (O(1) lookup)
 ****************************************************************************/
static int re_name_ht_rehash(dg_pcre2_code *re, size_t new_cap)
{
    int *ht;
    size_t i;
    size_t mask;

    ht = (int *)g_dg_alloc.malloc_fn(new_cap * sizeof(int));
    if (ht == NULL) {
        return -1;
    }
    for (i = 0; i < new_cap; i++) {
        ht[i] = -1;
    }
    mask = new_cap - 1;
    for (i = 0; i < re->name_len; i++) {
        /* Only insert head entries for duplicate names into hash slots */
        size_t slot;
        int is_dup = 0;
        slot = (size_t)re->names[i].hash & mask;
        while (ht[slot] >= 0) {
            const re_named_group *ex = &re->names[ht[slot]];
            if (ex->hash == re->names[i].hash &&
                ex->name_len == re->names[i].name_len &&
                memcmp(ex->name, re->names[i].name, ex->name_len) == 0) {
                is_dup = 1;
                break;
            }
            slot = (slot + 1) & mask;
        }
        if (!is_dup) {
            ht[slot] = (int)i;
        }
    }
    g_dg_alloc.free_fn(re->name_ht);
    re->name_ht = ht;
    re->name_ht_cap = new_cap;
    return 0;
}

static int re_find_name_head(const dg_pcre2_code *re, const char *name, size_t name_len)
{
    unsigned long h;
    size_t mask;
    size_t slot;

    if (re == NULL || name == NULL || re->name_len == 0 || re->name_ht == NULL) {
        return -1;
    }

    h = re_fnv1a(name, name_len);
    mask = re->name_ht_cap - 1;
    slot = (size_t)h & mask;

    while (re->name_ht[slot] >= 0) {
        int idx = re->name_ht[slot];
        const re_named_group *g = &re->names[idx];
        if (g->hash == h && g->name_len == name_len &&
            memcmp(g->name, name, name_len) == 0) {
            return idx;
        }
        slot = (slot + 1) & mask;
    }
    return -1;
}

static int re_register_name(dg_pcre2_code *re, const char *name, size_t name_len,
                            int group_idx, int allow_dup)
{
    re_named_group *arr;
    unsigned long h;
    int existing;
    int new_idx;

    if (name_len == 0) {
        return DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED;
    }
    if (name_len >= REGEXP_MAX_NAME_LEN) {
        return DG_PCRE2_ERROR_SUBPATTERN_NAME_TOO_LONG;
    }

    existing = re_find_name_head(re, name, name_len);
    if (existing >= 0 && !allow_dup) {
        return DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME;
    }

    if (re->name_len + 1 > re->name_cap) {
        arr = (re_named_group *)re_grow_array(re->names, sizeof(re_named_group),
                                              &re->name_cap, re->name_len + 1);
        if (arr == NULL) {
            return DG_PCRE2_ERROR_HEAP_FAILED;
        }
        re->names = arr;
    }

    h = re_fnv1a(name, name_len);
    new_idx = (int)re->name_len++;
    memcpy(re->names[new_idx].name, name, name_len);
    re->names[new_idx].name[name_len] = '\0';
    re->names[new_idx].name_len = name_len;
    re->names[new_idx].hash = h;
    re->names[new_idx].group_idx = group_idx;
    re->names[new_idx].next_same = -1;

    if (existing >= 0) {
        int tail = existing;
        while (re->names[tail].next_same >= 0) {
            tail = re->names[tail].next_same;
        }
        re->names[tail].next_same = new_idx;
        return 0;
    }

    if (re->name_ht_cap == 0 || (re->name_len * 2) > re->name_ht_cap) {
        size_t next_cap = (re->name_ht_cap == 0) ? 16 : (re->name_ht_cap * 2);
        if (re_name_ht_rehash(re, next_cap) != 0) {
            return DG_PCRE2_ERROR_HEAP_FAILED;
        }
    } else {
        size_t mask = re->name_ht_cap - 1;
        size_t slot = (size_t)h & mask;
        while (re->name_ht[slot] >= 0) {
            slot = (slot + 1) & mask;
        }
        re->name_ht[slot] = new_idx;
    }

    return 0;
}

static int re_build_pcre2_nametable(dg_pcre2_code *re)
{
    size_t max_len = 0;
    size_t entry_sz;
    size_t i;
    size_t j;
    size_t *order;

    if (re->name_len == 0) {
        re->name_table = NULL;
        re->name_entry_size = 0;
        return 0;
    }

    for (i = 0; i < re->name_len; i++) {
        if (re->names[i].name_len > max_len) {
            max_len = re->names[i].name_len;
        }
    }
    entry_sz = 2 + max_len + 1; /* 2-byte big-endian group number + name + NUL */

    order = (size_t *)g_dg_alloc.malloc_fn(re->name_len * sizeof(size_t));
    if (order == NULL) {
        return -1;
    }
    for (i = 0; i < re->name_len; i++) {
        order[i] = i;
    }
    /* Insertion sort indices alphabetically by name (then by group_idx) */
    for (i = 1; i < re->name_len; i++) {
        size_t key = order[i];
        j = i;
        while (j > 0) {
            const re_named_group *a = &re->names[order[j - 1]];
            const re_named_group *b = &re->names[key];
            int cmp = strcmp(a->name, b->name);
            if (cmp < 0 || (cmp == 0 && a->group_idx <= b->group_idx)) {
                break;
            }
            order[j] = order[j - 1];
            j--;
        }
        order[j] = key;
    }

    re->name_table = (unsigned char *)g_dg_alloc.calloc_fn(re->name_len, entry_sz);
    if (re->name_table == NULL) {
        g_dg_alloc.free_fn(order);
        return -1;
    }
    for (i = 0; i < re->name_len; i++) {
        const re_named_group *g = &re->names[order[i]];
        unsigned char *dst = re->name_table + (i * entry_sz);
        dst[0] = (unsigned char)((g->group_idx >> 8) & 0xFF);
        dst[1] = (unsigned char)(g->group_idx & 0xFF);
        memcpy(dst + 2, g->name, g->name_len + 1);
    }
    re->name_entry_size = (dg_pcre2_uint32)entry_sz;
    g_dg_alloc.free_fn(order);
    return 0;
}

/****************************************************************************
 * AST representation & compiler state (O(1) child append + class dedup HT)
 ****************************************************************************/
typedef enum ast_kind {
    AST_EMPTY = 0,
    AST_LITERAL,
    AST_ANY,
    AST_CLASS,
    AST_GENERIC_NL,
    AST_ANCHOR,
    AST_RESET_START,
    AST_BACKREF,
    AST_CONCAT,
    AST_ALT,
    AST_QUANT,
    AST_GROUP
} ast_kind;

typedef enum grp_kind {
    GRP_CAPTURE = 0,
    GRP_NONCAP,
    GRP_ATOMIC,
    GRP_POS_LA,
    GRP_NEG_LA,
    GRP_POS_LB,
    GRP_NEG_LB
} grp_kind;

typedef struct ast_node {
    ast_kind kind;
    dg_pcre2_uint32 flags;
    long val;
    int min_rep;
    int max_rep;
    int quant_mode;
    int loop_slot;
    int first_child;
    int last_child;     /* O(1) tail pointer for child append */
    int next_sibling;
    size_t pat_offset;  /* pattern offset for accurate compile diagnostics */
} ast_node;

typedef struct re_compiler {
    const unsigned char *pat;
    size_t len;
    size_t pos;
    dg_pcre2_uint32 flags;
    dg_pcre2_uint32 nest_limit;
    dg_pcre2_uint32 nest_depth;
    int num_captures;
    int num_loops;
    dg_pcre2_code *re;

    int err_code;
    size_t err_offset;

    ast_node *nodes;
    int node_len;
    int node_cap;

    /* Compile-time class deduplication hash table */
    int *class_ht;
    size_t class_ht_cap;
} re_compiler;

static void comp_set_error(re_compiler *c, int code, size_t offset)
{
    if (c->err_code == DG_PCRE2_ERROR_NONE) {
        c->err_code = code;
        c->err_offset = offset;
    }
}

static int re_emit(dg_pcre2_code *re, int op, long a1, int a2, int a3, int a4, int a5, int a6)
{
    re_inst *arr;
    int idx;

    if (re->code_len >= REGEXP_MAX_CODE_LEN) {
        return -1;
    }
    if (re->code_len + 1 > re->code_cap) {
        arr = (re_inst *)re_grow_array(re->code, sizeof(re_inst),
                                       &re->code_cap, re->code_len + 1);
        if (arr == NULL) {
            return -1;
        }
        re->code = arr;
    }

    idx = (int)re->code_len++;
    re->code[idx].op = op;
    re->code[idx].a1 = a1;
    re->code[idx].a2 = a2;
    re->code[idx].a3 = a3;
    re->code[idx].a4 = a4;
    re->code[idx].a5 = a5;
    re->code[idx].a6 = a6;
    return idx;
}

static int re_append_literal(dg_pcre2_code *re, const unsigned char *bytes, size_t n, size_t *out_off)
{
    if (re->lit_len + n > re->lit_cap) {
        unsigned char *arr = (unsigned char *)re_grow_array(re->literals, 1,
                                                            &re->lit_cap,
                                                            re->lit_len + n);
        if (arr == NULL) {
            return -1;
        }
        re->literals = arr;
    }
    *out_off = re->lit_len;
    if (n > 0) {
        memcpy(re->literals + re->lit_len, bytes, n);
        re->lit_len += n;
    }
    return 0;
}

static unsigned long re_hash_cclass(const re_cclass *cls)
{
    unsigned long h = re_fnv1a(cls->bits, 32);
    if (cls->range_len > 0 && cls->ranges != NULL) {
        unsigned long hr = re_fnv1a(cls->ranges, cls->range_len * sizeof(re_cp_range));
        h ^= hr + 0x9E3779B9UL + (h << 6) + (h >> 2);
    }
    return h;
}

static int re_cclass_eq(const re_cclass *a, const re_cclass *b)
{
    if (a->range_len != b->range_len) return 0;
    if (memcmp(a->bits, b->bits, 32) != 0) return 0;
    if (a->range_len > 0 &&
        memcmp(a->ranges, b->ranges, a->range_len * sizeof(re_cp_range)) != 0) {
        return 0;
    }
    return 1;
}

static int re_class_ht_rehash(re_compiler *c, size_t new_cap)
{
    int *ht;
    size_t i;
    size_t mask;

    ht = (int *)g_dg_alloc.malloc_fn(new_cap * sizeof(int));
    if (ht == NULL) {
        return -1;
    }
    for (i = 0; i < new_cap; i++) {
        ht[i] = -1;
    }
    mask = new_cap - 1;
    for (i = 0; i < c->re->class_len; i++) {
        unsigned long h = re_hash_cclass(&c->re->classes[i]);
        size_t slot = (size_t)h & mask;
        while (ht[slot] >= 0) {
            slot = (slot + 1) & mask;
        }
        ht[slot] = (int)i;
    }
    g_dg_alloc.free_fn(c->class_ht);
    c->class_ht = ht;
    c->class_ht_cap = new_cap;
    return 0;
}

/* Deduplicated O(1) character class registration; takes ownership of cls->ranges */
static int re_add_class(re_compiler *c, re_cclass *cls)
{
    dg_pcre2_code *re = c->re;
    unsigned long h;
    re_cclass *arr;
    int idx;

    h = re_hash_cclass(cls);

    if (c->class_ht != NULL && c->class_ht_cap > 0) {
        size_t mask = c->class_ht_cap - 1;
        size_t slot = (size_t)h & mask;
        while (c->class_ht[slot] >= 0) {
            int existing = c->class_ht[slot];
            if (re_cclass_eq(&re->classes[existing], cls)) {
                cls_free(cls);
                return existing;
            }
            slot = (slot + 1) & mask;
        }
    }

    if (re->class_len + 1 > re->class_cap) {
        arr = (re_cclass *)re_grow_array(re->classes, sizeof(re_cclass),
                                         &re->class_cap, re->class_len + 1);
        if (arr == NULL) {
            cls_free(cls);
            return -1;
        }
        re->classes = arr;
    }

    idx = (int)re->class_len++;
    re->classes[idx] = *cls;
    cls->ranges = NULL;
    cls->range_len = 0;
    cls->range_cap = 0;

    if (c->class_ht_cap == 0 || (re->class_len * 2) > c->class_ht_cap) {
        size_t next_cap = (c->class_ht_cap == 0) ? 16 : (c->class_ht_cap * 2);
        if (re_class_ht_rehash(c, next_cap) != 0) {
            return -1;
        }
    } else {
        size_t mask = c->class_ht_cap - 1;
        size_t slot = (size_t)h & mask;
        while (c->class_ht[slot] >= 0) {
            slot = (slot + 1) & mask;
        }
        c->class_ht[slot] = idx;
    }

    return idx;
}

static int re_new_ast(re_compiler *c, ast_kind kind)
{
    size_t cap_sz;
    ast_node *arr;
    int idx;

    if (c->node_len >= REGEXP_MAX_NODES) {
        comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
        return -1;
    }
    if (c->node_len + 1 > c->node_cap) {
        cap_sz = (size_t)c->node_cap;
        arr = (ast_node *)re_grow_array(c->nodes, sizeof(ast_node),
                                        &cap_sz, (size_t)(c->node_len + 1));
        if (arr == NULL) {
            comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos);
            return -1;
        }
        c->nodes = arr;
        c->node_cap = (int)cap_sz;
    }

    idx = c->node_len++;
    memset(&c->nodes[idx], 0, sizeof(ast_node));
    c->nodes[idx].kind = kind;
    c->nodes[idx].flags = c->flags;
    c->nodes[idx].first_child = -1;
    c->nodes[idx].last_child = -1;
    c->nodes[idx].next_sibling = -1;
    c->nodes[idx].pat_offset = c->pos;
    return idx;
}

/* O(1) AST child append */
static void re_ast_append_child(re_compiler *c, int parent, int child)
{
    if (parent < 0 || child < 0) {
        return;
    }
    c->nodes[child].next_sibling = -1;
    if (c->nodes[parent].first_child < 0) {
        c->nodes[parent].first_child = child;
        c->nodes[parent].last_child = child;
    } else {
        c->nodes[c->nodes[parent].last_child].next_sibling = child;
        c->nodes[parent].last_child = child;
    }
}

/****************************************************************************
 * Escape & pattern parser (recursive descent with nesting guard -> AST)
 ****************************************************************************/
static long re_parse_char_escape(re_compiler *c, int in_class)
{
    unsigned char ch;
    dg_pcre2_uint32 val;
    dg_pcre2_uint32 max_hex;
    int utf_mode = (c->flags & DG_PCRE2_UTF) ? 1 : 0;
    int h;
    int digits;

    if (c->pos >= c->len) {
        comp_set_error(c, DG_PCRE2_ERROR_END_BACKSLASH, c->pos);
        return -1;
    }

    ch = c->pat[c->pos++];
    switch (ch) {
        case 'a': return 0x07L;
        case 'b':
            if (in_class) {
                return 0x08L; /* backspace inside [...] per Perl/PCRE2 */
            }
            comp_set_error(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos - 1);
            return -1;
        case 'e': return 0x1BL;
        case 'f': return (long)'\f';
        case 'n': return (long)'\n';
        case 'r': return (long)'\r';
        case 't': return (long)'\t';
        case 'v': return (long)'\v';

        case 'c':
            if (c->pos >= c->len) {
                comp_set_error(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos);
                return -1;
            }
            ch = c->pat[c->pos++];
            return (long)(re_upper_tbl[ch] ^ 0x40);

        case 'x':
            max_hex = utf_mode ? 0x10FFFFUL : 0xFFUL;
            if (c->pos < c->len && c->pat[c->pos] == '{') {
                size_t hex_start = c->pos;
                c->pos++;
                val = 0;
                digits = 0;
                while (c->pos < c->len && c->pat[c->pos] != '}') {
                    h = re_hex_tbl[c->pat[c->pos++]];
                    if (h < 0) {
                        comp_set_error(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos - 1);
                        return -1;
                    }
                    if (val > max_hex) {
                        comp_set_error(c, DG_PCRE2_ERROR_HEX_CODE_TOO_BIG, c->pos - 1);
                        return -1;
                    }
                    val = (val << 4) | (dg_pcre2_uint32)h;
                    digits++;
                }
                if (c->pos >= c->len || c->pat[c->pos] != '}') {
                    comp_set_error(c, DG_PCRE2_ERROR_MISSING_HEX_BRACE, hex_start);
                    return -1;
                }
                if (digits == 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_INVALID_ESCAPE, hex_start);
                    return -1;
                }
                if (val > max_hex || (utf_mode && val >= 0xD800UL && val <= 0xDFFFUL)) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEX_CODE_TOO_BIG, hex_start);
                    return -1;
                }
                c->pos++;
                return (long)val;
            }
            val = 0;
            digits = 0;
            while (digits < 2 && c->pos < c->len) {
                h = re_hex_tbl[c->pat[c->pos]];
                if (h < 0) {
                    break;
                }
                val = (val << 4) | (dg_pcre2_uint32)h;
                c->pos++;
                digits++;
            }
            if (digits == 0) {
                return 0L; /* PCRE2 treats bare \x as \x00 */
            }
            return (long)(val & 0xFFUL);

        case '0':
        case '1':
        case '2':
        case '3':
        case '4':
        case '5':
        case '6':
        case '7':
            if (ch == '0' || in_class) {
                val = (dg_pcre2_uint32)(ch - '0');
                digits = (ch == '0') ? 0 : 1;
                while (digits < 3 && c->pos < c->len &&
                       c->pat[c->pos] >= '0' && c->pat[c->pos] <= '7') {
                    val = (val << 3) | (dg_pcre2_uint32)(c->pat[c->pos] - '0');
                    c->pos++;
                    digits++;
                }
                return (long)(val & 0xFFUL);
            }
            comp_set_error(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos - 1);
            return -1;

        default:
            if (!RE_IS_WORD(ch)) {
                return (long)ch;
            }
            comp_set_error(c, DG_PCRE2_ERROR_INVALID_ESCAPE, c->pos - 1);
            return -1;
    }
}

/* Skips (?x) whitespace/# comments AND inline (?#...) comments everywhere */
static int re_skip_ws_and_comments(re_compiler *c)
{
    for (;;) {
        if ((c->flags & DG_PCRE2_EXTENDED) && c->pos < c->len) {
            unsigned char ch = c->pat[c->pos];
            if (ch == ' ' || ch == '\t' || ch == '\n' ||
                ch == '\r' || ch == '\f' || ch == '\v') {
                c->pos++;
                continue;
            }
            if (ch == '#') {
                while (c->pos < c->len && c->pat[c->pos] != '\n') {
                    c->pos++;
                }
                continue;
            }
        }
        /* Transparent (?#...) comment */
        if (c->pos + 2 < c->len &&
            c->pat[c->pos] == '(' &&
            c->pat[c->pos + 1] == '?' &&
            c->pat[c->pos + 2] == '#') {
            size_t start_pos = c->pos;
            c->pos += 3;
            while (c->pos < c->len && c->pat[c->pos] != ')') {
                if (c->pat[c->pos] == '\\' && c->pos + 1 < c->len) {
                    c->pos += 2;
                } else {
                    c->pos++;
                }
            }
            if (c->pos >= c->len) {
                comp_set_error(c, DG_PCRE2_ERROR_MISSING_COMMENT_CLOSING, start_pos);
                return -1;
            }
            c->pos++;
            continue;
        }
        break;
    }
    return 0;
}

static int re_parse_alternation(re_compiler *c, int stop_paren);

static int re_parse_bracket_class(re_compiler *c)
{
    re_cclass cls;
    int negated;
    int first;
    int have_prev;
    dg_pcre2_uint32 prev_cp;
    int in_quote;
    int caseless;
    int utf_mode;
    int class_idx;
    int node;
    size_t start_pos = c->pos - 1;

    memset(&cls, 0, sizeof(cls));
    caseless = (c->flags & DG_PCRE2_CASELESS) ? 1 : 0;
    utf_mode = (c->flags & DG_PCRE2_UTF) ? 1 : 0;
    negated = 0;

    if (c->pos < c->len && c->pat[c->pos] == '^') {
        negated = 1;
        c->pos++;
    }

    first = (c->flags & DG_PCRE2_ALLOW_EMPTY_CLASS) ? 0 : 1;
    have_prev = 0;
    prev_cp = 0;
    in_quote = 0;

    while (c->pos < c->len) {
        unsigned char ch = c->pat[c->pos];

        if (in_quote) {
            dg_pcre2_uint32 cp = ch;
            if (ch == '\\' && c->pos + 1 < c->len && c->pat[c->pos + 1] == 'E') {
                in_quote = 0;
                c->pos += 2;
                continue;
            }
            if (utf_mode && ch >= 0x80) {
                int nb = dg_utf8_decode_one(c->pat + c->pos, c->len - c->pos, &cp);
                if (nb < 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_UTF8_ERR, c->pos);
                    return -1;
                }
                c->pos += (size_t)nb;
            } else {
                c->pos++;
            }
            if (cls_set_cp_caseless(&cls, cp, caseless, utf_mode) != 0) {
                cls_free(&cls);
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, start_pos);
                return -1;
            }
            prev_cp = cp;
            have_prev = 1;
            first = 0;
            continue;
        }

        if (ch == ']' && !first) {
            c->pos++;
            if (negated) {
                if (cls_invert_utf(&cls, utf_mode) != 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, start_pos);
                    return -1;
                }
            }
            class_idx = re_add_class(c, &cls);
            if (class_idx < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, start_pos);
                return -1;
            }
            node = re_new_ast(c, AST_CLASS);
            if (node < 0) {
                return -1;
            }
            c->nodes[node].val = (long)class_idx;
            return node;
        }

        /* POSIX bracket class [:alpha:] or [:^alpha:] */
        if (ch == '[' && c->pos + 1 < c->len && c->pat[c->pos + 1] == ':') {
            size_t p_start = c->pos + 2;
            size_t p_end = p_start;
            int p_neg = 0;

            if (p_end < c->len && c->pat[p_end] == '^') {
                p_neg = 1;
                p_end++;
                p_start = p_end;
            }
            while (p_end + 1 < c->len &&
                   !(c->pat[p_end] == ':' && c->pat[p_end + 1] == ']')) {
                p_end++;
            }
            if (p_end + 1 < c->len &&
                c->pat[p_end] == ':' && c->pat[p_end + 1] == ']') {
                if (cls_add_posix(&cls, (const char *)(c->pat + p_start),
                                  p_end - p_start, p_neg, caseless, utf_mode) != 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS, c->pos);
                    return -1;
                }
                c->pos = p_end + 2;
                first = 0;
                have_prev = 0;
                continue;
            }
        }

        /* Range operator a-z or Unicode range */
        if (ch == '-' && have_prev && c->pos + 1 < c->len && c->pat[c->pos + 1] != ']') {
            dg_pcre2_uint32 end_cp;
            size_t dash_pos = c->pos;
            c->pos++;
            if (c->pat[c->pos] == '\\') {
                unsigned char nx;
                if (c->pos + 1 >= c->len) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET, start_pos);
                    return -1;
                }
                nx = c->pat[c->pos + 1];
                if (nx == 'd' || nx == 'D' || nx == 'w' || nx == 'W' ||
                    nx == 's' || nx == 'S' || nx == 'h' || nx == 'H' ||
                    nx == 'v' || nx == 'V') {
                    cls_set(&cls, '-');
                    have_prev = 0;
                    first = 0;
                    continue;
                }
                c->pos++;
                {
                    long esc = re_parse_char_escape(c, 1);
                    if (esc < 0) {
                        cls_free(&cls);
                        return -1;
                    }
                    end_cp = (dg_pcre2_uint32)esc;
                }
            } else if (utf_mode && c->pat[c->pos] >= 0x80) {
                int nb = dg_utf8_decode_one(c->pat + c->pos, c->len - c->pos, &end_cp);
                if (nb < 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_UTF8_ERR, c->pos);
                    return -1;
                }
                c->pos += (size_t)nb;
            } else {
                end_cp = (dg_pcre2_uint32)c->pat[c->pos++];
            }
            if (prev_cp > end_cp) {
                cls_free(&cls);
                comp_set_error(c, DG_PCRE2_ERROR_CLASS_RANGE_ORDER, dash_pos);
                return -1;
            }
            if (cls_add_cp_range(&cls, prev_cp, end_cp, caseless, utf_mode) != 0) {
                cls_free(&cls);
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, dash_pos);
                return -1;
            }
            have_prev = 0;
            first = 0;
            continue;
        }

        if (ch == '\\') {
            unsigned char next_c;
            c->pos++;
            if (c->pos >= c->len) {
                cls_free(&cls);
                comp_set_error(c, DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET, start_pos);
                return -1;
            }
            next_c = c->pat[c->pos];
            if (next_c == 'Q') {
                in_quote = 1;
                c->pos++;
                continue;
            }
            if (next_c == 'E') {
                c->pos++;
                continue;
            }
            if (next_c == 'd' || next_c == 'D' ||
                next_c == 'w' || next_c == 'W' ||
                next_c == 's' || next_c == 'S' ||
                next_c == 'h' || next_c == 'H' ||
                next_c == 'v' || next_c == 'V') {
                if (cls_add_shorthand(&cls, (char)next_c, utf_mode) != 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, start_pos);
                    return -1;
                }
                c->pos++;
                have_prev = 0;
                first = 0;
                continue;
            }
            {
                long esc = re_parse_char_escape(c, 1);
                if (esc < 0) {
                    cls_free(&cls);
                    return -1;
                }
                if (cls_set_cp_caseless(&cls, (dg_pcre2_uint32)esc, caseless, utf_mode) != 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, start_pos);
                    return -1;
                }
                prev_cp = (dg_pcre2_uint32)esc;
                have_prev = 1;
                first = 0;
            }
            continue;
        }

        {
            dg_pcre2_uint32 cp = ch;
            if (utf_mode && ch >= 0x80) {
                int nb = dg_utf8_decode_one(c->pat + c->pos, c->len - c->pos, &cp);
                if (nb < 0) {
                    cls_free(&cls);
                    comp_set_error(c, DG_PCRE2_ERROR_UTF8_ERR, c->pos);
                    return -1;
                }
                c->pos += (size_t)nb;
            } else {
                c->pos++;
            }
            if (cls_set_cp_caseless(&cls, cp, caseless, utf_mode) != 0) {
                cls_free(&cls);
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, start_pos);
                return -1;
            }
            prev_cp = cp;
            have_prev = 1;
            first = 0;
        }
    }

    cls_free(&cls);
    comp_set_error(c, DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET, start_pos);
    return -1;
}

static int re_parse_flag_letters(re_compiler *c, dg_pcre2_uint32 *io_flags)
{
    int clearing = 0;
    int seen_any = 0;

    while (c->pos < c->len) {
        unsigned char ch = c->pat[c->pos];
        dg_pcre2_uint32 bit = 0;

        if (ch == ')' || ch == ':') {
            if (!seen_any && !clearing) {
                comp_set_error(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
                return -1;
            }
            return 0;
        }
        if (ch == '-') {
            if (clearing) {
                comp_set_error(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
                return -1;
            }
            clearing = 1;
            c->pos++;
            continue;
        }

        switch (ch) {
            case 'i': bit = DG_PCRE2_CASELESS; break;
            case 'm': bit = DG_PCRE2_MULTILINE; break;
            case 's': bit = DG_PCRE2_DOTALL; break;
            case 'x': bit = DG_PCRE2_EXTENDED; break;
            case 'U': bit = DG_PCRE2_UNGREEDY; break;
            case 'n': bit = DG_PCRE2_NO_AUTO_CAPTURE; break;
            case 'J': bit = DG_PCRE2_DUPNAMES; break;
            default:
                comp_set_error(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
                return -1;
        }

        seen_any = 1;
        if (clearing) {
            *io_flags &= ~bit;
        } else {
            *io_flags |= bit;
        }
        c->pos++;
    }

    comp_set_error(c, DG_PCRE2_ERROR_MISSING_CLOSING_PAREN, c->pos);
    return -1;
}

static int re_parse_group_name(re_compiler *c, unsigned char delim,
                               size_t *out_start, size_t *out_len)
{
    size_t n_start = c->pos;

    if (c->pos >= c->len || (!RE_IS_ALPHA(c->pat[c->pos]) && c->pat[c->pos] != '_')) {
        comp_set_error(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, n_start);
        return -1;
    }
    while (c->pos < c->len && RE_IS_WORD(c->pat[c->pos])) {
        c->pos++;
    }
    if (c->pos >= c->len || c->pat[c->pos] != delim) {
        comp_set_error(c, DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED, c->pos);
        return -1;
    }
    *out_start = n_start;
    *out_len = c->pos - n_start;
    c->pos++; /* consume delimiter */
    return 0;
}

static int re_parse_group(re_compiler *c)
{
    size_t start_pos;
    dg_pcre2_uint32 saved_flags;
    int group_idx;
    int sub;
    int grp;
    grp_kind kind;

    if (c->nest_depth >= c->nest_limit) {
        comp_set_error(c, DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP, c->pos - 1);
        return -1;
    }

    start_pos = c->pos - 1;
    saved_flags = c->flags;
    kind = GRP_CAPTURE;
    group_idx = 0;

    if (c->pos < c->len && c->pat[c->pos] == '?') {
        c->pos++;
        if (c->pos >= c->len) {
            comp_set_error(c, DG_PCRE2_ERROR_MISSING_CLOSING_PAREN, start_pos);
            return -1;
        }

        if (c->pat[c->pos] == ':') {
            c->pos++;
            kind = GRP_NONCAP;
        } else if (c->pat[c->pos] == '>') {
            c->pos++;
            kind = GRP_ATOMIC;
        } else if (c->pat[c->pos] == '=') {
            c->pos++;
            kind = GRP_POS_LA;
        } else if (c->pat[c->pos] == '!') {
            c->pos++;
            kind = GRP_NEG_LA;
        } else if (c->pat[c->pos] == '<') {
            c->pos++;
            if (c->pos < c->len && c->pat[c->pos] == '=') {
                c->pos++;
                kind = GRP_POS_LB;
            } else if (c->pos < c->len && c->pat[c->pos] == '!') {
                c->pos++;
                kind = GRP_NEG_LB;
            } else {
                size_t n_start = 0;
                size_t n_len = 0;
                int reg_rc;
                if (re_parse_group_name(c, '>', &n_start, &n_len) != 0) {
                    return -1;
                }
                if (c->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                    comp_set_error(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, start_pos);
                    return -1;
                }
                kind = GRP_CAPTURE;
                group_idx = c->num_captures++;
                reg_rc = re_register_name(c->re, (const char *)(c->pat + n_start), n_len,
                                          group_idx, (c->flags & DG_PCRE2_DUPNAMES) ? 1 : 0);
                if (reg_rc != 0) {
                    comp_set_error(c, reg_rc, n_start);
                    return -1;
                }
            }
        } else if (c->pat[c->pos] == '\'') {
            size_t n_start = 0;
            size_t n_len = 0;
            int reg_rc;
            c->pos++;
            if (re_parse_group_name(c, '\'', &n_start, &n_len) != 0) {
                return -1;
            }
            if (c->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                comp_set_error(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, start_pos);
                return -1;
            }
            kind = GRP_CAPTURE;
            group_idx = c->num_captures++;
            reg_rc = re_register_name(c->re, (const char *)(c->pat + n_start), n_len,
                                      group_idx, (c->flags & DG_PCRE2_DUPNAMES) ? 1 : 0);
            if (reg_rc != 0) {
                comp_set_error(c, reg_rc, n_start);
                return -1;
            }
        } else if (c->pat[c->pos] == 'P' && c->pos + 1 < c->len && c->pat[c->pos + 1] == '<') {
            size_t n_start = 0;
            size_t n_len = 0;
            int reg_rc;
            c->pos += 2;
            if (re_parse_group_name(c, '>', &n_start, &n_len) != 0) {
                return -1;
            }
            if (c->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                comp_set_error(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, start_pos);
                return -1;
            }
            kind = GRP_CAPTURE;
            group_idx = c->num_captures++;
            reg_rc = re_register_name(c->re, (const char *)(c->pat + n_start), n_len,
                                      group_idx, (c->flags & DG_PCRE2_DUPNAMES) ? 1 : 0);
            if (reg_rc != 0) {
                comp_set_error(c, reg_rc, n_start);
                return -1;
            }
        } else if (c->pat[c->pos] == 'P' && c->pos + 1 < c->len && c->pat[c->pos + 1] == '=') {
            /* (?P=name) Python/PCRE named backreference */
            size_t n_start = 0;
            size_t n_len = 0;
            int head;
            int bnode;
            c->pos += 2;
            if (re_parse_group_name(c, ')', &n_start, &n_len) != 0) {
                return -1;
            }
            head = re_find_name_head(c->re, (const char *)(c->pat + n_start), n_len);
            if (head < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, n_start);
                return -1;
            }
            bnode = re_new_ast(c, AST_BACKREF);
            if (bnode < 0) {
                return -1;
            }
            c->nodes[bnode].val = c->re->names[head].group_idx;
            return bnode;
        } else {
            dg_pcre2_uint32 new_flags = c->flags;
            if (re_parse_flag_letters(c, &new_flags) != 0) {
                return -1;
            }
            if (c->pos < c->len && c->pat[c->pos] == ')') {
                c->pos++;
                c->flags = new_flags;
                return re_new_ast(c, AST_EMPTY);
            }
            if (c->pos < c->len && c->pat[c->pos] == ':') {
                c->pos++;
                c->flags = new_flags;
                kind = GRP_NONCAP;
            } else {
                comp_set_error(c, DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q, c->pos);
                return -1;
            }
        }
    } else {
        if (c->flags & DG_PCRE2_NO_AUTO_CAPTURE) {
            kind = GRP_NONCAP;
        } else {
            if (c->num_captures >= DG_REGEXP_MAX_CAPTURES) {
                comp_set_error(c, DG_PCRE2_ERROR_TOO_MANY_CAPTURES, start_pos);
                return -1;
            }
            kind = GRP_CAPTURE;
            group_idx = c->num_captures++;
        }
    }

    c->nest_depth++;
    sub = re_parse_alternation(c, 1);
    c->nest_depth--;
    c->flags = saved_flags;
    if (sub < 0) {
        return -1;
    }

    grp = re_new_ast(c, AST_GROUP);
    if (grp < 0) {
        return -1;
    }
    c->nodes[grp].val = (int)kind;
    c->nodes[grp].min_rep = group_idx;
    re_ast_append_child(c, grp, sub);
    return grp;
}

static int re_parse_atom(re_compiler *c)
{
    unsigned char ch;
    int node;

    ch = c->pat[c->pos++];

    if (ch == '(') {
        return re_parse_group(c);
    }
    if (ch == '[') {
        return re_parse_bracket_class(c);
    }
    if (ch == '.') {
        return re_new_ast(c, AST_ANY);
    }
    if (ch == '^') {
        node = re_new_ast(c, AST_ANCHOR);
        if (node >= 0) c->nodes[node].val = ANC_CIRCUMFLEX;
        return node;
    }
    if (ch == '$') {
        node = re_new_ast(c, AST_ANCHOR);
        if (node >= 0) c->nodes[node].val = ANC_DOLLAR;
        return node;
    }
    if (ch == '*' || ch == '+' || ch == '?') {
        comp_set_error(c, DG_PCRE2_ERROR_QUANTIFIER_INVALID, c->pos - 1);
        return -1;
    }

    if (ch == '\\') {
        unsigned char next_c;
        if (c->pos >= c->len) {
            comp_set_error(c, DG_PCRE2_ERROR_END_BACKSLASH, c->pos - 1);
            return -1;
        }
        next_c = c->pat[c->pos];

        /* \Q...\E literal quoting block */
        if (next_c == 'Q') {
            int cat;
            int utf_mode = (c->flags & DG_PCRE2_UTF) ? 1 : 0;
            c->pos++;
            cat = re_new_ast(c, AST_CONCAT);
            if (cat < 0) {
                return -1;
            }
            while (c->pos < c->len) {
                dg_pcre2_uint32 cp;
                if (c->pat[c->pos] == '\\' && c->pos + 1 < c->len && c->pat[c->pos + 1] == 'E') {
                    c->pos += 2;
                    break;
                }
                if (utf_mode && c->pat[c->pos] >= 0x80) {
                    int nb = dg_utf8_decode_one(c->pat + c->pos, c->len - c->pos, &cp);
                    if (nb < 0) {
                        comp_set_error(c, DG_PCRE2_ERROR_UTF8_ERR, c->pos);
                        return -1;
                    }
                    c->pos += (size_t)nb;
                } else {
                    cp = (dg_pcre2_uint32)c->pat[c->pos++];
                }
                node = re_new_ast(c, AST_LITERAL);
                if (node < 0) {
                    return -1;
                }
                c->nodes[node].val = (long)cp;
                re_ast_append_child(c, cat, node);
            }
            if (c->nodes[cat].first_child < 0) {
                return re_new_ast(c, AST_EMPTY);
            }
            return cat;
        }
        if (next_c == 'E') {
            c->pos++;
            return re_new_ast(c, AST_EMPTY);
        }

        /* \K reset match start */
        if (next_c == 'K') {
            c->pos++;
            return re_new_ast(c, AST_RESET_START);
        }

        /* \R generic newline */
        if (next_c == 'R') {
            c->pos++;
            return re_new_ast(c, AST_GENERIC_NL);
        }

        /* Anchors \A, \Z, \z, \G, \b, \B */
        if (next_c == 'A' || next_c == 'Z' || next_c == 'z' ||
            next_c == 'G' || next_c == 'b' || next_c == 'B') {
            c->pos++;
            node = re_new_ast(c, AST_ANCHOR);
            if (node < 0) {
                return -1;
            }
            switch (next_c) {
                case 'A': c->nodes[node].val = ANC_STR_START; break;
                case 'Z': c->nodes[node].val = ANC_STR_END_NL; break;
                case 'z': c->nodes[node].val = ANC_STR_END; break;
                case 'G': c->nodes[node].val = ANC_FIRST_POS; break;
                case 'b': c->nodes[node].val = ANC_WORD_BOUND; break;
                case 'B': c->nodes[node].val = ANC_NON_WORD_BOUND; break;
                default: break;
            }
            return node;
        }

        /* Shorthand character classes */
        if (next_c == 'd' || next_c == 'D' ||
            next_c == 'w' || next_c == 'W' ||
            next_c == 's' || next_c == 'S' ||
            next_c == 'h' || next_c == 'H' ||
            next_c == 'v' || next_c == 'V' ||
            next_c == 'N') {
            re_cclass cls;
            int class_idx;
            int utf_mode = (c->flags & DG_PCRE2_UTF) ? 1 : 0;
            c->pos++;
            memset(&cls, 0, sizeof(cls));
            if (cls_add_shorthand(&cls, (char)next_c, utf_mode) != 0) {
                cls_free(&cls);
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos - 1);
                return -1;
            }
            class_idx = re_add_class(c, &cls);
            if (class_idx < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, c->pos - 1);
                return -1;
            }
            node = re_new_ast(c, AST_CLASS);
            if (node < 0) {
                return -1;
            }
            c->nodes[node].val = (long)class_idx;
            return node;
        }

        /* Numbered backreference \1 .. \9 (and multi-digit \10.. if within captures) */
        if (next_c >= '1' && next_c <= '9') {
            size_t ref_pos = c->pos - 1;
            int ref_num = (int)(next_c - '0');
            c->pos++;
            if (c->pos < c->len && RE_IS_DIGIT(c->pat[c->pos])) {
                int two_digit = ref_num * 10 + (int)(c->pat[c->pos] - '0');
                if (two_digit < c->num_captures) {
                    ref_num = two_digit;
                    c->pos++;
                }
            }
            node = re_new_ast(c, AST_BACKREF);
            if (node < 0) {
                return -1;
            }
            c->nodes[node].val = ref_num;
            c->nodes[node].pat_offset = ref_pos;
            return node;
        }

        /* Named or relative backreference \k<name>, \k'name', \k{name}, \g{...} */
        if ((next_c == 'k' || next_c == 'g') && c->pos + 1 < c->len &&
            (c->pat[c->pos + 1] == '<' || c->pat[c->pos + 1] == '\'' || c->pat[c->pos + 1] == '{')) {
            unsigned char open_ch = c->pat[c->pos + 1];
            unsigned char close_ch = (open_ch == '<') ? '>' : ((open_ch == '{') ? '}' : '\'');
            size_t n_start;
            size_t n_len;
            int g_idx;

            c->pos += 2;
            n_start = c->pos;
            while (c->pos < c->len && c->pat[c->pos] != close_ch) {
                c->pos++;
            }
            if (c->pos >= c->len || c->pat[c->pos] != close_ch || c->pos == n_start) {
                comp_set_error(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, n_start);
                return -1;
            }
            n_len = c->pos - n_start;
            c->pos++; /* consume close_ch */

            if (next_c == 'g' && (c->pat[n_start] == '-' || RE_IS_DIGIT(c->pat[n_start]))) {
                long rel = 0;
                int sign = 1;
                size_t k = n_start;
                if (c->pat[k] == '-') {
                    sign = -1;
                    k++;
                }
                if (k >= n_start + n_len) {
                    comp_set_error(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, n_start);
                    return -1;
                }
                while (k < n_start + n_len) {
                    if (!RE_IS_DIGIT(c->pat[k])) {
                        comp_set_error(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, k);
                        return -1;
                    }
                    if (rel <= DG_REGEXP_MAX_CAPTURES) {
                        rel = rel * 10 + (long)(c->pat[k] - '0');
                    }
                    k++;
                }
                g_idx = (sign < 0) ? (int)((long)c->num_captures - rel) : (int)rel;
                if (g_idx <= 0 || g_idx >= DG_REGEXP_MAX_CAPTURES ||
                    (sign < 0 && g_idx >= c->num_captures)) {
                    comp_set_error(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, n_start);
                    return -1;
                }
            } else {
                int head = re_find_name_head(c->re, (const char *)(c->pat + n_start), n_len);
                if (head < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN, n_start);
                    return -1;
                }
                g_idx = c->re->names[head].group_idx;
            }

            node = re_new_ast(c, AST_BACKREF);
            if (node < 0) {
                return -1;
            }
            c->nodes[node].val = g_idx;
            c->nodes[node].pat_offset = n_start;
            return node;
        }

        /* Single character escape */
        {
            long esc = re_parse_char_escape(c, 0);
            if (esc < 0) {
                return -1;
            }
            node = re_new_ast(c, AST_LITERAL);
            if (node < 0) {
                return -1;
            }
            c->nodes[node].val = esc;
            return node;
        }
    }

    if ((c->flags & DG_PCRE2_UTF) && ch >= 0x80) {
        dg_pcre2_uint32 cp = 0;
        int nb = dg_utf8_decode_one(c->pat + (c->pos - 1), c->len - (c->pos - 1), &cp);
        if (nb < 0) {
            comp_set_error(c, DG_PCRE2_ERROR_UTF8_ERR, c->pos - 1);
            return -1;
        }
        c->pos += (size_t)(nb - 1);
        node = re_new_ast(c, AST_LITERAL);
        if (node < 0) {
            return -1;
        }
        c->nodes[node].val = (long)cp;
        return node;
    }

    node = re_new_ast(c, AST_LITERAL);
    if (node < 0) {
        return -1;
    }
    c->nodes[node].val = (long)ch;
    return node;
}

static int re_maybe_parse_quantifier(re_compiler *c, int atom)
{
    size_t save_pos;
    int min_rep;
    int max_rep;
    int mode;
    int qnode;
    unsigned char ch;

    if (re_skip_ws_and_comments(c) != 0) {
        return -1;
    }
    if (c->pos >= c->len) {
        return atom;
    }

    save_pos = c->pos;
    ch = c->pat[c->pos];

    if (ch == '*') {
        min_rep = 0;
        max_rep = -1;
        c->pos++;
    } else if (ch == '+') {
        min_rep = 1;
        max_rep = -1;
        c->pos++;
    } else if (ch == '?') {
        min_rep = 0;
        max_rep = 1;
        c->pos++;
    } else if (ch == '{') {
        size_t p = c->pos + 1;
        unsigned long d1 = 0;
        unsigned long d2 = 0;
        int has_d1 = 0;
        int has_d2 = 0;

        while (p < c->len && RE_IS_DIGIT(c->pat[p])) {
            d1 = d1 * 10UL + (unsigned long)(c->pat[p] - '0');
            if (d1 > (unsigned long)REGEXP_MAX_QUANT) {
                comp_set_error(c, DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG, save_pos);
                return -1;
            }
            has_d1 = 1;
            p++;
        }
        if (!has_d1 || p >= c->len) {
            return atom; /* literal '{' per Perl/PCRE2 */
        }
        if (c->pat[p] == '}') {
            min_rep = (int)d1;
            max_rep = (int)d1;
            c->pos = p + 1;
        } else if (c->pat[p] == ',') {
            p++;
            while (p < c->len && RE_IS_DIGIT(c->pat[p])) {
                d2 = d2 * 10UL + (unsigned long)(c->pat[p] - '0');
                if (d2 > (unsigned long)REGEXP_MAX_QUANT) {
                    comp_set_error(c, DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG, save_pos);
                    return -1;
                }
                has_d2 = 1;
                p++;
            }
            if (p >= c->len || c->pat[p] != '}') {
                return atom;
            }
            min_rep = (int)d1;
            max_rep = has_d2 ? (int)d2 : -1;
            if (max_rep >= 0 && max_rep < min_rep) {
                comp_set_error(c, DG_PCRE2_ERROR_QUANTIFIER_OUT_OF_ORDER, save_pos);
                return -1;
            }
            c->pos = p + 1;
        } else {
            return atom;
        }
    } else {
        return atom;
    }

    if (c->nodes[atom].kind == AST_ANCHOR ||
        c->nodes[atom].kind == AST_EMPTY ||
        c->nodes[atom].kind == AST_RESET_START) {
        comp_set_error(c, DG_PCRE2_ERROR_QUANTIFIER_INVALID, save_pos);
        return -1;
    }

    mode = (c->flags & DG_PCRE2_UNGREEDY) ? QUANT_LAZY : QUANT_GREEDY;
    if (re_skip_ws_and_comments(c) != 0) {
        return -1;
    }
    if (c->pos < c->len) {
        if (c->pat[c->pos] == '?') {
            mode = (c->flags & DG_PCRE2_UNGREEDY) ? QUANT_GREEDY : QUANT_LAZY;
            c->pos++;
        } else if (c->pat[c->pos] == '+') {
            mode = QUANT_POSSESSIVE;
            c->pos++;
        }
    }

    qnode = re_new_ast(c, AST_QUANT);
    if (qnode < 0) {
        return -1;
    }
    c->nodes[qnode].min_rep = min_rep;
    c->nodes[qnode].max_rep = max_rep;
    c->nodes[qnode].quant_mode = mode;
    c->nodes[qnode].loop_slot = -1;
    re_ast_append_child(c, qnode, atom);
    return qnode;
}

static int re_parse_branch(re_compiler *c, int stop_paren)
{
    int cat;
    int count;
    int single;

    cat = re_new_ast(c, AST_CONCAT);
    if (cat < 0) {
        return -1;
    }

    count = 0;
    single = -1;

    for (;;) {
        if (re_skip_ws_and_comments(c) != 0) {
            return -1;
        }
        if (c->pos >= c->len) {
            break;
        }
        if (c->pat[c->pos] == '|') {
            break;
        }
        if (c->pat[c->pos] == ')') {
            if (!stop_paren) {
                comp_set_error(c, DG_PCRE2_ERROR_UNMATCHED_CLOSING_PAREN, c->pos);
                return -1;
            }
            break;
        }

        {
            int atom = re_parse_atom(c);
            if (atom < 0) {
                return -1;
            }
            atom = re_maybe_parse_quantifier(c, atom);
            if (atom < 0) {
                return -1;
            }
            if (c->nodes[atom].kind != AST_EMPTY) {
                re_ast_append_child(c, cat, atom);
                single = atom;
                count++;
            }
        }
    }

    if (count == 0) {
        return re_new_ast(c, AST_EMPTY);
    }
    if (count == 1) {
        return single;
    }
    return cat;
}

static int re_parse_alternation(re_compiler *c, int stop_paren)
{
    int first_branch;
    int alt;

    first_branch = re_parse_branch(c, stop_paren);
    if (first_branch < 0) {
        return -1;
    }

    if (c->pos < c->len && c->pat[c->pos] == '|') {
        alt = re_new_ast(c, AST_ALT);
        if (alt < 0) {
            return -1;
        }
        re_ast_append_child(c, alt, first_branch);

        while (c->pos < c->len && c->pat[c->pos] == '|') {
            int next_b;
            c->pos++; /* consume '|' */
            next_b = re_parse_branch(c, stop_paren);
            if (next_b < 0) {
                return -1;
            }
            re_ast_append_child(c, alt, next_b);
        }

        if (stop_paren) {
            if (c->pos >= c->len || c->pat[c->pos] != ')') {
                comp_set_error(c, DG_PCRE2_ERROR_MISSING_CLOSING_PAREN, c->pos);
                return -1;
            }
            c->pos++;
        }
        return alt;
    }

    if (stop_paren) {
        if (c->pos >= c->len || c->pat[c->pos] != ')') {
            comp_set_error(c, DG_PCRE2_ERROR_MISSING_CLOSING_PAREN, c->pos);
            return -1;
        }
        c->pos++;
    }

    return first_branch;
}

/****************************************************************************
 * AST analysis: span calculation, start-set / literal prefix / anchor analysis
 ****************************************************************************/
static int re_calc_span(const re_compiler *c, int idx, int *out_min, int *out_max, int depth)
{
    const ast_node *n;
    int child;
    int cmin;
    int cmax;

    if (depth > 512) {
        return -1;
    }
    if (idx < 0) {
        *out_min = 0;
        *out_max = 0;
        return 0;
    }

    n = &c->nodes[idx];
    switch (n->kind) {
        case AST_EMPTY:
        case AST_ANCHOR:
        case AST_RESET_START:
            *out_min = 0;
            *out_max = 0;
            return 0;

        case AST_LITERAL:
            if (n->flags & DG_PCRE2_UTF) {
                int clen = re_utf8_cp_len((dg_pcre2_uint32)n->val);
                if (n->flags & DG_PCRE2_CASELESS) {
                    dg_pcre2_uint32 alt = re_case_partner_cp((dg_pcre2_uint32)n->val);
                    int alen = re_utf8_cp_len(alt);
                    *out_min = (clen < alen) ? clen : alen;
                    *out_max = (clen > alen) ? clen : alen;
                } else {
                    *out_min = clen;
                    *out_max = clen;
                }
            } else {
                *out_min = 1;
                *out_max = 1;
            }
            return 0;

        case AST_ANY:
            *out_min = 1;
            *out_max = (n->flags & DG_PCRE2_UTF) ? 4 : 1;
            return 0;

        case AST_CLASS:
            *out_min = 1;
            if (n->flags & DG_PCRE2_UTF) {
                const re_cclass *cls = &c->re->classes[(size_t)n->val];
                int has_hi = (cls->range_len > 0) ? 1 : 0;
                int b;
                if (!has_hi) {
                    for (b = 16; b < 32; b++) {
                        if (cls->bits[b] != 0) { has_hi = 1; break; }
                    }
                }
                *out_max = has_hi ? 4 : 1;
            } else {
                *out_max = 1;
            }
            return 0;

        case AST_GENERIC_NL:
            *out_min = 1;
            *out_max = 2;
            return 0;

        case AST_BACKREF:
            return -1;

        case AST_CONCAT:
            *out_min = 0;
            *out_max = 0;
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (re_calc_span(c, child, &cmin, &cmax, depth + 1) != 0) {
                    return -1;
                }
                if (*out_min > REGEXP_MAX_LOOKBEHIND - cmin) {
                    return -1;
                }
                *out_min += cmin;
                if (*out_max < 0 || cmax < 0) {
                    *out_max = -1;
                } else {
                    if (*out_max > REGEXP_MAX_LOOKBEHIND - cmax) {
                        return -1;
                    }
                    *out_max += cmax;
                }
            }
            return 0;

        case AST_ALT:
            *out_min = -1;
            *out_max = 0;
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (re_calc_span(c, child, &cmin, &cmax, depth + 1) != 0) {
                    return -1;
                }
                if (*out_min < 0 || cmin < *out_min) {
                    *out_min = cmin;
                }
                if (*out_max < 0 || cmax < 0) {
                    *out_max = -1;
                } else if (cmax > *out_max) {
                    *out_max = cmax;
                }
            }
            if (*out_min < 0) {
                *out_min = 0;
            }
            return 0;

        case AST_QUANT:
            if (re_calc_span(c, n->first_child, &cmin, &cmax, depth + 1) != 0) {
                return -1;
            }
            if (n->min_rep > 0 && cmin > REGEXP_MAX_LOOKBEHIND / n->min_rep) {
                return -1;
            }
            *out_min = cmin * n->min_rep;
            if (n->max_rep < 0 || cmax < 0) {
                *out_max = -1;
            } else {
                if (n->max_rep > 0 && cmax > REGEXP_MAX_LOOKBEHIND / n->max_rep) {
                    return -1;
                }
                *out_max = cmax * n->max_rep;
            }
            return 0;

        case AST_GROUP:
            if (n->val == GRP_POS_LA || n->val == GRP_NEG_LA ||
                n->val == GRP_POS_LB || n->val == GRP_NEG_LB) {
                *out_min = 0;
                *out_max = 0;
                return 0;
            }
            return re_calc_span(c, n->first_child, out_min, out_max, depth + 1);
    }

    return -1;
}

/* Safe minimum match length (returns 0 on backrefs or unknown) */
static unsigned long re_calc_min_len(const re_compiler *c, int idx, int depth)
{
    const ast_node *n;
    int child;
    unsigned long total;
    unsigned long best;

    if (idx < 0 || depth > 512) {
        return 0;
    }
    n = &c->nodes[idx];
    switch (n->kind) {
        case AST_EMPTY:
        case AST_ANCHOR:
        case AST_RESET_START:
        case AST_BACKREF:
            return 0;
        case AST_LITERAL:
            if ((n->flags & DG_PCRE2_UTF) && !(n->flags & DG_PCRE2_CASELESS)) {
                return (unsigned long)re_utf8_cp_len((dg_pcre2_uint32)n->val);
            }
            return 1;
        case AST_ANY:
        case AST_CLASS:
        case AST_GENERIC_NL:
            return 1;
        case AST_CONCAT:
            total = 0;
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                unsigned long cl = re_calc_min_len(c, child, depth + 1);
                if (total > 0x7FFFFFFFUL - cl) {
                    return 0x7FFFFFFFUL;
                }
                total += cl;
            }
            return total;
        case AST_ALT:
            best = 0xFFFFFFFFUL;
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                unsigned long cl = re_calc_min_len(c, child, depth + 1);
                if (cl < best) {
                    best = cl;
                }
            }
            return (best == 0xFFFFFFFFUL) ? 0 : best;
        case AST_QUANT:
            if (n->min_rep <= 0) {
                return 0;
            }
            total = re_calc_min_len(c, n->first_child, depth + 1);
            if (total > 0x7FFFFFFFUL / (unsigned long)n->min_rep) {
                return 0x7FFFFFFFUL;
            }
            return total * (unsigned long)n->min_rep;
        case AST_GROUP:
            if (n->val == GRP_POS_LA || n->val == GRP_NEG_LA ||
                n->val == GRP_POS_LB || n->val == GRP_NEG_LB) {
                return 0;
            }
            return re_calc_min_len(c, n->first_child, depth + 1);
    }
    return 0;
}

static int re_is_anchored_start(const re_compiler *c, int idx, int depth)
{
    const ast_node *n;
    int child;

    if (idx < 0 || depth > 512) {
        return 0;
    }
    n = &c->nodes[idx];
    switch (n->kind) {
        case AST_ANCHOR:
            if (n->val == ANC_STR_START) {
                return 1;
            }
            if (n->val == ANC_CIRCUMFLEX && !(n->flags & DG_PCRE2_MULTILINE)) {
                return 1;
            }
            return 0;
        case AST_CONCAT:
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (c->nodes[child].kind == AST_EMPTY) {
                    continue;
                }
                return re_is_anchored_start(c, child, depth + 1);
            }
            return 0;
        case AST_ALT:
            if (n->first_child < 0) {
                return 0;
            }
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (!re_is_anchored_start(c, child, depth + 1)) {
                    return 0;
                }
            }
            return 1;
        case AST_GROUP:
            if (n->val == GRP_CAPTURE || n->val == GRP_NONCAP || n->val == GRP_ATOMIC) {
                return re_is_anchored_start(c, n->first_child, depth + 1);
            }
            return 0;
        default:
            return 0;
    }
}

/* Marks valid UTF-8 lead bytes (0xC2..0xF4) in a 256-bit start-byte bitmap */
static void re_bmp_set_utf8_leads(re_cclass_bmp *out_cls)
{
    unsigned int b;
    for (b = 0xC2; b <= 0xF4; b++) {
        cls_bmp_set(out_cls, (unsigned char)b);
    }
}

/* Computes conservative first-byte bitmap; returns 1 if node can match empty */
static int re_analyze_start_set(const re_compiler *c, int idx, re_cclass_bmp *out_cls, int depth)
{
    const ast_node *n;
    int child;

    if (idx < 0 || depth > 512) {
        return 1;
    }
    n = &c->nodes[idx];
    switch (n->kind) {
        case AST_EMPTY:
        case AST_ANCHOR:
        case AST_RESET_START:
            return 1;

        case AST_LITERAL:
            if (n->flags & DG_PCRE2_UTF) {
                dg_pcre2_uint32 cp = (dg_pcre2_uint32)n->val;
                unsigned char tmp[4];
                if (dg_utf8_encode_one(cp, tmp) > 0) {
                    cls_bmp_set(out_cls, tmp[0]);
                }
                if (n->flags & DG_PCRE2_CASELESS) {
                    dg_pcre2_uint32 alt = re_case_partner_cp(cp);
                    if (dg_utf8_encode_one(alt, tmp) > 0) {
                        cls_bmp_set(out_cls, tmp[0]);
                    }
                    if (cp == 0x03A3UL || cp == 0x03C3UL || cp == 0x03C2UL) {
                        re_bmp_set_utf8_leads(out_cls);
                    }
                }
            } else {
                unsigned char u = (unsigned char)n->val;
                cls_bmp_set(out_cls, u);
                if (n->flags & DG_PCRE2_CASELESS) {
                    cls_bmp_set(out_cls, re_lower_tbl[u]);
                    cls_bmp_set(out_cls, re_upper_tbl[u]);
                }
            }
            return 0;

        case AST_ANY:
            if (n->flags & DG_PCRE2_UTF) {
                int i;
                for (i = 0; i < 16; i++) out_cls->bits[i] |= 0xFF;
                if (!(n->flags & DG_PCRE2_DOTALL)) {
                    out_cls->bits['\n' >> 3] &= (unsigned char)(~(1U << ('\n' & 7)));
                }
                re_bmp_set_utf8_leads(out_cls);
            } else if (n->flags & DG_PCRE2_DOTALL) {
                memset(out_cls->bits, 0xFF, 32);
            } else {
                cls_bmp_or(out_cls, cls_bmp_notnl.bits);
            }
            return 0;

        case AST_CLASS: {
            const re_cclass *cls = &c->re->classes[(size_t)n->val];
            if (n->flags & DG_PCRE2_UTF) {
                int i;
                int has_hi = (cls->range_len > 0) ? 1 : 0;
                for (i = 0; i < 16; i++) {
                    out_cls->bits[i] |= cls->bits[i];
                }
                if (!has_hi) {
                    for (i = 16; i < 32; i++) {
                        if (cls->bits[i] != 0) { has_hi = 1; break; }
                    }
                }
                if (has_hi) {
                    re_bmp_set_utf8_leads(out_cls);
                }
            } else {
                cls_bmp_or(out_cls, cls->bits);
            }
            return 0;
        }

        case AST_GENERIC_NL:
            cls_bmp_or(out_cls, cls_bmp_vspace.bits);
            return 0;

        case AST_BACKREF:
            memset(out_cls->bits, 0xFF, 32);
            return 1;

        case AST_CONCAT:
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (!re_analyze_start_set(c, child, out_cls, depth + 1)) {
                    return 0;
                }
            }
            return 1;

        case AST_ALT: {
            int any_empty = 0;
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (re_analyze_start_set(c, child, out_cls, depth + 1)) {
                    any_empty = 1;
                }
            }
            return any_empty;
        }

        case AST_QUANT:
            if (n->max_rep == 0) {
                return 1;
            }
            {
                int child_empty = re_analyze_start_set(c, n->first_child, out_cls, depth + 1);
                return (n->min_rep == 0 || child_empty) ? 1 : 0;
            }

        case AST_GROUP:
            if (n->val == GRP_POS_LA || n->val == GRP_NEG_LA ||
                n->val == GRP_POS_LB || n->val == GRP_NEG_LB) {
                return 1;
            }
            return re_analyze_start_set(c, n->first_child, out_cls, depth + 1);
    }
    return 1;
}

/* Extracts leading mandatory literal byte prefix (up to 64 bytes) for memchr prefilter */
static int re_extract_prefix(const re_compiler *c, int idx,
                             unsigned char *buf, size_t *len, size_t max_len,
                             int *caseless_set, int *caseless, int depth)
{
    const ast_node *n;
    int child;

    if (idx < 0 || *len >= max_len || depth > 512) {
        return 0;
    }
    n = &c->nodes[idx];
    switch (n->kind) {
        case AST_EMPTY:
        case AST_RESET_START:
            return 1; /* keep scanning past empty/reset */

        case AST_LITERAL: {
            int cl = (n->flags & DG_PCRE2_CASELESS) ? 1 : 0;
            int utf = (n->flags & DG_PCRE2_UTF) ? 1 : 0;
            if (!(*caseless_set)) {
                *caseless_set = 1;
                *caseless = cl;
            } else if (*caseless != cl) {
                return 0; /* stop when caseless mode changes */
            }
            if (utf && n->val >= 128L) {
                unsigned char tmp[4];
                int nb;
                if (cl) {
                    return 0; /* non-ASCII caseless prefix stops here */
                }
                nb = dg_utf8_encode_one((dg_pcre2_uint32)n->val, tmp);
                if (nb <= 0 || *len + (size_t)nb > max_len) {
                    return 0;
                }
                memcpy(buf + *len, tmp, (size_t)nb);
                *len += (size_t)nb;
                return 1;
            }
            buf[(*len)++] = cl ? re_lower_tbl[(unsigned char)n->val]
                               : (unsigned char)n->val;
            return 1;
        }

        case AST_CONCAT:
            for (child = n->first_child; child >= 0; child = c->nodes[child].next_sibling) {
                if (!re_extract_prefix(c, child, buf, len, max_len,
                                       caseless_set, caseless, depth + 1)) {
                    return 0;
                }
                if (*len >= max_len) {
                    return 0;
                }
            }
            return 1;

        case AST_GROUP:
            if (n->val == GRP_CAPTURE || n->val == GRP_NONCAP || n->val == GRP_ATOMIC) {
                return re_extract_prefix(c, n->first_child, buf, len, max_len,
                                         caseless_set, caseless, depth + 1);
            }
            return 0;

        default:
            return 0;
    }
}

/****************************************************************************
 * AST -> optimized bytecode emitter
 ****************************************************************************/
static int re_emit_ast(re_compiler *c, int idx, int depth)
{
    const ast_node *n;
    dg_pcre2_code *re;
    int child;

    if (depth > 512) {
        comp_set_error(c, DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP, 0);
        return -1;
    }
    if (idx < 0) {
        return 0;
    }

    n = &c->nodes[idx];
    re = c->re;

    switch (n->kind) {
        case AST_EMPTY:
            return 0;

        case AST_LITERAL:
            if (re_emit(re, OP_CHAR, n->val,
                        (n->flags & DG_PCRE2_CASELESS) ? 1 : 0,
                        0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        case AST_ANY:
            if (re_emit(re, OP_ANY,
                        (n->flags & DG_PCRE2_DOTALL) ? 1 : 0,
                        0, 0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        case AST_CLASS:
            if (re_emit(re, OP_CLASS, n->val, 0, 0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        case AST_GENERIC_NL:
            if (re_emit(re, OP_GENERIC_NL, 0, 0, 0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        case AST_ANCHOR:
            if (re_emit(re, OP_ANCHOR, n->val, (int)n->flags, 0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        case AST_RESET_START:
            if (re_emit(re, OP_RESET_START, 0, 0, 0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        case AST_BACKREF:
            if (re_emit(re, OP_BACKREF, n->val,
                        (n->flags & DG_PCRE2_CASELESS) ? 1 : 0,
                        0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            return 0;

        /* Collapse runs of consecutive literals with matching caseless flag into OP_STR */
        case AST_CONCAT:
            child = n->first_child;
            while (child >= 0) {
                const ast_node *cn = &c->nodes[child];
                if (cn->kind == AST_LITERAL) {
                    int cl = (cn->flags & DG_PCRE2_CASELESS) ? 1 : 0;
                    int utf = (cn->flags & DG_PCRE2_UTF) ? 1 : 0;
                    int run = child;
                    size_t run_nodes = 0;
                    size_t run_bytes = 0;

                    while (run >= 0 &&
                           c->nodes[run].kind == AST_LITERAL &&
                           (((c->nodes[run].flags & DG_PCRE2_CASELESS) ? 1 : 0) == cl)) {
                        if (utf && cl && c->nodes[run].val >= 128L) {
                            break; /* non-ASCII caseless uses OP_CHAR for Unicode folding */
                        }
                        run_bytes += (utf && c->nodes[run].val >= 128L)
                                     ? (size_t)re_utf8_cp_len((dg_pcre2_uint32)c->nodes[run].val)
                                     : 1;
                        run_nodes++;
                        run = c->nodes[run].next_sibling;
                    }

                    if (run_nodes >= 2) {
                        size_t lit_off = re->lit_len;
                        int k = child;
                        if (re->lit_len + run_bytes > re->lit_cap) {
                            unsigned char *arr = (unsigned char *)re_grow_array(
                                re->literals, 1, &re->lit_cap, re->lit_len + run_bytes);
                            if (arr == NULL) {
                                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, cn->pat_offset);
                                return -1;
                            }
                            re->literals = arr;
                        }
                        while (k != run) {
                            if (utf && c->nodes[k].val >= 128L) {
                                int nb = dg_utf8_encode_one((dg_pcre2_uint32)c->nodes[k].val,
                                                            re->literals + re->lit_len);
                                re->lit_len += (size_t)nb;
                            } else {
                                unsigned char b = (unsigned char)c->nodes[k].val;
                                re->literals[re->lit_len++] = cl ? re_lower_tbl[b] : b;
                            }
                            k = c->nodes[k].next_sibling;
                        }
                        if (re_emit(re, OP_STR, (long)lit_off, (int)run_bytes, cl,
                                    0, 0, 0) < 0) {
                            comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, cn->pat_offset);
                            return -1;
                        }
                        child = run;
                        continue;
                    }
                }
                if (re_emit_ast(c, child, depth + 1) != 0) {
                    return -1;
                }
                child = c->nodes[child].next_sibling;
            }
            return 0;

        case AST_ALT: {
            int *jmp_patches = NULL;
            size_t jmp_cnt = 0;
            size_t jmp_cap = 0;
            int end_pc;

            child = n->first_child;
            while (child >= 0) {
                int next_sib = c->nodes[child].next_sibling;
                if (next_sib >= 0) {
                    int split_pc = re_emit(re, OP_SPLIT, 0, 0, 0, 0, 0, 0);
                    int jmp_pc;

                    if (split_pc < 0) {
                        g_dg_alloc.free_fn(jmp_patches);
                        comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                        return -1;
                    }
                    re->code[split_pc].a1 = split_pc + 1;
                    if (re_emit_ast(c, child, depth + 1) != 0) {
                        g_dg_alloc.free_fn(jmp_patches);
                        return -1;
                    }
                    jmp_pc = re_emit(re, OP_JMP, 0, 0, 0, 0, 0, 0);
                    if (jmp_pc < 0) {
                        g_dg_alloc.free_fn(jmp_patches);
                        comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                        return -1;
                    }
                    if (jmp_cnt + 1 > jmp_cap) {
                        int *np = (int *)re_grow_array(jmp_patches, sizeof(int),
                                                       &jmp_cap, jmp_cnt + 1);
                        if (np == NULL) {
                            g_dg_alloc.free_fn(jmp_patches);
                            comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                            return -1;
                        }
                        jmp_patches = np;
                    }
                    jmp_patches[jmp_cnt++] = jmp_pc;
                    re->code[split_pc].a2 = (int)re->code_len;
                } else {
                    if (re_emit_ast(c, child, depth + 1) != 0) {
                        g_dg_alloc.free_fn(jmp_patches);
                        return -1;
                    }
                }
                child = next_sib;
            }

            end_pc = (int)re->code_len;
            while (jmp_cnt > 0) {
                jmp_cnt--;
                re->code[jmp_patches[jmp_cnt]].a1 = end_pc;
            }
            g_dg_alloc.free_fn(jmp_patches);
            return 0;
        }

        case AST_QUANT: {
            const ast_node *body = &c->nodes[n->first_child];
            int loop_slot;
            int test_pc;
            int body_pc;
            int next_pc;
            int exit_pc;

            /* {0,0} quantifier emits nothing */
            if (n->max_rep == 0) {
                return 0;
            }
            /* {1,1} quantifier just emits its child directly */
            if (n->min_rep == 1 && n->max_rep == 1) {
                return re_emit_ast(c, n->first_child, depth + 1);
            }

            /* Fast-path specialized single-byte repeat opcodes (O(1) backtrack memory) */
            if (body->kind == AST_LITERAL) {
                if (re_emit(re, OP_REPEAT_CHAR, body->val,
                            (body->flags & DG_PCRE2_CASELESS) ? 1 : 0,
                            n->min_rep, n->max_rep, n->quant_mode, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                return 0;
            }
            if (body->kind == AST_ANY) {
                if (re_emit(re, OP_REPEAT_ANY,
                            (body->flags & DG_PCRE2_DOTALL) ? 1 : 0, 0,
                            n->min_rep, n->max_rep, n->quant_mode, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                return 0;
            }
            if (body->kind == AST_CLASS) {
                if (re_emit(re, OP_REPEAT_CLASS, body->val, 0,
                            n->min_rep, n->max_rep, n->quant_mode, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                return 0;
            }

            /* General quantifier loop: possessive wraps greedy loop in atomic group per PCRE2 */
            loop_slot = c->num_loops++;
            if (n->quant_mode == QUANT_POSSESSIVE) {
                if (re_emit(re, OP_ATOMIC_START, 0, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
            }
            if (re_emit(re, OP_LOOP_INIT, loop_slot, 0, 0, 0, 0, 0) < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            test_pc = re_emit(re, OP_LOOP_TEST, loop_slot, n->min_rep, n->max_rep,
                              (n->quant_mode == QUANT_LAZY) ? QUANT_LAZY : QUANT_GREEDY,
                              0, 0);
            if (test_pc < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            body_pc = (int)re->code_len;
            if (re_emit_ast(c, n->first_child, depth + 1) != 0) {
                return -1;
            }
            next_pc = re_emit(re, OP_LOOP_NEXT, loop_slot, n->min_rep,
                              (n->quant_mode == QUANT_LAZY) ? QUANT_LAZY : QUANT_GREEDY,
                              test_pc, 0, 0);
            if (next_pc < 0) {
                comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                return -1;
            }
            exit_pc = (int)re->code_len;

            re->code[test_pc].a5 = body_pc;
            re->code[test_pc].a6 = exit_pc;
            re->code[next_pc].a5 = exit_pc;

            if (n->quant_mode == QUANT_POSSESSIVE) {
                if (re_emit(re, OP_ATOMIC_END, 0, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
            }
            return 0;
        }

        case AST_GROUP: {
            grp_kind gkind = (grp_kind)n->val;

            if (gkind == GRP_CAPTURE) {
                if (re_emit(re, OP_SAVE_START, n->min_rep, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                if (re_emit_ast(c, n->first_child, depth + 1) != 0) {
                    return -1;
                }
                if (re_emit(re, OP_SAVE_END, n->min_rep, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                return 0;
            }
            if (gkind == GRP_NONCAP) {
                return re_emit_ast(c, n->first_child, depth + 1);
            }
            if (gkind == GRP_ATOMIC) {
                if (re_emit(re, OP_ATOMIC_START, 0, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                if (re_emit_ast(c, n->first_child, depth + 1) != 0) {
                    return -1;
                }
                if (re_emit(re, OP_ATOMIC_END, 0, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                return 0;
            }
            if (gkind == GRP_POS_LA || gkind == GRP_NEG_LA) {
                int op = (gkind == GRP_POS_LA) ? OP_LOOKAHEAD_POS : OP_LOOKAHEAD_NEG;
                int la_pc = re_emit(re, op, 0, 0, 0, 0, 0, 0);
                if (la_pc < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                re->code[la_pc].a1 = la_pc + 1;
                if (re_emit_ast(c, n->first_child, depth + 1) != 0) {
                    return -1;
                }
                if (re_emit(re, OP_MATCH, 0, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                re->code[la_pc].a2 = (int)re->code_len;
                return 0;
            }
            if (gkind == GRP_POS_LB || gkind == GRP_NEG_LB) {
                int min_lb = 0;
                int max_lb = 0;
                int op;
                int lb_pc;

                if (re_calc_span(c, n->first_child, &min_lb, &max_lb, 0) != 0 || max_lb < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED, n->pat_offset);
                    return -1;
                }
                if ((dg_pcre2_uint32)max_lb > re->max_lookbehind) {
                    re->max_lookbehind = (dg_pcre2_uint32)max_lb;
                }
                op = (gkind == GRP_POS_LB) ? OP_LOOKBEHIND_POS : OP_LOOKBEHIND_NEG;
                lb_pc = re_emit(re, op, 0, 0, min_lb, max_lb, 0, 0);
                if (lb_pc < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                re->code[lb_pc].a1 = lb_pc + 1;
                if (re_emit_ast(c, n->first_child, depth + 1) != 0) {
                    return -1;
                }
                if (re_emit(re, OP_MATCH, 0, 0, 0, 0, 0, 0) < 0) {
                    comp_set_error(c, DG_PCRE2_ERROR_HEAP_FAILED, n->pat_offset);
                    return -1;
                }
                re->code[lb_pc].a2 = (int)re->code_len;
                return 0;
            }
        }
    }

    return 0;
}

/****************************************************************************
 * Thompson NFA Compiler, Bounded Lazy DFA State Engine & PikeVM Fallback
 ****************************************************************************/
typedef enum re_nfa_op {
    NFA_MATCH = 0,
    NFA_BYTE,
    NFA_CLASS,
    NFA_ANY,
    NFA_ANCHOR,
    NFA_SPLIT,
    NFA_JMP,
    NFA_SAVE
} re_nfa_op;

typedef struct re_nfa_inst {
    int op;
    int a1;
    int a2;
    int out1;
    int out2;
} re_nfa_inst;

typedef struct re_nfa_prog {
    re_nfa_inst *insts;
    int len;
    int cap;
    int nwords;
    int start_pc;
} re_nfa_prog;

typedef struct re_dfa_state {
    dg_pcre2_uint32 trans[RE_DFA_SYM_COUNT];
    unsigned char prev_flags;
    unsigned int bitset_off;
    unsigned long hash;
    int ht_next;
} re_dfa_state;

typedef struct re_dfa_cache {
    re_dfa_state *states;
    unsigned long state_len;
    unsigned long state_cap;
    unsigned long *bitsets;
    size_t bitset_cap;
    int *ht;
    size_t ht_cap;
    int nwords;
    unsigned long max_states;

    /* Fast cached start state IDs for common initial flags (0 = uncached) */
    dg_pcre2_uint32 st_anc_bot;
    dg_pcre2_uint32 st_anc_mid;
    dg_pcre2_uint32 st_unanc_bot;
    dg_pcre2_uint32 st_unanc_mid;
} re_dfa_cache;

typedef struct re_dfa_engine {
    re_nfa_prog fwd;
    int exact_end;
    int has_anchors;
    unsigned long max_states;
    re_dfa_cache *cache;
} re_dfa_engine;

typedef struct re_nfa_meta {
    int eligible;
    int est_states;
    int has_lazy;
    int has_alt;
    int has_anchors;
} re_nfa_meta;

static int re_nfa_check_end_anchored(const re_compiler *c, int node_idx, int depth)
{
    const ast_node *n;

    if (node_idx < 0 || depth > 256) {
        return 0;
    }
    n = &c->nodes[node_idx];
    switch (n->kind) {
        case AST_ANCHOR:
            return (n->val == ANC_DOLLAR || n->val == ANC_STR_END ||
                    n->val == ANC_STR_END_NL) ? 1 : 0;
        case AST_CONCAT: {
            int child = n->first_child;
            int last = -1;
            while (child >= 0) {
                if (c->nodes[child].kind != AST_EMPTY) {
                    last = child;
                }
                child = c->nodes[child].next_sibling;
            }
            return (last >= 0) ? re_nfa_check_end_anchored(c, last, depth + 1) : 0;
        }
        case AST_ALT: {
            int child = n->first_child;
            if (child < 0) {
                return 0;
            }
            while (child >= 0) {
                if (!re_nfa_check_end_anchored(c, child, depth + 1)) {
                    return 0;
                }
                child = c->nodes[child].next_sibling;
            }
            return 1;
        }
        case AST_GROUP:
            if (n->val == GRP_CAPTURE || n->val == GRP_NONCAP) {
                return re_nfa_check_end_anchored(c, n->first_child, depth + 1);
            }
            return 0;
        default:
            return 0;
    }
}

static void re_nfa_check_ast(const re_compiler *c, int node_idx,
                             re_nfa_meta *meta, int depth)
{
    const ast_node *n;

    if (!meta->eligible || node_idx < 0 || depth > 256) {
        meta->eligible = 0;
        return;
    }
    if (meta->est_states > RE_NFA_MAX_STATES) {
        meta->eligible = 0;
        return;
    }

    n = &c->nodes[node_idx];
    switch (n->kind) {
        case AST_EMPTY:
            return;
        case AST_LITERAL:
            if (n->val < 0 || n->val > 255) {
                meta->eligible = 0;
                return;
            }
            meta->est_states += 1;
            return;
        case AST_ANY:
            meta->est_states += 1;
            return;
        case AST_CLASS:
            if (n->val < 0 || (size_t)n->val >= c->re->class_len ||
                c->re->classes[(size_t)n->val].range_len > 0) {
                meta->eligible = 0;
                return;
            }
            meta->est_states += 1;
            return;
        case AST_GENERIC_NL:
            meta->est_states += 5;
            return;
        case AST_ANCHOR:
            if (n->val == ANC_FIRST_POS) {
                meta->eligible = 0;
                return;
            }
            meta->has_anchors = 1;
            meta->est_states += 1;
            return;
        case AST_RESET_START:
        case AST_BACKREF:
            meta->eligible = 0;
            return;
        case AST_CONCAT: {
            int child = n->first_child;
            while (child >= 0 && meta->eligible) {
                re_nfa_check_ast(c, child, meta, depth + 1);
                child = c->nodes[child].next_sibling;
            }
            return;
        }
        case AST_ALT: {
            int child = n->first_child;
            int branches = 0;
            meta->has_alt = 1;
            while (child >= 0 && meta->eligible) {
                re_nfa_check_ast(c, child, meta, depth + 1);
                branches++;
                child = c->nodes[child].next_sibling;
            }
            if (branches > 1) {
                meta->est_states += (branches - 1) * 2;
            }
            return;
        }
        case AST_QUANT: {
            re_nfa_meta sub;
            int copies;

            if (n->quant_mode == QUANT_POSSESSIVE) {
                meta->eligible = 0;
                return;
            }
            if (n->quant_mode == QUANT_LAZY) {
                meta->has_lazy = 1;
            }
            if (n->max_rep == 0) {
                return;
            }
            memset(&sub, 0, sizeof(sub));
            sub.eligible = 1;
            re_nfa_check_ast(c, n->first_child, &sub, depth + 1);
            if (!sub.eligible) {
                meta->eligible = 0;
                return;
            }
            if (sub.has_lazy) meta->has_lazy = 1;
            if (sub.has_alt) meta->has_alt = 1;
            if (sub.has_anchors) meta->has_anchors = 1;

            if (n->max_rep < 0) {
                copies = n->min_rep + 1;
                if (copies > 64 || (long)copies * (long)(sub.est_states + 2) > RE_NFA_MAX_STATES) {
                    meta->eligible = 0;
                    return;
                }
                meta->est_states += copies * (sub.est_states + 2) + 2;
            } else {
                copies = n->max_rep;
                if (copies > 64 || (long)copies * (long)(sub.est_states + 1) > RE_NFA_MAX_STATES) {
                    meta->eligible = 0;
                    return;
                }
                meta->est_states += copies * (sub.est_states + 1);
            }
            return;
        }
        case AST_GROUP:
            if (n->val == GRP_CAPTURE) {
                meta->est_states += 2;
                re_nfa_check_ast(c, n->first_child, meta, depth + 1);
                return;
            }
            if (n->val == GRP_NONCAP) {
                re_nfa_check_ast(c, n->first_child, meta, depth + 1);
                return;
            }
            meta->eligible = 0;
            return;
    }
}

static int re_nfa_emit(re_nfa_prog *nfa, int op, int a1, int a2, int out1, int out2)
{
    if (nfa->len >= RE_NFA_MAX_STATES) {
        return -1;
    }
    if (nfa->len + 1 > nfa->cap) {
        size_t cap = (size_t)nfa->cap;
        re_nfa_inst *arr = (re_nfa_inst *)re_grow_array(nfa->insts, sizeof(re_nfa_inst),
                                                        &cap, (size_t)(nfa->len + 1));
        if (arr == NULL) {
            return -1;
        }
        nfa->insts = arr;
        nfa->cap = (int)cap;
    }
    {
        int idx = nfa->len++;
        nfa->insts[idx].op = op;
        nfa->insts[idx].a1 = a1;
        nfa->insts[idx].a2 = a2;
        nfa->insts[idx].out1 = out1;
        nfa->insts[idx].out2 = out2;
        return idx;
    }
}

static int re_nfa_emit_ast(const re_compiler *c, re_nfa_prog *nfa, int node_idx, int depth)
{
    const ast_node *n;

    if (node_idx < 0 || depth > 256 || nfa->len >= RE_NFA_MAX_STATES) {
        return -1;
    }
    n = &c->nodes[node_idx];

    switch (n->kind) {
        case AST_EMPTY:
            return 0;

        case AST_LITERAL: {
            int pc = re_nfa_emit(nfa, NFA_BYTE, (int)(n->val & 0xFF),
                                 (n->flags & DG_PCRE2_CASELESS) ? 1 : 0, 0, -1);
            if (pc < 0) return -1;
            nfa->insts[pc].out1 = pc + 1;
            return 0;
        }

        case AST_ANY: {
            int pc = re_nfa_emit(nfa, NFA_ANY, 0,
                                 (n->flags & DG_PCRE2_DOTALL) ? 1 : 0, 0, -1);
            if (pc < 0) return -1;
            nfa->insts[pc].out1 = pc + 1;
            return 0;
        }

        case AST_CLASS: {
            int pc = re_nfa_emit(nfa, NFA_CLASS, (int)n->val, 0, 0, -1);
            if (pc < 0) return -1;
            nfa->insts[pc].out1 = pc + 1;
            return 0;
        }

        case AST_GENERIC_NL: {
            /* \r\n | \n | \r | \v | \f */
            int s0 = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
            int cr1, lf1, j1;
            int s1, b_lf, j2, s2, b_cr, j3, s3, b_vt, j4, b_ff, end_pc;
            if (s0 < 0) return -1;
            cr1 = re_nfa_emit(nfa, NFA_BYTE, '\r', 0, 0, -1);
            lf1 = re_nfa_emit(nfa, NFA_BYTE, '\n', 0, 0, -1);
            j1  = re_nfa_emit(nfa, NFA_JMP, 0, 0, 0, -1);
            s1  = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
            b_lf = re_nfa_emit(nfa, NFA_BYTE, '\n', 0, 0, -1);
            j2  = re_nfa_emit(nfa, NFA_JMP, 0, 0, 0, -1);
            s2  = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
            b_cr = re_nfa_emit(nfa, NFA_BYTE, '\r', 0, 0, -1);
            j3  = re_nfa_emit(nfa, NFA_JMP, 0, 0, 0, -1);
            s3  = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
            b_vt = re_nfa_emit(nfa, NFA_BYTE, '\v', 0, 0, -1);
            j4  = re_nfa_emit(nfa, NFA_JMP, 0, 0, 0, -1);
            b_ff = re_nfa_emit(nfa, NFA_BYTE, '\f', 0, 0, -1);
            if (b_ff < 0) return -1;
            end_pc = nfa->len;
            nfa->insts[s0].out1 = cr1; nfa->insts[s0].out2 = s1;
            nfa->insts[cr1].out1 = lf1; nfa->insts[lf1].out1 = j1; nfa->insts[j1].out1 = end_pc;
            nfa->insts[s1].out1 = b_lf; nfa->insts[s1].out2 = s2;
            nfa->insts[b_lf].out1 = j2; nfa->insts[j2].out1 = end_pc;
            nfa->insts[s2].out1 = b_cr; nfa->insts[s2].out2 = s3;
            nfa->insts[b_cr].out1 = j3; nfa->insts[j3].out1 = end_pc;
            nfa->insts[s3].out1 = b_vt; nfa->insts[s3].out2 = b_ff;
            nfa->insts[b_vt].out1 = j4; nfa->insts[j4].out1 = end_pc;
            nfa->insts[b_ff].out1 = end_pc;
            return 0;
        }

        case AST_ANCHOR: {
            int pc = re_nfa_emit(nfa, NFA_ANCHOR, (int)n->val, (int)n->flags, 0, -1);
            if (pc < 0) return -1;
            nfa->insts[pc].out1 = pc + 1;
            return 0;
        }

        case AST_CONCAT: {
            int child = n->first_child;
            while (child >= 0) {
                if (re_nfa_emit_ast(c, nfa, child, depth + 1) != 0) {
                    return -1;
                }
                child = c->nodes[child].next_sibling;
            }
            return 0;
        }

        case AST_ALT: {
            int child = n->first_child;
            int jmp_stack[64];
            int *jmps = jmp_stack;
            size_t jmp_cnt = 0;
            size_t jmp_cap = 64;
            int end_pc;

            while (child >= 0) {
                int next_sib = c->nodes[child].next_sibling;
                if (next_sib >= 0) {
                    int spc = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
                    int jpc;
                    if (spc < 0) {
                        if (jmps != jmp_stack) g_dg_alloc.free_fn(jmps);
                        return -1;
                    }
                    nfa->insts[spc].out1 = nfa->len;
                    if (re_nfa_emit_ast(c, nfa, child, depth + 1) != 0) {
                        if (jmps != jmp_stack) g_dg_alloc.free_fn(jmps);
                        return -1;
                    }
                    jpc = re_nfa_emit(nfa, NFA_JMP, 0, 0, 0, -1);
                    if (jpc < 0) {
                        if (jmps != jmp_stack) g_dg_alloc.free_fn(jmps);
                        return -1;
                    }
                    if (jmp_cnt >= jmp_cap) {
                        size_t new_cap = jmp_cap * 2;
                        int *nj = (int *)g_dg_alloc.malloc_fn(new_cap * sizeof(int));
                        if (nj == NULL) {
                            if (jmps != jmp_stack) g_dg_alloc.free_fn(jmps);
                            return -1;
                        }
                        memcpy(nj, jmps, jmp_cnt * sizeof(int));
                        if (jmps != jmp_stack) g_dg_alloc.free_fn(jmps);
                        jmps = nj;
                        jmp_cap = new_cap;
                    }
                    jmps[jmp_cnt++] = jpc;
                    nfa->insts[spc].out2 = nfa->len;
                } else {
                    if (re_nfa_emit_ast(c, nfa, child, depth + 1) != 0) {
                        if (jmps != jmp_stack) g_dg_alloc.free_fn(jmps);
                        return -1;
                    }
                }
                child = next_sib;
            }
            end_pc = nfa->len;
            while (jmp_cnt > 0) {
                nfa->insts[jmps[--jmp_cnt]].out1 = end_pc;
            }
            if (jmps != jmp_stack) {
                g_dg_alloc.free_fn(jmps);
            }
            return 0;
        }

        case AST_QUANT: {
            int i;
            if (n->max_rep == 0) {
                return 0;
            }
            for (i = 0; i < n->min_rep; i++) {
                if (re_nfa_emit_ast(c, nfa, n->first_child, depth + 1) != 0) {
                    return -1;
                }
            }
            if (n->max_rep < 0) {
                int spc = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
                int body_pc;
                int jpc;
                int exit_pc;
                if (spc < 0) return -1;
                body_pc = nfa->len;
                if (re_nfa_emit_ast(c, nfa, n->first_child, depth + 1) != 0) {
                    return -1;
                }
                jpc = re_nfa_emit(nfa, NFA_JMP, 0, 0, spc, -1);
                if (jpc < 0) return -1;
                exit_pc = nfa->len;
                if (n->quant_mode == QUANT_LAZY) {
                    nfa->insts[spc].out1 = exit_pc;
                    nfa->insts[spc].out2 = body_pc;
                } else {
                    nfa->insts[spc].out1 = body_pc;
                    nfa->insts[spc].out2 = exit_pc;
                }
            } else {
                int opt_cnt = n->max_rep - n->min_rep;
                for (i = 0; i < opt_cnt; i++) {
                    int spc = re_nfa_emit(nfa, NFA_SPLIT, 0, 0, 0, 0);
                    int body_pc;
                    int exit_pc;
                    if (spc < 0) return -1;
                    body_pc = nfa->len;
                    if (re_nfa_emit_ast(c, nfa, n->first_child, depth + 1) != 0) {
                        return -1;
                    }
                    exit_pc = nfa->len;
                    if (n->quant_mode == QUANT_LAZY) {
                        nfa->insts[spc].out1 = exit_pc;
                        nfa->insts[spc].out2 = body_pc;
                    } else {
                        nfa->insts[spc].out1 = body_pc;
                        nfa->insts[spc].out2 = exit_pc;
                    }
                }
            }
            return 0;
        }

        case AST_GROUP: {
            if (n->val == GRP_CAPTURE) {
                int g = n->min_rep;
                int s1 = re_nfa_emit(nfa, NFA_SAVE, g * 2, 0, 0, -1);
                int s2;
                if (s1 < 0) return -1;
                nfa->insts[s1].out1 = s1 + 1;
                if (re_nfa_emit_ast(c, nfa, n->first_child, depth + 1) != 0) {
                    return -1;
                }
                s2 = re_nfa_emit(nfa, NFA_SAVE, g * 2 + 1, 0, 0, -1);
                if (s2 < 0) return -1;
                nfa->insts[s2].out1 = s2 + 1;
                return 0;
            }
            if (n->val == GRP_NONCAP) {
                return re_nfa_emit_ast(c, nfa, n->first_child, depth + 1);
            }
            return -1;
        }

        default:
            return -1;
    }
}

static void re_dfa_cache_free(re_dfa_cache *cache)
{
    if (cache == NULL) {
        return;
    }
    g_dg_alloc.free_fn(cache->states);
    g_dg_alloc.free_fn(cache->bitsets);
    g_dg_alloc.free_fn(cache->ht);
    g_dg_alloc.free_fn(cache);
}

static void re_dfa_free(re_dfa_engine *dfa)
{
    if (dfa == NULL) {
        return;
    }
    g_dg_alloc.free_fn(dfa->fwd.insts);
    re_dfa_cache_free(dfa->cache);
    g_dg_alloc.free_fn(dfa);
}

static re_dfa_engine *re_dfa_copy(const re_dfa_engine *src)
{
    re_dfa_engine *dst;

    if (src == NULL) {
        return NULL;
    }
    dst = (re_dfa_engine *)g_dg_alloc.calloc_fn(1, sizeof(re_dfa_engine));
    if (dst == NULL) {
        return NULL;
    }
    dst->exact_end = src->exact_end;
    dst->has_anchors = src->has_anchors;
    dst->max_states = src->max_states;
    dst->fwd.len = src->fwd.len;
    dst->fwd.cap = src->fwd.len;
    dst->fwd.nwords = src->fwd.nwords;
    dst->fwd.start_pc = src->fwd.start_pc;
    if (src->fwd.len > 0 && src->fwd.insts != NULL) {
        size_t bytes = (size_t)src->fwd.len * sizeof(re_nfa_inst);
        dst->fwd.insts = (re_nfa_inst *)g_dg_alloc.malloc_fn(bytes);
        if (dst->fwd.insts == NULL) {
            g_dg_alloc.free_fn(dst);
            return NULL;
        }
        memcpy(dst->fwd.insts, src->fwd.insts, bytes);
    }
    dst->cache = NULL;
    return dst;
}

static void re_dfa_build(const re_compiler *c, int root_ast, dg_pcre2_code *re)
{
    re_nfa_meta meta;
    re_dfa_engine *dfa;
    int s0, s1, mpc;

    if ((re->compile_opts & DG_PCRE2_UTF) ||
        re->newline_mode != DG_PCRE2_NEWLINE_LF) {
        return;
    }

    memset(&meta, 0, sizeof(meta));
    meta.eligible = 1;
    meta.est_states = 4; /* SAVE(0), SAVE(1), MATCH */
    re_nfa_check_ast(c, root_ast, &meta, 0);
    if (!meta.eligible || meta.est_states > RE_NFA_MAX_STATES) {
        return;
    }

    dfa = (re_dfa_engine *)g_dg_alloc.calloc_fn(1, sizeof(re_dfa_engine));
    if (dfa == NULL) {
        return;
    }

    s0 = re_nfa_emit(&dfa->fwd, NFA_SAVE, 0, 0, 0, -1);
    if (s0 < 0) {
        re_dfa_free(dfa);
        return;
    }
    dfa->fwd.insts[s0].out1 = s0 + 1;

    if (re_nfa_emit_ast(c, &dfa->fwd, root_ast, 0) != 0) {
        re_dfa_free(dfa);
        return;
    }

    s1 = re_nfa_emit(&dfa->fwd, NFA_SAVE, 1, 0, 0, -1);
    mpc = re_nfa_emit(&dfa->fwd, NFA_MATCH, 0, 0, -1, -1);
    if (s1 < 0 || mpc < 0) {
        re_dfa_free(dfa);
        return;
    }
    dfa->fwd.insts[s1].out1 = mpc;

    dfa->fwd.start_pc = 0;
    dfa->fwd.nwords = (int)(((size_t)dfa->fwd.len + RE_DFA_WORD_BITS - 1) / RE_DFA_WORD_BITS);
    if (dfa->fwd.nwords <= 0) {
        dfa->fwd.nwords = 1;
    }
    dfa->has_anchors = meta.has_anchors;
    dfa->exact_end = (!meta.has_lazy &&
                      (!meta.has_alt ||
                       re_nfa_check_end_anchored(c, root_ast, 0) ||
                       ((re->compile_opts & DG_PCRE2_ENDANCHORED) != 0))) ? 1 : 0;
    dfa->max_states = RE_DFA_DEFAULT_MAX_STATES;
    dfa->cache = NULL;
    re->dfa = dfa;
}

static re_dfa_cache *re_dfa_cache_create(int nwords, unsigned long max_states)
{
    re_dfa_cache *cache;
    size_t init_states = 32;
    size_t init_ht = 64;
    size_t i;

    if (max_states == 0) {
        return NULL;
    }
    cache = (re_dfa_cache *)g_dg_alloc.calloc_fn(1, sizeof(re_dfa_cache));
    if (cache == NULL) {
        return NULL;
    }
    if (init_states > (size_t)max_states + 2) {
        init_states = (size_t)max_states + 2;
    }
    cache->states = (re_dfa_state *)g_dg_alloc.calloc_fn(init_states, sizeof(re_dfa_state));
    cache->bitsets = (unsigned long *)g_dg_alloc.calloc_fn(init_states * (size_t)nwords, sizeof(unsigned long));
    cache->ht = (int *)g_dg_alloc.malloc_fn(init_ht * sizeof(int));
    if (cache->states == NULL || cache->bitsets == NULL || cache->ht == NULL) {
        re_dfa_cache_free(cache);
        return NULL;
    }
    for (i = 0; i < init_ht; i++) {
        cache->ht[i] = -1;
    }
    cache->state_len = 2; /* 0 = uncomputed, 1 = dead */
    cache->state_cap = (unsigned long)init_states;
    cache->bitset_cap = init_states * (size_t)nwords;
    cache->ht_cap = init_ht;
    cache->nwords = nwords;
    cache->max_states = max_states;
    return cache;
}

static void re_dfa_cache_reset(re_dfa_cache *cache)
{
    size_t i;
    if (cache == NULL) {
        return;
    }
    cache->state_len = 2;
    for (i = 0; i < cache->ht_cap; i++) {
        cache->ht[i] = -1;
    }
    cache->st_anc_bot = 0;
    cache->st_anc_mid = 0;
    cache->st_unanc_bot = 0;
    cache->st_unanc_mid = 0;
}

static int re_dfa_cache_rehash(re_dfa_cache *cache, size_t new_cap)
{
    int *nht = (int *)g_dg_alloc.malloc_fn(new_cap * sizeof(int));
    size_t i;
    size_t mask = new_cap - 1;

    if (nht == NULL) {
        return -1;
    }
    for (i = 0; i < new_cap; i++) {
        nht[i] = -1;
    }
    for (i = 2; i < (size_t)cache->state_len; i++) {
        size_t bucket = (size_t)cache->states[i].hash & mask;
        cache->states[i].ht_next = nht[bucket];
        nht[bucket] = (int)i;
    }
    g_dg_alloc.free_fn(cache->ht);
    cache->ht = nht;
    cache->ht_cap = new_cap;
    return 0;
}

static dg_pcre2_uint32 re_dfa_cache_intern(re_dfa_cache *cache,
                                           unsigned char prev_flags,
                                           const unsigned long *bits)
{
    int nwords = cache->nwords;
    unsigned long h = 2166136261UL ^ (unsigned long)prev_flags;
    size_t bucket;
    int idx;
    int w;

    h = (h * 16777619UL) & 0xFFFFFFFFUL;
    for (w = 0; w < nwords; w++) {
        unsigned long v = bits[w];
        h ^= v & 0xFFUL; h = (h * 16777619UL) & 0xFFFFFFFFUL;
        h ^= (v >> 8) & 0xFFUL; h = (h * 16777619UL) & 0xFFFFFFFFUL;
        h ^= (v >> 16) & 0xFFUL; h = (h * 16777619UL) & 0xFFFFFFFFUL;
        h ^= (v >> 24) & 0xFFUL; h = (h * 16777619UL) & 0xFFFFFFFFUL;
    }

    bucket = (size_t)h & (cache->ht_cap - 1);
    for (idx = cache->ht[bucket]; idx >= 0; idx = cache->states[idx].ht_next) {
        const re_dfa_state *st = &cache->states[idx];
        if (st->hash == h && st->prev_flags == prev_flags &&
            memcmp(cache->bitsets + st->bitset_off, bits,
                   (size_t)nwords * sizeof(unsigned long)) == 0) {
            return (dg_pcre2_uint32)idx;
        }
    }

    if (cache->state_len >= cache->max_states + 2) {
        return 0; /* cache full: caller will flush cleanly */
    }

    if (cache->state_len >= cache->state_cap) {
        size_t sc = (size_t)cache->state_cap;
        size_t need = (size_t)cache->state_len + 1;
        size_t max_cap = (size_t)cache->max_states + 2;
        size_t new_sc = sc * 2;
        re_dfa_state *ns;
        unsigned long *nb;

        if (new_sc < need) new_sc = need;
        if (new_sc > max_cap) new_sc = max_cap;
        ns = (re_dfa_state *)g_dg_alloc.realloc_fn(cache->states, new_sc * sizeof(re_dfa_state));
        if (ns == NULL) {
            return 0;
        }
        cache->states = ns;
        nb = (unsigned long *)g_dg_alloc.realloc_fn(cache->bitsets,
                                      new_sc * (size_t)nwords * sizeof(unsigned long));
        if (nb == NULL) {
            return 0;
        }
        cache->bitsets = nb;
        cache->state_cap = (unsigned long)new_sc;
        cache->bitset_cap = new_sc * (size_t)nwords;
    }

    if ((size_t)cache->state_len * 2 > cache->ht_cap) {
        if (re_dfa_cache_rehash(cache, cache->ht_cap * 2) != 0) {
            return 0;
        }
        bucket = (size_t)h & (cache->ht_cap - 1);
    }

    {
        dg_pcre2_uint32 new_id = (dg_pcre2_uint32)cache->state_len++;
        re_dfa_state *st = &cache->states[new_id];
        unsigned int boff = (unsigned int)((size_t)new_id * (size_t)nwords);

        memset(st->trans, 0, sizeof(st->trans));
        st->prev_flags = prev_flags;
        st->bitset_off = boff;
        st->hash = h;
        st->ht_next = cache->ht[bucket];
        cache->ht[bucket] = (int)new_id;
        memcpy(cache->bitsets + boff, bits, (size_t)nwords * sizeof(unsigned long));
        return new_id;
    }
}

static int re_dfa_anchor_ok(int kind, int flags, unsigned char prev_flags, int sym)
{
    switch ((re_anchor_kind)kind) {
        case ANC_CIRCUMFLEX:
            if ((prev_flags & RE_DFA_PREV_BOT) && !(prev_flags & RE_DFA_PREV_NOTBOL)) {
                return 1;
            }
            if ((flags & DG_PCRE2_MULTILINE) &&
                !(prev_flags & RE_DFA_PREV_BOT) &&
                (prev_flags & RE_DFA_PREV_BOL) &&
                sym != RE_DFA_SYM_EOF) {
                return 1;
            }
            return 0;

        case ANC_DOLLAR:
            if (sym == RE_DFA_SYM_EOF && !(prev_flags & RE_DFA_PREV_NOTEOL)) {
                return 1;
            }
            if (!(flags & DG_PCRE2_DOLLAR_ENDONLY) &&
                !(prev_flags & RE_DFA_PREV_NOTEOL) &&
                sym == RE_DFA_SYM_FINAL_NL) {
                return 1;
            }
            if ((flags & DG_PCRE2_MULTILINE) &&
                (sym == '\n' || sym == RE_DFA_SYM_FINAL_NL)) {
                return 1;
            }
            return 0;

        case ANC_STR_START:
            return (prev_flags & RE_DFA_PREV_BOT) ? 1 : 0;

        case ANC_STR_END_NL:
            return (sym == RE_DFA_SYM_EOF || sym == RE_DFA_SYM_FINAL_NL) ? 1 : 0;

        case ANC_STR_END:
            return (sym == RE_DFA_SYM_EOF) ? 1 : 0;

        case ANC_WORD_BOUND:
        case ANC_NON_WORD_BOUND: {
            int prev_w = (prev_flags & RE_DFA_PREV_WORD) ? 1 : 0;
            int curr_w = 0;
            int is_b;
            if (sym < RE_DFA_SYM_EOF) {
                unsigned char ch = (sym == RE_DFA_SYM_FINAL_NL) ? (unsigned char)'\n' : (unsigned char)sym;
                curr_w = RE_IS_WORD(ch) ? 1 : 0;
            }
            is_b = (prev_w != curr_w) ? 1 : 0;
            return (kind == ANC_WORD_BOUND) ? is_b : !is_b;
        }

        default:
            return 0;
    }
}

static void re_dfa_closure_and_step(const dg_pcre2_code *re,
                                    const re_nfa_prog *nfa,
                                    const unsigned long *in_bits,
                                    unsigned char prev_flags,
                                    int sym,
                                    unsigned long *out_bits,
                                    int *out_match_before,
                                    int *out_has_next)
{
    unsigned long seen[RE_NFA_MAX_WORDS];
    int stack[RE_NFA_MAX_STATES];
    int sp = 0;
    int nwords = nfa->nwords;
    int w;
    int match_before = 0;
    int has_next = 0;
    unsigned char ch = 0;
    int consume = (sym < RE_DFA_SYM_EOF) ? 1 : 0;

    if (consume) {
        ch = (sym == RE_DFA_SYM_FINAL_NL) ? (unsigned char)'\n' : (unsigned char)sym;
    }

    for (w = 0; w < nwords; w++) {
        seen[w] = in_bits[w];
        out_bits[w] = 0UL;
    }

    /* Seed workstack with all set bits in in_bits */
    for (w = 0; w < nwords; w++) {
        unsigned long word = in_bits[w];
        int base = w * (int)RE_DFA_WORD_BITS;
        while (word != 0UL) {
            int bit = 0;
            while (((word >> bit) & 1UL) == 0UL) {
                bit++;
            }
            stack[sp++] = base + bit;
            word &= ~(1UL << bit);
        }
    }

    while (sp > 0) {
        int pc = stack[--sp];
        const re_nfa_inst *inst = &nfa->insts[pc];

        switch (inst->op) {
            case NFA_MATCH:
                if (!(prev_flags & RE_DFA_PREV_ENDANCHORED) || sym == RE_DFA_SYM_EOF) {
                    match_before = 1;
                }
                break;

            case NFA_JMP:
            case NFA_SAVE: {
                int nx = inst->out1;
                if (nx >= 0 && nx < nfa->len) {
                    int nw = nx / (int)RE_DFA_WORD_BITS;
                    unsigned long nb = 1UL << (nx % (int)RE_DFA_WORD_BITS);
                    if ((seen[nw] & nb) == 0UL) {
                        seen[nw] |= nb;
                        stack[sp++] = nx;
                    }
                }
                break;
            }

            case NFA_SPLIT: {
                int n2 = inst->out2;
                int n1 = inst->out1;
                if (n2 >= 0 && n2 < nfa->len) {
                    int nw = n2 / (int)RE_DFA_WORD_BITS;
                    unsigned long nb = 1UL << (n2 % (int)RE_DFA_WORD_BITS);
                    if ((seen[nw] & nb) == 0UL) {
                        seen[nw] |= nb;
                        stack[sp++] = n2;
                    }
                }
                if (n1 >= 0 && n1 < nfa->len) {
                    int nw = n1 / (int)RE_DFA_WORD_BITS;
                    unsigned long nb = 1UL << (n1 % (int)RE_DFA_WORD_BITS);
                    if ((seen[nw] & nb) == 0UL) {
                        seen[nw] |= nb;
                        stack[sp++] = n1;
                    }
                }
                break;
            }

            case NFA_ANCHOR:
                if (re_dfa_anchor_ok(inst->a1, inst->a2, prev_flags, sym)) {
                    int nx = inst->out1;
                    if (nx >= 0 && nx < nfa->len) {
                        int nw = nx / (int)RE_DFA_WORD_BITS;
                        unsigned long nb = 1UL << (nx % (int)RE_DFA_WORD_BITS);
                        if ((seen[nw] & nb) == 0UL) {
                            seen[nw] |= nb;
                            stack[sp++] = nx;
                        }
                    }
                }
                break;

            case NFA_BYTE:
                if (consume) {
                    int ok = inst->a2
                             ? (re_lower_tbl[ch] == re_lower_tbl[(unsigned char)inst->a1])
                             : (ch == (unsigned char)inst->a1);
                    if (ok && inst->out1 >= 0 && inst->out1 < nfa->len) {
                        int nx = inst->out1;
                        out_bits[nx / (int)RE_DFA_WORD_BITS] |=
                            (1UL << (nx % (int)RE_DFA_WORD_BITS));
                        has_next = 1;
                    }
                }
                break;

            case NFA_ANY:
                if (consume && (inst->a2 || ch != '\n')) {
                    if (inst->out1 >= 0 && inst->out1 < nfa->len) {
                        int nx = inst->out1;
                        out_bits[nx / (int)RE_DFA_WORD_BITS] |=
                            (1UL << (nx % (int)RE_DFA_WORD_BITS));
                        has_next = 1;
                    }
                }
                break;

            case NFA_CLASS:
                if (consume && cls_test(&re->classes[(size_t)inst->a1], ch)) {
                    if (inst->out1 >= 0 && inst->out1 < nfa->len) {
                        int nx = inst->out1;
                        out_bits[nx / (int)RE_DFA_WORD_BITS] |=
                            (1UL << (nx % (int)RE_DFA_WORD_BITS));
                        has_next = 1;
                    }
                }
                break;
        }
    }

    if (consume && (prev_flags & RE_DFA_PREV_UNANCHORED)) {
        int s = nfa->start_pc;
        out_bits[s / (int)RE_DFA_WORD_BITS] |= (1UL << (s % (int)RE_DFA_WORD_BITS));
        has_next = 1;
    }

    *out_match_before = match_before;
    *out_has_next = has_next;
}

static dg_pcre2_uint32 re_dfa_get_start(re_dfa_engine *dfa, unsigned char prev_flags)
{
    re_dfa_cache *cache;
    unsigned long bits[RE_NFA_MAX_WORDS];
    int w;
    dg_pcre2_uint32 sid;

    if (dfa->cache == NULL) {
        dfa->cache = re_dfa_cache_create(dfa->fwd.nwords, dfa->max_states);
        if (dfa->cache == NULL) {
            return 0;
        }
    }
    cache = dfa->cache;

    /* Fast path for the 4 most common start configurations */
    if (prev_flags == (RE_DFA_PREV_BOT | RE_DFA_PREV_BOL) && cache->st_anc_bot != 0) {
        return cache->st_anc_bot;
    }
    if (prev_flags == 0 && cache->st_anc_mid != 0) {
        return cache->st_anc_mid;
    }
    if (prev_flags == (RE_DFA_PREV_BOT | RE_DFA_PREV_BOL | RE_DFA_PREV_UNANCHORED) &&
        cache->st_unanc_bot != 0) {
        return cache->st_unanc_bot;
    }
    if (prev_flags == RE_DFA_PREV_UNANCHORED && cache->st_unanc_mid != 0) {
        return cache->st_unanc_mid;
    }

    for (w = 0; w < cache->nwords; w++) {
        bits[w] = 0UL;
    }
    bits[dfa->fwd.start_pc / (int)RE_DFA_WORD_BITS] |=
        (1UL << (dfa->fwd.start_pc % (int)RE_DFA_WORD_BITS));

    sid = re_dfa_cache_intern(cache, prev_flags, bits);
    if (sid == 0) {
        re_dfa_cache_reset(cache);
        sid = re_dfa_cache_intern(cache, prev_flags, bits);
    }

    if (prev_flags == (RE_DFA_PREV_BOT | RE_DFA_PREV_BOL)) {
        cache->st_anc_bot = sid;
    } else if (prev_flags == 0) {
        cache->st_anc_mid = sid;
    } else if (prev_flags == (RE_DFA_PREV_BOT | RE_DFA_PREV_BOL | RE_DFA_PREV_UNANCHORED)) {
        cache->st_unanc_bot = sid;
    } else if (prev_flags == RE_DFA_PREV_UNANCHORED) {
        cache->st_unanc_mid = sid;
    }
    return sid;
}

static dg_pcre2_uint32 re_dfa_step(const dg_pcre2_code *re,
                                   re_dfa_engine *dfa,
                                   dg_pcre2_uint32 st_id,
                                   int sym)
{
    re_dfa_cache *cache = dfa->cache;
    re_dfa_state *st = &cache->states[st_id];
    unsigned char prev_flags = st->prev_flags;
    unsigned long next_bits[RE_NFA_MAX_WORDS];
    int match_before = 0;
    int has_next = 0;
    dg_pcre2_uint32 next_id;
    dg_pcre2_uint32 tr;
    unsigned char next_flags;

    re_dfa_closure_and_step(re, &dfa->fwd, cache->bitsets + st->bitset_off,
                            prev_flags, sym, next_bits, &match_before, &has_next);

    if (!has_next || sym == RE_DFA_SYM_EOF) {
        next_id = RE_DFA_DEAD_ID;
        tr = next_id | (match_before ? RE_DFA_FLAG_MATCH_BEFORE : 0UL);
        cache->states[st_id].trans[sym] = tr;
        return tr;
    }

    next_flags = (unsigned char)(prev_flags &
        (RE_DFA_PREV_UNANCHORED | RE_DFA_PREV_NOTBOL |
         RE_DFA_PREV_NOTEOL | RE_DFA_PREV_ENDANCHORED));
    if (dfa->has_anchors) {
        unsigned char ch = (sym == RE_DFA_SYM_FINAL_NL) ? (unsigned char)'\n' : (unsigned char)sym;
        if (ch == '\n') {
            next_flags |= RE_DFA_PREV_BOL;
        }
        if (RE_IS_WORD(ch)) {
            next_flags |= RE_DFA_PREV_WORD;
        }
    }

    next_id = re_dfa_cache_intern(cache, next_flags, next_bits);
    if (next_id == 0) {
        /* Cache full: flush and re-intern only the newly reached target state */
        re_dfa_cache_reset(cache);
        next_id = re_dfa_cache_intern(cache, next_flags, next_bits);
        if (next_id == 0) {
            return RE_DFA_DEAD_ID | (match_before ? RE_DFA_FLAG_MATCH_BEFORE : 0UL);
        }
        return next_id | (match_before ? RE_DFA_FLAG_MATCH_BEFORE : 0UL);
    }

    tr = next_id | (match_before ? RE_DFA_FLAG_MATCH_BEFORE : 0UL);
    cache->states[st_id].trans[sym] = tr;
    return tr;
}

static unsigned char re_dfa_init_flags(const dg_pcre2_code *re,
                                       const unsigned char *subj,
                                       size_t pos,
                                       dg_pcre2_uint32 exec_opts,
                                       int unanchored)
{
    unsigned char f = 0;

    if (re->dfa == NULL || re->dfa->has_anchors) {
        if (pos == 0) {
            f |= RE_DFA_PREV_BOT | RE_DFA_PREV_BOL;
        } else {
            if (subj[pos - 1] == '\n') {
                f |= RE_DFA_PREV_BOL;
            }
            if (RE_IS_WORD(subj[pos - 1])) {
                f |= RE_DFA_PREV_WORD;
            }
        }
        if (exec_opts & DG_PCRE2_NOTBOL) {
            f |= RE_DFA_PREV_NOTBOL;
        }
        if (exec_opts & DG_PCRE2_NOTEOL) {
            f |= RE_DFA_PREV_NOTEOL;
        }
    }
    if (unanchored) {
        f |= RE_DFA_PREV_UNANCHORED;
    }
    if ((exec_opts | re->compile_opts) & DG_PCRE2_ENDANCHORED) {
        f |= RE_DFA_PREV_ENDANCHORED;
    }
    return f;
}

/* Anchored Forward Lazy DFA: returns 1 on match (*out_end set), 0 on nomatch, <0 on OOM */
static int re_dfa_run_anchored(const dg_pcre2_code *re,
                               const unsigned char *subj,
                               size_t len,
                               size_t start_pos,
                               dg_pcre2_uint32 exec_opts,
                               int shortest,
                               size_t *out_end)
{
    re_dfa_engine *dfa = re->dfa;
    unsigned char init_f = re_dfa_init_flags(re, subj, start_pos, exec_opts, 0);
    dg_pcre2_uint32 st_id = re_dfa_get_start(dfa, init_f);
    re_dfa_cache *cache;
    const re_dfa_state *states;
    const re_dfa_state *st;
    size_t fast_end;
    size_t pos;
    size_t last_end = 0;
    int matched = 0;

    if (st_id == 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    cache = dfa->cache;
    states = cache->states;
    st = &states[st_id];
    fast_end = (len > 0 && subj[len - 1] == '\n') ? (len - 1) : len;

    for (pos = start_pos; pos < fast_end; pos++) {
        unsigned char ch = subj[pos];
        dg_pcre2_uint32 tr = st->trans[ch];
        if (tr == 0) {
            tr = re_dfa_step(re, dfa, st_id, (int)ch);
            states = cache->states;
        }
        if (tr & RE_DFA_FLAG_MATCH_BEFORE) {
            last_end = pos;
            matched = 1;
            if (shortest) {
                if (out_end != NULL) *out_end = last_end;
                return 1;
            }
        }
        st_id = tr & RE_DFA_STATE_MASK;
        if (st_id == RE_DFA_DEAD_ID) {
            if (matched && out_end != NULL) *out_end = last_end;
            return matched;
        }
        st = &states[st_id];
    }

    if (pos < len && st_id != RE_DFA_DEAD_ID) {
        dg_pcre2_uint32 tr = st->trans[RE_DFA_SYM_FINAL_NL];
        if (tr == 0) {
            tr = re_dfa_step(re, dfa, st_id, RE_DFA_SYM_FINAL_NL);
            states = cache->states;
        }
        if (tr & RE_DFA_FLAG_MATCH_BEFORE) {
            last_end = pos;
            matched = 1;
            if (shortest) {
                if (out_end != NULL) *out_end = last_end;
                return 1;
            }
        }
        st_id = tr & RE_DFA_STATE_MASK;
        if (st_id != RE_DFA_DEAD_ID) {
            st = &states[st_id];
        }
        pos++;
    }

    if (st_id != RE_DFA_DEAD_ID) {
        dg_pcre2_uint32 tr = st->trans[RE_DFA_SYM_EOF];
        if (tr == 0) {
            tr = re_dfa_step(re, dfa, st_id, RE_DFA_SYM_EOF);
        }
        if (tr & RE_DFA_FLAG_MATCH_BEFORE) {
            last_end = len;
            matched = 1;
        }
    }

    if (matched && out_end != NULL) {
        *out_end = last_end;
    }
    return matched;
}

/*
 * Unanchored Forward Lazy DFA scanner:
 * Scans once in O(n) from start_pos to find whether any match exists.
 * Tracks `last_reset_pos` (last offset where only the unanchored start state
 * was active), guaranteeing no match can begin before `last_reset_pos`.
 * Accelerates clean-state scanning with memchr / start_set bitmap jumps.
 */
static int re_dfa_run_unanchored_scan(const dg_pcre2_code *re,
                                      const unsigned char *subj,
                                      size_t len,
                                      size_t start_pos,
                                      dg_pcre2_uint32 exec_opts,
                                      size_t *out_reset_pos,
                                      size_t *out_first_end)
{
    re_dfa_engine *dfa = re->dfa;
    unsigned char init_f = re_dfa_init_flags(re, subj, start_pos, exec_opts, 1);
    dg_pcre2_uint32 st_id = re_dfa_get_start(dfa, init_f);
    dg_pcre2_uint32 mid_clean_id;
    re_dfa_cache *cache;
    const re_dfa_state *states;
    const re_dfa_state *st;
    size_t fast_end;
    size_t pos;
    size_t last_reset = start_pos;
    int can_skip_bmp = (!dfa->has_anchors && re->has_start_set) ? 1 : 0;
    int can_skip_pref = (!dfa->has_anchors && re->prefix_len > 0 && !re->prefix_caseless) ? 1 : 0;
    unsigned char pref0 = can_skip_pref ? re->literals[re->prefix_off] : 0;

    if (st_id == 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    cache = dfa->cache;
    {
        unsigned char mf = (unsigned char)(init_f &
            (RE_DFA_PREV_UNANCHORED | RE_DFA_PREV_NOTBOL |
             RE_DFA_PREV_NOTEOL | RE_DFA_PREV_ENDANCHORED));
        mid_clean_id = re_dfa_get_start(dfa, mf);
    }

    states = cache->states;
    st = &states[st_id];
    fast_end = (len > 0 && subj[len - 1] == '\n') ? (len - 1) : len;

    for (pos = start_pos; pos < fast_end; pos++) {
        unsigned char ch;
        dg_pcre2_uint32 tr;

        if (st_id == mid_clean_id) {
            if (can_skip_pref) {
                const unsigned char *hit = (const unsigned char *)memchr(
                    subj + pos, (int)pref0, fast_end - pos);
                if (hit == NULL) {
                    pos = fast_end;
                    last_reset = pos;
                    break;
                }
                pos = (size_t)(hit - subj);
            } else if (can_skip_bmp) {
                while (pos < fast_end && !cls_bmp_test(&re->start_set, subj[pos])) {
                    pos++;
                }
                if (pos >= fast_end) {
                    last_reset = pos;
                    break;
                }
            }
            last_reset = pos;
        }

        ch = subj[pos];
        tr = st->trans[ch];
        if (tr == 0) {
            unsigned long prev_len = cache->state_len;
            tr = re_dfa_step(re, dfa, st_id, (int)ch);
            states = cache->states;
            if (cache->state_len < prev_len) {
                mid_clean_id = 0;
            }
        }
        if (tr & RE_DFA_FLAG_MATCH_BEFORE) {
            if (out_reset_pos != NULL) *out_reset_pos = last_reset;
            if (out_first_end != NULL) *out_first_end = pos;
            return 1;
        }
        st_id = tr & RE_DFA_STATE_MASK;
        if (st_id == RE_DFA_DEAD_ID) {
            return 0;
        }
        st = &states[st_id];
    }

    if (pos < len && st_id != RE_DFA_DEAD_ID) {
        dg_pcre2_uint32 tr;
        if (st_id == mid_clean_id) {
            last_reset = pos;
        }
        tr = st->trans[RE_DFA_SYM_FINAL_NL];
        if (tr == 0) {
            tr = re_dfa_step(re, dfa, st_id, RE_DFA_SYM_FINAL_NL);
            states = cache->states;
        }
        if (tr & RE_DFA_FLAG_MATCH_BEFORE) {
            if (out_reset_pos != NULL) *out_reset_pos = last_reset;
            if (out_first_end != NULL) *out_first_end = pos;
            return 1;
        }
        st_id = tr & RE_DFA_STATE_MASK;
        if (st_id != RE_DFA_DEAD_ID) {
            st = &states[st_id];
        }
        pos++;
    }

    if (st_id != RE_DFA_DEAD_ID) {
        dg_pcre2_uint32 tr = st->trans[RE_DFA_SYM_EOF];
        if (tr == 0) {
            tr = re_dfa_step(re, dfa, st_id, RE_DFA_SYM_EOF);
        }
        if (tr & RE_DFA_FLAG_MATCH_BEFORE) {
            if (out_reset_pos != NULL) *out_reset_pos = last_reset;
            if (out_first_end != NULL) *out_first_end = len;
            return 1;
        }
    }

    return 0;
}

/* Full Lazy DFA match/search: 1 = match, 0 = nomatch, <0 = error */
static int re_dfa_search(const dg_pcre2_code *re,
                         const unsigned char *subj,
                         size_t len,
                         size_t start_pos,
                         dg_pcre2_uint32 exec_opts,
                         int shortest,
                         size_t *out_start,
                         size_t *out_end)
{
    int anchored;
    size_t reset_pos = start_pos;
    size_t first_end = len;
    size_t pos;
    size_t mend = 0;
    int rc;

    if (len - start_pos < (size_t)re->min_match_len) {
        return 0;
    }

    anchored = ((exec_opts | re->compile_opts) & DG_PCRE2_ANCHORED) ? 1 : 0;
    if (anchored || re->is_start_anchored) {
        if (!anchored && re->is_start_anchored && start_pos > 0) {
            return 0;
        }
        rc = re_dfa_run_anchored(re, subj, len, start_pos, exec_opts, shortest, &mend);
        if (rc == 1) {
            if (out_start != NULL) *out_start = start_pos;
            if (out_end != NULL) *out_end = mend;
        }
        return rc;
    }

    /* Unanchored: single O(n) forward scan proves nomatch or pins start window */
    rc = re_dfa_run_unanchored_scan(re, subj, len, start_pos, exec_opts,
                                    &reset_pos, &first_end);
    if (rc <= 0) {
        return rc;
    }

    /* Pure boolean query: no need to locate exact start/end boundaries */
    if (out_start == NULL && out_end == NULL) {
        return 1;
    }

    /* Pin down exact leftmost start in [reset_pos .. first_end] */
    for (pos = reset_pos; pos <= first_end; pos++) {
        if (re->has_start_set && pos < len && !cls_bmp_test(&re->start_set, subj[pos])) {
            continue;
        }
        rc = re_dfa_run_anchored(re, subj, len, pos, exec_opts, shortest, &mend);
        if (rc < 0) {
            return rc;
        }
        if (rc == 1) {
            if (out_start != NULL) *out_start = pos;
            if (out_end != NULL) *out_end = mend;
            return 1;
        }
    }

    return 0;
}

/****************************************************************************
 * Thompson PikeVM: Guaranteed O(n * m) Linear-Time Capture Extractor
 ****************************************************************************/
typedef struct re_pike_thread {
    int pc;
    size_t *caps;
} re_pike_thread;

typedef struct re_pike_list {
    re_pike_thread *items;
    size_t *cap_slab;
    int len;
} re_pike_list;

static void re_pike_add_thread(const re_nfa_prog *nfa,
                               re_pike_list *list,
                               int *visited_gen,
                               int gen,
                               int start_pc,
                               const size_t *in_caps,
                               int nslots,
                               unsigned char prev_flags,
                               int sym,
                               size_t sp)
{
    /* Explicit DFS stack preserving exact PCRE2 leftmost-first priority */
    typedef struct pike_frame {
        int pc;
        int undo_slot;
        size_t undo_val;
    } pike_frame;

    pike_frame stack[RE_NFA_MAX_STATES * 2];
    size_t cur_caps[DG_REGEXP_MAX_CAPTURES * 2];
    int top = 0;

    memcpy(cur_caps, in_caps, (size_t)nslots * sizeof(size_t));
    stack[top].pc = start_pc;
    stack[top].undo_slot = -1;
    stack[top].undo_val = 0;
    top++;

    while (top > 0) {
        pike_frame fr = stack[--top];
        const re_nfa_inst *inst;

        if (fr.pc < 0) {
            /* Undo marker for NFA_SAVE on branch exit */
            if (fr.undo_slot >= 0) {
                cur_caps[fr.undo_slot] = fr.undo_val;
            }
            continue;
        }
        if (fr.pc >= nfa->len) {
            continue;
        }
        if (visited_gen[fr.pc] == gen) {
            continue;
        }
        visited_gen[fr.pc] = gen;

        inst = &nfa->insts[fr.pc];
        switch (inst->op) {
            case NFA_JMP:
                if (top < (RE_NFA_MAX_STATES * 2) - 1) {
                    stack[top].pc = inst->out1;
                    stack[top].undo_slot = -1;
                    stack[top].undo_val = 0;
                    top++;
                }
                break;

            case NFA_SPLIT:
                /* Push out2 first so out1 pops first (leftmost-first priority) */
                if (top < (RE_NFA_MAX_STATES * 2) - 2) {
                    stack[top].pc = inst->out2;
                    stack[top].undo_slot = -1;
                    stack[top].undo_val = 0;
                    top++;
                    stack[top].pc = inst->out1;
                    stack[top].undo_slot = -1;
                    stack[top].undo_val = 0;
                    top++;
                }
                break;

            case NFA_SAVE:
                if (inst->a1 >= 0 && inst->a1 < nslots &&
                    top < (RE_NFA_MAX_STATES * 2) - 2) {
                    /* Push undo marker, then mutate cur_caps and push out1 */
                    stack[top].pc = -1;
                    stack[top].undo_slot = inst->a1;
                    stack[top].undo_val = cur_caps[inst->a1];
                    top++;
                    cur_caps[inst->a1] = sp;
                    stack[top].pc = inst->out1;
                    stack[top].undo_slot = -1;
                    stack[top].undo_val = 0;
                    top++;
                }
                break;

            case NFA_ANCHOR:
                if (re_dfa_anchor_ok(inst->a1, inst->a2, prev_flags, sym) &&
                    top < (RE_NFA_MAX_STATES * 2) - 1) {
                    stack[top].pc = inst->out1;
                    stack[top].undo_slot = -1;
                    stack[top].undo_val = 0;
                    top++;
                }
                break;

            default: {
                /* Byte-consuming instruction or NFA_MATCH: record active thread */
                int idx = list->len++;
                size_t *dst = list->cap_slab + ((size_t)idx * (size_t)nslots);
                list->items[idx].pc = fr.pc;
                list->items[idx].caps = dst;
                memcpy(dst, cur_caps, (size_t)nslots * sizeof(size_t));
                break;
            }
        }
    }
}

/*
 * Guaranteed O(n * m) anchored PikeVM capture extractor.
 * Populates vm_cap_start[0..ncap-1] and vm_cap_end[0..ncap-1] on match.
 */
static int re_pikevm_exec(const dg_pcre2_code *re,
                          const unsigned char *subj,
                          size_t len,
                          size_t start_sp,
                          size_t anchor_pos,
                          dg_pcre2_uint32 exec_opts,
                          size_t *cap_start,
                          size_t *cap_end)
{
    const re_nfa_prog *nfa = &re->dfa->fwd;
    int ncap = re->num_captures;
    int nslots = ncap * 2;
    int nstates = nfa->len;
    re_pike_list lcur, lnxt;
    int *visited_gen = NULL;
    size_t init_caps[DG_REGEXP_MAX_CAPTURES * 2];
    size_t best_caps[DG_REGEXP_MAX_CAPTURES * 2];
    int found = 0;
    int gen = 1;
    size_t sp;
    int i;

    if (ncap > DG_REGEXP_MAX_CAPTURES || nstates <= 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    memset(&lcur, 0, sizeof(lcur));
    memset(&lnxt, 0, sizeof(lnxt));
    lcur.items = (re_pike_thread *)g_dg_alloc.malloc_fn((size_t)nstates * sizeof(re_pike_thread));
    lnxt.items = (re_pike_thread *)g_dg_alloc.malloc_fn((size_t)nstates * sizeof(re_pike_thread));
    lcur.cap_slab = (size_t *)g_dg_alloc.malloc_fn((size_t)nstates * (size_t)nslots * sizeof(size_t));
    lnxt.cap_slab = (size_t *)g_dg_alloc.malloc_fn((size_t)nstates * (size_t)nslots * sizeof(size_t));
    visited_gen = (int *)g_dg_alloc.calloc_fn((size_t)nstates, sizeof(int));

    if (lcur.items == NULL || lnxt.items == NULL ||
        lcur.cap_slab == NULL || lnxt.cap_slab == NULL || visited_gen == NULL) {
        g_dg_alloc.free_fn(lcur.items);
        g_dg_alloc.free_fn(lnxt.items);
        g_dg_alloc.free_fn(lcur.cap_slab);
        g_dg_alloc.free_fn(lnxt.cap_slab);
        g_dg_alloc.free_fn(visited_gen);
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    for (i = 0; i < nslots; i++) {
        init_caps[i] = DG_PCRE2_UNSET;
        best_caps[i] = DG_PCRE2_UNSET;
    }

    {
        unsigned char pf = re_dfa_init_flags(re, subj, start_sp, exec_opts, 0);
        int sym = (start_sp >= len)
                  ? RE_DFA_SYM_EOF
                  : ((start_sp + 1 == len && subj[start_sp] == '\n')
                     ? RE_DFA_SYM_FINAL_NL : (int)subj[start_sp]);
        re_pike_add_thread(nfa, &lcur, visited_gen, gen++, nfa->start_pc,
                           init_caps, nslots, pf, sym, start_sp);
    }

    for (sp = start_sp; sp <= len && lcur.len > 0; sp++) {
        int ti;
        int next_sym;
        unsigned char next_pf = 0;

        lnxt.len = 0;
        if (sp < len) {
            next_pf = re_dfa_init_flags(re, subj, sp + 1, exec_opts, 0);
            next_sym = (sp + 1 >= len)
                       ? RE_DFA_SYM_EOF
                       : ((sp + 2 == len && subj[sp + 1] == '\n')
                          ? RE_DFA_SYM_FINAL_NL : (int)subj[sp + 1]);
        } else {
            next_sym = RE_DFA_SYM_EOF;
        }

        gen++;
        for (ti = 0; ti < lcur.len; ti++) {
            int pc = lcur.items[ti].pc;
            const size_t *tcaps = lcur.items[ti].caps;
            const re_nfa_inst *inst = &nfa->insts[pc];

            if (inst->op == NFA_MATCH) {
                int ok = 1;
                if (((re->compile_opts | exec_opts) & DG_PCRE2_ENDANCHORED) && sp != len) {
                    ok = 0;
                }
                if (ok && (exec_opts & DG_PCRE2_NOTEMPTY) && tcaps[0] == tcaps[1]) {
                    ok = 0;
                }
                if (ok && (exec_opts & DG_PCRE2_NOTEMPTY_ATSTART) &&
                    tcaps[0] == tcaps[1] && tcaps[0] == anchor_pos) {
                    ok = 0;
                }
                if (ok) {
                    memcpy(best_caps, tcaps, (size_t)nslots * sizeof(size_t));
                    found = 1;
                    break; /* Leftmost-first: discard lower-priority threads */
                }
                continue;
            }

            if (sp >= len) {
                continue;
            }

            {
                unsigned char ch = subj[sp];
                int matched_byte = 0;
                if (inst->op == NFA_BYTE) {
                    matched_byte = inst->a2
                        ? (re_lower_tbl[ch] == re_lower_tbl[(unsigned char)inst->a1])
                        : (ch == (unsigned char)inst->a1);
                } else if (inst->op == NFA_ANY) {
                    matched_byte = (inst->a2 || ch != '\n') ? 1 : 0;
                } else if (inst->op == NFA_CLASS) {
                    matched_byte = cls_test(&re->classes[(size_t)inst->a1], ch);
                }
                if (matched_byte && inst->out1 >= 0) {
                    re_pike_add_thread(nfa, &lnxt, visited_gen, gen, inst->out1,
                                       tcaps, nslots, next_pf, next_sym, sp + 1);
                }
            }
        }

        {
            re_pike_list tmp = lcur;
            lcur = lnxt;
            lnxt = tmp;
        }
    }

    if (found) {
        for (i = 0; i < ncap; i++) {
            cap_start[i] = best_caps[i * 2];
            cap_end[i] = best_caps[i * 2 + 1];
        }
    }

    g_dg_alloc.free_fn(lcur.items);
    g_dg_alloc.free_fn(lnxt.items);
    g_dg_alloc.free_fn(lcur.cap_slab);
    g_dg_alloc.free_fn(lnxt.cap_slab);
    g_dg_alloc.free_fn(visited_gen);
    return found;
}

/****************************************************************************
 * Iterative stack/heap-backed backtracking VM
 ****************************************************************************/
#define BT_NORMAL        0
#define BT_ATOMIC_MARK   1
#define BT_REPEAT_GREEDY 2
#define BT_REPEAT_LAZY   3

typedef struct re_bt_frame {
    int kind;
    int pc;
    int is_utf;          /* 1 = UTF-8 codepoint stepping for repeat frames */
    size_t sp;
    size_t limit_sp;     /* min_sp for GREEDY repeat, max_sp for LAZY repeat */
    size_t state_offset;
} re_bt_frame;

typedef struct re_vm {
    const dg_pcre2_code *re;
    const unsigned char *subj;
    size_t len;
    size_t anchor_pos;   /* startoffset for \G and NOTEMPTY_ATSTART */
    size_t match_start;  /* pos where current match attempt started */
    dg_pcre2_uint32 exec_opts;
    unsigned long max_steps;
    unsigned long steps;
    unsigned long dfa_fallback_steps;
    int need_subcaps;
    dg_pcre2_uint32 max_depth;
    dg_pcre2_uint32 cur_depth;

    /* Contiguous capture state: [0..ncap-1] start, [ncap..2*ncap-1] end, [2*ncap..3*ncap-1] open */
    size_t *caps;
    size_t *loop_vars;   /* [0..nloop-1] count, [nloop..2*nloop-1] last_sp */

    re_bt_frame *bt_stack;
    size_t bt_len;
    size_t bt_cap;

    size_t *state_slab;
    size_t state_len;
    size_t state_cap;
    size_t cap_words;
    size_t loop_words;
    size_t frame_words;

    /* Inline stack storage to avoid malloc/free in the common case */
    size_t inline_caps[VM_INLINE_CAPS * 3];
    size_t inline_loops[VM_INLINE_LOOPS * 2];
    re_bt_frame inline_bt[VM_INLINE_BT];
    size_t inline_state[VM_INLINE_STATE];
} re_vm;

static int vm_init(re_vm *vm, const dg_pcre2_code *re,
                   const unsigned char *subj, size_t len,
                   size_t anchor_pos, dg_pcre2_uint32 exec_opts,
                   const dg_pcre2_match_context *mcontext)
{
    size_t ncap = (size_t)re->num_captures;
    size_t nloop = (size_t)re->num_loops;

    vm->re = re;
    vm->subj = subj;
    vm->len = len;
    vm->anchor_pos = anchor_pos;
    vm->match_start = anchor_pos;
    vm->exec_opts = exec_opts;
    vm->steps = 0;
    vm->dfa_fallback_steps = 0;
    vm->need_subcaps = (re->num_captures > 1) ? 1 : 0;
    vm->cur_depth = 0;

    if (mcontext != NULL && mcontext->has_match_limit) {
        vm->max_steps = (unsigned long)mcontext->match_limit;
    } else {
        vm->max_steps = re->max_steps;
    }
    if (mcontext != NULL && mcontext->has_depth_limit && mcontext->depth_limit > 0) {
        vm->max_depth = mcontext->depth_limit;
    } else {
        vm->max_depth = REGEXP_DEFAULT_DEPTH_LIMIT;
    }

    vm->cap_words = ncap * 3;
    vm->loop_words = nloop * 2;
    vm->frame_words = vm->cap_words + vm->loop_words;

    if (ncap <= VM_INLINE_CAPS) {
        vm->caps = vm->inline_caps;
    } else {
        vm->caps = (size_t *)g_dg_alloc.malloc_fn(vm->cap_words * sizeof(size_t));
        if (vm->caps == NULL) {
            return -1;
        }
    }

    if (nloop == 0) {
        vm->loop_vars = NULL;
    } else if (nloop <= VM_INLINE_LOOPS) {
        vm->loop_vars = vm->inline_loops;
        memset(vm->loop_vars, 0, vm->loop_words * sizeof(size_t));
    } else {
        vm->loop_vars = (size_t *)g_dg_alloc.calloc_fn(vm->loop_words, sizeof(size_t));
        if (vm->loop_vars == NULL) {
            if (vm->caps != vm->inline_caps) g_dg_alloc.free_fn(vm->caps);
            vm->caps = NULL;
            return -1;
        }
    }

    vm->bt_stack = vm->inline_bt;
    vm->bt_len = 0;
    vm->bt_cap = VM_INLINE_BT;

    vm->state_slab = vm->inline_state;
    vm->state_len = 0;
    vm->state_cap = VM_INLINE_STATE;
    return 0;
}

static void vm_free(re_vm *vm)
{
    if (vm->caps != NULL && vm->caps != vm->inline_caps) {
        g_dg_alloc.free_fn(vm->caps);
    }
    if (vm->loop_vars != NULL && vm->loop_vars != vm->inline_loops) {
        g_dg_alloc.free_fn(vm->loop_vars);
    }
    if (vm->bt_stack != NULL && vm->bt_stack != vm->inline_bt) {
        g_dg_alloc.free_fn(vm->bt_stack);
    }
    if (vm->state_slab != NULL && vm->state_slab != vm->inline_state) {
        g_dg_alloc.free_fn(vm->state_slab);
    }
}

static int vm_push_bt(re_vm *vm, int kind, int pc, size_t sp, size_t limit_sp)
{
    size_t idx;
    size_t soff;
    size_t *dst;

    if (vm->bt_len + 1 > vm->bt_cap) {
        size_t new_cap = vm->bt_cap * 2;
        re_bt_frame *nf;
        if (vm->bt_stack == vm->inline_bt) {
            nf = (re_bt_frame *)g_dg_alloc.malloc_fn(new_cap * sizeof(re_bt_frame));
            if (nf == NULL) {
                return -1;
            }
            memcpy(nf, vm->inline_bt, vm->bt_len * sizeof(re_bt_frame));
            vm->bt_stack = nf;
            vm->bt_cap = new_cap;
        } else {
            nf = (re_bt_frame *)re_grow_array(vm->bt_stack, sizeof(re_bt_frame),
                                              &vm->bt_cap, vm->bt_len + 1);
            if (nf == NULL) {
                return -1;
            }
            vm->bt_stack = nf;
        }
    }

    soff = vm->state_len;
    if (vm->frame_words > 0) {
        if (vm->state_len + vm->frame_words > vm->state_cap) {
            if (vm->state_slab == vm->inline_state) {
                size_t new_cap = vm->state_cap * 2;
                size_t *ns;
                while (new_cap < vm->state_len + vm->frame_words) {
                    if (new_cap > (((size_t)-1) / sizeof(size_t)) / 2) {
                        return -1;
                    }
                    new_cap *= 2;
                }
                ns = (size_t *)g_dg_alloc.malloc_fn(new_cap * sizeof(size_t));
                if (ns == NULL) {
                    return -1;
                }
                memcpy(ns, vm->inline_state, vm->state_len * sizeof(size_t));
                vm->state_slab = ns;
                vm->state_cap = new_cap;
            } else {
                size_t *ns = (size_t *)re_grow_array(vm->state_slab, sizeof(size_t),
                                                     &vm->state_cap,
                                                     vm->state_len + vm->frame_words);
                if (ns == NULL) {
                    return -1;
                }
                vm->state_slab = ns;
            }
        }
        dst = vm->state_slab + soff;
        memcpy(dst, vm->caps, vm->cap_words * sizeof(size_t));
        if (vm->loop_words > 0) {
            memcpy(dst + vm->cap_words, vm->loop_vars, vm->loop_words * sizeof(size_t));
        }
        vm->state_len += vm->frame_words;
    }

    idx = vm->bt_len++;
    vm->bt_stack[idx].kind = kind;
    vm->bt_stack[idx].pc = pc;
    vm->bt_stack[idx].is_utf = 0;
    vm->bt_stack[idx].sp = sp;
    vm->bt_stack[idx].limit_sp = limit_sp;
    vm->bt_stack[idx].state_offset = soff;
    return 0;
}

static void vm_restore_frame(re_vm *vm, const re_bt_frame *f)
{
    const size_t *src;

    if (vm->frame_words == 0) {
        return;
    }
    src = vm->state_slab + f->state_offset;
    memcpy(vm->caps, src, vm->cap_words * sizeof(size_t));
    if (vm->loop_words > 0) {
        memcpy(vm->loop_vars, src + vm->cap_words, vm->loop_words * sizeof(size_t));
    }
}

static int re_repeat_byte_matches(const dg_pcre2_code *re, const re_inst *inst, unsigned char ch)
{
    if (inst->op == OP_REPEAT_CHAR) {
        if (inst->a2) {
            return (re_lower_tbl[ch] == re_lower_tbl[(unsigned char)inst->a1]) ? 1 : 0;
        }
        return (ch == (unsigned char)inst->a1) ? 1 : 0;
    }
    if (inst->op == OP_REPEAT_ANY) {
        return (inst->a1 || ch != '\n') ? 1 : 0;
    }
    return cls_test(&re->classes[(size_t)inst->a1], ch);
}

/* Matches one UTF-8 code point for OP_REPEAT_*; returns bytes consumed (1..4) or 0 on mismatch */
static size_t re_repeat_utf8_matches(const dg_pcre2_code *re, const re_inst *inst,
                                     const unsigned char *subj, size_t sp, size_t len)
{
    dg_pcre2_uint32 cp = 0;
    int nb;

    if (sp >= len) {
        return 0;
    }
    if (subj[sp] < 0x80) {
        cp = (dg_pcre2_uint32)subj[sp];
        nb = 1;
    } else {
        nb = dg_utf8_decode_one(subj + sp, len - sp, &cp);
        if (nb <= 0) {
            return 0;
        }
    }

    if (inst->op == OP_REPEAT_CHAR) {
        return re_cp_eq(cp, (dg_pcre2_uint32)inst->a1, inst->a2) ? (size_t)nb : 0;
    }
    if (inst->op == OP_REPEAT_ANY) {
        return (inst->a1 || cp != '\n') ? (size_t)nb : 0;
    }
    return cls_test_cp(&re->classes[(size_t)inst->a1], cp) ? (size_t)nb : 0;
}

/*
 * Executes bytecode starting at `start_pc` and subject offset `start_sp`.
 * `is_sub` == 0 for top-level match, 1 for lookahead, 2 for lookbehind.
 * Returns: 1 on match, 0 on no match, or negative DG_PCRE2_ERROR_* code.
 */
static int vm_exec(re_vm *vm, int start_pc, size_t start_sp,
                   int is_sub, size_t exact_end_sp)
{
    const dg_pcre2_code *re = vm->re;
    const unsigned char *subj = vm->subj;
    size_t len = vm->len;
    int utf = (re->compile_opts & DG_PCRE2_UTF) ? 1 : 0;
    int ncap = re->num_captures;
    int nloop = re->num_loops;
    size_t *cap_start = vm->caps;
    size_t *cap_end = vm->caps + ncap;
    size_t *cap_open = vm->caps + (ncap * 2);
    size_t *loop_cnt = vm->loop_vars;
    size_t *loop_last = (nloop > 0) ? (vm->loop_vars + nloop) : NULL;
    int pc = start_pc;
    size_t sp = start_sp;
    size_t base_bt = vm->bt_len;

    for (;;) {
        const re_inst *inst;

        if (vm->max_steps > 0 && ++vm->steps > vm->max_steps) {
            return DG_PCRE2_ERROR_MATCHLIMIT;
        }
        if (vm->dfa_fallback_steps > 0 && is_sub == 0 &&
            vm->steps >= vm->dfa_fallback_steps) {
            return RE_VM_FALLBACK_DFA;
        }

        inst = &re->code[pc];

        switch (inst->op) {
            case OP_MATCH:
                if (is_sub == 2 && sp != exact_end_sp) {
                    goto backtrack;
                }
                if (is_sub == 0) {
                    if (((re->compile_opts | vm->exec_opts) & DG_PCRE2_ENDANCHORED) &&
                        sp != len) {
                        goto backtrack;
                    }
                    if ((vm->exec_opts & DG_PCRE2_NOTEMPTY) &&
                        cap_start[0] == cap_end[0]) {
                        goto backtrack;
                    }
                    if ((vm->exec_opts & DG_PCRE2_NOTEMPTY_ATSTART) &&
                        cap_start[0] == cap_end[0] &&
                        cap_start[0] == vm->anchor_pos) {
                        goto backtrack;
                    }
                }
                vm->bt_len = base_bt;
                return 1;

            case OP_CHAR:
                if (sp >= len) {
                    goto backtrack;
                }
                if (!utf || inst->a1 < 128L) {
                    if (inst->a2) {
                        if (re_lower_tbl[subj[sp]] != re_lower_tbl[(unsigned char)inst->a1]) {
                            goto backtrack;
                        }
                    } else {
                        if (subj[sp] != (unsigned char)inst->a1) {
                            goto backtrack;
                        }
                    }
                    sp++;
                } else {
                    dg_pcre2_uint32 cp = 0;
                    int nb = dg_utf8_decode_one(subj + sp, len - sp, &cp);
                    if (nb <= 0 || !re_cp_eq(cp, (dg_pcre2_uint32)inst->a1, inst->a2)) {
                        goto backtrack;
                    }
                    sp += (size_t)nb;
                }
                pc++;
                break;

            case OP_STR: {
                size_t slen = (size_t)inst->a2;
                const unsigned char *lit = re->literals + (size_t)inst->a1;
                if (sp + slen > len) {
                    goto backtrack;
                }
                if (inst->a3) {
                    size_t k;
                    for (k = 0; k < slen; k++) {
                        if (re_lower_tbl[subj[sp + k]] != lit[k]) {
                            goto backtrack;
                        }
                    }
                } else {
                    if (memcmp(subj + sp, lit, slen) != 0) {
                        goto backtrack;
                    }
                }
                sp += slen;
                pc++;
                break;
            }

            case OP_ANY:
                if (sp >= len || (!inst->a1 && subj[sp] == '\n')) {
                    goto backtrack;
                }
                sp += utf ? re_utf8_step(subj, len, sp) : 1;
                pc++;
                break;

            case OP_CLASS:
                if (sp >= len) {
                    goto backtrack;
                }
                if (!utf || subj[sp] < 0x80) {
                    if (!cls_test(&re->classes[(size_t)inst->a1], subj[sp])) {
                        goto backtrack;
                    }
                    sp++;
                } else {
                    dg_pcre2_uint32 cp = 0;
                    int nb = dg_utf8_decode_one(subj + sp, len - sp, &cp);
                    if (nb <= 0 || !cls_test_cp(&re->classes[(size_t)inst->a1], cp)) {
                        goto backtrack;
                    }
                    sp += (size_t)nb;
                }
                pc++;
                break;

            case OP_GENERIC_NL:
                if (sp >= len) {
                    goto backtrack;
                }
                if (subj[sp] == '\r' && sp + 1 < len && subj[sp + 1] == '\n') {
                    sp += 2;
                    pc++;
                } else if (subj[sp] == '\n' || subj[sp] == '\r' ||
                           subj[sp] == '\v' || subj[sp] == '\f') {
                    sp++;
                    pc++;
                } else {
                    goto backtrack;
                }
                break;

            case OP_ANCHOR: {
                int ok = 0;
                dg_pcre2_uint32 flags = (dg_pcre2_uint32)inst->a2;

                switch ((re_anchor_kind)inst->a1) {
                    case ANC_CIRCUMFLEX:
                        if (sp == 0 && !(vm->exec_opts & DG_PCRE2_NOTBOL)) {
                            ok = 1;
                        } else if ((flags & DG_PCRE2_MULTILINE) &&
                                   sp > 0 && sp < len && subj[sp - 1] == '\n') {
                            ok = 1;
                        }
                        break;

                    case ANC_DOLLAR:
                        if (sp == len && !(vm->exec_opts & DG_PCRE2_NOTEOL)) {
                            ok = 1;
                        } else if (!(flags & DG_PCRE2_DOLLAR_ENDONLY) &&
                                   !(vm->exec_opts & DG_PCRE2_NOTEOL) &&
                                   sp + 1 == len && subj[sp] == '\n') {
                            ok = 1;
                        } else if ((flags & DG_PCRE2_MULTILINE) &&
                                   sp < len && subj[sp] == '\n') {
                            ok = 1;
                        }
                        break;

                    case ANC_STR_START:
                        ok = (sp == 0) ? 1 : 0;
                        break;

                    case ANC_STR_END_NL:
                        ok = (sp == len || (sp + 1 == len && subj[sp] == '\n')) ? 1 : 0;
                        break;

                    case ANC_STR_END:
                        ok = (sp == len) ? 1 : 0;
                        break;

                    case ANC_FIRST_POS:
                        ok = (sp == vm->anchor_pos) ? 1 : 0;
                        break;

                    case ANC_WORD_BOUND:
                    case ANC_NON_WORD_BOUND: {
                        int prev_w = (sp > 0) ? RE_IS_WORD(subj[sp - 1]) : 0;
                        int curr_w = (sp < len) ? RE_IS_WORD(subj[sp]) : 0;
                        int is_b = (prev_w != curr_w) ? 1 : 0;
                        ok = (inst->a1 == ANC_WORD_BOUND) ? is_b : !is_b;
                        break;
                    }
                }
                if (!ok) {
                    goto backtrack;
                }
                pc++;
                break;
            }

            case OP_RESET_START:
                cap_open[0] = sp;
                pc++;
                break;

            case OP_BACKREF: {
                int g = (int)inst->a1;
                size_t gs;
                size_t ge;
                size_t glen;

                if (g < 0 || g >= ncap) {
                    goto backtrack;
                }
                gs = cap_start[g];
                ge = cap_end[g];
                if (gs == DG_PCRE2_UNSET || ge == DG_PCRE2_UNSET || ge < gs) {
                    goto backtrack;
                }
                glen = ge - gs;
                if (inst->a2 && utf) {
                    size_t gp = gs;
                    size_t tp = sp;
                    while (gp < ge) {
                        dg_pcre2_uint32 c1 = 0;
                        dg_pcre2_uint32 c2 = 0;
                        int n1, n2;
                        if (tp >= len) {
                            goto backtrack;
                        }
                        n1 = dg_utf8_decode_one(subj + gp, ge - gp, &c1);
                        n2 = dg_utf8_decode_one(subj + tp, len - tp, &c2);
                        if (n1 <= 0 || n2 <= 0 || !re_cp_eq(c1, c2, 1)) {
                            goto backtrack;
                        }
                        gp += (size_t)n1;
                        tp += (size_t)n2;
                    }
                    sp = tp;
                    pc++;
                    break;
                }
                if (sp + glen > len) {
                    goto backtrack;
                }
                if (inst->a2) {
                    size_t k;
                    for (k = 0; k < glen; k++) {
                        if (re_lower_tbl[subj[sp + k]] != re_lower_tbl[subj[gs + k]]) {
                            goto backtrack;
                        }
                    }
                } else {
                    if (glen > 0 && memcmp(subj + sp, subj + gs, glen) != 0) {
                        goto backtrack;
                    }
                }
                sp += glen;
                pc++;
                break;
            }

            case OP_REPEAT_CHAR:
            case OP_REPEAT_ANY:
            case OP_REPEAT_CLASS: {
                size_t min_r = (size_t)inst->a3;
                int max_r = inst->a4;
                int mode = inst->a5;
                int use_utf = (utf && !(inst->op == OP_REPEAT_CHAR && inst->a1 < 128L)) ? 1 : 0;

                if (use_utf) {
                    size_t cnt = 0;
                    size_t cur = sp;
                    size_t min_sp = sp;

                    if (mode == QUANT_LAZY) {
                        size_t nb;
                        while (cnt < min_r) {
                            nb = re_repeat_utf8_matches(re, inst, subj, cur, len);
                            if (nb == 0) goto backtrack;
                            cur += nb;
                            cnt++;
                        }
                        if ((max_r < 0 || cnt < (size_t)max_r) && cur < len) {
                            nb = re_repeat_utf8_matches(re, inst, subj, cur, len);
                            if (nb > 0) {
                                /* Store max remaining count in limit_sp? Store max_r in frame via scan or max_sp */
                                size_t scan_p = cur;
                                size_t scan_c = cnt;
                                if (max_r >= 0) {
                                    while (scan_c < (size_t)max_r && scan_p < len) {
                                        size_t sn = re_repeat_utf8_matches(re, inst, subj, scan_p, len);
                                        if (sn == 0) break;
                                        scan_p += sn;
                                        scan_c++;
                                    }
                                } else {
                                    scan_p = len;
                                }
                                if (vm_push_bt(vm, BT_REPEAT_LAZY, pc, cur + nb, scan_p) != 0) {
                                    return DG_PCRE2_ERROR_NOMEMORY;
                                }
                                vm->bt_stack[vm->bt_len - 1].is_utf = 1;
                            }
                        }
                        sp = cur;
                        pc++;
                        break;
                    }

                    /* UTF-8 Greedy / Possessive scan */
                    while ((max_r < 0 || cnt < (size_t)max_r) && cur < len) {
                        size_t nb = re_repeat_utf8_matches(re, inst, subj, cur, len);
                        if (nb == 0) break;
                        cur += nb;
                        cnt++;
                        if (cnt == min_r) {
                            min_sp = cur;
                        }
                    }
                    if (cnt < min_r) {
                        goto backtrack;
                    }
                    if (mode == QUANT_GREEDY && cur > min_sp) {
                        size_t prev = cur - 1;
                        while (prev > min_sp && (subj[prev] & 0xC0) == 0x80) {
                            prev--;
                        }
                        if (vm_push_bt(vm, BT_REPEAT_GREEDY, pc + 1, prev, min_sp) != 0) {
                            return DG_PCRE2_ERROR_NOMEMORY;
                        }
                        vm->bt_stack[vm->bt_len - 1].is_utf = 1;
                    }
                    sp = cur;
                    pc++;
                    break;
                }

                /* Fast 1-byte mode (and ASCII OP_REPEAT_CHAR in UTF-8 mode) */
                {
                    size_t avail = len - sp;
                    size_t limit;
                    size_t cnt = 0;

                    if (avail < min_r) {
                        goto backtrack;
                    }
                    limit = (max_r < 0 || (size_t)max_r > avail) ? avail : (size_t)max_r;

                    if (mode == QUANT_LAZY) {
                        while (cnt < min_r) {
                            if (!re_repeat_byte_matches(re, inst, subj[sp + cnt])) {
                                goto backtrack;
                            }
                            cnt++;
                        }
                        if (cnt < limit && re_repeat_byte_matches(re, inst, subj[sp + cnt])) {
                            if (vm_push_bt(vm, BT_REPEAT_LAZY, pc, sp + cnt + 1, sp + limit) != 0) {
                                return DG_PCRE2_ERROR_NOMEMORY;
                            }
                        }
                        sp += cnt;
                        pc++;
                        break;
                    }

                    if (inst->op == OP_REPEAT_CHAR) {
                        if (inst->a2) {
                            unsigned char lch = re_lower_tbl[(unsigned char)inst->a1];
                            while (cnt < limit && re_lower_tbl[subj[sp + cnt]] == lch) {
                                cnt++;
                            }
                        } else {
                            unsigned char ch = (unsigned char)inst->a1;
                            while (cnt < limit && subj[sp + cnt] == ch) {
                                cnt++;
                            }
                        }
                    } else if (inst->op == OP_REPEAT_ANY) {
                        if (inst->a1) {
                            cnt = limit;
                        } else {
                            const unsigned char *nl = (const unsigned char *)memchr(subj + sp, '\n', limit);
                            cnt = (nl != NULL) ? (size_t)(nl - (subj + sp)) : limit;
                        }
                    } else {
                        const re_cclass *cls = &re->classes[(size_t)inst->a1];
                        while (cnt < limit && cls_test(cls, subj[sp + cnt])) {
                            cnt++;
                        }
                    }

                    if (cnt < min_r) {
                        goto backtrack;
                    }
                    if (mode == QUANT_GREEDY && cnt > min_r) {
                        if (vm_push_bt(vm, BT_REPEAT_GREEDY, pc + 1,
                                       sp + cnt - 1, sp + min_r) != 0) {
                            return DG_PCRE2_ERROR_NOMEMORY;
                        }
                    }
                    sp += cnt;
                    pc++;
                    break;
                }
            }

            case OP_JMP:
                pc = (int)inst->a1;
                break;

            case OP_SPLIT:
                if (vm_push_bt(vm, BT_NORMAL, inst->a2, sp, 0) != 0) {
                    return DG_PCRE2_ERROR_NOMEMORY;
                }
                pc = (int)inst->a1;
                break;

            case OP_SAVE_START:
                cap_open[inst->a1] = sp;
                pc++;
                break;

            case OP_SAVE_END:
                cap_start[inst->a1] = cap_open[inst->a1];
                cap_end[inst->a1] = sp;
                pc++;
                break;

            case OP_LOOP_INIT:
                loop_cnt[inst->a1] = 0;
                loop_last[inst->a1] = DG_PCRE2_UNSET;
                pc++;
                break;

            case OP_LOOP_TEST: {
                int slot = (int)inst->a1;
                size_t min_r = (size_t)inst->a2;
                int max_r = inst->a3;
                int mode = inst->a4;
                int body_pc = inst->a5;
                int exit_pc = inst->a6;
                size_t cnt = loop_cnt[slot];

                if (max_r >= 0 && cnt >= (size_t)max_r) {
                    pc = exit_pc;
                    break;
                }
                if (cnt < min_r) {
                    loop_last[slot] = sp;
                    pc = body_pc;
                    break;
                }
                if (mode == QUANT_GREEDY) {
                    if (vm_push_bt(vm, BT_NORMAL, exit_pc, sp, 0) != 0) {
                        return DG_PCRE2_ERROR_NOMEMORY;
                    }
                    loop_last[slot] = sp;
                    pc = body_pc;
                } else {
                    /* QUANT_LAZY */
                    loop_last[slot] = sp;
                    if (vm_push_bt(vm, BT_NORMAL, body_pc, sp, 0) != 0) {
                        return DG_PCRE2_ERROR_NOMEMORY;
                    }
                    pc = exit_pc;
                }
                break;
            }

            case OP_LOOP_NEXT: {
                int slot = (int)inst->a1;
                size_t min_r = (size_t)inst->a2;
                int loop_pc = inst->a4;
                int exit_pc = inst->a5;
                size_t cnt = ++loop_cnt[slot];

                /* Zero-length match progress guard beyond mandatory minimum */
                if (cnt > min_r && sp == loop_last[slot]) {
                    pc = exit_pc;
                    break;
                }
                pc = loop_pc;
                break;
            }

            case OP_ATOMIC_START:
                if (vm_push_bt(vm, BT_ATOMIC_MARK, -1, sp, 0) != 0) {
                    return DG_PCRE2_ERROR_NOMEMORY;
                }
                pc++;
                break;

            case OP_ATOMIC_END:
                while (vm->bt_len > base_bt) {
                    re_bt_frame *top = &vm->bt_stack[vm->bt_len - 1];
                    vm->bt_len--;
                    vm->state_len = top->state_offset;
                    if (top->kind == BT_ATOMIC_MARK) {
                        break;
                    }
                }
                pc++;
                break;

            case OP_LOOKAHEAD_POS:
            case OP_LOOKAHEAD_NEG: {
                size_t saved_bt;
                size_t saved_st;
                int rc;

                if (vm->cur_depth >= vm->max_depth) {
                    return DG_PCRE2_ERROR_DEPTHLIMIT;
                }
                saved_bt = vm->bt_len;
                saved_st = vm->state_len;

                if (vm_push_bt(vm, BT_ATOMIC_MARK, -1, sp, 0) != 0) {
                    return DG_PCRE2_ERROR_NOMEMORY;
                }
                vm->cur_depth++;
                rc = vm_exec(vm, (int)inst->a1, sp, 1, 0);
                vm->cur_depth--;
                if (rc < 0) {
                    return rc;
                }
                if (inst->op == OP_LOOKAHEAD_POS) {
                    if (rc == 1) {
                        vm->bt_len = saved_bt;
                        vm->state_len = saved_st;
                    } else {
                        vm_restore_frame(vm, &vm->bt_stack[saved_bt]);
                        vm->bt_len = saved_bt;
                        vm->state_len = saved_st;
                        goto backtrack;
                    }
                } else {
                    vm_restore_frame(vm, &vm->bt_stack[saved_bt]);
                    vm->bt_len = saved_bt;
                    vm->state_len = saved_st;
                    if (rc == 1) {
                        goto backtrack;
                    }
                }
                pc = inst->a2;
                break;
            }

            case OP_LOOKBEHIND_POS:
            case OP_LOOKBEHIND_NEG: {
                int min_lb = inst->a3;
                int max_lb = inst->a4;
                int k;
                int matched = 0;

                if (vm->cur_depth >= vm->max_depth) {
                    return DG_PCRE2_ERROR_DEPTHLIMIT;
                }

                for (k = min_lb; k <= max_lb; k++) {
                    if (sp >= (size_t)k) {
                        size_t try_sp = sp - (size_t)k;
                        size_t saved_bt;
                        size_t saved_st;
                        int rc;

                        if (utf && try_sp < len && (subj[try_sp] & 0xC0) == 0x80) {
                            continue; /* never start lookbehind mid-UTF-8 char */
                        }
                        saved_bt = vm->bt_len;
                        saved_st = vm->state_len;

                        if (vm_push_bt(vm, BT_ATOMIC_MARK, -1, sp, 0) != 0) {
                            return DG_PCRE2_ERROR_NOMEMORY;
                        }
                        vm->cur_depth++;
                        rc = vm_exec(vm, (int)inst->a1, try_sp, 2, sp);
                        vm->cur_depth--;
                        if (rc < 0) {
                            return rc;
                        }
                        if (rc == 1) {
                            if (inst->op == OP_LOOKBEHIND_NEG) {
                                vm_restore_frame(vm, &vm->bt_stack[saved_bt]);
                            }
                            vm->bt_len = saved_bt;
                            vm->state_len = saved_st;
                            matched = 1;
                            break;
                        }
                        vm_restore_frame(vm, &vm->bt_stack[saved_bt]);
                        vm->bt_len = saved_bt;
                        vm->state_len = saved_st;
                    }
                }

                if ((inst->op == OP_LOOKBEHIND_POS && !matched) ||
                    (inst->op == OP_LOOKBEHIND_NEG && matched)) {
                    goto backtrack;
                }
                pc = inst->a2;
                break;
            }
        }
        continue;

    backtrack:
        while (vm->bt_len > base_bt) {
            re_bt_frame *top = &vm->bt_stack[vm->bt_len - 1];

            if (top->kind == BT_ATOMIC_MARK) {
                vm->bt_len--;
                vm->state_len = top->state_offset;
                continue;
            }
            if (top->kind == BT_REPEAT_GREEDY) {
                vm_restore_frame(vm, top);
                sp = top->sp;
                pc = top->pc;
                if (top->sp > top->limit_sp) {
                    if (top->is_utf) {
                        size_t p = top->sp - 1;
                        while (p > top->limit_sp && (subj[p] & 0xC0) == 0x80) {
                            p--;
                        }
                        top->sp = p;
                    } else {
                        top->sp--;
                    }
                } else {
                    vm->bt_len--;
                    vm->state_len = top->state_offset;
                }
                goto resumed;
            }
            if (top->kind == BT_REPEAT_LAZY) {
                const re_inst *rinst = &re->code[top->pc];
                vm_restore_frame(vm, top);
                sp = top->sp;
                pc = top->pc + 1;
                if (top->is_utf) {
                    size_t nb = (top->sp < top->limit_sp)
                                ? re_repeat_utf8_matches(re, rinst, subj, top->sp, top->limit_sp)
                                : 0;
                    if (nb > 0) {
                        top->sp += nb;
                    } else {
                        vm->bt_len--;
                        vm->state_len = top->state_offset;
                    }
                } else if (top->sp < top->limit_sp &&
                           re_repeat_byte_matches(re, rinst, subj[top->sp])) {
                    top->sp++;
                } else {
                    vm->bt_len--;
                    vm->state_len = top->state_offset;
                }
                goto resumed;
            }
            /* BT_NORMAL */
            vm_restore_frame(vm, top);
            sp = top->sp;
            pc = top->pc;
            vm->bt_len--;
            vm->state_len = top->state_offset;
            goto resumed;
        }
        return 0;

    resumed:
        ;
    }
}

/* Executes search using an already-initialized VM (reusable across global loops) */
static int re_search_with_vm(re_vm *vm, size_t start_offset, dg_pcre2_uint32 exec_opts)
{
    const dg_pcre2_code *re = vm->re;
    const unsigned char *subj = vm->subj;
    size_t len = vm->len;
    int utf = (re->compile_opts & DG_PCRE2_UTF) ? 1 : 0;
    size_t max_start;
    size_t pos;
    int anchored;
    int use_dfa;
    int rc;

    if (start_offset > len) {
        return DG_PCRE2_ERROR_BADOFFSET;
    }
    if (utf && start_offset < len && (subj[start_offset] & 0xC0) == 0x80) {
        return DG_PCRE2_ERROR_BADUTFOFFSET;
    }
    if (len - start_offset < (size_t)re->min_match_len) {
        return 0;
    }

    vm->anchor_pos = start_offset;
    vm->exec_opts = exec_opts;
    vm->steps = 0;
    vm->cur_depth = 0;

    anchored = ((exec_opts | re->compile_opts) & DG_PCRE2_ANCHORED) ? 1 : 0;
    max_start = len - (size_t)re->min_match_len;

    if (anchored) {
        max_start = start_offset;
    } else if (re->is_start_anchored) {
        if (start_offset > 0) {
            return 0;
        }
        max_start = 0;
    }

    use_dfa = (re->dfa != NULL &&
               re->dfa->max_states > 0 &&
               !(exec_opts & DG_PCRE2_NO_DFA) &&
               !(exec_opts & (DG_PCRE2_NOTEMPTY | DG_PCRE2_NOTEMPTY_ATSTART))) ? 1 : 0;

    /* Fast Path A: Pure O(n) Lazy DFA when sub-captures are not required and match-end is exact */
    if (use_dfa && !vm->need_subcaps && re->dfa->exact_end) {
        size_t m_start = 0;
        size_t m_end = 0;
        int drc = re_dfa_search(re, subj, len, start_offset, exec_opts, 0, &m_start, &m_end);
        if (drc == 1) {
            size_t i;
            for (i = 0; i < vm->cap_words; i++) {
                vm->caps[i] = DG_PCRE2_UNSET;
            }
            vm->caps[0] = m_start;
            vm->caps[re->num_captures] = m_end;
            vm->match_start = m_start;
        }
        return drc;
    }

    /* Fast Path B: Unanchored prefixless search accelerated by single-pass Lazy DFA scan */
    if (use_dfa && !anchored && !re->is_start_anchored && re->prefix_len == 0) {
        size_t reset_pos = start_offset;
        size_t first_end = len;
        int drc = re_dfa_run_unanchored_scan(re, subj, len, start_offset, exec_opts,
                                             &reset_pos, &first_end);
        if (drc <= 0) {
            return drc;
        }
        if (reset_pos > start_offset) {
            start_offset = reset_pos;
        }
        if (first_end < max_start) {
            max_start = first_end;
        }
    }

    /* Enable automatic ReDoS fallback from VM -> Lazy DFA + PikeVM */
    vm->dfa_fallback_steps = use_dfa ? RE_VM_PIKE_THRESHOLD : 0;

    rc = 0;
    for (pos = start_offset; pos <= max_start; ) {
        /* Prefilter 1: literal prefix jump via memchr / tight caseless scan */
        if (!anchored && re->prefix_len > 0) {
            const unsigned char *pref = re->literals + re->prefix_off;
            size_t plen = re->prefix_len;

            if (pos + plen > len) {
                break;
            }
            if (!re->prefix_caseless) {
                const unsigned char *hit = (const unsigned char *)memchr(
                    subj + pos, (int)pref[0], (max_start - pos) + 1);
                if (hit == NULL) {
                    break;
                }
                pos = (size_t)(hit - subj);
                if (plen > 1) {
                    if (pos + plen > len) {
                        break;
                    }
                    if (memcmp(subj + pos + 1, pref + 1, plen - 1) != 0) {
                        pos += utf ? re_utf8_step(subj, len, pos) : 1;
                        continue;
                    }
                }
            } else {
                unsigned char p0 = pref[0];
                size_t k;
                int matched = 1;
                while (pos <= max_start && re_lower_tbl[subj[pos]] != p0) {
                    pos += utf ? re_utf8_step(subj, len, pos) : 1;
                }
                if (pos > max_start || pos + plen > len) {
                    break;
                }
                for (k = 1; k < plen; k++) {
                    if (re_lower_tbl[subj[pos + k]] != pref[k]) {
                        matched = 0;
                        break;
                    }
                }
                if (!matched) {
                    pos += utf ? re_utf8_step(subj, len, pos) : 1;
                    continue;
                }
            }
        }
        /* Prefilter 2: 256-bit start-byte bitmap scan */
        else if (!anchored && re->has_start_set) {
            while (pos <= max_start && !cls_bmp_test(&re->start_set, subj[pos])) {
                pos += utf ? re_utf8_step(subj, len, pos) : 1;
            }
            if (pos > max_start) {
                break;
            }
        }

        /* Reset capture slots and VM stacks for this candidate position */
        {
            size_t i;
            for (i = 0; i < vm->cap_words; i++) {
                vm->caps[i] = DG_PCRE2_UNSET;
            }
        }
        vm->bt_len = 0;
        vm->state_len = 0;
        vm->match_start = pos;

        rc = vm_exec(vm, 0, pos, 0, 0);
        if (rc == RE_VM_FALLBACK_DFA) {
            /* Catastrophic backtracking detected: finish in guaranteed linear time via Lazy DFA + PikeVM */
            size_t d_start = pos;
            size_t d_end = 0;
            int drc;

            if (anchored || re->is_start_anchored) {
                drc = re_dfa_run_anchored(re, subj, len, pos, exec_opts, 0, &d_end);
                d_start = pos;
            } else {
                drc = re_dfa_search(re, subj, len, pos, exec_opts, 0, &d_start, &d_end);
            }
            if (drc <= 0) {
                return drc;
            }
            if (!vm->need_subcaps && re->dfa->exact_end) {
                size_t i;
                for (i = 0; i < vm->cap_words; i++) {
                    vm->caps[i] = DG_PCRE2_UNSET;
                }
                vm->caps[0] = d_start;
                vm->caps[re->num_captures] = d_end;
                vm->match_start = d_start;
                return 1;
            }
            /* Extract exact PCRE2 leftmost-first captures in guaranteed O(n * m) via PikeVM */
            {
                size_t i;
                for (i = 0; i < vm->cap_words; i++) {
                    vm->caps[i] = DG_PCRE2_UNSET;
                }
                vm->match_start = d_start;
                return re_pikevm_exec(re, subj, len, d_start, vm->anchor_pos, exec_opts,
                                      vm->caps, vm->caps + re->num_captures);
            }
        }
        if (rc != 0) {
            break;
        }
        if (anchored) {
            break;
        }
        if (pos == max_start) {
            break;
        }
        pos += utf ? re_utf8_step(subj, len, pos) : 1;
    }

    return rc;
}

/****************************************************************************
 * PCRE2-compatible Context Management API
 ****************************************************************************/
dg_pcre2_general_context EXPORT *dg_pcre2_general_context_create(
    void *(*private_malloc)(dg_pcre2_size, void *),
    void (*private_free)(void *, void *),
    void *memory_data)
{
    re_alloc_fns a;
    dg_pcre2_general_context *ctx;

    a.malloc_fn = private_malloc;
    a.free_fn = private_free;
    a.mem_data = memory_data;

    ctx = (dg_pcre2_general_context *)re_ctx_malloc(&a, sizeof(dg_pcre2_general_context));
    if (ctx == NULL) {
        return NULL;
    }
    ctx->alloc = a;
    return ctx;
}

dg_pcre2_general_context EXPORT *dg_pcre2_general_context_copy(
    dg_pcre2_general_context *gcontext)
{
    if (gcontext == NULL) {
        return NULL;
    }
    return dg_pcre2_general_context_create(gcontext->alloc.malloc_fn,
                                           gcontext->alloc.free_fn,
                                           gcontext->alloc.mem_data);
}

void EXPORT dg_pcre2_general_context_free(dg_pcre2_general_context *gcontext)
{
    re_alloc_fns a;
    if (gcontext == NULL) {
        return;
    }
    a = gcontext->alloc;
    re_ctx_free(&a, gcontext);
}

dg_pcre2_compile_context EXPORT *dg_pcre2_compile_context_create(
    dg_pcre2_general_context *gcontext)
{
    re_alloc_fns a;
    dg_pcre2_compile_context *ctx;

    if (gcontext != NULL) {
        a = gcontext->alloc;
    } else {
        memset(&a, 0, sizeof(a));
    }
    ctx = (dg_pcre2_compile_context *)re_ctx_malloc(&a, sizeof(dg_pcre2_compile_context));
    if (ctx == NULL) {
        return NULL;
    }
    ctx->alloc = a;
    ctx->newline = DG_PCRE2_NEWLINE_LF;
    ctx->parens_nest_limit = REGEXP_DEFAULT_NEST_LIMIT;
    return ctx;
}

dg_pcre2_compile_context EXPORT *dg_pcre2_compile_context_copy(
    dg_pcre2_compile_context *ccontext)
{
    dg_pcre2_compile_context *copy;
    if (ccontext == NULL) {
        return NULL;
    }
    copy = (dg_pcre2_compile_context *)re_ctx_malloc(&ccontext->alloc,
                                                     sizeof(dg_pcre2_compile_context));
    if (copy == NULL) {
        return NULL;
    }
    *copy = *ccontext;
    return copy;
}

void EXPORT dg_pcre2_compile_context_free(dg_pcre2_compile_context *ccontext)
{
    re_alloc_fns a;
    if (ccontext == NULL) {
        return;
    }
    a = ccontext->alloc;
    re_ctx_free(&a, ccontext);
}

int EXPORT dg_pcre2_set_newline(dg_pcre2_compile_context *ccontext, dg_pcre2_uint32 value)
{
    if (ccontext == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (value < DG_PCRE2_NEWLINE_CR || value > DG_PCRE2_NEWLINE_ANYCRLF) {
        return DG_PCRE2_ERROR_BADDATA;
    }
    ccontext->newline = value;
    return 0;
}

int EXPORT dg_pcre2_set_parens_nest_limit(dg_pcre2_compile_context *ccontext,
                                          dg_pcre2_uint32 value)
{
    if (ccontext == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (value == 0) {
        return DG_PCRE2_ERROR_BADDATA;
    }
    ccontext->parens_nest_limit = value;
    return 0;
}

dg_pcre2_match_context EXPORT *dg_pcre2_match_context_create(
    dg_pcre2_general_context *gcontext)
{
    re_alloc_fns a;
    dg_pcre2_match_context *ctx;

    if (gcontext != NULL) {
        a = gcontext->alloc;
    } else {
        memset(&a, 0, sizeof(a));
    }
    ctx = (dg_pcre2_match_context *)re_ctx_malloc(&a, sizeof(dg_pcre2_match_context));
    if (ctx == NULL) {
        return NULL;
    }
    ctx->alloc = a;
    ctx->match_limit = (dg_pcre2_uint32)REGEXP_DEFAULT_STEP_LIMIT;
    ctx->depth_limit = REGEXP_DEFAULT_DEPTH_LIMIT;
    ctx->has_match_limit = 0;
    ctx->has_depth_limit = 0;
    return ctx;
}

dg_pcre2_match_context EXPORT *dg_pcre2_match_context_copy(
    dg_pcre2_match_context *mcontext)
{
    dg_pcre2_match_context *copy;
    if (mcontext == NULL) {
        return NULL;
    }
    copy = (dg_pcre2_match_context *)re_ctx_malloc(&mcontext->alloc,
                                                   sizeof(dg_pcre2_match_context));
    if (copy == NULL) {
        return NULL;
    }
    *copy = *mcontext;
    return copy;
}

void EXPORT dg_pcre2_match_context_free(dg_pcre2_match_context *mcontext)
{
    re_alloc_fns a;
    if (mcontext == NULL) {
        return;
    }
    a = mcontext->alloc;
    re_ctx_free(&a, mcontext);
}

int EXPORT dg_pcre2_set_match_limit(dg_pcre2_match_context *mcontext, dg_pcre2_uint32 value)
{
    if (mcontext == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    mcontext->match_limit = value;
    mcontext->has_match_limit = 1;
    return 0;
}

int EXPORT dg_pcre2_set_depth_limit(dg_pcre2_match_context *mcontext, dg_pcre2_uint32 value)
{
    if (mcontext == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    mcontext->depth_limit = value;
    mcontext->has_depth_limit = 1;
    return 0;
}

/****************************************************************************
 * PCRE2-compatible Pattern Compilation, Copy, Free, and Info API
 ****************************************************************************/
dg_pcre2_code EXPORT *dg_pcre2_compile(
    dg_pcre2_sptr pattern,
    dg_pcre2_size length,
    dg_pcre2_uint32 options,
    int *errorcode,
    dg_pcre2_size *erroroffset,
    dg_pcre2_compile_context *ccontext)
{
    re_compiler c;
    re_alloc_fns alloc;
    dg_pcre2_code *re;
    int root_ast;
    int i;

    if (errorcode != NULL) {
        *errorcode = DG_PCRE2_ERROR_NONE;
    }
    if (erroroffset != NULL) {
        *erroroffset = 0;
    }

    if (pattern == NULL) {
        if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_COMPILE_NULL;
        return NULL;
    }

    if (ccontext != NULL) {
        alloc = ccontext->alloc;
    } else {
        memset(&alloc, 0, sizeof(alloc));
    }

    re = (dg_pcre2_code *)re_ctx_malloc(&alloc, sizeof(dg_pcre2_code));
    if (re == NULL) {
        if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_HEAP_FAILED;
        return NULL;
    }
    memset(re, 0, sizeof(dg_pcre2_code));
    re->alloc = alloc;
    re->arg_opts = options;
    re->compile_opts = options;
    re->newline_mode = (ccontext != NULL) ? ccontext->newline : DG_PCRE2_NEWLINE_LF;
    re->max_steps = REGEXP_DEFAULT_STEP_LIMIT;

    memset(&c, 0, sizeof(c));
    c.pat = pattern;
    c.len = (length == DG_PCRE2_ZERO_TERMINATED) ? strlen((const char *)pattern) : length;
    c.pos = 0;
    c.flags = options;

    if ((options & DG_PCRE2_UTF) && !(options & DG_PCRE2_NO_UTF_CHECK)) {
        size_t bad_off = 0;
        if (dg_utf8_validate(c.pat, c.len, &bad_off) != 0) {
            if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_UTF8_ERR;
            if (erroroffset != NULL) *erroroffset = bad_off;
            dg_pcre2_code_free(re);
            return NULL;
        }
    }
    c.nest_limit = (ccontext != NULL && ccontext->parens_nest_limit > 0)
                   ? ccontext->parens_nest_limit
                   : REGEXP_DEFAULT_NEST_LIMIT;
    c.num_captures = 1; /* group 0 = full match */
    c.num_loops = 0;
    c.re = re;
    c.err_code = DG_PCRE2_ERROR_NONE;
    c.err_offset = 0;

    root_ast = re_parse_alternation(&c, 0);
    if (root_ast < 0) {
        if (errorcode != NULL) *errorcode = c.err_code;
        if (erroroffset != NULL) *erroroffset = c.err_offset;
        g_dg_alloc.free_fn(c.nodes);
        g_dg_alloc.free_fn(c.class_ht);
        dg_pcre2_code_free(re);
        return NULL;
    }

    /* Validate all backreferences now that total capture count is known */
    for (i = 0; i < c.node_len; i++) {
        if (c.nodes[i].kind == AST_BACKREF) {
            if (c.nodes[i].val <= 0 || c.nodes[i].val >= c.num_captures) {
                if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN;
                if (erroroffset != NULL) *erroroffset = c.nodes[i].pat_offset;
                g_dg_alloc.free_fn(c.nodes);
                g_dg_alloc.free_fn(c.class_ht);
                dg_pcre2_code_free(re);
                return NULL;
            }
        }
    }

    re->num_captures = c.num_captures;
    re->compile_opts = c.flags;

    /* Compute search prefilter metadata (anchor, min length, prefix, start-set) */
    re->is_start_anchored = re_is_anchored_start(&c, root_ast, 0);
    re->min_match_len = (dg_pcre2_uint32)re_calc_min_len(&c, root_ast, 0);

    {
        unsigned char pref_buf[64];
        size_t pref_len = 0;
        int cl_set = 0;
        int cl_val = 0;

        re_extract_prefix(&c, root_ast, pref_buf, &pref_len, sizeof(pref_buf),
                          &cl_set, &cl_val, 0);
        if (pref_len > 0) {
            if (re_append_literal(re, pref_buf, pref_len, &re->prefix_off) != 0) {
                if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_HEAP_FAILED;
                g_dg_alloc.free_fn(c.nodes);
                g_dg_alloc.free_fn(c.class_ht);
                dg_pcre2_code_free(re);
                return NULL;
            }
            re->prefix_len = pref_len;
            re->prefix_caseless = cl_val;
        }
    }

    {
        re_cclass_bmp start_cls;
        int can_empty;
        int all_set = 1;
        int b;

        memset(&start_cls, 0, sizeof(start_cls));
        can_empty = re_analyze_start_set(&c, root_ast, &start_cls, 0);
        if (!can_empty) {
            for (b = 0; b < 32; b++) {
                if (start_cls.bits[b] != 0xFF) {
                    all_set = 0;
                    break;
                }
            }
            if (!all_set) {
                re->start_set = start_cls;
                re->has_start_set = 1;
            }
        }
    }

    /* Emit bytecode */
    if (re_emit(re, OP_SAVE_START, 0, 0, 0, 0, 0, 0) < 0 ||
        re_emit_ast(&c, root_ast, 0) != 0 ||
        re_emit(re, OP_SAVE_END, 0, 0, 0, 0, 0, 0) < 0 ||
        re_emit(re, OP_MATCH, 0, 0, 0, 0, 0, 0) < 0) {
        if (errorcode != NULL) {
            *errorcode = (c.err_code != DG_PCRE2_ERROR_NONE)
                         ? c.err_code : DG_PCRE2_ERROR_HEAP_FAILED;
        }
        if (erroroffset != NULL) *erroroffset = c.err_offset;
        g_dg_alloc.free_fn(c.nodes);
        g_dg_alloc.free_fn(c.class_ht);
        dg_pcre2_code_free(re);
        return NULL;
    }

    re->num_loops = c.num_loops;

    if (re_build_pcre2_nametable(re) != 0) {
        if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_HEAP_FAILED;
        g_dg_alloc.free_fn(c.nodes);
        g_dg_alloc.free_fn(c.class_ht);
        dg_pcre2_code_free(re);
        return NULL;
    }

    /* Compile Thompson NFA for the on-the-fly Lazy DFA engine (best-effort; falls back to VM) */
    re_dfa_build(&c, root_ast, re);

    g_dg_alloc.free_fn(c.nodes);
    g_dg_alloc.free_fn(c.class_ht);
    return re;
}

dg_pcre2_code EXPORT *dg_pcre2_code_copy(const dg_pcre2_code *code)
{
    dg_pcre2_code *copy;

    if (code == NULL) {
        return NULL;
    }
    copy = (dg_pcre2_code *)re_ctx_malloc(&code->alloc, sizeof(dg_pcre2_code));
    if (copy == NULL) {
        return NULL;
    }
    *copy = *code;
    copy->code = NULL;
    copy->classes = NULL;
    copy->literals = NULL;
    copy->names = NULL;
    copy->name_ht = NULL;
    copy->name_table = NULL;
    copy->dfa = NULL;

    if (code->code_len > 0) {
        copy->code = (re_inst *)g_dg_alloc.malloc_fn(code->code_len * sizeof(re_inst));
        if (copy->code == NULL) goto fail;
        memcpy(copy->code, code->code, code->code_len * sizeof(re_inst));
        copy->code_cap = code->code_len;
    }
    if (code->class_len > 0) {
        size_t ci;
        copy->classes = (re_cclass *)g_dg_alloc.calloc_fn(code->class_len, sizeof(re_cclass));
        if (copy->classes == NULL) goto fail;
        copy->class_cap = code->class_len;
        copy->class_len = code->class_len;
        for (ci = 0; ci < code->class_len; ci++) {
            memcpy(copy->classes[ci].bits, code->classes[ci].bits, 32);
            if (code->classes[ci].range_len > 0 && code->classes[ci].ranges != NULL) {
                size_t rb = code->classes[ci].range_len * sizeof(re_cp_range);
                copy->classes[ci].ranges = (re_cp_range *)g_dg_alloc.malloc_fn(rb);
                if (copy->classes[ci].ranges == NULL) goto fail;
                memcpy(copy->classes[ci].ranges, code->classes[ci].ranges, rb);
                copy->classes[ci].range_len = code->classes[ci].range_len;
                copy->classes[ci].range_cap = code->classes[ci].range_len;
            }
        }
    }
    if (code->lit_len > 0) {
        copy->literals = (unsigned char *)g_dg_alloc.malloc_fn(code->lit_len);
        if (copy->literals == NULL) goto fail;
        memcpy(copy->literals, code->literals, code->lit_len);
        copy->lit_cap = code->lit_len;
    }
    if (code->name_len > 0) {
        copy->names = (re_named_group *)g_dg_alloc.malloc_fn(code->name_len * sizeof(re_named_group));
        if (copy->names == NULL) goto fail;
        memcpy(copy->names, code->names, code->name_len * sizeof(re_named_group));
        copy->name_cap = code->name_len;
    }
    if (code->name_ht_cap > 0 && code->name_ht != NULL) {
        copy->name_ht = (int *)g_dg_alloc.malloc_fn(code->name_ht_cap * sizeof(int));
        if (copy->name_ht == NULL) goto fail;
        memcpy(copy->name_ht, code->name_ht, code->name_ht_cap * sizeof(int));
    }
    if (code->name_table != NULL && code->name_len > 0 && code->name_entry_size > 0) {
        size_t nt_bytes = code->name_len * (size_t)code->name_entry_size;
        copy->name_table = (unsigned char *)g_dg_alloc.malloc_fn(nt_bytes);
        if (copy->name_table == NULL) goto fail;
        memcpy(copy->name_table, code->name_table, nt_bytes);
    }
    if (code->dfa != NULL) {
        copy->dfa = re_dfa_copy(code->dfa);
        if (copy->dfa == NULL) goto fail;
    }

    return copy;

fail:
    dg_pcre2_code_free(copy);
    return NULL;
}

void EXPORT dg_pcre2_code_free(dg_pcre2_code *code)
{
    re_alloc_fns a;
    size_t i;
    if (code == NULL) {
        return;
    }
    a = code->alloc;
    if (code->classes != NULL) {
        for (i = 0; i < code->class_len; i++) {
            g_dg_alloc.free_fn(code->classes[i].ranges);
        }
        g_dg_alloc.free_fn(code->classes);
    }
    g_dg_alloc.free_fn(code->code);
    g_dg_alloc.free_fn(code->literals);
    g_dg_alloc.free_fn(code->names);
    g_dg_alloc.free_fn(code->name_ht);
    g_dg_alloc.free_fn(code->name_table);
    re_dfa_free(code->dfa);
    re_ctx_free(&a, code);
}

int EXPORT dg_pcre2_pattern_info(const dg_pcre2_code *code, dg_pcre2_uint32 what, void *where)
{
    if (code == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }

    if (where == NULL) {
        switch (what) {
            case DG_PCRE2_INFO_ALLOPTIONS:
            case DG_PCRE2_INFO_ARGOPTIONS:
            case DG_PCRE2_INFO_CAPTURECOUNT:
            case DG_PCRE2_INFO_MAXLOOKBEHIND:
            case DG_PCRE2_INFO_MINLENGTH:
            case DG_PCRE2_INFO_NAMECOUNT:
            case DG_PCRE2_INFO_NAMEENTRYSIZE:
            case DG_PCRE2_INFO_DFA_ELIGIBLE:
            case DG_PCRE2_INFO_DFA_STATES:
                return (int)sizeof(dg_pcre2_uint32);
            case DG_PCRE2_INFO_NAMETABLE:
                return (int)sizeof(dg_pcre2_sptr);
            case DG_PCRE2_INFO_SIZE:
                return (int)sizeof(size_t);
            default:
                return DG_PCRE2_ERROR_BADOPTION;
        }
    }

    switch (what) {
        case DG_PCRE2_INFO_ALLOPTIONS:
            *(dg_pcre2_uint32 *)where = code->compile_opts;
            return 0;
        case DG_PCRE2_INFO_ARGOPTIONS:
            *(dg_pcre2_uint32 *)where = code->arg_opts;
            return 0;
        case DG_PCRE2_INFO_CAPTURECOUNT:
            *(dg_pcre2_uint32 *)where = (dg_pcre2_uint32)(code->num_captures - 1);
            return 0;
        case DG_PCRE2_INFO_MAXLOOKBEHIND:
            *(dg_pcre2_uint32 *)where = code->max_lookbehind;
            return 0;
        case DG_PCRE2_INFO_MINLENGTH:
            *(dg_pcre2_uint32 *)where = code->min_match_len;
            return 0;
        case DG_PCRE2_INFO_NAMECOUNT:
            *(dg_pcre2_uint32 *)where = (dg_pcre2_uint32)code->name_len;
            return 0;
        case DG_PCRE2_INFO_NAMEENTRYSIZE:
            *(dg_pcre2_uint32 *)where = code->name_entry_size;
            return 0;
        case DG_PCRE2_INFO_NAMETABLE:
            *(dg_pcre2_sptr *)where = code->name_table;
            return 0;
        case DG_PCRE2_INFO_SIZE: {
            size_t sz = sizeof(dg_pcre2_code) +
                        code->code_len * sizeof(re_inst) +
                        code->class_len * sizeof(re_cclass) +
                        code->lit_len +
                        code->name_len * sizeof(re_named_group);
            if (code->dfa != NULL) {
                sz += sizeof(re_dfa_engine) +
                      (size_t)code->dfa->fwd.len * sizeof(re_nfa_inst);
                if (code->dfa->cache != NULL) {
                    sz += sizeof(re_dfa_cache) +
                          (size_t)code->dfa->cache->state_cap * sizeof(re_dfa_state) +
                          code->dfa->cache->bitset_cap * sizeof(unsigned long) +
                          code->dfa->cache->ht_cap * sizeof(int);
                }
            }
            *(size_t *)where = sz;
            return 0;
        }
        case DG_PCRE2_INFO_DFA_ELIGIBLE:
            *(dg_pcre2_uint32 *)where = (code->dfa != NULL && code->dfa->max_states > 0) ? 1U : 0U;
            return 0;
        case DG_PCRE2_INFO_DFA_STATES:
            *(dg_pcre2_uint32 *)where = (code->dfa != NULL && code->dfa->cache != NULL &&
                                         code->dfa->cache->state_len >= 2)
                                        ? (dg_pcre2_uint32)(code->dfa->cache->state_len - 2)
                                        : 0U;
            return 0;
        default:
            return DG_PCRE2_ERROR_BADOPTION;
    }
}

/****************************************************************************
 * PCRE2-compatible Match Data & Match Execution API
 ****************************************************************************/
dg_pcre2_match_data EXPORT *dg_pcre2_match_data_create(
    dg_pcre2_uint32 ovecsize,
    dg_pcre2_general_context *gcontext)
{
    re_alloc_fns a;
    dg_pcre2_match_data *md;
    size_t i;

    if (ovecsize == 0) {
        ovecsize = 1;
    }
    if (ovecsize > 65535U) {
        ovecsize = 65535U;
    }

    if (gcontext != NULL) {
        a = gcontext->alloc;
    } else {
        memset(&a, 0, sizeof(a));
    }

    md = (dg_pcre2_match_data *)re_ctx_malloc(&a, sizeof(dg_pcre2_match_data));
    if (md == NULL) {
        return NULL;
    }
    memset(md, 0, sizeof(dg_pcre2_match_data));
    md->alloc = a;
    md->ovec_count = ovecsize;
    md->startchar = DG_PCRE2_UNSET;
    md->last_rc = DG_PCRE2_ERROR_NOMATCH;

    md->ovector = (dg_pcre2_size *)re_ctx_malloc(&a, (size_t)ovecsize * 2 * sizeof(dg_pcre2_size));
    if (md->ovector == NULL) {
        re_ctx_free(&a, md);
        return NULL;
    }
    for (i = 0; i < (size_t)ovecsize * 2; i++) {
        md->ovector[i] = DG_PCRE2_UNSET;
    }
    return md;
}

dg_pcre2_match_data EXPORT *dg_pcre2_match_data_create_from_pattern(
    const dg_pcre2_code *code,
    dg_pcre2_general_context *gcontext)
{
    if (code == NULL) {
        return NULL;
    }
    return dg_pcre2_match_data_create((dg_pcre2_uint32)code->num_captures, gcontext);
}

void EXPORT dg_pcre2_match_data_free(dg_pcre2_match_data *match_data)
{
    re_alloc_fns a;
    if (match_data == NULL) {
        return;
    }
    a = match_data->alloc;
    re_ctx_free(&a, match_data->copied_subject);
    re_ctx_free(&a, match_data->ovector);
    re_ctx_free(&a, match_data);
}

dg_pcre2_size EXPORT *dg_pcre2_get_ovector_pointer(dg_pcre2_match_data *match_data)
{
    return (match_data != NULL) ? match_data->ovector : NULL;
}

dg_pcre2_uint32 EXPORT dg_pcre2_get_ovector_count(dg_pcre2_match_data *match_data)
{
    return (match_data != NULL) ? match_data->ovec_count : 0;
}

dg_pcre2_size EXPORT dg_pcre2_get_startchar(dg_pcre2_match_data *match_data)
{
    return (match_data != NULL) ? match_data->startchar : DG_PCRE2_UNSET;
}

static int re_populate_match_data(dg_pcre2_match_data *md, const re_vm *vm,
                                  const unsigned char *subject, size_t len,
                                  dg_pcre2_uint32 options)
{
    int i;
    int highest_set = 0;
    int ncap = vm->re->num_captures;
    size_t *cap_start = vm->caps;
    size_t *cap_end = vm->caps + ncap;

    if (md->copied_subject != NULL) {
        re_ctx_free(&md->alloc, md->copied_subject);
        md->copied_subject = NULL;
    }
    if (options & DG_PCRE2_COPY_MATCHED_SUBJECT) {
        md->copied_subject = (unsigned char *)re_ctx_malloc(&md->alloc, len + 1);
        if (md->copied_subject == NULL) {
            return DG_PCRE2_ERROR_NOMEMORY;
        }
        if (len > 0) {
            memcpy(md->copied_subject, subject, len);
        }
        md->copied_subject[len] = '\0';
        md->subject = md->copied_subject;
    } else {
        md->subject = subject;
    }

    md->code = vm->re;
    md->subject_len = len;
    md->startchar = vm->match_start;

    for (i = 0; i < (int)md->ovec_count * 2; i++) {
        md->ovector[i] = DG_PCRE2_UNSET;
    }
    for (i = 0; i < ncap; i++) {
        if (cap_start[i] != DG_PCRE2_UNSET && cap_end[i] != DG_PCRE2_UNSET) {
            highest_set = i;
        }
        if ((dg_pcre2_uint32)i < md->ovec_count) {
            md->ovector[i * 2] = cap_start[i];
            md->ovector[i * 2 + 1] = cap_end[i];
        }
    }

    md->last_rc = ((dg_pcre2_uint32)(highest_set + 1) > md->ovec_count) ? 0 : (highest_set + 1);
    return md->last_rc;
}

int EXPORT dg_pcre2_match(
    const dg_pcre2_code *code,
    dg_pcre2_sptr subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data *match_data,
    dg_pcre2_match_context *mcontext)
{
    re_vm vm;
    size_t len;
    int rc;

    if (code == NULL || subject == NULL || match_data == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }

    len = (length == DG_PCRE2_ZERO_TERMINATED) ? strlen((const char *)subject) : length;
    if (startoffset > len) {
        match_data->last_rc = DG_PCRE2_ERROR_BADOFFSET;
        return DG_PCRE2_ERROR_BADOFFSET;
    }
    if ((code->compile_opts & DG_PCRE2_UTF) && !(options & DG_PCRE2_NO_UTF_CHECK)) {
        if (dg_utf8_validate(subject, len, NULL) != 0) {
            match_data->last_rc = DG_PCRE2_ERROR_UTF8_ERR;
            return DG_PCRE2_ERROR_UTF8_ERR;
        }
    }
    if ((code->compile_opts & DG_PCRE2_UTF) && startoffset < len &&
        (subject[startoffset] & 0xC0) == 0x80) {
        match_data->last_rc = DG_PCRE2_ERROR_BADUTFOFFSET;
        return DG_PCRE2_ERROR_BADUTFOFFSET;
    }

    if (vm_init(&vm, code, subject, len, startoffset, options, mcontext) != 0) {
        match_data->last_rc = DG_PCRE2_ERROR_NOMEMORY;
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    vm.need_subcaps = (code->num_captures > 1 && match_data->ovec_count > 1) ? 1 : 0;

    rc = re_search_with_vm(&vm, startoffset, options);
    if (rc == 1) {
        rc = re_populate_match_data(match_data, &vm, subject, len, options);
    } else if (rc == 0) {
        match_data->last_rc = DG_PCRE2_ERROR_NOMATCH;
        rc = DG_PCRE2_ERROR_NOMATCH;
    } else {
        match_data->last_rc = rc;
    }

    vm_free(&vm);
    return rc;
}

int EXPORT dg_pcre2_dfa_match(
    const dg_pcre2_code *code,
    dg_pcre2_sptr subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data *match_data,
    dg_pcre2_match_context *mcontext,
    int *workspace,
    dg_pcre2_size wscount)
{
    size_t len;
    size_t m_start = 0;
    size_t m_end = 0;
    int shortest;
    int rc;

    (void)workspace;
    (void)wscount;

    if (code == NULL || subject == NULL || match_data == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }

    len = (length == DG_PCRE2_ZERO_TERMINATED) ? strlen((const char *)subject) : length;
    if (startoffset > len) {
        match_data->last_rc = DG_PCRE2_ERROR_BADOFFSET;
        return DG_PCRE2_ERROR_BADOFFSET;
    }

    /* Fall back cleanly to bytecode VM if pattern uses non-regular features or DFA disabled */
    if (code->dfa == NULL || code->dfa->max_states == 0 ||
        (options & (DG_PCRE2_NO_DFA | DG_PCRE2_NOTEMPTY | DG_PCRE2_NOTEMPTY_ATSTART))) {
        return dg_pcre2_match(code, subject, len, startoffset, options, match_data, mcontext);
    }

    shortest = (options & DG_PCRE2_DFA_SHORTEST) ? 1 : 0;
    rc = re_dfa_search(code, subject, len, startoffset, options, shortest, &m_start, &m_end);
    if (rc < 0) {
        match_data->last_rc = rc;
        return rc;
    }
    if (rc == 0) {
        match_data->last_rc = DG_PCRE2_ERROR_NOMATCH;
        return DG_PCRE2_ERROR_NOMATCH;
    }

    if (match_data->copied_subject != NULL) {
        re_ctx_free(&match_data->alloc, match_data->copied_subject);
        match_data->copied_subject = NULL;
    }
    if (options & DG_PCRE2_COPY_MATCHED_SUBJECT) {
        match_data->copied_subject = (unsigned char *)re_ctx_malloc(&match_data->alloc, len + 1);
        if (match_data->copied_subject == NULL) {
            match_data->last_rc = DG_PCRE2_ERROR_NOMEMORY;
            return DG_PCRE2_ERROR_NOMEMORY;
        }
        if (len > 0) {
            memcpy(match_data->copied_subject, subject, len);
        }
        match_data->copied_subject[len] = '\0';
        match_data->subject = match_data->copied_subject;
    } else {
        match_data->subject = subject;
    }

    match_data->code = code;
    match_data->subject_len = len;
    match_data->startchar = m_start;
    {
        dg_pcre2_uint32 i;
        for (i = 0; i < match_data->ovec_count * 2; i++) {
            match_data->ovector[i] = DG_PCRE2_UNSET;
        }
    }
    if (match_data->ovec_count >= 1) {
        match_data->ovector[0] = m_start;
        match_data->ovector[1] = m_end;
        match_data->last_rc = 1;
    } else {
        match_data->last_rc = 0;
    }
    return match_data->last_rc;
}

/****************************************************************************
 * PCRE2-compatible Substring Extraction API
 ****************************************************************************/
int EXPORT dg_pcre2_substring_number_from_name(const dg_pcre2_code *code, dg_pcre2_sptr name)
{
    int head;

    if (code == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    head = re_find_name_head(code, (const char *)name, strlen((const char *)name));
    if (head < 0) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    if (code->names[head].next_same >= 0) {
        return DG_PCRE2_ERROR_NOUNIQUESUBSTRING;
    }
    return code->names[head].group_idx;
}

static int re_resolve_named_in_match(const dg_pcre2_match_data *md, const char *name,
                                     size_t name_len)
{
    int idx;
    int first_group;

    if (md == NULL || md->code == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    idx = re_find_name_head(md->code, name, name_len);
    if (idx < 0) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    first_group = md->code->names[idx].group_idx;

    /* For DUPNAMES, return the first participating (set) group matching `name` */
    while (idx >= 0) {
        int g = md->code->names[idx].group_idx;
        if ((dg_pcre2_uint32)g < md->ovec_count &&
            md->ovector[g * 2] != DG_PCRE2_UNSET &&
            md->ovector[g * 2 + 1] != DG_PCRE2_UNSET) {
            return g;
        }
        idx = md->code->names[idx].next_same;
    }
    return first_group;
}

int EXPORT dg_pcre2_substring_length_bynumber(
    dg_pcre2_match_data *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_size *length)
{
    dg_pcre2_size s;
    dg_pcre2_size e;

    if (match_data == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (match_data->last_rc < 0) {
        return match_data->last_rc;
    }
    if (number >= match_data->ovec_count) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    s = match_data->ovector[number * 2];
    e = match_data->ovector[number * 2 + 1];
    if (s == DG_PCRE2_UNSET || e == DG_PCRE2_UNSET || e < s) {
        return DG_PCRE2_ERROR_UNSET;
    }
    if (length != NULL) {
        *length = e - s;
    }
    return 0;
}

int EXPORT dg_pcre2_substring_length_byname(
    dg_pcre2_match_data *match_data,
    dg_pcre2_sptr name,
    dg_pcre2_size *length)
{
    int g;
    if (match_data == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    g = re_resolve_named_in_match(match_data, (const char *)name, strlen((const char *)name));
    if (g < 0) {
        return g;
    }
    return dg_pcre2_substring_length_bynumber(match_data, (dg_pcre2_uint32)g, length);
}

int EXPORT dg_pcre2_substring_copy_bynumber(
    dg_pcre2_match_data *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar *buffer,
    dg_pcre2_size *bufflen)
{
    dg_pcre2_size s;
    dg_pcre2_size e;
    dg_pcre2_size slen;

    if (match_data == NULL || buffer == NULL || bufflen == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (match_data->last_rc < 0) {
        return match_data->last_rc;
    }
    if (match_data->subject == NULL) {
        return DG_PCRE2_ERROR_UNAVAILABLE;
    }
    if (number >= match_data->ovec_count) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    s = match_data->ovector[number * 2];
    e = match_data->ovector[number * 2 + 1];
    if (s == DG_PCRE2_UNSET || e == DG_PCRE2_UNSET || e < s) {
        return DG_PCRE2_ERROR_UNSET;
    }
    slen = e - s;
    if (*bufflen < slen + 1) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    if (slen > 0) {
        memcpy(buffer, match_data->subject + s, slen);
    }
    buffer[slen] = '\0';
    *bufflen = slen;
    return 0;
}

int EXPORT dg_pcre2_substring_copy_byname(
    dg_pcre2_match_data *match_data,
    dg_pcre2_sptr name,
    dg_pcre2_uchar *buffer,
    dg_pcre2_size *bufflen)
{
    int g;
    if (match_data == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    g = re_resolve_named_in_match(match_data, (const char *)name, strlen((const char *)name));
    if (g < 0) {
        return g;
    }
    return dg_pcre2_substring_copy_bynumber(match_data, (dg_pcre2_uint32)g, buffer, bufflen);
}

int EXPORT dg_pcre2_substring_get_bynumber(
    dg_pcre2_match_data *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar **bufferptr,
    dg_pcre2_size *bufflen)
{
    dg_pcre2_size slen = 0;
    dg_pcre2_size cap;
    dg_pcre2_uchar *buf;
    int rc;

    if (match_data == NULL || bufferptr == NULL || bufflen == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    rc = dg_pcre2_substring_length_bynumber(match_data, number, &slen);
    if (rc < 0) {
        return rc;
    }
    buf = (dg_pcre2_uchar *)g_dg_alloc.malloc_fn(slen + 1);
    if (buf == NULL) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    cap = slen + 1;
    rc = dg_pcre2_substring_copy_bynumber(match_data, number, buf, &cap);
    if (rc < 0) {
        g_dg_alloc.free_fn(buf);
        return rc;
    }
    *bufferptr = buf;
    *bufflen = cap;
    return 0;
}

int EXPORT dg_pcre2_substring_get_byname(
    dg_pcre2_match_data *match_data,
    dg_pcre2_sptr name,
    dg_pcre2_uchar **bufferptr,
    dg_pcre2_size *bufflen)
{
    int g;
    if (match_data == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    g = re_resolve_named_in_match(match_data, (const char *)name, strlen((const char *)name));
    if (g < 0) {
        return g;
    }
    return dg_pcre2_substring_get_bynumber(match_data, (dg_pcre2_uint32)g, bufferptr, bufflen);
}

void EXPORT dg_pcre2_substring_free(dg_pcre2_uchar *buffer)
{
    g_dg_alloc.free_fn(buffer);
}

/****************************************************************************
 * Output buffer & PCRE2-compatible substitution engine
 ****************************************************************************/
typedef struct re_outbuf {
    unsigned char *data;
    size_t len;
    size_t cap;
    int fixed;      /* 1 = caller-provided fixed buffer (dg_pcre2_substitute) */
    int overflow;   /* 1 = fixed buffer exceeded; len still tracks needed size */
} re_outbuf;

static int ob_init_dyn(re_outbuf *ob, size_t init_cap)
{
    if (init_cap < 16) {
        init_cap = 16;
    }
    ob->data = (unsigned char *)g_dg_alloc.malloc_fn(init_cap);
    if (ob->data == NULL) {
        ob->len = 0;
        ob->cap = 0;
        return -1;
    }
    ob->data[0] = '\0';
    ob->len = 0;
    ob->cap = init_cap;
    ob->fixed = 0;
    ob->overflow = 0;
    return 0;
}

static int ob_append_mem(re_outbuf *ob, const unsigned char *src, size_t n)
{
    if (n == 0) {
        return 0;
    }
    if (ob->fixed) {
        if (!ob->overflow && ob->data != NULL && ob->len + n + 1 <= ob->cap) {
            memcpy(ob->data + ob->len, src, n);
        } else {
            ob->overflow = 1;
        }
        ob->len += n;
        return 0;
    }
    if (ob->len + n + 1 > ob->cap) {
        unsigned char *nd = (unsigned char *)re_grow_array(ob->data, 1,
                                                           &ob->cap, ob->len + n + 1);
        if (nd == NULL) {
            return -1;
        }
        ob->data = nd;
    }
    memcpy(ob->data + ob->len, src, n);
    ob->len += n;
    ob->data[ob->len] = '\0';
    return 0;
}

static int ob_append_byte(re_outbuf *ob, unsigned char ch)
{
    return ob_append_mem(ob, &ch, 1);
}

static int ob_append_group_ov(re_outbuf *ob, const dg_pcre2_size *ov,
                              dg_pcre2_uint32 ovec_cnt,
                              const unsigned char *subject,
                              int group, dg_pcre2_uint32 opts)
{
    if (group < 0 || (dg_pcre2_uint32)group >= ovec_cnt) {
        if (opts & DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET) {
            if (opts & DG_PCRE2_SUBSTITUTE_UNSET_EMPTY) {
                return 0;
            }
            return DG_PCRE2_ERROR_UNSET;
        }
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    if (ov[group * 2] == DG_PCRE2_UNSET || ov[group * 2 + 1] == DG_PCRE2_UNSET) {
        if (opts & DG_PCRE2_SUBSTITUTE_UNSET_EMPTY) {
            return 0;
        }
        return DG_PCRE2_ERROR_UNSET;
    }
    if (ob_append_mem(ob, subject + ov[group * 2],
                      ov[group * 2 + 1] - ov[group * 2]) != 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    return 0;
}

static int re_expand_replacement(re_outbuf *ob,
                                 const dg_pcre2_code *re,
                                 const dg_pcre2_size *ov,
                                 dg_pcre2_uint32 ovec_cnt,
                                 const unsigned char *subject, size_t subj_len,
                                 const unsigned char *repl, size_t repl_len,
                                 dg_pcre2_uint32 opts)
{
    size_t i = 0;
    int rc;

    if (opts & DG_PCRE2_SUBSTITUTE_LITERAL) {
        return (ob_append_mem(ob, repl, repl_len) == 0) ? 0 : DG_PCRE2_ERROR_NOMEMORY;
    }

    while (i < repl_len) {
        unsigned char ch = repl[i];

        if ((opts & DG_PCRE2_SUBSTITUTE_EXTENDED) && ch == '\\' && i + 1 < repl_len) {
            unsigned char nx = repl[i + 1];
            if (nx >= '1' && nx <= '9') {
                rc = ob_append_group_ov(ob, ov, ovec_cnt, subject, (int)(nx - '0'), opts);
                if (rc != 0) return rc;
                i += 2;
                continue;
            }
            switch (nx) {
                case 'n':  if (ob_append_byte(ob, '\n') != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case 'r':  if (ob_append_byte(ob, '\r') != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case 't':  if (ob_append_byte(ob, '\t') != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case 'f':  if (ob_append_byte(ob, '\f') != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case 'v':  if (ob_append_byte(ob, '\v') != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case 'a':  if (ob_append_byte(ob, 0x07) != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case 'e':  if (ob_append_byte(ob, 0x1B) != 0) return DG_PCRE2_ERROR_NOMEMORY; i += 2; continue;
                case '\\':
                case '$':
                    if (ob_append_byte(ob, nx) != 0) return DG_PCRE2_ERROR_NOMEMORY;
                    i += 2;
                    continue;
                default:
                    break;
            }
        }

        if (ch == '$' && i + 1 < repl_len) {
            unsigned char nx = repl[i + 1];

            if (nx == '$') {
                if (ob_append_byte(ob, '$') != 0) return DG_PCRE2_ERROR_NOMEMORY;
                i += 2;
                continue;
            }
            if (nx == '&') {
                rc = ob_append_group_ov(ob, ov, ovec_cnt, subject, 0, opts);
                if (rc != 0) return rc;
                i += 2;
                continue;
            }
            if (nx == '`') {
                if (ob_append_mem(ob, subject, ov[0]) != 0) return DG_PCRE2_ERROR_NOMEMORY;
                i += 2;
                continue;
            }
            if (nx == '\'') {
                if (ob_append_mem(ob, subject + ov[1], subj_len - ov[1]) != 0) {
                    return DG_PCRE2_ERROR_NOMEMORY;
                }
                i += 2;
                continue;
            }
            if (nx >= '0' && nx <= '9') {
                int g = (int)(nx - '0');
                i += 2;
                if (i < repl_len && RE_IS_DIGIT(repl[i])) {
                    int g2 = g * 10 + (int)(repl[i] - '0');
                    if ((dg_pcre2_uint32)g2 < ovec_cnt) {
                        g = g2;
                        i++;
                    }
                }
                rc = ob_append_group_ov(ob, ov, ovec_cnt, subject, g, opts);
                if (rc != 0) return rc;
                continue;
            }
            /* ${1}, ${name}, or $+{name} */
            if (nx == '{' || (nx == '+' && i + 2 < repl_len && repl[i + 2] == '{')) {
                size_t b_start = (nx == '{') ? (i + 2) : (i + 3);
                size_t b_end = b_start;
                while (b_end < repl_len && repl[b_end] != '}') {
                    b_end++;
                }
                if (b_end >= repl_len || repl[b_end] != '}' || b_end == b_start) {
                    return DG_PCRE2_ERROR_BADREPLACEMENT;
                }
                {
                    size_t blen = b_end - b_start;
                    int all_digits = 1;
                    size_t k;
                    for (k = b_start; k < b_end; k++) {
                        if (!RE_IS_DIGIT(repl[k])) {
                            all_digits = 0;
                            break;
                        }
                    }
                    if (all_digits) {
                        int g = 0;
                        for (k = b_start; k < b_end; k++) {
                            if (g <= (int)ovec_cnt) {
                                g = g * 10 + (int)(repl[k] - '0');
                            }
                        }
                        rc = ob_append_group_ov(ob, ov, ovec_cnt, subject, g, opts);
                        if (rc != 0) return rc;
                    } else {
                        int head = re_find_name_head(re, (const char *)(repl + b_start), blen);
                        if (head < 0) {
                            if (opts & DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET) {
                                if (!(opts & DG_PCRE2_SUBSTITUTE_UNSET_EMPTY)) {
                                    return DG_PCRE2_ERROR_UNSET;
                                }
                            } else {
                                return DG_PCRE2_ERROR_NOSUBSTRING;
                            }
                        } else {
                            int chosen = re->names[head].group_idx;
                            int cur = head;
                            while (cur >= 0) {
                                int cg = re->names[cur].group_idx;
                                if ((dg_pcre2_uint32)cg < ovec_cnt &&
                                    ov[cg * 2] != DG_PCRE2_UNSET &&
                                    ov[cg * 2 + 1] != DG_PCRE2_UNSET) {
                                    chosen = cg;
                                    break;
                                }
                                cur = re->names[cur].next_same;
                            }
                            rc = ob_append_group_ov(ob, ov, ovec_cnt, subject, chosen, opts);
                            if (rc != 0) return rc;
                        }
                    }
                    i = b_end + 1;
                    continue;
                }
            }
        }

        if (ob_append_byte(ob, ch) != 0) {
            return DG_PCRE2_ERROR_NOMEMORY;
        }
        i++;
    }

    return 0;
}

int EXPORT dg_pcre2_substitute(
    const dg_pcre2_code *code,
    dg_pcre2_sptr subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data *match_data,
    dg_pcre2_match_context *mcontext,
    dg_pcre2_sptr replacement,
    dg_pcre2_size rlength,
    dg_pcre2_uchar *outputbuffer,
    dg_pcre2_size *outlengthptr)
{
    re_vm vm;
    re_outbuf ob;
    dg_pcre2_match_data *local_md = NULL;
    dg_pcre2_match_data *md;
    size_t len;
    size_t rlen;
    size_t search_pos;
    size_t last_copy_pos;
    int global;
    int repl_only;
    int use_matched;
    int subst_count = 0;
    int rc;

    if (code == NULL || subject == NULL || replacement == NULL || outlengthptr == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (outputbuffer == NULL && *outlengthptr > 0) {
        return DG_PCRE2_ERROR_NULL;
    }

    len = (length == DG_PCRE2_ZERO_TERMINATED) ? strlen((const char *)subject) : length;
    rlen = (rlength == DG_PCRE2_ZERO_TERMINATED) ? strlen((const char *)replacement) : rlength;

    if (startoffset > len) {
        return DG_PCRE2_ERROR_BADOFFSET;
    }
    if ((code->compile_opts & DG_PCRE2_UTF) && !(options & DG_PCRE2_NO_UTF_CHECK)) {
        if (dg_utf8_validate(subject, len, NULL) != 0) {
            return DG_PCRE2_ERROR_UTF8_ERR;
        }
    }
    if ((code->compile_opts & DG_PCRE2_UTF) && startoffset < len &&
        (subject[startoffset] & 0xC0) == 0x80) {
        return DG_PCRE2_ERROR_BADUTFOFFSET;
    }

    if (match_data != NULL) {
        md = match_data;
    } else {
        local_md = dg_pcre2_match_data_create_from_pattern(code, NULL);
        if (local_md == NULL) {
            return DG_PCRE2_ERROR_NOMEMORY;
        }
        md = local_md;
    }

    if (vm_init(&vm, code, subject, len, startoffset, options, mcontext) != 0) {
        dg_pcre2_match_data_free(local_md);
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    ob.data = outputbuffer;
    ob.len = 0;
    ob.cap = *outlengthptr;
    ob.fixed = 1;
    ob.overflow = (outputbuffer == NULL || *outlengthptr == 0) ? 1 : 0;

    global = (options & DG_PCRE2_SUBSTITUTE_GLOBAL) ? 1 : 0;
    repl_only = (options & DG_PCRE2_SUBSTITUTE_REPLACEMENT_ONLY) ? 1 : 0;
    use_matched = (options & DG_PCRE2_SUBSTITUTE_MATCHED) ? 1 : 0;

    search_pos = startoffset;
    last_copy_pos = 0;

    if (!repl_only && startoffset > 0) {
        ob_append_mem(&ob, subject, startoffset);
        last_copy_pos = startoffset;
    }

    while (search_pos <= len) {
        dg_pcre2_size m_start;
        dg_pcre2_size m_end;

        if (use_matched) {
            use_matched = 0;
            if (md->last_rc < 0 || md->ovector[0] == DG_PCRE2_UNSET) {
                break;
            }
        } else {
            dg_pcre2_uint32 mopts = options & (DG_PCRE2_ANCHORED | DG_PCRE2_ENDANCHORED |
                                               DG_PCRE2_NOTBOL | DG_PCRE2_NOTEOL |
                                               DG_PCRE2_NOTEMPTY | DG_PCRE2_NOTEMPTY_ATSTART);
            rc = re_search_with_vm(&vm, search_pos, mopts);
            if (rc < 0) {
                vm_free(&vm);
                dg_pcre2_match_data_free(local_md);
                return rc;
            }
            if (rc == 0) {
                break;
            }
            rc = re_populate_match_data(md, &vm, subject, len, 0);
            if (rc < 0) {
                vm_free(&vm);
                dg_pcre2_match_data_free(local_md);
                return rc;
            }
        }

        m_start = md->ovector[0];
        m_end = md->ovector[1];

        if (!repl_only && m_start > last_copy_pos) {
            ob_append_mem(&ob, subject + last_copy_pos, m_start - last_copy_pos);
        }

        rc = re_expand_replacement(&ob, code, md->ovector, md->ovec_count,
                                   subject, len, replacement, rlen, options);
        if (rc < 0) {
            vm_free(&vm);
            dg_pcre2_match_data_free(local_md);
            return rc;
        }
        subst_count++;
        last_copy_pos = m_end;

        if (!global) {
            break;
        }

        if (m_end > m_start) {
            search_pos = m_end;
        } else {
            /* PCRE2 empty-match progression: retry at same pos with NOTEMPTY_ATSTART|ANCHORED */
            dg_pcre2_uint32 retry_opts = (options & (DG_PCRE2_NOTBOL | DG_PCRE2_NOTEOL)) |
                                         DG_PCRE2_NOTEMPTY_ATSTART | DG_PCRE2_ANCHORED;
            if (m_end >= len) {
                break;
            }
            rc = re_search_with_vm(&vm, m_end, retry_opts);
            if (rc < 0) {
                vm_free(&vm);
                dg_pcre2_match_data_free(local_md);
                return rc;
            }
            if (rc == 1) {
                rc = re_populate_match_data(md, &vm, subject, len, 0);
                if (rc < 0) {
                    vm_free(&vm);
                    dg_pcre2_match_data_free(local_md);
                    return rc;
                }
                use_matched = 1;
                search_pos = m_end;
                continue;
            }
            {
                size_t step = (code->compile_opts & DG_PCRE2_UTF)
                              ? re_utf8_step(subject, len, m_end) : 1;
                if (!repl_only) {
                    ob_append_mem(&ob, subject + m_end, step);
                }
                last_copy_pos = m_end + step;
                search_pos = m_end + step;
            }
        }
    }

    if (!repl_only && last_copy_pos < len) {
        ob_append_mem(&ob, subject + last_copy_pos, len - last_copy_pos);
    }

    vm_free(&vm);
    dg_pcre2_match_data_free(local_md);

    if (ob.overflow || ob.len + 1 > ob.cap) {
        if (options & DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH) {
            *outlengthptr = ob.len + 1;
        }
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    outputbuffer[ob.len] = '\0';
    *outlengthptr = ob.len;
    return subst_count;
}

/****************************************************************************
 * PCRE2-compatible Error Message & Config API
 ****************************************************************************/
int EXPORT dg_pcre2_get_error_message(int errorcode, dg_pcre2_uchar *buffer,
                                      dg_pcre2_size bufflen)
{
    const char *msg;
    size_t mlen;

    if (buffer == NULL || bufflen == 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    msg = re_lookup_error_msg(errorcode);
    if (msg == NULL) {
        const char *fallback = "unknown error code";
        size_t flen = strlen(fallback);
        if (flen + 1 > bufflen) {
            memcpy(buffer, fallback, bufflen - 1);
            buffer[bufflen - 1] = '\0';
        } else {
            memcpy(buffer, fallback, flen + 1);
        }
        return DG_PCRE2_ERROR_BADDATA;
    }

    mlen = strlen(msg);
    if (mlen + 1 > bufflen) {
        memcpy(buffer, msg, bufflen - 1);
        buffer[bufflen - 1] = '\0';
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    memcpy(buffer, msg, mlen + 1);
    return (int)mlen;
}

int EXPORT dg_pcre2_config(dg_pcre2_uint32 what, void *where)
{
    switch (what) {
        case DG_PCRE2_CONFIG_BSR:
            if (where != NULL) *(dg_pcre2_uint32 *)where = 1U;
            return 0;
        case DG_PCRE2_CONFIG_JIT:
            if (where != NULL) *(dg_pcre2_uint32 *)where = 0U;
            return 0;
        case DG_PCRE2_CONFIG_NEWLINE:
            if (where != NULL) *(dg_pcre2_uint32 *)where = DG_PCRE2_NEWLINE_LF;
            return 0;
        case DG_PCRE2_CONFIG_PARENSLIMIT:
            if (where != NULL) *(dg_pcre2_uint32 *)where = REGEXP_DEFAULT_NEST_LIMIT;
            return 0;
        case DG_PCRE2_CONFIG_MATCHLIMIT:
            if (where != NULL) *(dg_pcre2_uint32 *)where = (dg_pcre2_uint32)REGEXP_DEFAULT_STEP_LIMIT;
            return 0;
        case DG_PCRE2_CONFIG_DEPTHLIMIT:
            if (where != NULL) *(dg_pcre2_uint32 *)where = REGEXP_DEFAULT_DEPTH_LIMIT;
            return 0;
        case DG_PCRE2_CONFIG_UNICODE:
            if (where != NULL) *(dg_pcre2_uint32 *)where = 1U;
            return 0;
        case DG_PCRE2_CONFIG_VERSION: {
            size_t vlen = strlen(REGEXP_VERSION_STR) + 1;
            if (where != NULL) {
                memcpy(where, REGEXP_VERSION_STR, vlen);
            }
            return (int)vlen;
        }
        case DG_PCRE2_CONFIG_DFA:
            if (where != NULL) *(dg_pcre2_uint32 *)where = 1U;
            return 0;
        default:
            return DG_PCRE2_ERROR_BADOPTION;
    }
}

/****************************************************************************
 * High-level dg_reg* Convenience API
 ****************************************************************************/
static void re_fill_regmatch(const re_vm *vm, dg_regexp_match *match)
{
    int i;
    int ncap;
    const size_t *cap_start;
    const size_t *cap_end;

    if (match == NULL) {
        return;
    }
    ncap = vm->re->num_captures;
    if (ncap > DG_REGEXP_MAX_CAPTURES) {
        ncap = DG_REGEXP_MAX_CAPTURES;
    }
    cap_start = vm->caps;
    cap_end = vm->caps + vm->re->num_captures;

    match->count = ncap;
    for (i = 0; i < ncap; i++) {
        match->start[i] = cap_start[i];
        match->end[i] = cap_end[i];
    }
    for (; i < DG_REGEXP_MAX_CAPTURES; i++) {
        match->start[i] = DG_PCRE2_UNSET;
        match->end[i] = DG_PCRE2_UNSET;
    }
}

dg_pcre2_code EXPORT *dg_regcompile(const char *pattern, dg_pcre2_uint32 options,
                                    dg_regexp_error *err)
{
    int ecode = DG_PCRE2_ERROR_NONE;
    dg_pcre2_size eoff = 0;
    dg_pcre2_code *re;

    re = dg_pcre2_compile((dg_pcre2_sptr)pattern, DG_PCRE2_ZERO_TERMINATED,
                          options, &ecode, &eoff, NULL);
    if (err != NULL) {
        err->code = ecode;
        err->offset = eoff;
        if (re == NULL) {
            dg_pcre2_get_error_message(ecode, (dg_pcre2_uchar *)err->msg, sizeof(err->msg));
        } else {
            err->msg[0] = '\0';
        }
    }
    return re;
}

void EXPORT dg_regfree(dg_pcre2_code *re)
{
    dg_pcre2_code_free(re);
}

int EXPORT dg_regcapture_count(const dg_pcre2_code *re)
{
    return (re != NULL) ? re->num_captures : 0;
}

int EXPORT dg_regnamed_group(const dg_pcre2_code *re, const char *name)
{
    int head;
    if (re == NULL || name == NULL) {
        return -1;
    }
    head = re_find_name_head(re, name, strlen(name));
    return (head >= 0) ? re->names[head].group_idx : -1;
}

void EXPORT dg_regset_match_limit(dg_pcre2_code *re, unsigned long max_steps)
{
    if (re != NULL) {
        re->max_steps = max_steps;
    }
}

void EXPORT dg_regset_dfa_cache_limit(dg_pcre2_code *re, unsigned long max_states)
{
    if (re == NULL || re->dfa == NULL) {
        return;
    }
    re->dfa->max_states = max_states;
    if (re->dfa->cache != NULL) {
        re_dfa_cache_free(re->dfa->cache);
        re->dfa->cache = NULL;
    }
}

int EXPORT dg_regmatch_dfa(const dg_pcre2_code *re, const char *subject, size_t len,
                           size_t start_offset, dg_pcre2_uint32 exec_opts,
                           size_t *out_start, size_t *out_end)
{
    int shortest;

    if (re == NULL || subject == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_REGEXP_NT) {
        len = strlen(subject);
    }
    if (start_offset > len) {
        return 0;
    }

    if (re->dfa == NULL || re->dfa->max_states == 0 ||
        (exec_opts & (DG_PCRE2_NO_DFA | DG_PCRE2_NOTEMPTY | DG_PCRE2_NOTEMPTY_ATSTART))) {
        dg_regexp_match m;
        int rc = dg_regsearch(re, subject, len, start_offset, exec_opts,
                              (out_start != NULL || out_end != NULL) ? &m : NULL);
        if (rc == 1) {
            if (out_start != NULL) *out_start = m.start[0];
            if (out_end != NULL) *out_end = m.end[0];
        }
        return rc;
    }

    shortest = (exec_opts & DG_PCRE2_DFA_SHORTEST) ? 1 : 0;
    return re_dfa_search(re, (const unsigned char *)subject, len, start_offset,
                         exec_opts, shortest, out_start, out_end);
}

int EXPORT dg_regsearch(const dg_pcre2_code *re, const char *subject, size_t len,
                        size_t start_offset, dg_pcre2_uint32 exec_opts,
                        dg_regexp_match *match)
{
    re_vm vm;
    int rc;

    if (re == NULL || subject == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_REGEXP_NT) {
        len = strlen(subject);
    }
    if (start_offset > len) {
        return 0;
    }
    if (vm_init(&vm, re, (const unsigned char *)subject, len,
                start_offset, exec_opts, NULL) != 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    vm.need_subcaps = (re->num_captures > 1 && match != NULL) ? 1 : 0;
    rc = re_search_with_vm(&vm, start_offset, exec_opts);
    if (rc == 1) {
        re_fill_regmatch(&vm, match);
    }
    vm_free(&vm);
    return rc;
}

int EXPORT dg_regsearch_cstr(const dg_pcre2_code *re, const char *subject,
                             dg_regexp_match *match)
{
    return dg_regsearch(re, subject, DG_REGEXP_NT, 0, 0, match);
}

int EXPORT dg_regmatch_start(const dg_pcre2_code *re, const char *subject, size_t len,
                             dg_pcre2_uint32 exec_opts, dg_regexp_match *match)
{
    return dg_regsearch(re, subject, len, 0, exec_opts | DG_PCRE2_ANCHORED, match);
}

int EXPORT dg_regfind_all(const dg_pcre2_code *re, const char *subject, size_t len,
                          dg_pcre2_uint32 exec_opts, dg_regexp_iter_fn cb, void *user_ctx)
{
    re_vm vm;
    dg_regexp_match m;
    size_t pos = 0;
    int count = 0;
    int rc;

    if (re == NULL || subject == NULL || cb == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (len == DG_REGEXP_NT) {
        len = strlen(subject);
    }
    if (vm_init(&vm, re, (const unsigned char *)subject, len, 0, exec_opts, NULL) != 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    while (pos <= len) {
        rc = re_search_with_vm(&vm, pos, exec_opts);
        if (rc < 0) {
            vm_free(&vm);
            return rc;
        }
        if (rc == 0) {
            break;
        }

        re_fill_regmatch(&vm, &m);
        count++;
        if (cb(&m, subject, user_ctx) != 0) {
            break;
        }

        if (m.end[0] > m.start[0]) {
            pos = m.end[0];
        } else {
            if (m.end[0] >= len) {
                break;
            }
            pos = m.end[0] + ((re->compile_opts & DG_PCRE2_UTF)
                              ? re_utf8_step((const unsigned char *)subject, len, m.end[0]) : 1);
        }
    }

    vm_free(&vm);
    return count;
}

int EXPORT dg_reggroup_slice(const dg_regexp_match *match, int group,
                             const char *subject,
                             const char **out_ptr, size_t *out_len)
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

int EXPORT dg_reggroup_copy(const dg_regexp_match *match, int group,
                            const char *subject, char *dst, size_t dst_size)
{
    const char *ptr;
    size_t slen;
    size_t copy_len;

    if (dst == NULL || dst_size == 0) {
        return -1;
    }
    if (dg_reggroup_slice(match, group, subject, &ptr, &slen) != 0) {
        dst[0] = '\0';
        return -1;
    }
    copy_len = (slen < dst_size - 1) ? slen : (dst_size - 1);
    if (copy_len > 0) {
        memcpy(dst, ptr, copy_len);
    }
    dst[copy_len] = '\0';
    return (copy_len > (size_t)INT_MAX) ? INT_MAX : (int)copy_len;
}

static char *re_replace_dyn(const dg_pcre2_code *re, const char *subject, size_t len,
                            const char *replacement,
                            dg_regexp_replace_fn cb, void *user_ctx,
                            int global, dg_pcre2_uint32 exec_opts, size_t *out_len)
{
    re_vm vm;
    re_outbuf ob;
    dg_regexp_match m;
    dg_pcre2_size ov[DG_REGEXP_MAX_CAPTURES * 2];
    size_t search_pos = 0;
    size_t last_copy_pos = 0;
    size_t repl_len;
    dg_pcre2_uint32 repl_opts;
    int rc;

    if (re == NULL || subject == NULL || (replacement == NULL && cb == NULL)) {
        return NULL;
    }
    if (len == DG_REGEXP_NT) {
        len = strlen(subject);
    }
    repl_len = (replacement != NULL) ? strlen(replacement) : 0;
    repl_opts = DG_PCRE2_SUBSTITUTE_EXTENDED |
                DG_PCRE2_SUBSTITUTE_UNSET_EMPTY |
                DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET;

    if (ob_init_dyn(&ob, len + 16) != 0) {
        return NULL;
    }
    if (vm_init(&vm, re, (const unsigned char *)subject, len, 0, exec_opts, NULL) != 0) {
        g_dg_alloc.free_fn(ob.data);
        return NULL;
    }

    while (search_pos <= len) {
        rc = re_search_with_vm(&vm, search_pos, exec_opts);
        if (rc < 0) {
            vm_free(&vm);
            g_dg_alloc.free_fn(ob.data);
            return NULL;
        }
        if (rc == 0) {
            break;
        }

        re_fill_regmatch(&vm, &m);

        if (ob_append_mem(&ob, (const unsigned char *)(subject + last_copy_pos),
                          m.start[0] - last_copy_pos) != 0) {
            vm_free(&vm);
            g_dg_alloc.free_fn(ob.data);
            return NULL;
        }

        if (cb != NULL) {
            size_t custom_len = DG_REGEXP_NT;
            char *custom = cb(&m, subject, &custom_len, user_ctx);
            if (custom != NULL) {
                if (custom_len == DG_REGEXP_NT) {
                    custom_len = strlen(custom);
                }
                if (ob_append_mem(&ob, (const unsigned char *)custom, custom_len) != 0) {
                    g_dg_alloc.free_fn(custom);
                    vm_free(&vm);
                    g_dg_alloc.free_fn(ob.data);
                    return NULL;
                }
                g_dg_alloc.free_fn(custom);
            }
        } else {
            int i;
            for (i = 0; i < m.count; i++) {
                ov[i * 2] = m.start[i];
                ov[i * 2 + 1] = m.end[i];
            }
            if (re_expand_replacement(&ob, re, ov, (dg_pcre2_uint32)m.count,
                                      (const unsigned char *)subject, len,
                                      (const unsigned char *)replacement, repl_len,
                                      repl_opts) != 0) {
                vm_free(&vm);
                g_dg_alloc.free_fn(ob.data);
                return NULL;
            }
        }

        last_copy_pos = m.end[0];
        if (!global) {
            break;
        }

        if (m.end[0] > m.start[0]) {
            search_pos = m.end[0];
        } else {
            size_t step;
            if (m.end[0] >= len) {
                break;
            }
            step = (re->compile_opts & DG_PCRE2_UTF)
                   ? re_utf8_step((const unsigned char *)subject, len, m.end[0]) : 1;
            if (ob_append_mem(&ob, (const unsigned char *)(subject + m.end[0]), step) != 0) {
                vm_free(&vm);
                g_dg_alloc.free_fn(ob.data);
                return NULL;
            }
            last_copy_pos = m.end[0] + step;
            search_pos = m.end[0] + step;
        }
    }

    vm_free(&vm);

    if (ob_append_mem(&ob, (const unsigned char *)(subject + last_copy_pos),
                      len - last_copy_pos) != 0) {
        g_dg_alloc.free_fn(ob.data);
        return NULL;
    }

    if (out_len != NULL) {
        *out_len = ob.len;
    }
    return (char *)ob.data;
}

char EXPORT *dg_regreplace(const dg_pcre2_code *re, const char *subject, size_t len,
                           const char *replacement, int global, dg_pcre2_uint32 exec_opts,
                           size_t *out_len)
{
    return re_replace_dyn(re, subject, len, replacement, NULL, NULL,
                          global, exec_opts, out_len);
}

char EXPORT *dg_regreplace_cb(const dg_pcre2_code *re, const char *subject, size_t len,
                              dg_regexp_replace_fn cb, void *user_ctx,
                              int global, dg_pcre2_uint32 exec_opts, size_t *out_len)
{
    return re_replace_dyn(re, subject, len, NULL, cb, user_ctx,
                          global, exec_opts, out_len);
}

char EXPORT **dg_regsplit(const dg_pcre2_code *re, const char *subject, size_t len,
                          size_t max_splits, dg_pcre2_uint32 exec_opts,
                          size_t *out_count)
{
    re_vm vm;
    char **parts = NULL;
    size_t cnt = 0;
    size_t cap = 0;
    size_t search_pos = 0;
    size_t piece_start = 0;
    dg_regexp_match m;
    int rc;

    if (out_count != NULL) {
        *out_count = 0;
    }
    if (re == NULL || subject == NULL) {
        return NULL;
    }
    if (len == DG_REGEXP_NT) {
        len = strlen(subject);
    }
    if (vm_init(&vm, re, (const unsigned char *)subject, len, 0, exec_opts, NULL) != 0) {
        return NULL;
    }

    while (search_pos <= len) {
        size_t piece_len;
        char *piece;

        if (max_splits > 0 && cnt >= max_splits) {
            break;
        }

        rc = re_search_with_vm(&vm, search_pos, exec_opts);
        if (rc < 0) {
            vm_free(&vm);
            dg_regsplit_free(parts, cnt);
            return NULL;
        }
        if (rc == 0) {
            break;
        }

        re_fill_regmatch(&vm, &m);

        if (m.start[0] == m.end[0] && (m.start[0] == piece_start || m.start[0] == len)) {
            if (search_pos >= len) {
                break;
            }
            search_pos += (re->compile_opts & DG_PCRE2_UTF)
                          ? re_utf8_step((const unsigned char *)subject, len, search_pos) : 1;
            continue;
        }

        piece_len = m.start[0] - piece_start;
        piece = (char *)g_dg_alloc.malloc_fn(piece_len + 1);
        if (piece == NULL) {
            vm_free(&vm);
            dg_regsplit_free(parts, cnt);
            return NULL;
        }
        if (piece_len > 0) {
            memcpy(piece, subject + piece_start, piece_len);
        }
        piece[piece_len] = '\0';

        if (cnt + 1 > cap) {
            char **np = (char **)re_grow_array(parts, sizeof(char *), &cap, cnt + 1);
            if (np == NULL) {
                g_dg_alloc.free_fn(piece);
                vm_free(&vm);
                dg_regsplit_free(parts, cnt);
                return NULL;
            }
            parts = np;
        }
        parts[cnt++] = piece;

        piece_start = m.end[0];
        if (m.end[0] > m.start[0]) {
            search_pos = m.end[0];
        } else {
            search_pos = m.end[0] + ((re->compile_opts & DG_PCRE2_UTF)
                                     ? re_utf8_step((const unsigned char *)subject, len, m.end[0]) : 1);
        }
    }

    vm_free(&vm);

    /* Append trailing piece */
    {
        size_t tail_len = len - piece_start;
        char *tail = (char *)g_dg_alloc.malloc_fn(tail_len + 1);
        if (tail == NULL) {
            dg_regsplit_free(parts, cnt);
            return NULL;
        }
        if (tail_len > 0) {
            memcpy(tail, subject + piece_start, tail_len);
        }
        tail[tail_len] = '\0';

        if (cnt + 1 > cap) {
            char **np = (char **)re_grow_array(parts, sizeof(char *), &cap, cnt + 1);
            if (np == NULL) {
                g_dg_alloc.free_fn(tail);
                dg_regsplit_free(parts, cnt);
                return NULL;
            }
            parts = np;
        }
        parts[cnt++] = tail;
    }

    if (out_count != NULL) {
        *out_count = cnt;
    }
    return parts;
}

void EXPORT dg_regsplit_free(char **parts, size_t count)
{
    size_t i;
    if (parts == NULL) {
        return;
    }
    for (i = 0; i < count; i++) {
        g_dg_alloc.free_fn(parts[i]);
    }
    g_dg_alloc.free_fn(parts);
}

char EXPORT *dg_regescape(const char *literal, size_t len, size_t *out_len)
{
    char *out;
    size_t i;
    size_t j;

    if (literal == NULL) {
        return NULL;
    }
    if (len == DG_REGEXP_NT) {
        len = strlen(literal);
    }
    if (len > (((size_t)-1) - 1) / 2) {
        return NULL;
    }

    out = (char *)g_dg_alloc.malloc_fn((len * 2) + 1);
    if (out == NULL) {
        return NULL;
    }

    j = 0;
    for (i = 0; i < len; i++) {
        unsigned char u = (unsigned char)literal[i];
        if (!RE_IS_WORD(u)) {
            out[j++] = '\\';
        }
        out[j++] = literal[i];
    }
    out[j] = '\0';

    if (out_len != NULL) {
        *out_len = j;
    }
    return out;
}

void EXPORT dg_regstrfree(char *str)
{
    g_dg_alloc.free_fn(str);
}

/****************************************************************************
 * PCRE2-16 Compatible API (UTF-16 / Win32 wchar_t / Delphi UnicodeString)
 ****************************************************************************/
struct dg_pcre2_code_16 {
    re_alloc_fns alloc;
    dg_pcre2_code *u8;
    dg_pcre2_uchar16 *name_table_16;
    dg_pcre2_uint32 name_entry_size_16;
};

struct dg_pcre2_match_data_16 {
    re_alloc_fns alloc;
    const dg_pcre2_code_16 *code;
    const dg_pcre2_uchar16 *subject;
    dg_pcre2_uchar16 *copied_subject;
    size_t subject_len;
    dg_pcre2_size startchar;
    dg_pcre2_uint32 ovec_count;
    int last_rc;
    dg_pcre2_size *ovector;
};

/* Maps a UTF-8 byte offset back to its exact UTF-16 code-unit offset */
static size_t re_u8_off_to_u16_off(const unsigned char *u8, size_t u8_off)
{
    size_t u16 = 0;
    size_t i;

    for (i = 0; i < u8_off; i++) {
        unsigned char b = u8[i];
        if ((b & 0xC0) != 0x80) {
            u16 += (b >= 0xF0) ? 2 : 1;
        }
    }
    return u16;
}

/*
 * Transcodes UTF-16 src[0..u16_len) into UTF-8 using stack_buf if it fits,
 * or malloc'd heap buffer otherwise. Also computes exact UTF-8 byte offset
 * corresponding to u16_startoffset and detects pure-ASCII fast path.
 */
static int re_u16_to_u8_scratch(const dg_pcre2_uchar16 *src, size_t u16_len,
                                size_t u16_startoffset, int check_utf,
                                unsigned char *stack_buf, size_t stack_cap,
                                unsigned char **out_buf, size_t *out_u8_len,
                                size_t *out_u8_start, int *out_is_ascii)
{
    size_t i = 0;
    size_t u8_need = 0;
    size_t u8_start = 0;
    int is_ascii = 1;
    unsigned char *dst;
    size_t w = 0;

    if (u16_startoffset > u16_len) {
        return DG_PCRE2_ERROR_BADOFFSET;
    }
    if (u16_startoffset < u16_len &&
        src[u16_startoffset] >= 0xDC00U && src[u16_startoffset] <= 0xDFFFU) {
        return DG_PCRE2_ERROR_BADUTFOFFSET;
    }

    /* Pass 1: validate, detect ASCII, compute exact UTF-8 byte length + start offset */
    while (i < u16_len) {
        dg_pcre2_uchar16 u = src[i];
        if (i == u16_startoffset) {
            u8_start = u8_need;
        }
        if (u < 0x80U) {
            u8_need += 1;
            i++;
        } else {
            dg_pcre2_uint32 cp = 0;
            int nu;
            is_ascii = 0;
            if (u < 0xD800U || u > 0xDFFFU) {
                cp = (dg_pcre2_uint32)u;
                nu = 1;
            } else {
                nu = dg_utf16_decode_one(src + i, u16_len - i, &cp);
                if (nu < 0) {
                    if (check_utf) {
                        return DG_PCRE2_ERROR_UTF16_ERR;
                    }
                    cp = 0xFFFDUL;
                    nu = 1;
                }
            }
            u8_need += (size_t)re_utf8_cp_len(cp);
            i += (size_t)nu;
        }
    }
    if (u16_startoffset == u16_len) {
        u8_start = u8_need;
    }

    if (u8_need + 1 <= stack_cap) {
        dst = stack_buf;
    } else {
        dst = (unsigned char *)g_dg_alloc.malloc_fn(u8_need + 1);
        if (dst == NULL) {
            return DG_PCRE2_ERROR_NOMEMORY;
        }
    }

    /* Pass 2: encode */
    if (is_ascii) {
        for (i = 0; i < u16_len; i++) {
            dst[i] = (unsigned char)src[i];
        }
        dst[u16_len] = '\0';
    } else {
        i = 0;
        while (i < u16_len) {
            dg_pcre2_uchar16 u = src[i];
            if (u < 0x80U) {
                dst[w++] = (unsigned char)u;
                i++;
            } else {
                dg_pcre2_uint32 cp = 0;
                int nu;
                int nb;
                if (u < 0xD800U || u > 0xDFFFU) {
                    cp = (dg_pcre2_uint32)u;
                    nu = 1;
                } else {
                    nu = dg_utf16_decode_one(src + i, u16_len - i, &cp);
                    if (nu < 0) {
                        cp = 0xFFFDUL;
                        nu = 1;
                    }
                }
                nb = dg_utf8_encode_one(cp, dst + w);
                w += (size_t)nb;
                i += (size_t)nu;
            }
        }
        dst[w] = '\0';
    }

    *out_buf = dst;
    *out_u8_len = u8_need;
    if (out_u8_start != NULL) *out_u8_start = u8_start;
    if (out_is_ascii != NULL) *out_is_ascii = is_ascii;
    return 0;
}

static int re_build_nametable_16(dg_pcre2_code_16 *code16)
{
    const dg_pcre2_code *u8 = code16->u8;
    size_t i;
    size_t max_u16 = 0;
    size_t entry_units;

    if (u8->name_len == 0 || u8->name_table == NULL) {
        code16->name_table_16 = NULL;
        code16->name_entry_size_16 = 0;
        return 0;
    }

    for (i = 0; i < u8->name_len; i++) {
        size_t n = u8->names[i].name_len;
        if (n > max_u16) max_u16 = n;
    }
    entry_units = 1 + max_u16 + 1; /* 1 uint16 group number + ASCII/BMP name + NUL */

    code16->name_table_16 = (dg_pcre2_uchar16 *)g_dg_alloc.calloc_fn(u8->name_len * entry_units,
                                                       sizeof(dg_pcre2_uchar16));
    if (code16->name_table_16 == NULL) {
        return -1;
    }
    for (i = 0; i < u8->name_len; i++) {
        const unsigned char *src_entry = u8->name_table + (i * (size_t)u8->name_entry_size);
        dg_pcre2_uchar16 *dst_entry = code16->name_table_16 + (i * entry_units);
        dg_pcre2_uchar16 gnum = (dg_pcre2_uchar16)(((unsigned int)src_entry[0] << 8) |
                                                   (unsigned int)src_entry[1]);
        size_t out_len = entry_units - 1;
        dst_entry[0] = gnum;
        dg_utf8_to_utf16(src_entry + 2, DG_PCRE2_ZERO_TERMINATED,
                         dst_entry + 1, &out_len, DG_UTF_REPLACE_INVALID);
    }
    code16->name_entry_size_16 = (dg_pcre2_uint32)entry_units;
    return 0;
}

dg_pcre2_code_16 EXPORT *dg_pcre2_compile_16(
    dg_pcre2_sptr16 pattern,
    dg_pcre2_size length,
    dg_pcre2_uint32 options,
    int *errorcode,
    dg_pcre2_size *erroroffset,
    dg_pcre2_compile_context *ccontext)
{
    re_alloc_fns alloc;
    unsigned char stack_u8[512];
    unsigned char *pat_u8 = NULL;
    size_t pat_u16_len;
    size_t pat_u8_len = 0;
    int is_ascii = 0;
    int check_utf;
    int rc;
    int ecode = DG_PCRE2_ERROR_NONE;
    dg_pcre2_size u8_eoff = 0;
    dg_pcre2_code *u8_code;
    dg_pcre2_code_16 *code16;

    if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_NONE;
    if (erroroffset != NULL) *erroroffset = 0;

    if (pattern == NULL) {
        if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_COMPILE_NULL;
        return NULL;
    }

    pat_u16_len = (length == DG_PCRE2_ZERO_TERMINATED) ? re_utf16_strlen(pattern) : length;
    check_utf = (options & DG_PCRE2_NO_UTF_CHECK) ? 0 : 1;

    if (check_utf) {
        size_t bad = 0;
        if (dg_utf16_validate(pattern, pat_u16_len, &bad) != 0) {
            if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_UTF16_ERR;
            if (erroroffset != NULL) *erroroffset = bad;
            return NULL;
        }
    }

    rc = re_u16_to_u8_scratch(pattern, pat_u16_len, 0, check_utf,
                              stack_u8, sizeof(stack_u8),
                              &pat_u8, &pat_u8_len, NULL, &is_ascii);
    if (rc < 0) {
        if (errorcode != NULL) *errorcode = rc;
        return NULL;
    }

    u8_code = dg_pcre2_compile(pat_u8, pat_u8_len,
                               options | DG_PCRE2_UTF | DG_PCRE2_NO_UTF_CHECK,
                               &ecode, &u8_eoff, ccontext);
    if (u8_code == NULL) {
        if (errorcode != NULL) *errorcode = ecode;
        if (erroroffset != NULL) {
            *erroroffset = is_ascii ? u8_eoff : re_u8_off_to_u16_off(pat_u8, u8_eoff);
        }
        if (pat_u8 != stack_u8) g_dg_alloc.free_fn(pat_u8);
        return NULL;
    }
    if (pat_u8 != stack_u8) g_dg_alloc.free_fn(pat_u8);

    if (ccontext != NULL) {
        alloc = ccontext->alloc;
    } else {
        memset(&alloc, 0, sizeof(alloc));
    }

    code16 = (dg_pcre2_code_16 *)re_ctx_malloc(&alloc, sizeof(dg_pcre2_code_16));
    if (code16 == NULL) {
        dg_pcre2_code_free(u8_code);
        if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_HEAP_FAILED;
        return NULL;
    }
    memset(code16, 0, sizeof(dg_pcre2_code_16));
    code16->alloc = alloc;
    code16->u8 = u8_code;
    if (re_build_nametable_16(code16) != 0) {
        dg_pcre2_code_free_16(code16);
        if (errorcode != NULL) *errorcode = DG_PCRE2_ERROR_HEAP_FAILED;
        return NULL;
    }
    return code16;
}

dg_pcre2_code_16 EXPORT *dg_pcre2_code_copy_16(const dg_pcre2_code_16 *code)
{
    dg_pcre2_code_16 *copy;

    if (code == NULL || code->u8 == NULL) {
        return NULL;
    }
    copy = (dg_pcre2_code_16 *)re_ctx_malloc(&code->alloc, sizeof(dg_pcre2_code_16));
    if (copy == NULL) {
        return NULL;
    }
    memset(copy, 0, sizeof(dg_pcre2_code_16));
    copy->alloc = code->alloc;
    copy->u8 = dg_pcre2_code_copy(code->u8);
    if (copy->u8 == NULL) {
        re_ctx_free(&code->alloc, copy);
        return NULL;
    }
    if (re_build_nametable_16(copy) != 0) {
        dg_pcre2_code_free_16(copy);
        return NULL;
    }
    return copy;
}

void EXPORT dg_pcre2_code_free_16(dg_pcre2_code_16 *code)
{
    re_alloc_fns a;
    if (code == NULL) {
        return;
    }
    a = code->alloc;
    g_dg_alloc.free_fn(code->name_table_16);
    dg_pcre2_code_free(code->u8);
    re_ctx_free(&a, code);
}

int EXPORT dg_pcre2_pattern_info_16(const dg_pcre2_code_16 *code,
                                    dg_pcre2_uint32 what, void *where)
{
    if (code == NULL || code->u8 == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (what == DG_PCRE2_INFO_NAMEENTRYSIZE) {
        if (where == NULL) return (int)sizeof(dg_pcre2_uint32);
        *(dg_pcre2_uint32 *)where = code->name_entry_size_16;
        return 0;
    }
    if (what == DG_PCRE2_INFO_NAMETABLE) {
        if (where == NULL) return (int)sizeof(dg_pcre2_sptr16);
        *(dg_pcre2_sptr16 *)where = code->name_table_16;
        return 0;
    }
    return dg_pcre2_pattern_info(code->u8, what, where);
}

dg_pcre2_match_data_16 EXPORT *dg_pcre2_match_data_create_16(
    dg_pcre2_uint32 ovecsize,
    dg_pcre2_general_context *gcontext)
{
    re_alloc_fns a;
    dg_pcre2_match_data_16 *md;
    size_t i;

    if (ovecsize == 0) ovecsize = 1;
    if (ovecsize > 65535U) ovecsize = 65535U;

    if (gcontext != NULL) {
        a = gcontext->alloc;
    } else {
        memset(&a, 0, sizeof(a));
    }

    md = (dg_pcre2_match_data_16 *)re_ctx_malloc(&a, sizeof(dg_pcre2_match_data_16));
    if (md == NULL) {
        return NULL;
    }
    memset(md, 0, sizeof(dg_pcre2_match_data_16));
    md->alloc = a;
    md->ovec_count = ovecsize;
    md->startchar = DG_PCRE2_UNSET;
    md->last_rc = DG_PCRE2_ERROR_NOMATCH;

    md->ovector = (dg_pcre2_size *)re_ctx_malloc(&a, (size_t)ovecsize * 2 * sizeof(dg_pcre2_size));
    if (md->ovector == NULL) {
        re_ctx_free(&a, md);
        return NULL;
    }
    for (i = 0; i < (size_t)ovecsize * 2; i++) {
        md->ovector[i] = DG_PCRE2_UNSET;
    }
    return md;
}

dg_pcre2_match_data_16 EXPORT *dg_pcre2_match_data_create_from_pattern_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_general_context *gcontext)
{
    if (code == NULL || code->u8 == NULL) {
        return NULL;
    }
    return dg_pcre2_match_data_create_16((dg_pcre2_uint32)code->u8->num_captures, gcontext);
}

void EXPORT dg_pcre2_match_data_free_16(dg_pcre2_match_data_16 *match_data)
{
    re_alloc_fns a;
    if (match_data == NULL) {
        return;
    }
    a = match_data->alloc;
    re_ctx_free(&a, match_data->copied_subject);
    re_ctx_free(&a, match_data->ovector);
    re_ctx_free(&a, match_data);
}

dg_pcre2_size EXPORT *dg_pcre2_get_ovector_pointer_16(dg_pcre2_match_data_16 *match_data)
{
    return (match_data != NULL) ? match_data->ovector : NULL;
}

dg_pcre2_uint32 EXPORT dg_pcre2_get_ovector_count_16(dg_pcre2_match_data_16 *match_data)
{
    return (match_data != NULL) ? match_data->ovec_count : 0;
}

dg_pcre2_size EXPORT dg_pcre2_get_startchar_16(dg_pcre2_match_data_16 *match_data)
{
    return (match_data != NULL) ? match_data->startchar : DG_PCRE2_UNSET;
}

int EXPORT dg_pcre2_match_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_sptr16 subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_match_context *mcontext)
{
    unsigned char stack_u8[512];
    unsigned char *subj_u8 = NULL;
    size_t u16_len;
    size_t u8_len = 0;
    size_t u8_start = 0;
    int is_ascii = 0;
    int check_utf;
    dg_pcre2_match_data *md8;
    int rc;

    if (code == NULL || code->u8 == NULL || subject == NULL || match_data == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }

    u16_len = (length == DG_PCRE2_ZERO_TERMINATED) ? re_utf16_strlen(subject) : length;
    check_utf = (options & DG_PCRE2_NO_UTF_CHECK) ? 0 : 1;

    rc = re_u16_to_u8_scratch(subject, u16_len, startoffset, check_utf,
                              stack_u8, sizeof(stack_u8),
                              &subj_u8, &u8_len, &u8_start, &is_ascii);
    if (rc < 0) {
        match_data->last_rc = rc;
        return rc;
    }

    md8 = dg_pcre2_match_data_create(match_data->ovec_count, NULL);
    if (md8 == NULL) {
        if (subj_u8 != stack_u8) g_dg_alloc.free_fn(subj_u8);
        match_data->last_rc = DG_PCRE2_ERROR_NOMEMORY;
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    rc = dg_pcre2_match(code->u8, subj_u8, u8_len, u8_start,
                        (options & ~DG_PCRE2_COPY_MATCHED_SUBJECT) | DG_PCRE2_NO_UTF_CHECK,
                        md8, mcontext);
    if (rc >= 0) {
        dg_pcre2_uint32 i;
        if (match_data->copied_subject != NULL) {
            re_ctx_free(&match_data->alloc, match_data->copied_subject);
            match_data->copied_subject = NULL;
        }
        if (options & DG_PCRE2_COPY_MATCHED_SUBJECT) {
            match_data->copied_subject = (dg_pcre2_uchar16 *)re_ctx_malloc(
                &match_data->alloc, (u16_len + 1) * sizeof(dg_pcre2_uchar16));
            if (match_data->copied_subject == NULL) {
                dg_pcre2_match_data_free(md8);
                if (subj_u8 != stack_u8) g_dg_alloc.free_fn(subj_u8);
                match_data->last_rc = DG_PCRE2_ERROR_NOMEMORY;
                return DG_PCRE2_ERROR_NOMEMORY;
            }
            if (u16_len > 0) {
                memcpy(match_data->copied_subject, subject, u16_len * sizeof(dg_pcre2_uchar16));
            }
            match_data->copied_subject[u16_len] = 0;
            match_data->subject = match_data->copied_subject;
        } else {
            match_data->subject = subject;
        }

        match_data->code = code;
        match_data->subject_len = u16_len;
        match_data->startchar = (md8->startchar == DG_PCRE2_UNSET) ? DG_PCRE2_UNSET
            : (is_ascii ? md8->startchar : re_u8_off_to_u16_off(subj_u8, md8->startchar));

        for (i = 0; i < match_data->ovec_count * 2; i++) {
            dg_pcre2_size v = md8->ovector[i];
            if (v == DG_PCRE2_UNSET) {
                match_data->ovector[i] = DG_PCRE2_UNSET;
            } else {
                match_data->ovector[i] = is_ascii ? v : re_u8_off_to_u16_off(subj_u8, v);
            }
        }
    }
    match_data->last_rc = rc;

    dg_pcre2_match_data_free(md8);
    if (subj_u8 != stack_u8) g_dg_alloc.free_fn(subj_u8);
    return rc;
}

int EXPORT dg_pcre2_substring_number_from_name_16(const dg_pcre2_code_16 *code,
                                                  dg_pcre2_sptr16 name)
{
    unsigned char nbuf[REGEXP_MAX_NAME_LEN * 4];
    size_t nlen = sizeof(nbuf);

    if (code == NULL || code->u8 == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (dg_utf16_to_utf8(name, DG_PCRE2_ZERO_TERMINATED, nbuf, &nlen, DG_UTF_STRICT) != 0) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    return dg_pcre2_substring_number_from_name(code->u8, nbuf);
}

static int re_resolve_named_in_match_16(const dg_pcre2_match_data_16 *md, dg_pcre2_sptr16 name)
{
    unsigned char nbuf[REGEXP_MAX_NAME_LEN * 4];
    size_t nlen = sizeof(nbuf);
    int idx;
    int first_group;

    if (md == NULL || md->code == NULL || md->code->u8 == NULL || name == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (dg_utf16_to_utf8(name, DG_PCRE2_ZERO_TERMINATED, nbuf, &nlen, DG_UTF_STRICT) != 0) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    idx = re_find_name_head(md->code->u8, (const char *)nbuf, nlen);
    if (idx < 0) {
        return DG_PCRE2_ERROR_NOSUBSTRING;
    }
    first_group = md->code->u8->names[idx].group_idx;
    while (idx >= 0) {
        int g = md->code->u8->names[idx].group_idx;
        if ((dg_pcre2_uint32)g < md->ovec_count &&
            md->ovector[g * 2] != DG_PCRE2_UNSET &&
            md->ovector[g * 2 + 1] != DG_PCRE2_UNSET) {
            return g;
        }
        idx = md->code->u8->names[idx].next_same;
    }
    return first_group;
}

int EXPORT dg_pcre2_substring_length_bynumber_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_size *length)
{
    dg_pcre2_size s;
    dg_pcre2_size e;

    if (match_data == NULL) return DG_PCRE2_ERROR_NULL;
    if (match_data->last_rc < 0) return match_data->last_rc;
    if (number >= match_data->ovec_count) return DG_PCRE2_ERROR_NOSUBSTRING;
    s = match_data->ovector[number * 2];
    e = match_data->ovector[number * 2 + 1];
    if (s == DG_PCRE2_UNSET || e == DG_PCRE2_UNSET || e < s) {
        return DG_PCRE2_ERROR_UNSET;
    }
    if (length != NULL) *length = e - s;
    return 0;
}

int EXPORT dg_pcre2_substring_length_byname_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_sptr16 name,
    dg_pcre2_size *length)
{
    int g;
    if (match_data == NULL || name == NULL) return DG_PCRE2_ERROR_NULL;
    g = re_resolve_named_in_match_16(match_data, name);
    if (g < 0) return g;
    return dg_pcre2_substring_length_bynumber_16(match_data, (dg_pcre2_uint32)g, length);
}

int EXPORT dg_pcre2_substring_copy_bynumber_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar16 *buffer,
    dg_pcre2_size *bufflen)
{
    dg_pcre2_size s;
    dg_pcre2_size e;
    dg_pcre2_size slen;

    if (match_data == NULL || buffer == NULL || bufflen == NULL) return DG_PCRE2_ERROR_NULL;
    if (match_data->last_rc < 0) return match_data->last_rc;
    if (match_data->subject == NULL) return DG_PCRE2_ERROR_UNAVAILABLE;
    if (number >= match_data->ovec_count) return DG_PCRE2_ERROR_NOSUBSTRING;
    s = match_data->ovector[number * 2];
    e = match_data->ovector[number * 2 + 1];
    if (s == DG_PCRE2_UNSET || e == DG_PCRE2_UNSET || e < s) return DG_PCRE2_ERROR_UNSET;
    slen = e - s;
    if (*bufflen < slen + 1) return DG_PCRE2_ERROR_NOMEMORY;
    if (slen > 0) {
        memcpy(buffer, match_data->subject + s, slen * sizeof(dg_pcre2_uchar16));
    }
    buffer[slen] = 0;
    *bufflen = slen;
    return 0;
}

int EXPORT dg_pcre2_substring_copy_byname_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_sptr16 name,
    dg_pcre2_uchar16 *buffer,
    dg_pcre2_size *bufflen)
{
    int g;
    if (match_data == NULL || name == NULL) return DG_PCRE2_ERROR_NULL;
    g = re_resolve_named_in_match_16(match_data, name);
    if (g < 0) return g;
    return dg_pcre2_substring_copy_bynumber_16(match_data, (dg_pcre2_uint32)g, buffer, bufflen);
}

int EXPORT dg_pcre2_substring_get_bynumber_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_uint32 number,
    dg_pcre2_uchar16 **bufferptr,
    dg_pcre2_size *bufflen)
{
    dg_pcre2_size slen = 0;
    dg_pcre2_size cap;
    dg_pcre2_uchar16 *buf;
    int rc;

    if (match_data == NULL || bufferptr == NULL || bufflen == NULL) return DG_PCRE2_ERROR_NULL;
    rc = dg_pcre2_substring_length_bynumber_16(match_data, number, &slen);
    if (rc < 0) return rc;
    buf = (dg_pcre2_uchar16 *)g_dg_alloc.malloc_fn((slen + 1) * sizeof(dg_pcre2_uchar16));
    if (buf == NULL) return DG_PCRE2_ERROR_NOMEMORY;
    cap = slen + 1;
    rc = dg_pcre2_substring_copy_bynumber_16(match_data, number, buf, &cap);
    if (rc < 0) {
        g_dg_alloc.free_fn(buf);
        return rc;
    }
    *bufferptr = buf;
    *bufflen = cap;
    return 0;
}

int EXPORT dg_pcre2_substring_get_byname_16(
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_sptr16 name,
    dg_pcre2_uchar16 **bufferptr,
    dg_pcre2_size *bufflen)
{
    int g;
    if (match_data == NULL || name == NULL) return DG_PCRE2_ERROR_NULL;
    g = re_resolve_named_in_match_16(match_data, name);
    if (g < 0) return g;
    return dg_pcre2_substring_get_bynumber_16(match_data, (dg_pcre2_uint32)g, bufferptr, bufflen);
}

void EXPORT dg_pcre2_substring_free_16(dg_pcre2_uchar16 *buffer)
{
    g_dg_alloc.free_fn(buffer);
}

int EXPORT dg_pcre2_substitute_16(
    const dg_pcre2_code_16 *code,
    dg_pcre2_sptr16 subject,
    dg_pcre2_size length,
    dg_pcre2_size startoffset,
    dg_pcre2_uint32 options,
    dg_pcre2_match_data_16 *match_data,
    dg_pcre2_match_context *mcontext,
    dg_pcre2_sptr16 replacement,
    dg_pcre2_size rlength,
    dg_pcre2_uchar16 *outputbuffer,
    dg_pcre2_size *outlengthptr)
{
    unsigned char stack_subj[512];
    unsigned char stack_repl[256];
    unsigned char stack_out[512];
    unsigned char *subj_u8 = NULL;
    unsigned char *repl_u8 = NULL;
    unsigned char *out_u8 = stack_out;
    size_t u16_len;
    size_t u16_rlen;
    size_t subj_u8_len = 0;
    size_t subj_u8_start = 0;
    size_t repl_u8_len = 0;
    size_t out_u8_len = sizeof(stack_out);
    int check_utf;
    int rc;
    int subst_rc;
    size_t u16_cap;
    int conv_rc;

    if (code == NULL || code->u8 == NULL || subject == NULL ||
        replacement == NULL || outlengthptr == NULL) {
        return DG_PCRE2_ERROR_NULL;
    }
    if (outputbuffer == NULL && *outlengthptr > 0) {
        return DG_PCRE2_ERROR_NULL;
    }

    u16_len = (length == DG_PCRE2_ZERO_TERMINATED) ? re_utf16_strlen(subject) : length;
    u16_rlen = (rlength == DG_PCRE2_ZERO_TERMINATED) ? re_utf16_strlen(replacement) : rlength;
    check_utf = (options & DG_PCRE2_NO_UTF_CHECK) ? 0 : 1;

    rc = re_u16_to_u8_scratch(subject, u16_len, startoffset, check_utf,
                              stack_subj, sizeof(stack_subj),
                              &subj_u8, &subj_u8_len, &subj_u8_start, NULL);
    if (rc < 0) return rc;

    rc = re_u16_to_u8_scratch(replacement, u16_rlen, 0, check_utf,
                              stack_repl, sizeof(stack_repl),
                              &repl_u8, &repl_u8_len, NULL, NULL);
    if (rc < 0) {
        if (subj_u8 != stack_subj) g_dg_alloc.free_fn(subj_u8);
        return rc;
    }

    (void)match_data;
    subst_rc = dg_pcre2_substitute(
        code->u8, subj_u8, subj_u8_len, subj_u8_start,
        (options & ~DG_PCRE2_SUBSTITUTE_MATCHED) | DG_PCRE2_NO_UTF_CHECK | DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH,
        NULL, mcontext, repl_u8, repl_u8_len, out_u8, &out_u8_len);

    if (subst_rc == DG_PCRE2_ERROR_NOMEMORY) {
        out_u8 = (unsigned char *)g_dg_alloc.malloc_fn(out_u8_len);
        if (out_u8 == NULL) {
            if (subj_u8 != stack_subj) g_dg_alloc.free_fn(subj_u8);
            if (repl_u8 != stack_repl) g_dg_alloc.free_fn(repl_u8);
            return DG_PCRE2_ERROR_NOMEMORY;
        }
        subst_rc = dg_pcre2_substitute(
            code->u8, subj_u8, subj_u8_len, subj_u8_start,
            (options & ~DG_PCRE2_SUBSTITUTE_MATCHED) | DG_PCRE2_NO_UTF_CHECK,
            NULL, mcontext, repl_u8, repl_u8_len, out_u8, &out_u8_len);
    }

    if (subj_u8 != stack_subj) g_dg_alloc.free_fn(subj_u8);
    if (repl_u8 != stack_repl) g_dg_alloc.free_fn(repl_u8);

    if (subst_rc < 0) {
        if (out_u8 != stack_out) g_dg_alloc.free_fn(out_u8);
        return subst_rc;
    }

    u16_cap = *outlengthptr;
    conv_rc = dg_utf8_to_utf16(out_u8, out_u8_len, outputbuffer, &u16_cap, DG_UTF_STRICT);
    if (out_u8 != stack_out) g_dg_alloc.free_fn(out_u8);

    if (conv_rc != 0 || outputbuffer == NULL) {
        if (options & DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH) {
            *outlengthptr = u16_cap;
        }
        return DG_PCRE2_ERROR_NOMEMORY;
    }

    *outlengthptr = u16_cap;
    return subst_rc;
}

int EXPORT dg_pcre2_get_error_message_16(int errorcode, dg_pcre2_uchar16 *buffer,
                                         dg_pcre2_size bufflen)
{
    unsigned char tmp[128];
    int rc;
    size_t i;

    if (buffer == NULL || bufflen == 0) {
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    rc = dg_pcre2_get_error_message(errorcode, tmp, sizeof(tmp));
    if (rc == DG_PCRE2_ERROR_BADDATA) {
        size_t flen = strlen((const char *)tmp);
        size_t copy = (flen < bufflen - 1) ? flen : (bufflen - 1);
        for (i = 0; i < copy; i++) buffer[i] = (dg_pcre2_uchar16)tmp[i];
        buffer[copy] = 0;
        return DG_PCRE2_ERROR_BADDATA;
    }
    if (rc < 0) {
        return rc;
    }
    if ((size_t)rc + 1 > bufflen) {
        for (i = 0; i < bufflen - 1; i++) buffer[i] = (dg_pcre2_uchar16)tmp[i];
        buffer[bufflen - 1] = 0;
        return DG_PCRE2_ERROR_NOMEMORY;
    }
    for (i = 0; i <= (size_t)rc; i++) {
        buffer[i] = (dg_pcre2_uchar16)tmp[i];
    }
    return rc;
}
