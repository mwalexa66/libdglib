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
 * @file dgpasswd.c
 * @brief Implementation of the strong Chrome-like & phonetic easy-to-remember
 *        password generator module (narrow and Unicode @c _w).
 *
 * Strictly compliant with ANSI C (C89/C90).
 */

#include "libdglib.h"
#include "dgpasswd.h"
#include "dghash.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

/* =========================================================================
 * Secure memory scrub & unbiased CSPRNG helper (backed by dghash SHA-256)
 * ========================================================================= */

#define DG_PWD_RNG_BUF_SIZE 64
#define DG_PWD_MAX_BOUNDS   128

typedef struct dg_pwd_rng {
    unsigned char buf[DG_PWD_RNG_BUF_SIZE];
    size_t        pos;
    unsigned long call_seq;
} dg_pwd_rng;

static void dg_pwd_secure_zero(void *ptr, size_t len)
{
    volatile unsigned char *p = (volatile unsigned char *)ptr;
    while (len-- > 0) {
        *p++ = 0;
    }
}

static unsigned char dg_pwd_next_byte(dg_pwd_rng *rng)
{
    if (rng->pos >= DG_PWD_RNG_BUF_SIZE) {
        char salt_tag[32];
        unsigned long seq = ++rng->call_seq;
        size_t i;

        /* Fold call sequence & stack entropy into dg_rand_bytes() SHA-256 mixer */
        salt_tag[0] = 'D';
        salt_tag[1] = 'G';
        salt_tag[2] = 'P';
        salt_tag[3] = 'W';
        for (i = 0; i < 8; ++i) {
            unsigned int nib = (unsigned int)((seq >> (i * 4)) & 0x0FUL);
            salt_tag[4 + i] = (char)((nib < 10U) ? ('0' + nib) : ('a' + (nib - 10U)));
        }
        salt_tag[12] = '\0';

        dg_rand_bytes(rng->buf, DG_PWD_RNG_BUF_SIZE, salt_tag);
        rng->pos = 0;
    }
    return rng->buf[rng->pos++];
}

/*
 * Unbiased uniform random integer in [0, limit - 1] via rejection sampling
 * (zero modulo bias).
 */
static size_t dg_pwd_rand_index(dg_pwd_rng *rng, size_t limit)
{
    if (limit <= 1) {
        return 0;
    }

    if (limit <= 256) {
        unsigned int lim = (unsigned int)limit;
        unsigned int threshold = (256U / lim) * lim;
        unsigned int v;
        for (;;) {
            v = (unsigned int)dg_pwd_next_byte(rng);
            if (v < threshold) {
                return (size_t)(v % lim);
            }
        }
    } else {
        unsigned long lim = (unsigned long)limit;
        unsigned long max_v = 0xFFFFFFFFUL;
        unsigned long threshold = max_v - (max_v % lim);
        unsigned long v;
        for (;;) {
            v =  ((unsigned long)dg_pwd_next_byte(rng) << 24)
               | ((unsigned long)dg_pwd_next_byte(rng) << 16)
               | ((unsigned long)dg_pwd_next_byte(rng) << 8)
               |  (unsigned long)dg_pwd_next_byte(rng);
            if (v < threshold) {
                return (size_t)(v % lim);
            }
        }
    }
}

/* =========================================================================
 * Character tables & built-in phonetic syllable dictionary
 * ========================================================================= */

/*
 * Unambiguous Chrome-style alphabets (omits confusing 0/O and 1/I/l).
 */
static const char g_strong_upper[]  = "ABCDEFGHJKLMNPQRSTUVWXYZ";   /* 24 */
static const char g_strong_lower[]  = "abcdefghijkmnopqrstuvwxyz";  /* 25 */
static const char g_strong_digits[] = "23456789";                   /*  8 */
static const char g_strong_syms[]   = "!@#$%^&*-_+=?~";             /* 14 */
static const char g_strong_all[]    =
    "ABCDEFGHJKLMNPQRSTUVWXYZ"
    "abcdefghijkmnopqrstuvwxyz"
    "23456789"
    "!@#$%^&*-_+=?~";                                               /* 71 */

static const char g_easy_digits[]   = "0123456789";
static const char g_easy_syms[]     = "!@#$%&*+-_=?";
static const char g_vowels[]        = "aeiou";

/*
 * 2-letter open Consonant-Vowel (CV) syllables (smooth, pronounceable).
 */
static const char *g_syl_cv2[] = {
    "ba", "be", "bi", "bo", "bu",
    "ca", "ce", "ci", "co", "cu",
    "da", "de", "di", "do", "du",
    "fa", "fe", "fi", "fo", "fu",
    "ga", "ge", "gi", "go", "gu",
    "ha", "he", "hi", "ho", "hu",
    "ka", "ke", "ki", "ko", "ku",
    "la", "le", "li", "lo", "lu",
    "ma", "me", "mi", "mo", "mu",
    "na", "ne", "ni", "no", "nu",
    "pa", "pe", "pi", "po", "pu",
    "ra", "re", "ri", "ro", "ru",
    "sa", "se", "si", "so", "su",
    "ta", "te", "ti", "to", "tu",
    "va", "ve", "vi", "vo", "vu",
    "za", "ze", "zi", "zo", "zu",
    "ja", "je", "jo", "ju",
    "wa", "we", "wi", "wo",
    "ya", "ye", "yo"
};

/*
 * 3-letter liquid consonant-blend + vowel (CCV) syllables (e.g. "bra" in "domobravodi").
 */
static const char *g_syl_ccv3[] = {
    "bra", "bre", "bri", "bro", "bru",
    "cla", "cle", "cli", "clo",
    "cra", "cre", "cri", "cro",
    "dra", "dre", "dri", "dro",
    "fla", "fle", "fli", "flo",
    "fra", "fre", "fri", "fro",
    "gla", "gle", "gli", "glo",
    "gra", "gre", "gri", "gro",
    "pla", "ple", "pli", "plo",
    "pra", "pre", "pri", "pro",
    "sca", "sco", "spa", "spe", "spi", "spo",
    "sta", "ste", "sti", "sto",
    "tra", "tre", "tri", "tro"
};

/*
 * 3-letter vowel-rich open syllables (CVV, e.g. "teo", "leo", "rio", "lia").
 */
static const char *g_syl_cvv3[] = {
    "bea", "bio", "cia", "deo", "dio",
    "gea", "gio", "lea", "leo", "lia",
    "mea", "mio", "nea", "neo", "nia",
    "pia", "rea", "ria", "rio", "sea",
    "sia", "tea", "teo", "tia", "vea", "via"
};

/*
 * 3-letter resonant consonant-ending syllables (CVC/VCC, e.g. "ant", "sol", "mar").
 * Followed by vowel-led continuations (e.g. "ant" + "eo" -> "anteo") for smooth flow.
 */
static const char *g_syl_cvc3[] = {
    "ant", "art", "bal", "bar", "bel", "car",
    "cor", "dal", "dar", "del", "dor", "fal",
    "far", "gar", "lan", "mal", "mar", "mel",
    "mon", "mor", "nor", "pal", "par", "ren",
    "sal", "san", "sel", "sol", "tal", "tor",
    "val", "vel", "ver"
};

/*
 * 2-letter vowel-led continuations used after consonant-ending syllables
 * (e.g. "ant" + "eo" -> "anteo", "sol" + "ia" -> "solia").
 */
static const char *g_syl_v2[] = {
    "ai", "ao", "ea", "ei", "eo", "ia", "io", "oa", "oi",
    "al", "el", "il", "ol", "an", "en", "in", "on", "ar", "er", "ir", "or"
};

#define DG_ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

static int dg_pwd_is_vowel(char c)
{
    return (c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u');
}

/* =========================================================================
 * Strong Chrome-like password builder
 * ========================================================================= */

static void dg_pwd_gen_strong(dg_pwd_rng *rng, char *out, size_t buf_len)
{
    size_t target_len;
    size_t pos;
    size_t i;
    size_t min_per_class;
    size_t upper_len  = sizeof(g_strong_upper)  - 1;
    size_t lower_len  = sizeof(g_strong_lower)  - 1;
    size_t digits_len = sizeof(g_strong_digits) - 1;
    size_t syms_len   = sizeof(g_strong_syms)   - 1;
    size_t all_len    = sizeof(g_strong_all)    - 1;

    if (out == NULL || buf_len == 0) {
        return;
    }
    if (buf_len == 1) {
        out[0] = '\0';
        return;
    }

    target_len = buf_len - 1;
    pos = 0;

    if (target_len >= 4) {
        min_per_class = (target_len >= 12) ? 2 : 1;
        for (i = 0; i < min_per_class; ++i) {
            out[pos++] = g_strong_upper[dg_pwd_rand_index(rng, upper_len)];
            out[pos++] = g_strong_lower[dg_pwd_rand_index(rng, lower_len)];
            out[pos++] = g_strong_digits[dg_pwd_rand_index(rng, digits_len)];
            out[pos++] = g_strong_syms[dg_pwd_rand_index(rng, syms_len)];
        }
    } else if (target_len == 3) {
        out[pos++] = g_strong_upper[dg_pwd_rand_index(rng, upper_len)];
        out[pos++] = g_strong_lower[dg_pwd_rand_index(rng, lower_len)];
        out[pos++] = g_strong_digits[dg_pwd_rand_index(rng, digits_len)];
    }

    while (pos < target_len) {
        out[pos++] = g_strong_all[dg_pwd_rand_index(rng, all_len)];
    }

    /* Unbiased Fisher-Yates shuffle */
    for (i = target_len - 1; i > 0; --i) {
        size_t j = dg_pwd_rand_index(rng, i + 1);
        char tmp = out[i];
        out[i] = out[j];
        out[j] = tmp;
    }

    out[target_len] = '\0';
}

/* =========================================================================
 * Easy-to-remember phonetic password builder (with optional salting)
 * ========================================================================= */

static void dg_pwd_insert_char(char *buf, size_t *cur_len, size_t ins_pos,
                               char ch, size_t *bounds, size_t bound_count)
{
    size_t i;

    if (ins_pos > *cur_len) {
        ins_pos = *cur_len;
    }

    memmove(buf + ins_pos + 1, buf + ins_pos, (*cur_len - ins_pos));
    buf[ins_pos] = ch;
    (*cur_len)++;

    for (i = 0; i < bound_count; ++i) {
        if (bounds[i] >= ins_pos) {
            bounds[i]++;
        }
    }
}

static void dg_pwd_gen_easy(dg_pwd_rng *rng, char *out, size_t buf_len,
                            int easypwd_salt)
{
    size_t target_len;
    size_t base_len;
    size_t cur_len;
    size_t bounds[DG_PWD_MAX_BOUNDS];
    size_t bound_count;
    int want_upper;
    int want_digit;
    int want_symbol;
    size_t extra;
    int prev_ended_cons;

    if (out == NULL || buf_len == 0) {
        return;
    }
    if (buf_len == 1) {
        out[0] = '\0';
        return;
    }

    target_len = buf_len - 1;

    /* Decode salt flag: 0 = none, 1 (DG_PASSWD_SALT_ALL) = all 3, else bitmask */
    want_upper  = 0;
    want_digit  = 0;
    want_symbol = 0;
    if (easypwd_salt != 0) {
        if ((easypwd_salt & DG_PASSWD_SALT_ALL) != 0) {
            want_upper  = 1;
            want_digit  = 1;
            want_symbol = 1;
        } else {
            want_upper  = ((easypwd_salt & DG_PASSWD_SALT_UPPER)  != 0) ? 1 : 0;
            want_digit  = ((easypwd_salt & DG_PASSWD_SALT_DIGIT)  != 0) ? 1 : 0;
            want_symbol = ((easypwd_salt & DG_PASSWD_SALT_SYMBOL) != 0) ? 1 : 0;
        }
    }

    /* Reserve room for inserted digit and/or symbol while keeping at least 1 letter if possible */
    extra = (size_t)(want_digit + want_symbol);
    if (extra >= target_len) {
        if (target_len == 1) {
            want_digit  = 0;
            want_symbol = 0;
            extra = 0;
        } else if (target_len == 2) {
            /* Keep 1 phonetic letter + 1 salt char */
            if (want_digit && want_symbol) {
                want_symbol = 0;
                extra = 1;
            }
        }
    }

    base_len = target_len - extra;
    cur_len = 0;
    bound_count = 0;
    prev_ended_cons = 0;

    /* Assemble smooth phonetic base from syllable tables */
    while (cur_len < base_len) {
        size_t rem = base_len - cur_len;
        const char *syl = NULL;
        size_t syl_len = 0;
        char single_v[2];

        if (bound_count < DG_PWD_MAX_BOUNDS) {
            bounds[bound_count++] = cur_len;
        }

        if (rem == 1) {
            single_v[0] = g_vowels[dg_pwd_rand_index(rng, 5)];
            single_v[1] = '\0';
            syl = single_v;
            syl_len = 1;
        } else if (rem == 2) {
            if (prev_ended_cons) {
                syl = g_syl_v2[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_v2))];
            } else {
                syl = g_syl_cv2[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_cv2))];
            }
            syl_len = 2;
        } else {
            size_t roll = dg_pwd_rand_index(rng, 100);
            if (prev_ended_cons) {
                /* Prefer vowel-led continuation after a consonant ending (e.g. "ant"+"eo") */
                if (roll < 70) {
                    syl = g_syl_v2[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_v2))];
                    syl_len = 2;
                } else {
                    syl = g_syl_cv2[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_cv2))];
                    syl_len = 2;
                }
            } else {
                if (roll < 56) {
                    syl = g_syl_cv2[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_cv2))];
                    syl_len = 2;
                } else if (roll < 78) {
                    syl = g_syl_ccv3[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_ccv3))];
                    syl_len = 3;
                } else if (roll < 90) {
                    syl = g_syl_cvv3[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_cvv3))];
                    syl_len = 3;
                } else if (rem >= 5) {
                    syl = g_syl_cvc3[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_cvc3))];
                    syl_len = 3;
                } else {
                    syl = g_syl_cv2[dg_pwd_rand_index(rng, DG_ARRAY_LEN(g_syl_cv2))];
                    syl_len = 2;
                }
            }
        }

        memcpy(out + cur_len, syl, syl_len);
        cur_len += syl_len;
        prev_ended_cons = !dg_pwd_is_vowel(syl[syl_len - 1]);
    }

    /* Apply optional uppercase salt at a syllable start for natural readability */
    if (want_upper && cur_len > 0) {
        size_t up_pos;
        if (bound_count > 0) {
            up_pos = bounds[dg_pwd_rand_index(rng, bound_count)];
        } else {
            up_pos = dg_pwd_rand_index(rng, cur_len);
        }
        if (out[up_pos] >= 'a' && out[up_pos] <= 'z') {
            out[up_pos] = (char)(out[up_pos] - ('a' - 'A'));
        }
    }

    /* Build candidate insertion slots at syllable boundaries + tail */
    if (want_digit || want_symbol) {
        size_t slots[DG_PWD_MAX_BOUNDS + 1];
        size_t slot_count = 0;
        size_t i;
        size_t digit_slot_idx = (size_t)-1;

        for (i = 0; i < bound_count && slot_count < DG_PWD_MAX_BOUNDS; ++i) {
            slots[slot_count++] = bounds[i];
        }
        slots[slot_count++] = cur_len;

        if (want_digit) {
            char dch = g_easy_digits[dg_pwd_rand_index(rng, sizeof(g_easy_digits) - 1)];
            size_t ins_pos;
            digit_slot_idx = dg_pwd_rand_index(rng, slot_count);
            ins_pos = slots[digit_slot_idx];
            dg_pwd_insert_char(out, &cur_len, ins_pos, dch, slots, slot_count);
        }

        if (want_symbol) {
            char sch = g_easy_syms[dg_pwd_rand_index(rng, sizeof(g_easy_syms) - 1)];
            size_t sym_slot_idx;
            size_t ins_pos;

            if (slot_count > 1 && digit_slot_idx != (size_t)-1) {
                sym_slot_idx = dg_pwd_rand_index(rng, slot_count - 1);
                if (sym_slot_idx >= digit_slot_idx) {
                    sym_slot_idx++;
                }
            } else {
                sym_slot_idx = dg_pwd_rand_index(rng, slot_count);
            }
            ins_pos = slots[sym_slot_idx];
            dg_pwd_insert_char(out, &cur_len, ins_pos, sch, slots, slot_count);
        }
    }

    out[cur_len] = '\0';
}

/* =========================================================================
 * Public API: Narrow & Unicode (_w) password generators
 * ========================================================================= */

void EXPORT dg_password_generate(char *strongbuf, const size_t strongbuf_len,
                                 char *easybuf, const size_t easybuf_len,
                                 const int easypwd_salt)
{
    dg_pwd_rng rng;

    memset(&rng, 0, sizeof(rng));
    rng.pos = DG_PWD_RNG_BUF_SIZE; /* trigger fresh dg_rand_bytes() fill */

    if (strongbuf != NULL && strongbuf_len > 0) {
        dg_pwd_gen_strong(&rng, strongbuf, strongbuf_len);
    }

    if (easybuf != NULL && easybuf_len > 0) {
        dg_pwd_gen_easy(&rng, easybuf, easybuf_len, easypwd_salt);
    }

    dg_pwd_secure_zero(&rng, sizeof(rng));
}

void EXPORT dg_password_generate_w(wchar_t *strongbuf, const size_t strongbuf_len,
                                   wchar_t *easybuf, const size_t easybuf_len,
                                   const int easypwd_salt)
{
    char stack_strong[256];
    char stack_easy[256];
    char *tmp_strong = NULL;
    char *tmp_easy   = NULL;
    int heap_strong  = 0;
    int heap_easy    = 0;
    size_t i;

    if (strongbuf != NULL && strongbuf_len > 0) {
        if (strongbuf_len <= sizeof(stack_strong)) {
            tmp_strong = stack_strong;
        } else {
            tmp_strong = (char *)g_dg_alloc.malloc_fn(strongbuf_len);
            if (tmp_strong == NULL) {
                strongbuf[0] = (wchar_t)0;
            } else {
                heap_strong = 1;
            }
        }
    }

    if (easybuf != NULL && easybuf_len > 0) {
        if (easybuf_len <= sizeof(stack_easy)) {
            tmp_easy = stack_easy;
        } else {
            tmp_easy = (char *)g_dg_alloc.malloc_fn(easybuf_len);
            if (tmp_easy == NULL) {
                easybuf[0] = (wchar_t)0;
            } else {
                heap_easy = 1;
            }
        }
    }

    dg_password_generate(tmp_strong, (tmp_strong != NULL) ? strongbuf_len : 0,
                         tmp_easy,   (tmp_easy   != NULL) ? easybuf_len   : 0,
                         easypwd_salt);

    if (tmp_strong != NULL) {
        for (i = 0; i < strongbuf_len; ++i) {
            strongbuf[i] = (wchar_t)(unsigned char)tmp_strong[i];
            if (tmp_strong[i] == '\0') {
                break;
            }
        }
        dg_pwd_secure_zero(tmp_strong, strongbuf_len);
        if (heap_strong) {
            g_dg_alloc.free_fn(tmp_strong);
        }
    }

    if (tmp_easy != NULL) {
        for (i = 0; i < easybuf_len; ++i) {
            easybuf[i] = (wchar_t)(unsigned char)tmp_easy[i];
            if (tmp_easy[i] == '\0') {
                break;
            }
        }
        dg_pwd_secure_zero(tmp_easy, easybuf_len);
        if (heap_easy) {
            g_dg_alloc.free_fn(tmp_easy);
        }
    }
}

/* =========================================================================
 * Public API: Password entropy estimator (narrow & _w)
 * ========================================================================= */

double EXPORT dg_password_entropy(const char *pwd)
{
    size_t len = 0;
    int has_lower = 0;
    int has_upper = 0;
    int has_digit = 0;
    int has_sym   = 0;
    int has_other = 0;
    int pool = 0;
    const unsigned char *p;

    if (pwd == NULL || *pwd == '\0') {
        return 0.0;
    }

    for (p = (const unsigned char *)pwd; *p != '\0'; ++p) {
        unsigned char c = *p;
        len++;
        if (c >= 'a' && c <= 'z') {
            has_lower = 1;
        } else if (c >= 'A' && c <= 'Z') {
            has_upper = 1;
        } else if (c >= '0' && c <= '9') {
            has_digit = 1;
        } else if (c >= 0x21 && c <= 0x7E) {
            has_sym = 1;
        } else {
            has_other = 1;
        }
    }

    if (has_lower) pool += 26;
    if (has_upper) pool += 26;
    if (has_digit) pool += 10;
    if (has_sym)   pool += 32;
    if (has_other) pool += 32;

    if (pool <= 1) {
        return 0.0;
    }

    return (double)len * (log((double)pool) / log(2.0));
}

double EXPORT dg_password_entropy_w(const wchar_t *pwd)
{
    size_t len = 0;
    int has_lower = 0;
    int has_upper = 0;
    int has_digit = 0;
    int has_sym   = 0;
    int has_other = 0;
    int pool = 0;
    const wchar_t *p;

    if (pwd == NULL || *pwd == (wchar_t)0) {
        return 0.0;
    }

    for (p = pwd; *p != (wchar_t)0; ++p) {
        wchar_t c = *p;
        len++;
        if (c >= (wchar_t)'a' && c <= (wchar_t)'z') {
            has_lower = 1;
        } else if (c >= (wchar_t)'A' && c <= (wchar_t)'Z') {
            has_upper = 1;
        } else if (c >= (wchar_t)'0' && c <= (wchar_t)'9') {
            has_digit = 1;
        } else if (c >= (wchar_t)0x21 && c <= (wchar_t)0x7E) {
            has_sym = 1;
        } else {
            has_other = 1;
        }
    }

    if (has_lower) pool += 26;
    if (has_upper) pool += 26;
    if (has_digit) pool += 10;
    if (has_sym)   pool += 32;
    if (has_other) pool += 32;

    if (pool <= 1) {
        return 0.0;
    }

    return (double)len * (log((double)pool) / log(2.0));
}
