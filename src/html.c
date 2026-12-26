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
 * @file html.c
 * @brief Strict ANSI C89/C90 HTML DOM/SAX parser, resource extractor, and URI toolkit.
 */
#include "libdglib.h"
#include "html.h"

#define HTML_RES_POOL_BLOCK 64
#define HTML_MAX_DEPTH      512

/****************************************************************************
 * Known Tag Registry & Bitset-Backed Tag Trait Tables
 ****************************************************************************/
typedef enum html_known_tag {
    TAG_A = 0,
    TAG_AREA,
    TAG_ARTICLE,
    TAG_ASIDE,
    TAG_AUDIO,
    TAG_BASE,
    TAG_BASEFONT,
    TAG_BGSOUND,
    TAG_BLOCKQUOTE,
    TAG_BODY,
    TAG_BR,
    TAG_COL,
    TAG_DD,
    TAG_DIV,
    TAG_DL,
    TAG_DT,
    TAG_EMBED,
    TAG_FOOTER,
    TAG_FORM,
    TAG_FRAME,
    TAG_H1,
    TAG_H2,
    TAG_H3,
    TAG_H4,
    TAG_H5,
    TAG_H6,
    TAG_HEAD,
    TAG_HEADER,
    TAG_HR,
    TAG_HTML,
    TAG_IFRAME,
    TAG_IMG,
    TAG_INPUT,
    TAG_ISINDEX,
    TAG_LI,
    TAG_LINK,
    TAG_MAIN,
    TAG_META,
    TAG_NAV,
    TAG_OBJECT,
    TAG_OL,
    TAG_OPTION,
    TAG_P,
    TAG_PARAM,
    TAG_PRE,
    TAG_SCRIPT,
    TAG_SECTION,
    TAG_SOURCE,
    TAG_STYLE,
    TAG_TABLE,
    TAG_TBODY,
    TAG_TD,
    TAG_TEXTAREA,
    TAG_TFOOT,
    TAG_TH,
    TAG_THEAD,
    TAG_TITLE,
    TAG_TR,
    TAG_TRACK,
    TAG_UL,
    TAG_VIDEO,
    TAG_WBR,
    TAG_KNOWN_COUNT
} html_known_tag;

/* Sorted alphabetically for O(log N) binary lookup */
static const char * const k_known_tag_names[TAG_KNOWN_COUNT] = {
    "a", "area", "article", "aside", "audio",
    "base", "basefont", "bgsound", "blockquote", "body",
    "br", "col", "dd", "div", "dl",
    "dt", "embed", "footer", "form", "frame",
    "h1", "h2", "h3", "h4", "h5",
    "h6", "head", "header", "hr", "html",
    "iframe", "img", "input", "isindex", "li",
    "link", "main", "meta", "nav", "object",
    "ol", "option", "p", "param", "pre",
    "script", "section", "source", "style", "table",
    "tbody", "td", "textarea", "tfoot", "th",
    "thead", "title", "tr", "track", "ul",
    "video", "wbr"
};

typedef struct html_tag_traits {
    bitset *void_tags;
    bitset *raw_text_tags;
    bitset *rcdata_tags;
    bitset *closes_p_tags;
    int initialized;
} html_tag_traits;

static html_tag_traits g_traits;

static int html_icmp_ascii(const char *a, const char *b)
{
    unsigned char ca;
    unsigned char cb;

    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        return -1;
    }
    if (b == NULL) {
        return 1;
    }

    while (*a != '\0' && *b != '\0') {
        ca = (unsigned char)tolower((unsigned char)*a);
        cb = (unsigned char)tolower((unsigned char)*b);
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        a++;
        b++;
    }
    ca = (unsigned char)tolower((unsigned char)*a);
    cb = (unsigned char)tolower((unsigned char)*b);
    return (int)ca - (int)cb;
}

static int html_lookup_tag_id(const char *tag)
{
    int lo;
    int hi;
    int mid;
    int cmp;

    if (tag == NULL || *tag == '\0') {
        return -1;
    }

    lo = 0;
    hi = TAG_KNOWN_COUNT - 1;
    while (lo <= hi) {
        mid = lo + ((hi - lo) / 2);
        cmp = html_icmp_ascii(tag, k_known_tag_names[mid]);
        if (cmp == 0) {
            return mid;
        }
        if (cmp < 0) {
            hi = mid - 1;
        } else {
            lo = mid + 1;
        }
    }
    return -1;
}

static int html_ensure_traits(void)
{
    if (g_traits.initialized) {
        return 0;
    }

    g_traits.void_tags = bitset_init(TAG_KNOWN_COUNT);
    g_traits.raw_text_tags = bitset_init(TAG_KNOWN_COUNT);
    g_traits.rcdata_tags = bitset_init(TAG_KNOWN_COUNT);
    g_traits.closes_p_tags = bitset_init(TAG_KNOWN_COUNT);

    if (g_traits.void_tags == NULL || g_traits.raw_text_tags == NULL ||
        g_traits.rcdata_tags == NULL || g_traits.closes_p_tags == NULL) {
        bitset_kill(g_traits.void_tags);
        bitset_kill(g_traits.raw_text_tags);
        bitset_kill(g_traits.rcdata_tags);
        bitset_kill(g_traits.closes_p_tags);
        memset(&g_traits, 0, sizeof(g_traits));
        return -1;
    }

    /* Void / self-closing elements */
    bitset_set(g_traits.void_tags, TAG_AREA);
    bitset_set(g_traits.void_tags, TAG_BASE);
    bitset_set(g_traits.void_tags, TAG_BASEFONT);
    bitset_set(g_traits.void_tags, TAG_BGSOUND);
    bitset_set(g_traits.void_tags, TAG_BR);
    bitset_set(g_traits.void_tags, TAG_COL);
    bitset_set(g_traits.void_tags, TAG_EMBED);
    bitset_set(g_traits.void_tags, TAG_FRAME);
    bitset_set(g_traits.void_tags, TAG_HR);
    bitset_set(g_traits.void_tags, TAG_IMG);
    bitset_set(g_traits.void_tags, TAG_INPUT);
    bitset_set(g_traits.void_tags, TAG_ISINDEX);
    bitset_set(g_traits.void_tags, TAG_LINK);
    bitset_set(g_traits.void_tags, TAG_META);
    bitset_set(g_traits.void_tags, TAG_PARAM);
    bitset_set(g_traits.void_tags, TAG_SOURCE);
    bitset_set(g_traits.void_tags, TAG_TRACK);
    bitset_set(g_traits.void_tags, TAG_WBR);

    /* Raw-text elements (<script>, <style>) */
    bitset_set(g_traits.raw_text_tags, TAG_SCRIPT);
    bitset_set(g_traits.raw_text_tags, TAG_STYLE);

    /* Escapable raw-text RCDATA elements (<title>, <textarea>) */
    bitset_set(g_traits.rcdata_tags, TAG_TITLE);
    bitset_set(g_traits.rcdata_tags, TAG_TEXTAREA);

    /* Block elements that implicitly close an open <p> */
    bitset_set(g_traits.closes_p_tags, TAG_ARTICLE);
    bitset_set(g_traits.closes_p_tags, TAG_ASIDE);
    bitset_set(g_traits.closes_p_tags, TAG_BLOCKQUOTE);
    bitset_set(g_traits.closes_p_tags, TAG_DIV);
    bitset_set(g_traits.closes_p_tags, TAG_DL);
    bitset_set(g_traits.closes_p_tags, TAG_FOOTER);
    bitset_set(g_traits.closes_p_tags, TAG_FORM);
    bitset_set(g_traits.closes_p_tags, TAG_H1);
    bitset_set(g_traits.closes_p_tags, TAG_H2);
    bitset_set(g_traits.closes_p_tags, TAG_H3);
    bitset_set(g_traits.closes_p_tags, TAG_H4);
    bitset_set(g_traits.closes_p_tags, TAG_H5);
    bitset_set(g_traits.closes_p_tags, TAG_H6);
    bitset_set(g_traits.closes_p_tags, TAG_HEADER);
    bitset_set(g_traits.closes_p_tags, TAG_HR);
    bitset_set(g_traits.closes_p_tags, TAG_MAIN);
    bitset_set(g_traits.closes_p_tags, TAG_NAV);
    bitset_set(g_traits.closes_p_tags, TAG_OL);
    bitset_set(g_traits.closes_p_tags, TAG_P);
    bitset_set(g_traits.closes_p_tags, TAG_PRE);
    bitset_set(g_traits.closes_p_tags, TAG_SECTION);
    bitset_set(g_traits.closes_p_tags, TAG_TABLE);
    bitset_set(g_traits.closes_p_tags, TAG_UL);

    g_traits.initialized = 1;
    return 0;
}

static int html_tag_is_void(int tag_id)
{
    if (tag_id < 0 || html_ensure_traits() != 0) {
        return 0;
    }
    return bitset_test(g_traits.void_tags, (size_t)tag_id);
}

static int html_tag_is_raw_text(int tag_id)
{
    if (tag_id < 0 || html_ensure_traits() != 0) {
        return 0;
    }
    return bitset_test(g_traits.raw_text_tags, (size_t)tag_id);
}

static int html_tag_is_rcdata(int tag_id)
{
    if (tag_id < 0 || html_ensure_traits() != 0) {
        return 0;
    }
    return bitset_test(g_traits.rcdata_tags, (size_t)tag_id);
}

static int html_tag_closes_p(int tag_id)
{
    if (tag_id < 0 || html_ensure_traits() != 0) {
        return 0;
    }
    return bitset_test(g_traits.closes_p_tags, (size_t)tag_id);
}

/****************************************************************************
 * HTML Entity & Numeric Reference Decoding (UTF-8 output)
 ****************************************************************************/
typedef struct html_entity_pair {
    const char *name;
    unsigned long cp;
} html_entity_pair;

/*static const html_entity_pair k_html_entities[] = {
    { "amp",    0x0026UL },
    { "apos",   0x0027UL },
    { "bull",   0x2022UL },
    { "cent",   0x00A2UL },
    { "copy",   0x00A9UL },
    { "deg",    0x00B0UL },
    { "divide", 0x00F7UL },
    { "euro",   0x20ACUL },
    { "gt",     0x003EUL },
    { "hellip", 0x2026UL },
    { "laquo",  0x00ABUL },
    { "ldquo",  0x201CUL },
    { "lsquo",  0x2018UL },
    { "lt",     0x003CUL },
    { "mdash",  0x2014UL },
    { "middot", 0x00B7UL },
    { "nbsp",   0x00A0UL },
    { "ndash",  0x2013UL },
    { "para",   0x00B6UL },
    { "plusmn", 0x00B1UL },
    { "pound",  0x00A3UL },
    { "quot",   0x0022UL },
    { "raquo",  0x00BBUL },
    { "rdquo",  0x201DUL },
    { "reg",    0x00AEUL },
    { "rsquo",  0x2019UL },
    { "sect",   0x00A7UL },
    { "times",  0x00D7UL },
    { "trade",  0x2122UL },
    { "yen",    0x00A5UL }
};
*/
static const html_entity_pair k_html_entities[] = {
    { "AElig",  198UL }, { "AMP", 38UL }, { "Aacute", 193UL }, { "Acirc", 194UL },
    { "Agrave", 192UL }, { "Aring", 197UL }, { "Atilde", 195UL }, { "Auml", 196UL },
    { "COPY", 169UL }, { "Ccedil", 199UL }, { "ETH", 208UL }, { "Eacute", 201UL },
    { "Ecirc", 202UL }, { "Egrave", 200UL }, { "Euml", 203UL }, { "GT", 62UL },
    { "Iacute", 205UL }, { "Icirc", 206UL }, { "Igrave", 204UL }, { "Iuml", 207UL },
    { "LT", 60UL }, { "Ntilde", 209UL }, { "Oacute", 211UL }, { "Ocirc", 212UL },
    { "Ograve", 210UL }, { "Oslash", 216UL }, { "Otilde", 213UL }, { "Ouml", 214UL },
    { "QUOT", 34UL }, { "REG", 174UL }, { "THORN", 222UL }, { "Uacute", 218UL },
    { "Ucirc", 219UL }, { "Ugrave", 217UL }, { "Uuml", 220UL }, { "Yacute", 221UL },
    { "aacute", 225UL }, { "acirc", 226UL }, { "acute", 180UL }, { "aelig", 230UL },
    { "agrave", 224UL }, { "amp", 38UL }, { "apos", 39UL }, { "aring", 229UL },
    { "atilde", 227UL }, { "auml", 228UL }, { "brvbar", 166UL }, { "bull", 8226UL },
    { "ccedil", 231UL }, { "cedil", 184UL }, { "cent", 162UL }, { "copy", 169UL },
    { "curren", 164UL }, { "deg", 176UL }, { "divide", 247UL }, { "eacute", 233UL },
    { "ecirc", 234UL }, { "egrave", 232UL }, { "emdash", 8212UL }, { "emsp", 8195UL },
    { "endash", 8211UL }, { "ensp", 8194UL }, { "eth", 240UL }, { "euml", 235UL },
    { "euro", 8364UL }, { "frac12", 189UL }, { "frac14", 188UL }, { "frac34", 190UL },
    { "gt", 62UL }, { "hellip", 8230UL }, { "iacute", 237UL }, { "icirc", 238UL },
    { "iexcl", 161UL }, { "igrave", 236UL }, { "iquest", 191UL }, { "iuml", 239UL },
    { "laquo", 171UL }, { "ldquo", 8220UL }, { "lsquo", 8216UL }, { "lt", 60UL },
    { "macr", 175UL }, { "mdash", 8212UL }, { "micro", 181UL }, { "middot", 183UL },
    { "nbsp", 160UL }, { "ndash", 8211UL }, { "not", 172UL }, { "ntilde", 241UL },
    { "oacute", 243UL }, { "ocirc", 244UL }, { "ograve", 242UL }, { "ordf", 170UL },
    { "ordm", 186UL }, { "oslash", 248UL }, { "otilde", 245UL }, { "ouml", 246UL },
    { "para", 182UL }, { "plusmn", 177UL }, { "pound", 163UL }, { "quot", 34UL },
    { "raquo", 187UL }, { "rdquo", 8221UL }, { "reg", 174UL }, { "rsquo", 8217UL },
    { "sect", 167UL }, { "shy", 173UL }, { "sup1", 185UL }, { "sup2", 178UL },
    { "sup3", 179UL }, { "szlig", 223UL }, { "thinsp", 8201UL }, { "thorn", 254UL },
    { "times", 215UL }, { "trade", 8482UL }, { "uacute", 250UL }, { "ucirc", 251UL },
    { "ugrave", 249UL }, { "uml", 168UL }, { "uuml", 252UL }, { "yacute", 253UL },
    { "yen", 165UL }, { "yuml", 255UL }
};

static const unsigned short k_win1252_c1[32] = {
    0x20ACU, 0x0081U, 0x201AU, 0x0192U, 0x201EU, 0x2026U, 0x2020U, 0x2021U,
    0x02C6U, 0x2030U, 0x0160U, 0x2039U, 0x0152U, 0x008DU, 0x017DU, 0x008FU,
    0x0090U, 0x2018U, 0x2019U, 0x201CU, 0x201DU, 0x2022U, 0x2013U, 0x2014U,
    0x02DCU, 0x2122U, 0x0161U, 0x203AU, 0x0153U, 0x009DU, 0x017EU, 0x0178U
};

static int html_append_utf8_cp(sbuf *out, unsigned long cp)
{
    unsigned char buf[4];

    if (cp >= 0x80UL && cp <= 0x9FUL) {
        cp = (unsigned long)k_win1252_c1[cp - 0x80UL];
    }
    if (cp == 0UL || cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
        cp = 0xFFFDUL;
    }

    if (cp <= 0x7FUL) {
        buf[0] = (unsigned char)cp;
        return sbuf_append_mem(out, buf, 1);
    }
    if (cp <= 0x7FFUL) {
        buf[0] = (unsigned char)(0xC0UL | (cp >> 6));
        buf[1] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, buf, 2);
    }
    if (cp <= 0xFFFFUL) {
        buf[0] = (unsigned char)(0xE0UL | (cp >> 12));
        buf[1] = (unsigned char)(0x80UL | ((cp >> 6) & 0x3FUL));
        buf[2] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, buf, 3);
    }
    buf[0] = (unsigned char)(0xF0UL | (cp >> 18));
    buf[1] = (unsigned char)(0x80UL | ((cp >> 12) & 0x3FUL));
    buf[2] = (unsigned char)(0x80UL | ((cp >> 6) & 0x3FUL));
    buf[3] = (unsigned char)(0x80UL | (cp & 0x3FUL));
    return sbuf_append_mem(out, buf, 4);
}

static unsigned long html_lookup_entity(const char *name, size_t len)
{
    size_t lo;
    size_t hi;
    size_t mid;
    int cmp;

    lo = 0;
    hi = sizeof(k_html_entities) / sizeof(k_html_entities[0]);
    while (lo < hi) {
        mid = lo + ((hi - lo) >> 1);
        cmp = strncmp(name, k_html_entities[mid].name, len);
        if (cmp == 0 && k_html_entities[mid].name[len] == '\0') {
            return k_html_entities[mid].cp;
        } else if (cmp <= 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return 0UL;
}
static int html_decode_entities(const char *src, size_t len, sbuf *out)
{
    size_t i;
    size_t j;
    char name_buf[16];
    size_t nlen;
    unsigned long cp;
    int is_hex;
    unsigned int digit;

    i = 0;

    while (i < len) {
        if (src[i] != '&') {
            if (sbuf_append_char(out, src[i]) != 0) {
                return HTML_ERR_NOMEM;
            }
            i++;
            continue;
        }

        if (i + 2 < len && src[i + 1] == '#') {
            j = i + 2;
            is_hex = 0;
            if (src[j] == 'x' || src[j] == 'X') {
                is_hex = 1;
                j++;
            }
            cp = 0;
            nlen = 0;
            while (j < len && nlen < 8) {
                if (src[j] >= '0' && src[j] <= '9') {
                    digit = (unsigned int)(src[j] - '0');
                } else if (is_hex && src[j] >= 'a' && src[j] <= 'f') {
                    digit = (unsigned int)(10 + (src[j] - 'a'));
                } else if (is_hex && src[j] >= 'A' && src[j] <= 'F') {
                    digit = (unsigned int)(10 + (src[j] - 'A'));
                } else {
                    break;
                }
                cp = (cp * (is_hex ? 16UL : 10UL)) + (unsigned long)digit;
                j++;
                nlen++;
            }
            if (nlen > 0 && j < len && src[j] == ';') {
                if (html_append_utf8_cp(out, cp) != 0) {
                    return HTML_ERR_NOMEM;
                }
                i = j + 1;
                continue;
            }
        } else {
            j = i + 1;
            nlen = 0;
            while (j < len && nlen < sizeof(name_buf) - 1 &&
                   isalnum((unsigned char)src[j])) {
                name_buf[nlen++] = src[j++];
            }
            name_buf[nlen] = '\0';
            if (nlen > 0 && j < len && src[j] == ';') {
               /* size_t k; old way - linear search 
                int matched;

                matched = 0;
                for (k = 0; k < num_entities; k++) {
                    if (strcmp(name_buf, k_html_entities[k].name) == 0) {
                        if (html_append_utf8_cp(out, k_html_entities[k].cp) != 0) {
                            return HTML_ERR_NOMEM;
                        }
                        i = j + 1;
                        matched = 1;
                        break;
                    }
                }
                if (matched) {
                    continue;
                }
				*/
				unsigned long found = html_lookup_entity(name_buf, nlen);
				if (found != 0UL) {
					if (html_append_utf8_cp(out, found) != 0) {
						return HTML_ERR_NOMEM;
					}
					i = j + 1;
					continue;
				}
            }
        }

        if (sbuf_append_char(out, '&') != 0) {
            return HTML_ERR_NOMEM;
        }
        i++;
    }

    return HTML_OK;
}

/****************************************************************************
 * Resource Classification & srcset Splitting Helpers
 ****************************************************************************/
static int html_rel_has_token(const char *rel_val, const char *token)
{
    const char *p;
    const char *start;
    size_t tok_len;
    size_t seg_len;
    size_t i;

    if (rel_val == NULL || token == NULL) {
        return 0;
    }

    tok_len = strlen(token);
    p = rel_val;

    while (*p != '\0') {
        while (*p != '\0' && isspace((unsigned char)*p)) {
            p++;
        }
        start = p;
        while (*p != '\0' && !isspace((unsigned char)*p)) {
            p++;
        }
        seg_len = (size_t)(p - start);
        if (seg_len == tok_len) {
            int eq;

            eq = 1;
            for (i = 0; i < tok_len; i++) {
                if (tolower((unsigned char)start[i]) !=
                    tolower((unsigned char)token[i])) {
                    eq = 0;
                    break;
                }
            }
            if (eq) {
                return 1;
            }
        }
    }
    return 0;
}

static int html_classify_attr_resource(const char *tag, const char *attr,
                                       const char *rel_hint,
                                       const char *type_hint,
                                       html_res_type *out_type)
{
    if (tag == NULL || attr == NULL || out_type == NULL) {
        return 0;
    }

    if (html_icmp_ascii(tag, "a") == 0 || html_icmp_ascii(tag, "area") == 0) {
        if (html_icmp_ascii(attr, "href") == 0) {
            *out_type = HTML_RES_LINK;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "base") == 0) {
        if (html_icmp_ascii(attr, "href") == 0) {
            *out_type = HTML_RES_LINK;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "form") == 0) {
        if (html_icmp_ascii(attr, "action") == 0) {
            *out_type = HTML_RES_LINK;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "img") == 0) {
        if (html_icmp_ascii(attr, "src") == 0 ||
            html_icmp_ascii(attr, "data-src") == 0 ||
            html_icmp_ascii(attr, "srcset") == 0) {
            *out_type = HTML_RES_IMAGE;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "input") == 0) {
        if (html_icmp_ascii(attr, "src") == 0 &&
            type_hint != NULL && html_icmp_ascii(type_hint, "image") == 0) {
            *out_type = HTML_RES_IMAGE;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "link") == 0) {
        if (html_icmp_ascii(attr, "href") == 0) {
            if (html_rel_has_token(rel_hint, "stylesheet")) {
                *out_type = HTML_RES_STYLESHEET;
                return 1;
            }
            if (html_rel_has_token(rel_hint, "icon") ||
                html_rel_has_token(rel_hint, "apple-touch-icon")) {
                *out_type = HTML_RES_IMAGE;
                return 1;
            }
            if (html_rel_has_token(rel_hint, "preload") ||
                html_rel_has_token(rel_hint, "canonical") ||
                html_rel_has_token(rel_hint, "alternate")) {
                *out_type = HTML_RES_LINK;
                return 1;
            }
        }
    } else if (html_icmp_ascii(tag, "script") == 0) {
        if (html_icmp_ascii(attr, "src") == 0) {
            *out_type = HTML_RES_SCRIPT;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "iframe") == 0 ||
               html_icmp_ascii(tag, "frame") == 0 ||
               html_icmp_ascii(tag, "embed") == 0) {
        if (html_icmp_ascii(attr, "src") == 0) {
            *out_type = HTML_RES_FRAME;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "object") == 0) {
        if (html_icmp_ascii(attr, "data") == 0) {
            *out_type = HTML_RES_FRAME;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "video") == 0) {
        if (html_icmp_ascii(attr, "poster") == 0) {
            *out_type = HTML_RES_IMAGE;
            return 1;
        }
        if (html_icmp_ascii(attr, "src") == 0) {
            *out_type = HTML_RES_MEDIA;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "audio") == 0 ||
               html_icmp_ascii(tag, "track") == 0) {
        if (html_icmp_ascii(attr, "src") == 0) {
            *out_type = HTML_RES_MEDIA;
            return 1;
        }
    } else if (html_icmp_ascii(tag, "source") == 0) {
        if (html_icmp_ascii(attr, "srcset") == 0) {
            *out_type = HTML_RES_IMAGE;
            return 1;
        }
        if (html_icmp_ascii(attr, "src") == 0) {
            *out_type = HTML_RES_MEDIA;
            return 1;
        }
    }

    return 0;
}

/* Iterate comma-separated URL candidates inside an HTML srcset attribute */
static int html_for_each_srcset(const char *srcset,
                                int (*fn)(const char *url, size_t len, void *ctx),
                                void *ctx)
{
    const char *p;
    const char *url_start;
    const char *url_end;
    int rc;

    if (srcset == NULL || fn == NULL) {
        return 0;
    }

    p = srcset;
    while (*p != '\0') {
        while (*p != '\0' && (isspace((unsigned char)*p) || *p == ',')) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        url_start = p;
        while (*p != '\0' && !isspace((unsigned char)*p) && *p != ',') {
            p++;
        }
        url_end = p;
        if (url_end > url_start) {
            rc = fn(url_start, (size_t)(url_end - url_start), ctx);
            if (rc != 0) {
                return rc;
            }
        }
        while (*p != '\0' && *p != ',') {
            p++;
        }
        if (*p == ',') {
            p++;
        }
    }
    return 0;
}

/****************************************************************************
 * Core SAX Parser Engine
 ****************************************************************************/
typedef struct html_sax_attr_tmp {
    sbuf *name;
    sbuf *value;
} html_sax_attr_tmp;

typedef struct html_srcset_sax_ctx {
    const html_sax_callbacks *cb;
    void *user_ctx;
    const char *tag;
    const char *attr;
    size_t line;
    sbuf *tmp;
} html_srcset_sax_ctx;

static int html_sax_srcset_cb(const char *url, size_t len, void *ctx)
{
    html_srcset_sax_ctx *sc;

    sc = (html_srcset_sax_ctx *)ctx;
    sbuf_clear(sc->tmp);
    if (sbuf_append_mem(sc->tmp, url, len) != 0) {
        return HTML_ERR_NOMEM;
    }
    if (sc->cb->on_image != NULL) {
        if (sc->cb->on_image(sc->user_ctx, sc->tag, sc->attr,
                             sbuf_cstr(sc->tmp), sc->line) != 0) {
            return HTML_ERR_ABORTED;
        }
    }
    return 0;
}

static void html_sax_emit_error(const html_sax_callbacks *cb, void *user_ctx,
                                int code, size_t line, size_t col,
                                const char *msg)
{
    if (cb != NULL && cb->on_error != NULL) {
        cb->on_error(user_ctx, code, line, col, msg);
    }
}

static size_t html_count_lines_in_span(const char *s, size_t len)
{
    size_t i;
    size_t lines;

    lines = 0;
    for (i = 0; i < len; i++) {
        if (s[i] == '\n') {
            lines++;
        }
    }
    return lines;
}

static int html_find_raw_close(const char *src, size_t len, size_t pos,
                               const char *tag, size_t *out_end_pos,
                               size_t *out_after_tag)
{
    size_t tlen;
    size_t i;

    tlen = strlen(tag);
    i = pos;
    while (i + 2 + tlen < len) {
        if (src[i] == '<' && src[i + 1] == '/') {
            size_t k;
            int match;

            match = 1;
            for (k = 0; k < tlen; k++) {
                if (tolower((unsigned char)src[i + 2 + k]) !=
                    tolower((unsigned char)tag[k])) {
                    match = 0;
                    break;
                }
            }
            if (match) {
                size_t scan;

                scan = i + 2 + tlen;
                while (scan < len && isspace((unsigned char)src[scan])) {
                    scan++;
                }
                if (scan < len && src[scan] == '>') {
                    *out_end_pos = i;
                    *out_after_tag = scan + 1;
                    return 1;
                }
            }
        }
        i++;
    }
    return 0;
}

int EXPORT html_sax_parse_str(const char *src, size_t len,
                              const html_sax_callbacks *cb, void *user_ctx,
                              int options)
{
    size_t pos;
    size_t line;
    int preserve_case;
    sbuf *tag_buf;
    sbuf *attr_name;
    sbuf *attr_val_raw;
    sbuf *attr_val_dec;
    sbuf *text_buf;
    sbuf *rel_hint;
    sbuf *type_hint;
    sbuf *media_hint;
    sbuf *script_src;
    html_sax_attr_tmp *attrs;
    size_t attr_count;
    size_t attr_cap;
    int rc;

    if (src == NULL && len > 0) {
        return HTML_ERR_INVALID;
    }

    preserve_case = ((options & HTML_OPT_PRESERVE_CASE) != 0) ? 1 : 0;
    rc = HTML_OK;

    tag_buf = sbuf_init(32);
    attr_name = sbuf_init(32);
    attr_val_raw = sbuf_init(128);
    attr_val_dec = sbuf_init(128);
    text_buf = sbuf_init(256);
    rel_hint = sbuf_init(32);
    type_hint = sbuf_init(32);
    media_hint = sbuf_init(32);
    script_src = sbuf_init(128);
    attr_cap = 16;
    attr_count = 0;
    attrs = (html_sax_attr_tmp *)g_dg_alloc.calloc_fn(attr_cap, sizeof(html_sax_attr_tmp));

    if (tag_buf == NULL || attr_name == NULL || attr_val_raw == NULL ||
        attr_val_dec == NULL || text_buf == NULL || rel_hint == NULL ||
        type_hint == NULL || media_hint == NULL || script_src == NULL ||
        attrs == NULL) {
        rc = HTML_ERR_NOMEM;
        goto cleanup;
    }

    pos = 0;
    line = 1;

    /* Skip optional UTF-8 BOM */
    if (len >= 3 &&
        (unsigned char)src[0] == 0xEFU &&
        (unsigned char)src[1] == 0xBBU &&
        (unsigned char)src[2] == 0xBFU) {
        pos = 3;
    }

    while (pos < len) {
        if (src[pos] != '<') {
            size_t start;

            start = pos;
            while (pos < len && src[pos] != '<') {
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            if (cb != NULL && cb->on_text != NULL) {
                sbuf_clear(text_buf);
                if (html_decode_entities(src + start, pos - start, text_buf) != HTML_OK) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }
                if (cb->on_text(user_ctx, sbuf_cstr(text_buf),
                                sbuf_len(text_buf), line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* Comment: <!-- ... --> */
        if (pos + 4 <= len && memcmp(src + pos, "<!--", 4) == 0) {
            size_t start_line;
            size_t body_start;
            size_t body_end;
            int closed;

            start_line = line;
            pos += 4;
            body_start = pos;
            closed = 0;

            while (pos < len) {
                if (pos + 3 <= len && memcmp(src + pos, "-->", 3) == 0) {
                    body_end = pos;
                    pos += 3;
                    closed = 1;
                    break;
                }
                if (pos + 4 <= len && memcmp(src + pos, "--!>", 4) == 0) {
                    body_end = pos;
                    pos += 4;
                    closed = 1;
                    break;
                }
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            if (!closed) {
                body_end = len;
            }
            if (cb != NULL && cb->on_comment != NULL) {
                sbuf_clear(text_buf);
                if (sbuf_append_mem(text_buf, src + body_start,
                                    body_end - body_start) != 0) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }
                if (cb->on_comment(user_ctx, sbuf_cstr(text_buf),
                                   sbuf_len(text_buf), start_line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* CDATA: <![CDATA[ ... ]]> */
        if (pos + 9 <= len && memcmp(src + pos, "<![CDATA[", 9) == 0) {
            size_t start_line;
            size_t body_start;
            size_t body_end;

            start_line = line;
            pos += 9;
            body_start = pos;
            body_end = len;

            while (pos < len) {
                if (pos + 3 <= len && memcmp(src + pos, "]]>", 3) == 0) {
                    body_end = pos;
                    pos += 3;
                    break;
                }
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            if (cb != NULL && cb->on_cdata != NULL) {
                sbuf_clear(text_buf);
                if (sbuf_append_mem(text_buf, src + body_start,
                                    body_end - body_start) != 0) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }
                if (cb->on_cdata(user_ctx, sbuf_cstr(text_buf),
                                 sbuf_len(text_buf), start_line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* DOCTYPE or bogus declaration: <! ... > */
        if (pos + 2 <= len && src[pos + 1] == '!') {
            size_t start_line;
            size_t body_start;
            size_t body_end;
            int is_doctype;

            start_line = line;
            is_doctype = (pos + 9 <= len &&
                          tolower((unsigned char)src[pos + 2]) == 'd' &&
                          tolower((unsigned char)src[pos + 3]) == 'o' &&
                          tolower((unsigned char)src[pos + 4]) == 'c' &&
                          tolower((unsigned char)src[pos + 5]) == 't' &&
                          tolower((unsigned char)src[pos + 6]) == 'y' &&
                          tolower((unsigned char)src[pos + 7]) == 'p' &&
                          tolower((unsigned char)src[pos + 8]) == 'e') ? 1 : 0;

            pos += is_doctype ? 9 : 2;
            while (pos < len && isspace((unsigned char)src[pos])) {
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            body_start = pos;
            while (pos < len && src[pos] != '>') {
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            body_end = pos;
            if (pos < len && src[pos] == '>') {
                pos++;
            }
            if (is_doctype && cb != NULL && cb->on_doctype != NULL) {
                sbuf_clear(text_buf);
                if (sbuf_append_mem(text_buf, src + body_start,
                                    body_end - body_start) != 0) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }
                sbuf_trim(text_buf);
                if (cb->on_doctype(user_ctx, sbuf_cstr(text_buf), start_line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* Processing instruction <? ... > */
        if (pos + 2 <= len && src[pos + 1] == '?') {
            pos += 2;
            while (pos < len && src[pos] != '>') {
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            if (pos < len) {
                pos++;
            }
            continue;
        }

        /* Closing tag: </tag> */
        if (pos + 2 <= len && src[pos + 1] == '/') {
            size_t start_line;
            size_t name_start;

            start_line = line;
            pos += 2;
            while (pos < len && isspace((unsigned char)src[pos])) {
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            name_start = pos;
            while (pos < len && !isspace((unsigned char)src[pos]) &&
                   src[pos] != '>') {
                pos++;
            }
            sbuf_clear(tag_buf);
            if (sbuf_append_mem(tag_buf, src + name_start, pos - name_start) != 0) {
                rc = HTML_ERR_NOMEM;
                break;
            }
            if (!preserve_case) {
                sbuf_to_lower(tag_buf);
            }
            while (pos < len && src[pos] != '>') {
                if (src[pos] == '\n') {
                    line++;
                }
                pos++;
            }
            if (pos < len && src[pos] == '>') {
                pos++;
            }
            if (sbuf_len(tag_buf) > 0 && cb != NULL && cb->on_elem_end != NULL) {
                if (cb->on_elem_end(user_ctx, sbuf_cstr(tag_buf), start_line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* Opening tag: <tag attr="val" ...> */
        if (pos + 1 < len && isalpha((unsigned char)src[pos + 1])) {
            size_t start_line;
            size_t name_start;
            int self_closing;
            int tag_id;
            int is_void;
            size_t i;

            start_line = line;
            pos++;
            name_start = pos;
            while (pos < len && !isspace((unsigned char)src[pos]) &&
                   src[pos] != '>' && src[pos] != '/') {
                pos++;
            }

            sbuf_clear(tag_buf);
            if (sbuf_append_mem(tag_buf, src + name_start, pos - name_start) != 0) {
                rc = HTML_ERR_NOMEM;
                break;
            }
            if (!preserve_case) {
                sbuf_to_lower(tag_buf);
            }

            if (cb != NULL && cb->on_elem_start != NULL) {
                if (cb->on_elem_start(user_ctx, sbuf_cstr(tag_buf), start_line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }

            /* Parse attributes into temporary array so hints like rel/type are known */
            for (i = 0; i < attr_count; i++) {
                sbuf_clear(attrs[i].name);
                sbuf_clear(attrs[i].value);
            }
            attr_count = 0;
            sbuf_clear(rel_hint);
            sbuf_clear(type_hint);
            sbuf_clear(media_hint);
            sbuf_clear(script_src);
            self_closing = 0;

            while (pos < len) {
                size_t a_start;
                int has_val;

                while (pos < len && isspace((unsigned char)src[pos])) {
                    if (src[pos] == '\n') {
                        line++;
                    }
                    pos++;
                }
                if (pos >= len) {
                    break;
                }
                if (src[pos] == '>') {
                    pos++;
                    break;
                }
                if (src[pos] == '/') {
                    self_closing = 1;
                    pos++;
                    if (pos < len && src[pos] == '>') {
                        pos++;
                    }
                    break;
                }

                a_start = pos;
                while (pos < len && !isspace((unsigned char)src[pos]) &&
                       src[pos] != '=' && src[pos] != '>' && src[pos] != '/') {
                    pos++;
                }
                if (pos == a_start) {
                    pos++;
                    continue;
                }

                sbuf_clear(attr_name);
                if (sbuf_append_mem(attr_name, src + a_start, pos - a_start) != 0) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }
                if (!preserve_case) {
                    sbuf_to_lower(attr_name);
                }

                while (pos < len && isspace((unsigned char)src[pos])) {
                    if (src[pos] == '\n') {
                        line++;
                    }
                    pos++;
                }

                has_val = 0;
                sbuf_clear(attr_val_raw);
                sbuf_clear(attr_val_dec);

                if (pos < len && src[pos] == '=') {
                    char quote;
                    size_t v_start;

                    has_val = 1;
                    pos++;
                    while (pos < len && isspace((unsigned char)src[pos])) {
                        if (src[pos] == '\n') {
                            line++;
                        }
                        pos++;
                    }
                    if (pos < len && (src[pos] == '"' || src[pos] == '\'')) {
                        quote = src[pos++];
                        v_start = pos;
                        while (pos < len && src[pos] != quote) {
                            if (src[pos] == '\n') {
                                line++;
                            }
                            pos++;
                        }
                        if (sbuf_append_mem(attr_val_raw, src + v_start,
                                            pos - v_start) != 0) {
                            rc = HTML_ERR_NOMEM;
                            break;
                        }
                        if (pos < len && src[pos] == quote) {
                            pos++;
                        }
                    } else {
                        v_start = pos;
                        while (pos < len && !isspace((unsigned char)src[pos]) &&
                               src[pos] != '>') {
                            pos++;
                        }
                        if (sbuf_append_mem(attr_val_raw, src + v_start,
                                            pos - v_start) != 0) {
                            rc = HTML_ERR_NOMEM;
                            break;
                        }
                    }
                    if (html_decode_entities(sbuf_cstr(attr_val_raw),
                                             sbuf_len(attr_val_raw),
                                             attr_val_dec) != HTML_OK) {
                        rc = HTML_ERR_NOMEM;
                        break;
                    }
                }

                if (attr_count == attr_cap) {
                    html_sax_attr_tmp *grown;
                    size_t new_cap;

                    new_cap = attr_cap * 2;
                    grown = (html_sax_attr_tmp *)g_dg_alloc.realloc_fn(
                        attrs, new_cap * sizeof(html_sax_attr_tmp));
                    if (grown == NULL) {
                        rc = HTML_ERR_NOMEM;
                        break;
                    }
                    memset(grown + attr_cap, 0,
                           (new_cap - attr_cap) * sizeof(html_sax_attr_tmp));
                    attrs = grown;
                    attr_cap = new_cap;
                }

                if (attrs[attr_count].name == NULL) {
                    attrs[attr_count].name = sbuf_init(32);
                }
                if (attrs[attr_count].value == NULL) {
                    attrs[attr_count].value = sbuf_init(64);
                }
                if (attrs[attr_count].name == NULL ||
                    attrs[attr_count].value == NULL) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }

                sbuf_append_sbuf(attrs[attr_count].name, attr_name);
                if (has_val) {
                    sbuf_append_sbuf(attrs[attr_count].value, attr_val_dec);
                }

                if (html_icmp_ascii(sbuf_cstr(attr_name), "rel") == 0) {
                    sbuf_clear(rel_hint);
                    sbuf_append_sbuf(rel_hint, attr_val_dec);
                } else if (html_icmp_ascii(sbuf_cstr(attr_name), "type") == 0) {
                    sbuf_clear(type_hint);
                    sbuf_append_sbuf(type_hint, attr_val_dec);
                } else if (html_icmp_ascii(sbuf_cstr(attr_name), "media") == 0) {
                    sbuf_clear(media_hint);
                    sbuf_append_sbuf(media_hint, attr_val_dec);
                } else if (html_icmp_ascii(sbuf_cstr(attr_name), "src") == 0) {
                    sbuf_clear(script_src);
                    sbuf_append_sbuf(script_src, attr_val_dec);
                }

                attr_count++;
            }

            if (rc != HTML_OK) {
                break;
            }

            /* Fire attribute callbacks and high-level link/image/stylesheet callbacks */
            for (i = 0; i < attr_count; i++) {
                const char *aname;
                const char *aval;
                html_res_type rtype;

                aname = sbuf_cstr(attrs[i].name);
                aval = sbuf_cstr(attrs[i].value);

                if (cb != NULL && cb->on_attr != NULL) {
                    if (cb->on_attr(user_ctx, sbuf_cstr(tag_buf),
                                    aname, aval, start_line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                }

                if (cb != NULL && *aval != '\0' &&
                    html_classify_attr_resource(sbuf_cstr(tag_buf), aname,
                                                sbuf_cstr(rel_hint),
                                                sbuf_cstr(type_hint),
                                                &rtype)) {
                    if (html_icmp_ascii(aname, "srcset") == 0) {
                        html_srcset_sax_ctx sc;

                        sc.cb = cb;
                        sc.user_ctx = user_ctx;
                        sc.tag = sbuf_cstr(tag_buf);
                        sc.attr = aname;
                        sc.line = start_line;
                        sc.tmp = attr_val_raw;
                        if (html_for_each_srcset(aval, html_sax_srcset_cb, &sc) != 0) {
                            rc = HTML_ERR_ABORTED;
                            break;
                        }
                    } else if (rtype == HTML_RES_LINK && cb->on_link != NULL) {
                        if (cb->on_link(user_ctx, sbuf_cstr(tag_buf),
                                        aname, aval, start_line) != 0) {
                            rc = HTML_ERR_ABORTED;
                            break;
                        }
                    } else if (rtype == HTML_RES_IMAGE && cb->on_image != NULL) {
                        if (cb->on_image(user_ctx, sbuf_cstr(tag_buf),
                                         aname, aval, start_line) != 0) {
                            rc = HTML_ERR_ABORTED;
                            break;
                        }
                    } else if (rtype == HTML_RES_STYLESHEET &&
                               cb->on_stylesheet != NULL) {
                        if (cb->on_stylesheet(user_ctx, aval,
                                              sbuf_cstr(media_hint),
                                              start_line) != 0) {
                            rc = HTML_ERR_ABORTED;
                            break;
                        }
                    }
                }
            }

            if (rc != HTML_OK) {
                break;
            }

            tag_id = html_lookup_tag_id(sbuf_cstr(tag_buf));
            is_void = (self_closing || html_tag_is_void(tag_id)) ? 1 : 0;

            if (cb != NULL && cb->on_elem_open_end != NULL) {
                if (cb->on_elem_open_end(user_ctx, sbuf_cstr(tag_buf),
                                         is_void, start_line) != 0) {
                    rc = HTML_ERR_ABORTED;
                    break;
                }
            }

            if (is_void) {
                if (tag_id == TAG_SCRIPT && cb != NULL && cb->on_script != NULL) {
                    if (cb->on_script(user_ctx, sbuf_cstr(script_src),
                                      sbuf_cstr(type_hint), "", 0, start_line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                }
                if (cb != NULL && cb->on_elem_end != NULL) {
                    if (cb->on_elem_end(user_ctx, sbuf_cstr(tag_buf), start_line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                }
                continue;
            }

            /* Raw-text (<script>, <style>) and RCDATA (<title>, <textarea>) handling */
            if (html_tag_is_raw_text(tag_id) || html_tag_is_rcdata(tag_id)) {
                size_t raw_end;
                size_t after_close;
                size_t raw_len;
                size_t close_line;

                if (!html_find_raw_close(src, len, pos, sbuf_cstr(tag_buf),
                                         &raw_end, &after_close)) {
                    raw_end = len;
                    after_close = len;
                }
                raw_len = raw_end - pos;
                close_line = line + html_count_lines_in_span(src + pos, raw_len);

                sbuf_clear(text_buf);
                if (html_tag_is_rcdata(tag_id)) {
                    if (html_decode_entities(src + pos, raw_len, text_buf) != HTML_OK) {
                        rc = HTML_ERR_NOMEM;
                        break;
                    }
                } else {
                    if (sbuf_append_mem(text_buf, src + pos, raw_len) != 0) {
                        rc = HTML_ERR_NOMEM;
                        break;
                    }
                }

                if (sbuf_len(text_buf) > 0 && cb != NULL && cb->on_text != NULL) {
                    if (cb->on_text(user_ctx, sbuf_cstr(text_buf),
                                    sbuf_len(text_buf), line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                }

                if (tag_id == TAG_SCRIPT && cb != NULL && cb->on_script != NULL) {
                    if (cb->on_script(user_ctx, sbuf_cstr(script_src),
                                      sbuf_cstr(type_hint),
                                      sbuf_cstr(text_buf),
                                      sbuf_len(text_buf), line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                } else if (tag_id == TAG_STYLE && cb != NULL && cb->on_style != NULL) {
                    if (cb->on_style(user_ctx, sbuf_cstr(text_buf),
                                     sbuf_len(text_buf), line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                }

                line = close_line;
                pos = after_close;

                if (cb != NULL && cb->on_elem_end != NULL) {
                    if (cb->on_elem_end(user_ctx, sbuf_cstr(tag_buf), line) != 0) {
                        rc = HTML_ERR_ABORTED;
                        break;
                    }
                }
            }
            continue;
        }

        /* Stray '<' in text */
        if (cb != NULL && cb->on_text != NULL) {
            if (cb->on_text(user_ctx, "<", 1, line) != 0) {
                rc = HTML_ERR_ABORTED;
                break;
            }
        }
        pos++;
    }

cleanup:
    if (attrs != NULL) {
        size_t k;
        for (k = 0; k < attr_cap; k++) {
            if (attrs[k].name != NULL) {
                sbuf_kill(attrs[k].name);
            }
            if (attrs[k].value != NULL) {
                sbuf_kill(attrs[k].value);
            }
        }
        g_dg_alloc.free_fn(attrs);
    }
    sbuf_kill(tag_buf);
    sbuf_kill(attr_name);
    sbuf_kill(attr_val_raw);
    sbuf_kill(attr_val_dec);
    sbuf_kill(text_buf);
    sbuf_kill(rel_hint);
    sbuf_kill(type_hint);
    sbuf_kill(media_hint);
    sbuf_kill(script_src);

    if (rc != HTML_OK) {
        html_sax_emit_error(cb, user_ctx, rc, 0, 0, "HTML SAX parse failed");
    }
    return rc;
}

static int html_read_stream_to_sbuf(FILE *fp, sbuf *out)
{
    char chunk[4096];
    size_t nread;

    if (fp == NULL || out == NULL) {
        return HTML_ERR_INVALID;
    }

    while ((nread = fread(chunk, 1, sizeof(chunk), fp)) > 0) {
        if (sbuf_append_mem(out, chunk, nread) != 0) {
            return HTML_ERR_NOMEM;
        }
    }
    if (ferror(fp)) {
        return HTML_ERR_IO;
    }
    return HTML_OK;
}

int EXPORT html_sax_parse_stream(FILE *fp,
                                 const html_sax_callbacks *cb, void *user_ctx,
                                 int options)
{
    sbuf *buf;
    int rc;

    if (fp == NULL) {
        return HTML_ERR_INVALID;
    }
    buf = sbuf_init(4096);
    if (buf == NULL) {
        return HTML_ERR_NOMEM;
    }
    rc = html_read_stream_to_sbuf(fp, buf);
    if (rc == HTML_OK) {
        rc = html_sax_parse_str(sbuf_cstr(buf), sbuf_len(buf),
                                cb, user_ctx, options);
    }
    sbuf_kill(buf);
    return rc;
}

int EXPORT html_sax_parse_file(const char *filename,
                               const html_sax_callbacks *cb, void *user_ctx,
                               int options)
{
    FILE *fp;
    int rc;

    if (filename == NULL) {
        return HTML_ERR_INVALID;
    }
    fp = fopen(filename, "rb");
    if (fp == NULL) {
        html_sax_emit_error(cb, user_ctx, HTML_ERR_IO, 0, 0,
                            "Cannot open HTML file");
        return HTML_ERR_IO;
    }
    rc = html_sax_parse_stream(fp, cb, user_ctx, options);
    fclose(fp);
    return rc;
}

typedef struct html_oneshot_ctx {
    html_res_visit_fn fn;
    void *user_ctx;
} html_oneshot_ctx;

static int html_oneshot_link_cb(void *ctx, const char *tag, const char *attr,
                                const char *url, size_t line)
{
    html_oneshot_ctx *oc = (html_oneshot_ctx *)ctx;
    return oc->fn(oc->user_ctx, HTML_RES_LINK, tag, attr, url, line);
}

static int html_oneshot_image_cb(void *ctx, const char *tag, const char *attr,
                                 const char *url, size_t line)
{
    html_oneshot_ctx *oc = (html_oneshot_ctx *)ctx;
    return oc->fn(oc->user_ctx, HTML_RES_IMAGE, tag, attr, url, line);
}

static int html_oneshot_style_cb(void *ctx, const char *href,
                                 const char *media, size_t line)
{
    html_oneshot_ctx *oc = (html_oneshot_ctx *)ctx;
    (void)media;
    return oc->fn(oc->user_ctx, HTML_RES_STYLESHEET, "link", "href", href, line);
}

int EXPORT html_sax_extract_links(const char *src, size_t len,
                                  html_res_visit_fn on_res, void *user_ctx)
{
    html_sax_callbacks cb;
    html_oneshot_ctx oc;

    if (on_res == NULL) {
        return HTML_ERR_INVALID;
    }
    memset(&cb, 0, sizeof(cb));
    oc.fn = on_res;
    oc.user_ctx = user_ctx;
    cb.on_link = html_oneshot_link_cb;
    return html_sax_parse_str(src, len, &cb, &oc, HTML_OPT_DEFAULT);
}

int EXPORT html_sax_extract_images(const char *src, size_t len,
                                   html_res_visit_fn on_res, void *user_ctx)
{
    html_sax_callbacks cb;
    html_oneshot_ctx oc;

    if (on_res == NULL) {
        return HTML_ERR_INVALID;
    }
    memset(&cb, 0, sizeof(cb));
    oc.fn = on_res;
    oc.user_ctx = user_ctx;
    cb.on_image = html_oneshot_image_cb;
    return html_sax_parse_str(src, len, &cb, &oc, HTML_OPT_DEFAULT);
}

int EXPORT html_sax_extract_stylesheets(const char *src, size_t len,
                                        html_res_visit_fn on_res, void *user_ctx)
{
    html_sax_callbacks cb;
    html_oneshot_ctx oc;

    if (on_res == NULL) {
        return HTML_ERR_INVALID;
    }
    memset(&cb, 0, sizeof(cb));
    oc.fn = on_res;
    oc.user_ctx = user_ctx;
    cb.on_stylesheet = html_oneshot_style_cb;
    return html_sax_parse_str(src, len, &cb, &oc, HTML_OPT_DEFAULT);
}

/****************************************************************************
 * DOM Construction, Intrusive Node/Resource Allocation & ID Index
 ****************************************************************************/
static html_node *html_alloc_node(html_node_type type, const char *name,
                                  const char *value, size_t line)
{
    html_node *n;

    n = (html_node *)dom_newnode(sizeof(html_node));
    if (n == NULL) {
        return NULL;
    }
    memset(n, 0, sizeof(html_node));
    n->type = type;
    n->line = line;

    if (name != NULL) {
        n->name = sbuf_from_cstr(name);
        if (n->name == NULL) {
            dom_freenode(n);
            return NULL;
        }
    }
    if (value != NULL) {
        n->value = sbuf_from_cstr(value);
        if (n->value == NULL) {
            if (n->name != NULL) {
                sbuf_kill(n->name);
            }
            dom_freenode(n);
            return NULL;
        }
    }
    return n;
}

void EXPORT html_freenode(void *ptr)
{
    html_node *n;

    n = (html_node *)ptr;
    if (n != NULL) {
        if (n->name != NULL) {
            sbuf_kill(n->name);
            n->name = NULL;
        }
        if (n->value != NULL) {
            sbuf_kill(n->value);
            n->value = NULL;
        }
        dom_freenode(n);
    }
}

void EXPORT html_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    html_freenode(ptr);
}

html_node EXPORT *html_new_element(const char *tag)
{
    html_node *n;
    int tid;

    if (tag == NULL || *tag == '\0') {
        return NULL;
    }
    n = html_alloc_node(HTML_ELEMENT, tag, NULL, 0);
    if (n != NULL) {
        tid = html_lookup_tag_id(tag);
        n->is_void = html_tag_is_void(tid);
    }
    return n;
}

html_node EXPORT *html_new_attr(const char *name, const char *value)
{
    if (name == NULL || *name == '\0') {
        return NULL;
    }
    return html_alloc_node(HTML_ATTRIBUTE, name, value, 0);
}

html_node EXPORT *html_new_text(const char *text)
{
    return html_alloc_node(HTML_TEXT, NULL, (text != NULL) ? text : "", 0);
}

html_node EXPORT *html_new_comment(const char *comment)
{
    return html_alloc_node(HTML_COMMENT, NULL, (comment != NULL) ? comment : "", 0);
}

static void html_free_resource_fields(html_resource *res)
{
    if (res == NULL) {
        return;
    }
    sbuf_kill(res->tag);
    sbuf_kill(res->attr);
    sbuf_kill(res->url);
    sbuf_kill(res->resolved_url);
}

static void html_clear_resource_lists(html_doc *doc)
{
    html_resource *curr;
    html_resource *next;

    if (doc == NULL) {
        return;
    }
    curr = doc->all_head;
    while (curr != NULL) {
        next = curr->next_all;
        html_free_resource_fields(curr);
        mpool_free(doc->res_pool, curr);
        curr = next;
    }
    doc->all_head = NULL;
    doc->all_tail = NULL;
    doc->links_head = NULL;
    doc->links_tail = NULL;
    doc->images_head = NULL;
    doc->images_tail = NULL;
    doc->styles_head = NULL;
    doc->styles_tail = NULL;
    doc->scripts_head = NULL;
    doc->scripts_tail = NULL;
    doc->link_count = 0;
    doc->image_count = 0;
    doc->style_count = 0;
    doc->script_count = 0;
}

void EXPORT html_kill(html_doc *doc)
{
    if (doc == NULL) {
        return;
    }
    html_clear_resource_lists(doc);
    if (doc->res_pool != NULL) {
        mpool_kill(doc->res_pool);
    }
    if (doc->id_index != NULL) {
        htab_kill(doc->id_index, NULL, NULL, NULL);
    }
    if (doc->tree != NULL) {
        dom_kill(doc->tree, html_freenode_cb, NULL);
    }
    if (doc->base_url != NULL) {
        sbuf_kill(doc->base_url);
    }
    g_dg_alloc.free_fn(doc);
}

static int html_doc_add_resource(html_doc *doc, html_res_type type,
                                 html_node *elem, const char *attr,
                                 const char *url, size_t line)
{
    html_resource *res;

    if (doc == NULL || elem == NULL || url == NULL || *url == '\0') {
        return HTML_OK;
    }

    res = (html_resource *)mpool_calloc(doc->res_pool, 1, sizeof(html_resource));
    if (res == NULL) {
        return HTML_ERR_NOMEM;
    }

    res->type = type;
    res->node = elem;
    res->line = line;
    res->tag = sbuf_from_cstr(sbuf_cstr(elem->name));
    res->attr = sbuf_from_cstr(attr);
    res->url = sbuf_from_cstr(url);
    res->resolved_url = sbuf_init(128);

    if (res->tag == NULL || res->attr == NULL ||
        res->url == NULL || res->resolved_url == NULL) {
        html_free_resource_fields(res);
        mpool_free(doc->res_pool, res);
        return HTML_ERR_NOMEM;
    }

    if (doc->base_url != NULL && !sbuf_is_empty(doc->base_url)) {
        if (html_uri_resolve_str(sbuf_cstr(doc->base_url), url,
                                 res->resolved_url) != HTML_OK) {
            sbuf_clear(res->resolved_url);
            sbuf_append_cstr(res->resolved_url, url);
        }
    } else {
        sbuf_append_cstr(res->resolved_url, url);
    }

    if (doc->all_tail != NULL) {
        doc->all_tail->next_all = res;
    } else {
        doc->all_head = res;
    }
    doc->all_tail = res;

    switch (type) {
        case HTML_RES_LINK:
            if (doc->links_tail != NULL) {
                doc->links_tail->next_type = res;
            } else {
                doc->links_head = res;
            }
            doc->links_tail = res;
            doc->link_count++;
            break;

        case HTML_RES_IMAGE:
            if (doc->images_tail != NULL) {
                doc->images_tail->next_type = res;
            } else {
                doc->images_head = res;
            }
            doc->images_tail = res;
            doc->image_count++;
            break;

        case HTML_RES_STYLESHEET:
            if (doc->styles_tail != NULL) {
                doc->styles_tail->next_type = res;
            } else {
                doc->styles_head = res;
            }
            doc->styles_tail = res;
            doc->style_count++;
            break;

        case HTML_RES_SCRIPT:
            if (doc->scripts_tail != NULL) {
                doc->scripts_tail->next_type = res;
            } else {
                doc->scripts_head = res;
            }
            doc->scripts_tail = res;
            doc->script_count++;
            break;

        default:
            break;
    }

    return HTML_OK;
}

typedef struct html_dom_srcset_ctx {
    html_doc *doc;
    html_node *elem;
    const char *attr;
    size_t line;
    sbuf *tmp;
} html_dom_srcset_ctx;

static int html_dom_srcset_cb(const char *url, size_t len, void *ctx)
{
    html_dom_srcset_ctx *dc;

    dc = (html_dom_srcset_ctx *)ctx;
    sbuf_clear(dc->tmp);
    if (sbuf_append_mem(dc->tmp, url, len) != 0) {
        return HTML_ERR_NOMEM;
    }
    return html_doc_add_resource(dc->doc, HTML_RES_IMAGE, dc->elem,
                                 dc->attr, sbuf_cstr(dc->tmp), dc->line);
}

static int html_index_node_visit(void *node_ptr, void *ctx)
{
    html_doc *doc;
    html_node *n;
    html_node *attr;
    const char *rel_val;
    const char *type_val;

    doc = (html_doc *)ctx;
    n = (html_node *)node_ptr;

    if (n->type != HTML_ELEMENT || n->name == NULL) {
        return 0;
    }

    /* Check <base href="..."> before resolving subsequent links */
    if (html_icmp_ascii(sbuf_cstr(n->name), "base") == 0) {
        const char *bhref;

        bhref = html_get_attr_cstr(n, "href", NULL);
        if (bhref != NULL && *bhref != '\0') {
            if (doc->base_url == NULL) {
                doc->base_url = sbuf_init(128);
            }
            if (doc->base_url != NULL) {
                if (!sbuf_is_empty(doc->base_url)) {
                    sbuf *merged = sbuf_init(128);
                    if (merged != NULL) {
                        if (html_uri_resolve_str(sbuf_cstr(doc->base_url),
                                                 bhref, merged) == HTML_OK) {
                            sbuf_clear(doc->base_url);
                            sbuf_append_sbuf(doc->base_url, merged);
                        }
                        sbuf_kill(merged);
                    }
                } else {
                    sbuf_append_cstr(doc->base_url, bhref);
                }
            }
        }
    }

    rel_val = html_get_attr_cstr(n, "rel", NULL);
    type_val = html_get_attr_cstr(n, "type", NULL);

    for (attr = html_first_attr(n); attr != NULL; attr = html_next_attr(attr)) {
        const char *aname;
        const char *aval;
        html_res_type rtype;

        aname = sbuf_cstr(attr->name);
        aval = sbuf_cstr(attr->value);

        if (html_icmp_ascii(aname, "id") == 0 && *aval != '\0' &&
            doc->id_index != NULL) {
            htab_insert(doc->id_index, (void *)aval, n, NULL);
        }

        if (*aval != '\0' &&
            html_classify_attr_resource(sbuf_cstr(n->name), aname,
                                        rel_val, type_val, &rtype)) {
            if (html_icmp_ascii(aname, "srcset") == 0) {
                html_dom_srcset_ctx dc;

                dc.doc = doc;
                dc.elem = n;
                dc.attr = aname;
                dc.line = n->line;
                dc.tmp = sbuf_init(128);
                if (dc.tmp == NULL) {
                    return HTML_ERR_NOMEM;
                }
                if (html_for_each_srcset(aval, html_dom_srcset_cb, &dc) != 0) {
                    sbuf_kill(dc.tmp);
                    return HTML_ERR_NOMEM;
                }
                sbuf_kill(dc.tmp);
            } else {
                if (html_doc_add_resource(doc, rtype, n, aname,
                                          aval, n->line) != HTML_OK) {
                    return HTML_ERR_NOMEM;
                }
            }
        }
    }

    return 0;
}

int EXPORT html_doc_refresh_resources(html_doc *doc, const char *base_url)
{
    if (doc == NULL || doc->tree == NULL) {
        return HTML_ERR_INVALID;
    }
    if (base_url != NULL) {
        if (doc->base_url == NULL) {
            doc->base_url = sbuf_init(128);
            if (doc->base_url == NULL) {
                return HTML_ERR_NOMEM;
            }
        }
        sbuf_clear(doc->base_url);
        if (sbuf_append_cstr(doc->base_url, base_url) != 0) {
            return HTML_ERR_NOMEM;
        }
    }

    html_clear_resource_lists(doc);
    if (doc->id_index != NULL) {
        htab_kill(doc->id_index, NULL, NULL, NULL);
        doc->id_index = htab_init(64, NULL, NULL);
        if (doc->id_index == NULL) {
            return HTML_ERR_NOMEM;
        }
    }

    if (dom_traverse(dom_root(doc->tree), DOM_TRAVERSE_PRE,
                     html_index_node_visit, doc) != 0) {
        return HTML_ERR_NOMEM;
    }
    return HTML_OK;
}

/* SAX-to-DOM builder state */
typedef struct html_dom_builder {
    html_doc *doc;
    html_node *curr;
    int options;
    int err_code;
} html_dom_builder;

static int html_is_blank_text(const char *s, size_t len)
{
    size_t i;
    for (i = 0; i < len; i++) {
        if (!isspace((unsigned char)s[i])) {
            return 0;
        }
    }
    return 1;
}

static int html_auto_close_for_open(html_dom_builder *b, int new_tag_id)
{
    html_node *p;
    int pid;

    if (new_tag_id < 0) {
        return 0;
    }

    p = b->curr;
    if (p == NULL || p->type != HTML_ELEMENT) {
        return 0;
    }
    pid = html_lookup_tag_id(sbuf_cstr(p->name));

    if (pid == TAG_P && html_tag_closes_p(new_tag_id)) {
        b->curr = (html_node *)dom_parent(p);
        return 1;
    }
    if (pid == TAG_LI && new_tag_id == TAG_LI) {
        b->curr = (html_node *)dom_parent(p);
        return 1;
    }
    if ((pid == TAG_DT || pid == TAG_DD) &&
        (new_tag_id == TAG_DT || new_tag_id == TAG_DD)) {
        b->curr = (html_node *)dom_parent(p);
        return 1;
    }
    if (pid == TAG_OPTION && new_tag_id == TAG_OPTION) {
        b->curr = (html_node *)dom_parent(p);
        return 1;
    }
    if ((pid == TAG_TD || pid == TAG_TH) &&
        (new_tag_id == TAG_TD || new_tag_id == TAG_TH || new_tag_id == TAG_TR)) {
        b->curr = (html_node *)dom_parent(p);
        if (new_tag_id == TAG_TR && b->curr != NULL && b->curr->type == HTML_ELEMENT &&
            html_lookup_tag_id(sbuf_cstr(b->curr->name)) == TAG_TR) {
            b->curr = (html_node *)dom_parent(b->curr);
        }
        return 1;
    }
    if (pid == TAG_TR && new_tag_id == TAG_TR) {
        b->curr = (html_node *)dom_parent(p);
        return 1;
    }
    return 0;
}

static int dom_cb_doctype(void *ctx, const char *doctype, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *n;

    n = html_alloc_node(HTML_DOCTYPE, NULL, doctype, line);
    if (n == NULL) {
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    dom_append_child(b->doc->tree, b->curr, n);
    return 0;
}

static int dom_cb_elem_start(void *ctx, const char *tag, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *n;
    int tid;

    tid = html_lookup_tag_id(tag);
    html_auto_close_for_open(b, tid);

    n = html_alloc_node(HTML_ELEMENT, tag, NULL, line);
    if (n == NULL) {
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    n->is_void = html_tag_is_void(tid);
    dom_append_child(b->doc->tree, b->curr, n);
    b->curr = n;
    return 0;
}

static int dom_cb_attr(void *ctx, const char *tag, const char *name,
                       const char *value, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *a;

    (void)tag;
    a = html_alloc_node(HTML_ATTRIBUTE, name, value, line);
    if (a == NULL) {
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    dom_append_child(b->doc->tree, b->curr, a);
    return 0;
}

static int dom_cb_elem_open_end(void *ctx, const char *tag,
                                int is_void, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;

    (void)tag;
    (void)line;
    if (b->curr != NULL && b->curr->type == HTML_ELEMENT && is_void) {
        b->curr->is_void = 1;
    }
    return 0;
}

static int dom_cb_elem_end(void *ctx, const char *tag, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *scan;

    (void)line;
    scan = b->curr;
    while (scan != NULL && scan->type == HTML_ELEMENT) {
        if (html_icmp_ascii(sbuf_cstr(scan->name), tag) == 0) {
            b->curr = (html_node *)dom_parent(scan);
            return 0;
        }
        scan = (html_node *)dom_parent(scan);
    }
    /* Ignore unmatched stray closing tag */
    return 0;
}

static int dom_cb_text(void *ctx, const char *text, size_t len, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *last;
    html_node *n;

    if (len == 0) {
        return 0;
    }
    if ((b->options & HTML_OPT_STRIP_WHITESPACE) != 0 &&
        html_is_blank_text(text, len)) {
        return 0;
    }

    last = (html_node *)dom_last_child(b->curr);
    if (last != NULL && last->type == HTML_TEXT && last->value != NULL) {
        if (sbuf_append_mem(last->value, text, len) != 0) {
            b->err_code = HTML_ERR_NOMEM;
            return -1;
        }
        return 0;
    }

    n = html_alloc_node(HTML_TEXT, NULL, NULL, line);
    if (n == NULL) {
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    n->value = sbuf_from_mem(text, len);
    if (n->value == NULL) {
        html_freenode(n);
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    dom_append_child(b->doc->tree, b->curr, n);
    return 0;
}

static int dom_cb_comment(void *ctx, const char *comment, size_t len, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *n;

    if ((b->options & HTML_OPT_STRIP_COMMENTS) != 0) {
        return 0;
    }
    n = html_alloc_node(HTML_COMMENT, NULL, NULL, line);
    if (n == NULL) {
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    n->value = sbuf_from_mem(comment, len);
    if (n->value == NULL) {
        html_freenode(n);
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    dom_append_child(b->doc->tree, b->curr, n);
    return 0;
}

static int dom_cb_cdata(void *ctx, const char *data, size_t len, size_t line)
{
    html_dom_builder *b = (html_dom_builder *)ctx;
    html_node *n;

    n = html_alloc_node(HTML_CDATA, NULL, NULL, line);
    if (n == NULL) {
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    n->value = sbuf_from_mem(data, len);
    if (n->value == NULL) {
        html_freenode(n);
        b->err_code = HTML_ERR_NOMEM;
        return -1;
    }
    dom_append_child(b->doc->tree, b->curr, n);
    return 0;
}

html_doc EXPORT *html_parse_str(const char *src, size_t len,
                                const char *base_url, int options,
                                html_error *err)
{
    html_doc *doc;
    html_node *root;
    html_dom_builder builder;
    html_sax_callbacks cb;
    int rc;

    if (err != NULL) {
        memset(err, 0, sizeof(html_error));
    }
    if (src == NULL && len > 0) {
        if (err != NULL) {
            err->code = HTML_ERR_INVALID;
            strcpy(err->msg, "NULL HTML source buffer");
        }
        return NULL;
    }

    doc = (html_doc *)g_dg_alloc.calloc_fn(1, sizeof(html_doc));
    if (doc == NULL) {
        if (err != NULL) {
            err->code = HTML_ERR_NOMEM;
            strcpy(err->msg, "Out of memory");
        }
        return NULL;
    }

    doc->tree = dom_init();
    doc->res_pool = mpool_init(sizeof(html_resource), HTML_RES_POOL_BLOCK);
    doc->id_index = htab_init(64, NULL, NULL);
    if (base_url != NULL && *base_url != '\0') {
        doc->base_url = sbuf_from_cstr(base_url);
    }

    if (doc->tree == NULL || doc->res_pool == NULL || doc->id_index == NULL ||
        (base_url != NULL && *base_url != '\0' && doc->base_url == NULL)) {
        html_kill(doc);
        if (err != NULL) {
            err->code = HTML_ERR_NOMEM;
            strcpy(err->msg, "Failed to initialize DOM pools");
        }
        return NULL;
    }

    root = html_alloc_node(HTML_DOCUMENT, "#document", NULL, 1);
    if (root == NULL) {
        html_kill(doc);
        if (err != NULL) {
            err->code = HTML_ERR_NOMEM;
            strcpy(err->msg, "Failed to allocate document root");
        }
        return NULL;
    }
    dom_set_root(doc->tree, root);

    memset(&builder, 0, sizeof(builder));
    builder.doc = doc;
    builder.curr = root;
    builder.options = options;
    builder.err_code = HTML_OK;

    memset(&cb, 0, sizeof(cb));
    cb.on_doctype = dom_cb_doctype;
    cb.on_elem_start = dom_cb_elem_start;
    cb.on_attr = dom_cb_attr;
    cb.on_elem_open_end = dom_cb_elem_open_end;
    cb.on_elem_end = dom_cb_elem_end;
    cb.on_text = dom_cb_text;
    cb.on_comment = dom_cb_comment;
    cb.on_cdata = dom_cb_cdata;

    rc = html_sax_parse_str(src, len, &cb, &builder, options);
    if (rc != HTML_OK) {
        if (err != NULL) {
            err->code = (builder.err_code != HTML_OK) ? builder.err_code : rc;
            strcpy(err->msg, "HTML DOM construction failed");
        }
        html_kill(doc);
        return NULL;
    }

    if (html_doc_refresh_resources(doc, NULL) != HTML_OK) {
        if (err != NULL) {
            err->code = HTML_ERR_NOMEM;
            strcpy(err->msg, "Failed to index document resources");
        }
        html_kill(doc);
        return NULL;
    }

    return doc;
}

html_doc EXPORT *html_parse_stream(FILE *fp, const char *base_url,
                                   int options, html_error *err)
{
    sbuf *buf;
    html_doc *doc;

    if (err != NULL) {
        memset(err, 0, sizeof(html_error));
    }
    if (fp == NULL) {
        if (err != NULL) {
            err->code = HTML_ERR_INVALID;
            strcpy(err->msg, "NULL FILE stream");
        }
        return NULL;
    }
    buf = sbuf_init(4096);
    if (buf == NULL) {
        if (err != NULL) {
            err->code = HTML_ERR_NOMEM;
            strcpy(err->msg, "Out of memory");
        }
        return NULL;
    }
    if (html_read_stream_to_sbuf(fp, buf) != HTML_OK) {
        sbuf_kill(buf);
        if (err != NULL) {
            err->code = HTML_ERR_IO;
            strcpy(err->msg, "Stream read error");
        }
        return NULL;
    }
    doc = html_parse_str(sbuf_cstr(buf), sbuf_len(buf), base_url, options, err);
    sbuf_kill(buf);
    return doc;
}

html_doc EXPORT *html_parse_file(const char *filename, const char *base_url,
                                 int options, html_error *err)
{
    FILE *fp;
    html_doc *doc;

    if (err != NULL) {
        memset(err, 0, sizeof(html_error));
    }
    if (filename == NULL) {
        if (err != NULL) {
            err->code = HTML_ERR_INVALID;
            strcpy(err->msg, "NULL filename");
        }
        return NULL;
    }
    fp = fopen(filename, "rb");
    if (fp == NULL) {
        if (err != NULL) {
            err->code = HTML_ERR_IO;
            strcpy(err->msg, "Cannot open HTML file");
        }
        return NULL;
    }
    doc = html_parse_stream(fp, base_url, options, err);
    fclose(fp);
    return doc;
}

/****************************************************************************
 * DOM Resource Accessors, Navigation & Editable JS/CSS Helpers
 ****************************************************************************/
const html_resource EXPORT *html_doc_links(const html_doc *doc)
{
    return (doc != NULL) ? doc->links_head : NULL;
}

const html_resource EXPORT *html_doc_images(const html_doc *doc)
{
    return (doc != NULL) ? doc->images_head : NULL;
}

const html_resource EXPORT *html_doc_stylesheets(const html_doc *doc)
{
    return (doc != NULL) ? doc->styles_head : NULL;
}

const html_resource EXPORT *html_doc_scripts(const html_doc *doc)
{
    return (doc != NULL) ? doc->scripts_head : NULL;
}

const html_resource EXPORT *html_doc_all_resources(const html_doc *doc)
{
    return (doc != NULL) ? doc->all_head : NULL;
}

html_node EXPORT *html_root(const html_doc *doc)
{
    return (doc != NULL && doc->tree != NULL) ? (html_node *)dom_root(doc->tree) : NULL;
}

html_node EXPORT *html_get_element_by_id(const html_doc *doc, const char *id)
{
    if (doc == NULL || doc->id_index == NULL || id == NULL || *id == '\0') {
        return NULL;
    }
    return (html_node *)htab_search(doc->id_index, id);
}

html_node EXPORT *html_first_attr(const html_node *elem)
{
    html_node *child;

    if (elem == NULL || elem->type != HTML_ELEMENT) {
        return NULL;
    }
    for (child = (html_node *)dom_first_child(elem);
         child != NULL;
         child = (html_node *)dom_next_sibling(child)) {
        if (child->type == HTML_ATTRIBUTE) {
            return child;
        }
    }
    return NULL;
}

html_node EXPORT *html_next_attr(const html_node *attr)
{
    html_node *sib;

    if (attr == NULL || attr->type != HTML_ATTRIBUTE) {
        return NULL;
    }
    for (sib = (html_node *)dom_next_sibling(attr);
         sib != NULL;
         sib = (html_node *)dom_next_sibling(sib)) {
        if (sib->type == HTML_ATTRIBUTE) {
            return sib;
        }
    }
    return NULL;
}

html_node EXPORT *html_get_attr(const html_node *elem, const char *name)
{
    html_node *attr;

    if (elem == NULL || name == NULL) {
        return NULL;
    }
    for (attr = html_first_attr(elem); attr != NULL; attr = html_next_attr(attr)) {
        if (html_icmp_ascii(sbuf_cstr(attr->name), name) == 0) {
            return attr;
        }
    }
    return NULL;
}

const char EXPORT *html_get_attr_cstr(const html_node *elem, const char *name,
                                      const char *fallback)
{
    html_node *attr;

    attr = html_get_attr(elem, name);
    if (attr == NULL) {
        return fallback;
    }
    return (attr->value != NULL) ? sbuf_cstr(attr->value) : "";
}

html_node EXPORT *html_set_attr(html_doc *doc, html_node *elem,
                                const char *name, const char *value)
{
    html_node *attr;
    html_node *last_attr;
    html_node *scan;

    if (elem == NULL || elem->type != HTML_ELEMENT || name == NULL || *name == '\0') {
        return NULL;
    }

    attr = html_get_attr(elem, name);
    if (attr != NULL) {
        if (doc != NULL && doc->id_index != NULL &&
            html_icmp_ascii(name, "id") == 0 && attr->value != NULL &&
            !sbuf_is_empty(attr->value)) {
            htab_delete(doc->id_index, sbuf_cstr(attr->value), NULL);
        }
        if (value == NULL) {
            if (attr->value != NULL) {
                sbuf_kill(attr->value);
                attr->value = NULL;
            }
        } else {
            if (attr->value == NULL) {
                attr->value = sbuf_from_cstr(value);
                if (attr->value == NULL) {
                    return NULL;
                }
            } else {
                sbuf_clear(attr->value);
                if (sbuf_append_cstr(attr->value, value) != 0) {
                    return NULL;
                }
            }
        }
    } else {
        attr = html_new_attr(name, value);
        if (attr == NULL) {
            return NULL;
        }
        last_attr = NULL;
        for (scan = html_first_attr(elem);
             scan != NULL;
             scan = html_next_attr(scan)) {
            last_attr = scan;
        }
        if (last_attr != NULL) {
            dom_insert_after((doc != NULL) ? doc->tree : NULL, last_attr, attr);
        } else {
            dom_prepend_child((doc != NULL) ? doc->tree : NULL, elem, attr);
        }
    }

    if (doc != NULL && doc->id_index != NULL &&
        html_icmp_ascii(name, "id") == 0 && value != NULL && *value != '\0') {
        htab_insert(doc->id_index, (void *)sbuf_cstr(attr->value), elem, NULL);
    }

    return attr;
}

int EXPORT html_remove_attr(html_doc *doc, html_node *elem, const char *name)
{
    html_node *attr;

    attr = html_get_attr(elem, name);
    if (attr == NULL) {
        return -1;
    }
    if (doc != NULL && doc->id_index != NULL &&
        html_icmp_ascii(name, "id") == 0 && attr->value != NULL &&
        !sbuf_is_empty(attr->value)) {
        htab_delete(doc->id_index, sbuf_cstr(attr->value), NULL);
    }
    dom_delete((doc != NULL) ? doc->tree : NULL, attr, html_freenode_cb, NULL);
    return 0;
}

html_node EXPORT *html_first_child_elem(const html_node *parent)
{
    html_node *child;

    if (parent == NULL) {
        return NULL;
    }
    for (child = (html_node *)dom_first_child(parent);
         child != NULL;
         child = (html_node *)dom_next_sibling(child)) {
        if (child->type == HTML_ELEMENT) {
            return child;
        }
    }
    return NULL;
}

html_node EXPORT *html_next_sibling_elem(const html_node *elem)
{
    html_node *sib;

    if (elem == NULL) {
        return NULL;
    }
    for (sib = (html_node *)dom_next_sibling(elem);
         sib != NULL;
         sib = (html_node *)dom_next_sibling(sib)) {
        if (sib->type == HTML_ELEMENT) {
            return sib;
        }
    }
    return NULL;
}

typedef struct html_tag_match_ctx {
    const char *tag_name;
} html_tag_match_ctx;

static int html_pred_tag_name(const void *node, const void *ctx)
{
    const html_node *n = (const html_node *)node;
    const html_tag_match_ctx *mc = (const html_tag_match_ctx *)ctx;

    return (n->type == HTML_ELEMENT &&
            html_icmp_ascii(sbuf_cstr(n->name), mc->tag_name) == 0) ? 1 : 0;
}

html_node EXPORT *html_find_elem(const html_node *subtree_root, const char *tag_name)
{
    html_tag_match_ctx mc;

    if (subtree_root == NULL || tag_name == NULL || *tag_name == '\0') {
        return NULL;
    }
    mc.tag_name = tag_name;
    return (html_node *)dom_find(subtree_root, html_pred_tag_name, &mc);
}

static int html_collect_text_visit(void *node, void *ctx)
{
    html_node *n = (html_node *)node;
    sbuf *out = (sbuf *)ctx;

    if ((n->type == HTML_TEXT || n->type == HTML_CDATA) && n->value != NULL) {
        if (sbuf_append_sbuf(out, n->value) != 0) {
            return HTML_ERR_NOMEM;
        }
    }
    return 0;
}

int EXPORT html_inner_text(const html_node *elem, sbuf *out)
{
    if (elem == NULL || out == NULL) {
        return HTML_ERR_INVALID;
    }
    return dom_traverse(elem, DOM_TRAVERSE_PRE, html_collect_text_visit, out);
}

static const char *html_raw_elem_code(const html_node *elem, const char *expected_tag)
{
    html_node *child;

    if (elem == NULL || elem->type != HTML_ELEMENT ||
        html_icmp_ascii(sbuf_cstr(elem->name), expected_tag) != 0) {
        return "";
    }
    for (child = (html_node *)dom_first_child(elem);
         child != NULL;
         child = (html_node *)dom_next_sibling(child)) {
        if (child->type == HTML_TEXT && child->value != NULL) {
            return sbuf_cstr(child->value);
        }
    }
    return "";
}

static int html_raw_elem_set_code(html_doc *doc, html_node *elem,
                                  const char *expected_tag, const char *code)
{
    html_node *child;
    html_node *next;
    html_node *txt;
    dom_tree *tree;

    if (elem == NULL || elem->type != HTML_ELEMENT ||
        html_icmp_ascii(sbuf_cstr(elem->name), expected_tag) != 0) {
        return HTML_ERR_INVALID;
    }

    tree = (doc != NULL) ? doc->tree : NULL;
    child = (html_node *)dom_first_child(elem);
    while (child != NULL) {
        next = (html_node *)dom_next_sibling(child);
        if (child->type != HTML_ATTRIBUTE) {
            dom_delete(tree, child, html_freenode_cb, NULL);
        }
        child = next;
    }

    if (code != NULL && *code != '\0') {
        txt = html_new_text(code);
        if (txt == NULL) {
            return HTML_ERR_NOMEM;
        }
        dom_append_child(tree, elem, txt);
    }
    return HTML_OK;
}

const char EXPORT *html_script_get_code(const html_node *script_elem)
{
    return html_raw_elem_code(script_elem, "script");
}

int EXPORT html_script_set_code(html_doc *doc, html_node *script_elem,
                                const char *js_code)
{
    return html_raw_elem_set_code(doc, script_elem, "script", js_code);
}

typedef struct html_all_js_ctx {
    sbuf *out;
    const char *sep;
    int count;
} html_all_js_ctx;

static int html_collect_js_visit(void *node, void *ctx)
{
    html_node *n = (html_node *)node;
    html_all_js_ctx *jc = (html_all_js_ctx *)ctx;
    const char *code;

    if (n->type == HTML_ELEMENT &&
        html_icmp_ascii(sbuf_cstr(n->name), "script") == 0) {
        code = html_script_get_code(n);
        if (code != NULL && *code != '\0') {
            if (jc->count > 0 && jc->sep != NULL) {
                if (sbuf_append_cstr(jc->out, jc->sep) != 0) {
                    return HTML_ERR_NOMEM;
                }
            }
            if (sbuf_append_cstr(jc->out, code) != 0) {
                return HTML_ERR_NOMEM;
            }
            jc->count++;
        }
    }
    return 0;
}

int EXPORT html_doc_get_all_js(const html_doc *doc, sbuf *out, const char *separator)
{
    html_all_js_ctx jc;
    int rc;

    if (doc == NULL || out == NULL) {
        return HTML_ERR_INVALID;
    }
    jc.out = out;
    jc.sep = separator;
    jc.count = 0;
    rc = dom_traverse(html_root(doc), DOM_TRAVERSE_PRE, html_collect_js_visit, &jc);
    if (rc != 0) {
        return rc;
    }
    return jc.count;
}

const char EXPORT *html_style_get_code(const html_node *style_elem)
{
    return html_raw_elem_code(style_elem, "style");
}

int EXPORT html_style_set_code(html_doc *doc, html_node *style_elem,
                               const char *css_code)
{
    return html_raw_elem_set_code(doc, style_elem, "style", css_code);
}

/****************************************************************************
 * DOM Serialization & ASCII Tree Dump
 ****************************************************************************/
static int html_append_escaped(sbuf *out, const char *s, int in_attr)
{
    while (*s != '\0') {
        switch (*s) {
            case '&':
                if (sbuf_append_cstr(out, "&amp;") != 0) {
                    return HTML_ERR_NOMEM;
                }
                break;
            case '<':
                if (sbuf_append_cstr(out, "&lt;") != 0) {
                    return HTML_ERR_NOMEM;
                }
                break;
            case '>':
                if (sbuf_append_cstr(out, "&gt;") != 0) {
                    return HTML_ERR_NOMEM;
                }
                break;
            case '"':
                if (in_attr) {
                    if (sbuf_append_cstr(out, "&quot;") != 0) {
                        return HTML_ERR_NOMEM;
                    }
                } else if (sbuf_append_char(out, '"') != 0) {
                    return HTML_ERR_NOMEM;
                }
                break;
            default:
                if (sbuf_append_char(out, *s) != 0) {
                    return HTML_ERR_NOMEM;
                }
                break;
        }
        s++;
    }
    return HTML_OK;
}

static int html_append_indent(sbuf *out, size_t depth)
{
    size_t i;
    for (i = 0; i < depth; i++) {
        if (sbuf_append_cstr(out, "  ") != 0) {
            return HTML_ERR_NOMEM;
        }
    }
    return HTML_OK;
}

static int html_serialize_node(const html_node *node, sbuf *out,
                               int pretty, size_t depth, int raw_parent)
{
    const html_node *child;
    const html_node *attr;
    int tid;
    int is_raw;
    int has_elem_children;

    if (node == NULL) {
        return HTML_OK;
    }

    switch (node->type) {
        case HTML_DOCUMENT:
            for (child = (const html_node *)dom_first_child(node);
                 child != NULL;
                 child = (const html_node *)dom_next_sibling(child)) {
                if (html_serialize_node(child, out, pretty, 0, 0) != HTML_OK) {
                    return HTML_ERR_NOMEM;
                }
            }
            return HTML_OK;

        case HTML_DOCTYPE:
            if (sbuf_append_cstr(out, "<!DOCTYPE ") != 0 ||
                sbuf_append_sbuf(out, node->value) != 0 ||
                sbuf_append_cstr(out, ">") != 0) {
                return HTML_ERR_NOMEM;
            }
            if (pretty && sbuf_append_char(out, '\n') != 0) {
                return HTML_ERR_NOMEM;
            }
            return HTML_OK;

        case HTML_COMMENT:
            if (pretty && html_append_indent(out, depth) != HTML_OK) {
                return HTML_ERR_NOMEM;
            }
            if (sbuf_append_cstr(out, "<!--") != 0 ||
                sbuf_append_sbuf(out, node->value) != 0 ||
                sbuf_append_cstr(out, "-->") != 0) {
                return HTML_ERR_NOMEM;
            }
            if (pretty && sbuf_append_char(out, '\n') != 0) {
                return HTML_ERR_NOMEM;
            }
            return HTML_OK;

        case HTML_CDATA:
            if (sbuf_append_cstr(out, "<![CDATA[") != 0 ||
                sbuf_append_sbuf(out, node->value) != 0 ||
                sbuf_append_cstr(out, "]]>") != 0) {
                return HTML_ERR_NOMEM;
            }
            return HTML_OK;

        case HTML_TEXT:
            if (node->value == NULL) {
                return HTML_OK;
            }
            if (raw_parent) {
                return (sbuf_append_sbuf(out, node->value) == 0) ?
                       HTML_OK : HTML_ERR_NOMEM;
            }
            return html_append_escaped(out, sbuf_cstr(node->value), 0);

        case HTML_ELEMENT:
            tid = html_lookup_tag_id(sbuf_cstr(node->name));
            is_raw = html_tag_is_raw_text(tid);

            if (pretty && html_append_indent(out, depth) != HTML_OK) {
                return HTML_ERR_NOMEM;
            }
            if (sbuf_append_char(out, '<') != 0 ||
                sbuf_append_sbuf(out, node->name) != 0) {
                return HTML_ERR_NOMEM;
            }

            for (attr = html_first_attr(node);
                 attr != NULL;
                 attr = html_next_attr(attr)) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_sbuf(out, attr->name) != 0) {
                    return HTML_ERR_NOMEM;
                }
                if (attr->value != NULL) {
                    if (sbuf_append_cstr(out, "=\"") != 0 ||
                        html_append_escaped(out, sbuf_cstr(attr->value), 1) != HTML_OK ||
                        sbuf_append_char(out, '"') != 0) {
                        return HTML_ERR_NOMEM;
                    }
                }
            }

            if (sbuf_append_char(out, '>') != 0) {
                return HTML_ERR_NOMEM;
            }

            if (node->is_void || html_tag_is_void(tid)) {
                if (pretty && sbuf_append_char(out, '\n') != 0) {
                    return HTML_ERR_NOMEM;
                }
                return HTML_OK;
            }

            has_elem_children = 0;
            for (child = (const html_node *)dom_first_child(node);
                 child != NULL;
                 child = (const html_node *)dom_next_sibling(child)) {
                if (child->type == HTML_ELEMENT || child->type == HTML_COMMENT) {
                    has_elem_children = 1;
                    break;
                }
            }

            if (pretty && has_elem_children && !is_raw) {
                if (sbuf_append_char(out, '\n') != 0) {
                    return HTML_ERR_NOMEM;
                }
            }

            for (child = (const html_node *)dom_first_child(node);
                 child != NULL;
                 child = (const html_node *)dom_next_sibling(child)) {
                if (child->type == HTML_ATTRIBUTE) {
                    continue;
                }
                if (html_serialize_node(child, out,
                                        (has_elem_children && !is_raw) ? pretty : 0,
                                        depth + 1, is_raw) != HTML_OK) {
                    return HTML_ERR_NOMEM;
                }
            }

            if (pretty && has_elem_children && !is_raw) {
                if (html_append_indent(out, depth) != HTML_OK) {
                    return HTML_ERR_NOMEM;
                }
            }
            if (sbuf_append_cstr(out, "</") != 0 ||
                sbuf_append_sbuf(out, node->name) != 0 ||
                sbuf_append_char(out, '>') != 0) {
                return HTML_ERR_NOMEM;
            }
            if (pretty && sbuf_append_char(out, '\n') != 0) {
                return HTML_ERR_NOMEM;
            }
            return HTML_OK;

        default:
            return HTML_OK;
    }
}

int EXPORT html_to_sbuf(const html_doc *doc, sbuf *out, int pretty)
{
    if (doc == NULL || out == NULL) {
        return HTML_ERR_INVALID;
    }
    return html_serialize_node(html_root(doc), out, pretty, 0, 0);
}

int EXPORT html_save_file(const html_doc *doc, const char *filename, int pretty)
{
    sbuf *out;
    FILE *fp;
    size_t len;
    int rc;

    if (doc == NULL || filename == NULL) {
        return HTML_ERR_INVALID;
    }
    out = sbuf_init(1024);
    if (out == NULL) {
        return HTML_ERR_NOMEM;
    }
    rc = html_to_sbuf(doc, out, pretty);
    if (rc != HTML_OK) {
        sbuf_kill(out);
        return rc;
    }
    fp = fopen(filename, "wb");
    if (fp == NULL) {
        sbuf_kill(out);
        return HTML_ERR_IO;
    }
    len = sbuf_len(out);
    if (len > 0 && fwrite(sbuf_cstr(out), 1, len, fp) != len) {
        fclose(fp);
        sbuf_kill(out);
        return HTML_ERR_IO;
    }
    fclose(fp);
    sbuf_kill(out);
    return HTML_OK;
}

static void html_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const html_node *n = (const html_node *)ptr;
		const char *s;
    (void)user_ctx;
    switch (n->type) {
        case HTML_DOCUMENT:
            fprintf(fp, "#document");
            break;
        case HTML_DOCTYPE:
            fprintf(fp, "<!DOCTYPE %s>", sbuf_cstr(n->value));
            break;
        case HTML_ELEMENT:
            fprintf(fp, "<%s>", sbuf_cstr(n->name));
            break;
        case HTML_ATTRIBUTE:
            fprintf(fp, "@%s=\"%s\"", sbuf_cstr(n->name), sbuf_cstr(n->value));
            break;
        case HTML_TEXT:
						s = sbuf_cstr(n->value);
            fputc('"', fp);
            while (*s != '\0') {
                if (*s == '\n') {
                    fputs("\\n", fp);
                } else if (*s == '\r') {
                    fputs("\\r", fp);
                } else if (*s == '\t') {
                    fputs("\\t", fp);
                } else {
                    fputc(*s, fp);
                }
                s++;
            }
            fputc('"', fp);
            break;        case HTML_COMMENT:
            fprintf(fp, "<!-- %s -->", sbuf_cstr(n->value));
            break;
        case HTML_CDATA:
            fprintf(fp, "<![CDATA[...]]>");
            break;
    }
}

void EXPORT html_dump_tree(const html_doc *doc, FILE *fp)
{
    if (doc != NULL && doc->tree != NULL && fp != NULL) {
        dom_dump(doc->tree, fp, html_print_dom_node, NULL);
    }
}

/****************************************************************************
 * RFC 3986 URI Parsing, Resolution, Normalization & wget Crawler Toolkit
 ****************************************************************************/
html_uri EXPORT *html_uri_init(void)
{
    html_uri *u;

    u = (html_uri *)g_dg_alloc.calloc_fn(1, sizeof(html_uri));
    if (u == NULL) {
        return NULL;
    }
    u->scheme = sbuf_init(16);
    u->userinfo = sbuf_init(32);
    u->host = sbuf_init(64);
    u->port = sbuf_init(8);
    u->path = sbuf_init(128);
    u->query = sbuf_init(64);
    u->fragment = sbuf_init(32);
    u->port_num = -1;
    u->is_relative = 1;

    if (u->scheme == NULL || u->userinfo == NULL || u->host == NULL ||
        u->port == NULL || u->path == NULL || u->query == NULL ||
        u->fragment == NULL) {
        html_uri_kill(u);
        return NULL;
    }
    return u;
}

void EXPORT html_uri_clear(html_uri *uri)
{
    if (uri == NULL) {
        return;
    }
    sbuf_clear(uri->scheme);
    sbuf_clear(uri->userinfo);
    sbuf_clear(uri->host);
    sbuf_clear(uri->port);
    sbuf_clear(uri->path);
    sbuf_clear(uri->query);
    sbuf_clear(uri->fragment);
    uri->port_num = -1;
    uri->has_authority = 0;
    uri->is_relative = 1;
}

void EXPORT html_uri_kill(html_uri *uri)
{
    if (uri == NULL) {
        return;
    }
    sbuf_kill(uri->scheme);
    sbuf_kill(uri->userinfo);
    sbuf_kill(uri->host);
    sbuf_kill(uri->port);
    sbuf_kill(uri->path);
    sbuf_kill(uri->query);
    sbuf_kill(uri->fragment);
    g_dg_alloc.free_fn(uri);
}

static int html_is_scheme_char(char c)
{
    return (isalnum((unsigned char)c) || c == '+' || c == '-' || c == '.') ? 1 : 0;
}

int EXPORT html_uri_parse(html_uri *uri, const char *str)
{
    const char *p;
    const char *end;
    const char *frag_pos;
    const char *query_pos;
    const char *auth_end;
    const char *at_pos;
    const char *host_start;
    const char *colon_pos;

    if (uri == NULL || str == NULL) {
        return HTML_ERR_INVALID;
    }

    html_uri_clear(uri);

    while (*str != '\0' && isspace((unsigned char)*str)) {
        str++;
    }
    end = str + strlen(str);
    while (end > str && isspace((unsigned char)end[-1])) {
        end--;
    }

    p = str;
    if (p == end) {
        return HTML_OK;
    }

    /* 1. Extract #fragment */
    frag_pos = (const char *)memchr(p, '#', (size_t)(end - p));
    if (frag_pos != NULL) {
        if (sbuf_append_mem(uri->fragment, frag_pos + 1,
                            (size_t)(end - (frag_pos + 1))) != 0) {
            return HTML_ERR_NOMEM;
        }
        end = frag_pos;
    }

    /* 2. Extract ?query */
    query_pos = (const char *)memchr(p, '?', (size_t)(end - p));
    if (query_pos != NULL) {
        if (sbuf_append_mem(uri->query, query_pos + 1,
                            (size_t)(end - (query_pos + 1))) != 0) {
            return HTML_ERR_NOMEM;
        }
        end = query_pos;
    }

    /* 3. Extract scheme: if present before '/', '?', '#' */
    if (p < end && isalpha((unsigned char)*p)) {
        const char *scan;

        scan = p + 1;
        while (scan < end && html_is_scheme_char(*scan)) {
            scan++;
        }
        if (scan < end && *scan == ':') {
            if (sbuf_append_mem(uri->scheme, p, (size_t)(scan - p)) != 0) {
                return HTML_ERR_NOMEM;
            }
            sbuf_to_lower(uri->scheme);
            uri->is_relative = 0;
            p = scan + 1;
        }
    }

    /* 4. Extract //authority */
    if (end - p >= 2 && p[0] == '/' && p[1] == '/') {
        uri->has_authority = 1;
        p += 2;
        auth_end = (const char *)memchr(p, '/', (size_t)(end - p));
        if (auth_end == NULL) {
            auth_end = end;
        }

        at_pos = (const char *)memchr(p, '@', (size_t)(auth_end - p));
        if (at_pos != NULL) {
            if (sbuf_append_mem(uri->userinfo, p, (size_t)(at_pos - p)) != 0) {
                return HTML_ERR_NOMEM;
            }
            host_start = at_pos + 1;
        } else {
            host_start = p;
        }

        /* Handle IPv6 literal [::1]:8080 */
        if (host_start < auth_end && *host_start == '[') {
            const char *rbrack;

            rbrack = (const char *)memchr(host_start, ']',
                                          (size_t)(auth_end - host_start));
            if (rbrack == NULL) {
                return HTML_ERR_SYNTAX;
            }
            if (sbuf_append_mem(uri->host, host_start,
                                (size_t)((rbrack + 1) - host_start)) != 0) {
                return HTML_ERR_NOMEM;
            }
            if (rbrack + 1 < auth_end && rbrack[1] == ':') {
                colon_pos = rbrack + 1;
            } else {
                colon_pos = NULL;
            }
        } else {
            colon_pos = (const char *)memchr(host_start, ':',
                                             (size_t)(auth_end - host_start));
            if (colon_pos != NULL) {
                if (sbuf_append_mem(uri->host, host_start,
                                    (size_t)(colon_pos - host_start)) != 0) {
                    return HTML_ERR_NOMEM;
                }
            } else {
                if (sbuf_append_mem(uri->host, host_start,
                                    (size_t)(auth_end - host_start)) != 0) {
                    return HTML_ERR_NOMEM;
                }
            }
        }
        sbuf_to_lower(uri->host);

        if (colon_pos != NULL) {
            const char *port_str;
            int port_val;

            port_str = colon_pos + 1;
            if (sbuf_append_mem(uri->port, port_str,
                                (size_t)(auth_end - port_str)) != 0) {
                return HTML_ERR_NOMEM;
            }
            if (auth_end > port_str) {
                port_val = atoi(sbuf_cstr(uri->port));
                uri->port_num = (port_val >= 0 && port_val <= 65535) ? port_val : -1;
            }
        }

        p = auth_end;
    }

    /* 5. Remaining bytes form path */
    if (p < end) {
        if (sbuf_append_mem(uri->path, p, (size_t)(end - p)) != 0) {
            return HTML_ERR_NOMEM;
        }
    }

    return HTML_OK;
}

int EXPORT html_uri_compose(const html_uri *uri, sbuf *out, int include_fragment)
{
    if (uri == NULL || out == NULL) {
        return HTML_ERR_INVALID;
    }

    if (!sbuf_is_empty(uri->scheme)) {
        if (sbuf_append_sbuf(out, uri->scheme) != 0 ||
            sbuf_append_char(out, ':') != 0) {
            return HTML_ERR_NOMEM;
        }
    }

    if (uri->has_authority || !sbuf_is_empty(uri->host)) {
        if (sbuf_append_cstr(out, "//") != 0) {
            return HTML_ERR_NOMEM;
        }
        if (!sbuf_is_empty(uri->userinfo)) {
            if (sbuf_append_sbuf(out, uri->userinfo) != 0 ||
                sbuf_append_char(out, '@') != 0) {
                return HTML_ERR_NOMEM;
            }
        }
        if (sbuf_append_sbuf(out, uri->host) != 0) {
            return HTML_ERR_NOMEM;
        }
        if (!sbuf_is_empty(uri->port)) {
            if (sbuf_append_char(out, ':') != 0 ||
                sbuf_append_sbuf(out, uri->port) != 0) {
                return HTML_ERR_NOMEM;
            }
        }
    }

    if (!sbuf_is_empty(uri->path)) {
        if (sbuf_append_sbuf(out, uri->path) != 0) {
            return HTML_ERR_NOMEM;
        }
    }

    if (!sbuf_is_empty(uri->query)) {
        if (sbuf_append_char(out, '?') != 0 ||
            sbuf_append_sbuf(out, uri->query) != 0) {
            return HTML_ERR_NOMEM;
        }
    }

    if (include_fragment && !sbuf_is_empty(uri->fragment)) {
        if (sbuf_append_char(out, '#') != 0 ||
            sbuf_append_sbuf(out, uri->fragment) != 0) {
            return HTML_ERR_NOMEM;
        }
    }

    return HTML_OK;
}

/* RFC 3986 Section 5.2.4 remove_dot_segments */
static int html_remove_dot_segments(const char *path, sbuf *out)
{
    sbuf *in;
    const char *p;
    size_t rem;

    in = sbuf_from_cstr((path != NULL) ? path : "");
    if (in == NULL) {
        return HTML_ERR_NOMEM;
    }
    sbuf_clear(out);

    p = sbuf_cstr(in);
    rem = sbuf_len(in);

    while (rem > 0) {
        if (rem >= 3 && memcmp(p, "../", 3) == 0) {
            p += 3;
            rem -= 3;
        } else if (rem >= 2 && memcmp(p, "./", 2) == 0) {
            p += 2;
            rem -= 2;
        } else if (rem >= 3 && memcmp(p, "/./", 3) == 0) {
            p += 2;
            rem -= 2;
        } else if (rem == 2 && memcmp(p, "/.", 2) == 0) {
            if (sbuf_append_char(out, '/') != 0) {
                sbuf_kill(in);
                return HTML_ERR_NOMEM;
            }
            break;
        } else if (rem >= 4 && memcmp(p, "/../", 4) == 0) {
            const char *obuf;
            size_t olen;

            p += 3;
            rem -= 3;
            obuf = sbuf_cstr(out);
            olen = sbuf_len(out);
            while (olen > 0 && obuf[olen - 1] != '/') {
                olen--;
            }
            if (olen > 0) {
                olen--;
            }
            sbuf_truncate(out, olen);
        } else if (rem == 3 && memcmp(p, "/..", 3) == 0) {
            const char *obuf;
            size_t olen;

            obuf = sbuf_cstr(out);
            olen = sbuf_len(out);
            while (olen > 0 && obuf[olen - 1] != '/') {
                olen--;
            }
            if (olen > 0) {
                olen--;
            }
            sbuf_truncate(out, olen);
            if (sbuf_append_char(out, '/') != 0) {
                sbuf_kill(in);
                return HTML_ERR_NOMEM;
            }
            break;
        } else if ((rem == 1 && p[0] == '.') ||
                   (rem == 2 && p[0] == '.' && p[1] == '.')) {
            break;
        } else {
            const char *slash;
            size_t seg_len;

            if (*p == '/') {
                slash = (const char *)memchr(p + 1, '/', rem - 1);
            } else {
                slash = (const char *)memchr(p, '/', rem);
            }
            seg_len = (slash != NULL) ? (size_t)(slash - p) : rem;
            if (sbuf_append_mem(out, p, seg_len) != 0) {
                sbuf_kill(in);
                return HTML_ERR_NOMEM;
            }
            p += seg_len;
            rem -= seg_len;
        }
    }

    sbuf_kill(in);
    return HTML_OK;
}

static int html_merge_paths(const html_uri *base, const char *rel_path, sbuf *out)
{
    const char *bpath;
    const char *last_slash;

    sbuf_clear(out);
    bpath = sbuf_cstr(base->path);

    if ((base->has_authority || !sbuf_is_empty(base->host)) && *bpath == '\0') {
        if (sbuf_append_char(out, '/') != 0 ||
            sbuf_append_cstr(out, rel_path) != 0) {
            return HTML_ERR_NOMEM;
        }
        return HTML_OK;
    }

    last_slash = strrchr(bpath, '/');
    if (last_slash != NULL) {
        if (sbuf_append_mem(out, bpath, (size_t)((last_slash + 1) - bpath)) != 0) {
            return HTML_ERR_NOMEM;
        }
    }
    if (sbuf_append_cstr(out, rel_path) != 0) {
        return HTML_ERR_NOMEM;
    }
    return HTML_OK;
}

static void html_copy_authority(html_uri *dst, const html_uri *src)
{
    sbuf_clear(dst->userinfo);
    sbuf_clear(dst->host);
    sbuf_clear(dst->port);
    sbuf_append_sbuf(dst->userinfo, src->userinfo);
    sbuf_append_sbuf(dst->host, src->host);
    sbuf_append_sbuf(dst->port, src->port);
    dst->port_num = src->port_num;
    dst->has_authority = src->has_authority;
}

int EXPORT html_uri_resolve(const html_uri *base, const html_uri *rel, html_uri *out)
{
    sbuf *merged;
    int rc;

    if (base == NULL || rel == NULL || out == NULL) {
        return HTML_ERR_INVALID;
    }

    html_uri_clear(out);
    merged = sbuf_init(128);
    if (merged == NULL) {
        return HTML_ERR_NOMEM;
    }
    rc = HTML_OK;

    if (!sbuf_is_empty(rel->scheme)) {
        sbuf_append_sbuf(out->scheme, rel->scheme);
        out->is_relative = 0;
        html_copy_authority(out, rel);
        rc = html_remove_dot_segments(sbuf_cstr(rel->path), out->path);
        sbuf_append_sbuf(out->query, rel->query);
    } else {
        sbuf_append_sbuf(out->scheme, base->scheme);
        out->is_relative = base->is_relative;

        if (rel->has_authority || !sbuf_is_empty(rel->host)) {
            html_copy_authority(out, rel);
            rc = html_remove_dot_segments(sbuf_cstr(rel->path), out->path);
            sbuf_append_sbuf(out->query, rel->query);
        } else {
            html_copy_authority(out, base);
            if (sbuf_is_empty(rel->path)) {
                sbuf_append_sbuf(out->path, base->path);
                if (!sbuf_is_empty(rel->query)) {
                    sbuf_append_sbuf(out->query, rel->query);
                } else {
                    sbuf_append_sbuf(out->query, base->query);
                }
            } else {
                if (sbuf_starts_with(rel->path, "/")) {
                    rc = html_remove_dot_segments(sbuf_cstr(rel->path), out->path);
                } else {
                    rc = html_merge_paths(base, sbuf_cstr(rel->path), merged);
                    if (rc == HTML_OK) {
                        rc = html_remove_dot_segments(sbuf_cstr(merged), out->path);
                    }
                }
                sbuf_append_sbuf(out->query, rel->query);
            }
        }
    }

    sbuf_append_sbuf(out->fragment, rel->fragment);
    sbuf_kill(merged);
    return rc;
}

int EXPORT html_uri_resolve_str(const char *base_url, const char *rel_url, sbuf *out_url)
{
    html_uri *base;
    html_uri *rel;
    html_uri *res;
    int rc;

    if (base_url == NULL || rel_url == NULL || out_url == NULL) {
        return HTML_ERR_INVALID;
    }

    base = html_uri_init();
    rel = html_uri_init();
    res = html_uri_init();
    if (base == NULL || rel == NULL || res == NULL) {
        html_uri_kill(base);
        html_uri_kill(rel);
        html_uri_kill(res);
        return HTML_ERR_NOMEM;
    }

    rc = html_uri_parse(base, base_url);
    if (rc == HTML_OK) {
        rc = html_uri_parse(rel, rel_url);
    }
    if (rc == HTML_OK) {
        rc = html_uri_resolve(base, rel, res);
    }
    if (rc == HTML_OK) {
        sbuf_clear(out_url);
        rc = html_uri_compose(res, out_url, 1);
    }

    html_uri_kill(base);
    html_uri_kill(rel);
    html_uri_kill(res);
    return rc;
}

int EXPORT html_uri_normalize(html_uri *uri)
{
    sbuf *clean_path;

    if (uri == NULL) {
        return HTML_ERR_INVALID;
    }

    sbuf_to_lower(uri->scheme);
    sbuf_to_lower(uri->host);

    if ((sbuf_cmp_cstr(uri->scheme, "http") == 0 && uri->port_num == 80) ||
        (sbuf_cmp_cstr(uri->scheme, "https") == 0 && uri->port_num == 443)) {
        sbuf_clear(uri->port);
        uri->port_num = -1;
    }

    if (uri->has_authority && sbuf_is_empty(uri->path)) {
        if (sbuf_append_char(uri->path, '/') != 0) {
            return HTML_ERR_NOMEM;
        }
    } else if (!sbuf_is_empty(uri->path)) {
        clean_path = sbuf_init(sbuf_len(uri->path) + 4);
        if (clean_path == NULL) {
            return HTML_ERR_NOMEM;
        }
        if (html_remove_dot_segments(sbuf_cstr(uri->path), clean_path) != HTML_OK) {
            sbuf_kill(clean_path);
            return HTML_ERR_NOMEM;
        }
        sbuf_clear(uri->path);
        sbuf_append_sbuf(uri->path, clean_path);
        sbuf_kill(clean_path);
    }

    return HTML_OK;
}

int EXPORT html_uri_encode(const char *str, size_t len, sbuf *out, int encode_slash)
{
    static const char k_hex[] = "0123456789ABCDEF";
    size_t i;
    unsigned char c;

    if ((str == NULL && len > 0) || out == NULL) {
        return HTML_ERR_INVALID;
    }

    for (i = 0; i < len; i++) {
        c = (unsigned char)str[i];
        if (isalnum(c) || c == '-' || c == '.' || c == '_' || c == '~' ||
            (!encode_slash && c == '/')) {
            if (sbuf_append_char(out, (char)c) != 0) {
                return HTML_ERR_NOMEM;
            }
        } else {
            char enc[3];

            enc[0] = '%';
            enc[1] = k_hex[(c >> 4) & 0x0FU];
            enc[2] = k_hex[c & 0x0FU];
            if (sbuf_append_mem(out, enc, 3) != 0) {
                return HTML_ERR_NOMEM;
            }
        }
    }
    return HTML_OK;
}

static int html_hex_val(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

int EXPORT html_uri_decode(const char *str, size_t len, sbuf *out)
{
    size_t i;

    if ((str == NULL && len > 0) || out == NULL) {
        return HTML_ERR_INVALID;
    }

    i = 0;
    while (i < len) {
        if (str[i] == '%' && i + 2 < len) {
            int hi;
            int lo;

            hi = html_hex_val(str[i + 1]);
            lo = html_hex_val(str[i + 2]);
            if (hi >= 0 && lo >= 0) {
                if (sbuf_append_char(out, (char)((hi << 4) | lo)) != 0) {
                    return HTML_ERR_NOMEM;
                }
                i += 3;
                continue;
            }
        }
        if (sbuf_append_char(out, str[i]) != 0) {
            return HTML_ERR_NOMEM;
        }
        i++;
    }
    return HTML_OK;
}

int EXPORT html_uri_get_query_param(const html_uri *uri, const char *key, sbuf *out_val)
{
    const char *q;
    const char *amp;
    const char *eq;
    sbuf *dec_key;
    int rc;

    if (uri == NULL || key == NULL || out_val == NULL) {
        return HTML_ERR_INVALID;
    }
    if (sbuf_is_empty(uri->query)) {
        return 1;
    }

    dec_key = sbuf_init(32);
    if (dec_key == NULL) {
        return HTML_ERR_NOMEM;
    }

    q = sbuf_cstr(uri->query);
    rc = 1;

    while (*q != '\0') {
        size_t pair_len;
        size_t klen;

        amp = strchr(q, '&');
        pair_len = (amp != NULL) ? (size_t)(amp - q) : strlen(q);
        eq = (const char *)memchr(q, '=', pair_len);
        klen = (eq != NULL) ? (size_t)(eq - q) : pair_len;

        sbuf_clear(dec_key);
        if (html_uri_decode(q, klen, dec_key) != HTML_OK) {
            rc = HTML_ERR_NOMEM;
            break;
        }
        if (strcmp(sbuf_cstr(dec_key), key) == 0) {
            sbuf_clear(out_val);
            if (eq != NULL) {
                if (html_uri_decode(eq + 1, pair_len - klen - 1, out_val) != HTML_OK) {
                    rc = HTML_ERR_NOMEM;
                    break;
                }
            }
            rc = 0;
            break;
        }

        if (amp == NULL) {
            break;
        }
        q = amp + 1;
    }

    sbuf_kill(dec_key);
    return rc;
}

int EXPORT html_uri_set_query_param(html_uri *uri, const char *key, const char *val)
{
    sbuf *new_q;
    sbuf *dec_key;
    const char *q;
    int replaced;
    int rc;

    if (uri == NULL || key == NULL || *key == '\0') {
        return HTML_ERR_INVALID;
    }

    new_q = sbuf_init(sbuf_len(uri->query) + 32);
    dec_key = sbuf_init(32);
    if (new_q == NULL || dec_key == NULL) {
        sbuf_kill(new_q);
        sbuf_kill(dec_key);
        return HTML_ERR_NOMEM;
    }

    q = sbuf_cstr(uri->query);
    replaced = 0;
    rc = HTML_OK;

    while (*q != '\0') {
        const char *amp;
        const char *eq;
        size_t pair_len;
        size_t klen;

        amp = strchr(q, '&');
        pair_len = (amp != NULL) ? (size_t)(amp - q) : strlen(q);
        eq = (const char *)memchr(q, '=', pair_len);
        klen = (eq != NULL) ? (size_t)(eq - q) : pair_len;

        sbuf_clear(dec_key);
        if (html_uri_decode(q, klen, dec_key) != HTML_OK) {
            rc = HTML_ERR_NOMEM;
            break;
        }

        if (!sbuf_is_empty(new_q)) {
            sbuf_append_char(new_q, '&');
        }

        if (strcmp(sbuf_cstr(dec_key), key) == 0) {
            html_uri_encode(key, strlen(key), new_q, 1);
            if (val != NULL) {
                sbuf_append_char(new_q, '=');
                html_uri_encode(val, strlen(val), new_q, 1);
            }
            replaced = 1;
        } else {
            sbuf_append_mem(new_q, q, pair_len);
        }

        if (amp == NULL) {
            break;
        }
        q = amp + 1;
    }

    if (rc == HTML_OK && !replaced) {
        if (!sbuf_is_empty(new_q)) {
            sbuf_append_char(new_q, '&');
        }
        html_uri_encode(key, strlen(key), new_q, 1);
        if (val != NULL) {
            sbuf_append_char(new_q, '=');
            html_uri_encode(val, strlen(val), new_q, 1);
        }
    }

    if (rc == HTML_OK) {
        sbuf_clear(uri->query);
        sbuf_append_sbuf(uri->query, new_q);
    }

    sbuf_kill(new_q);
    sbuf_kill(dec_key);
    return rc;
}

int EXPORT html_uri_remove_query_param(html_uri *uri, const char *key)
{
    sbuf *new_q;
    sbuf *dec_key;
    const char *q;
    int removed;

    if (uri == NULL || key == NULL) {
        return HTML_ERR_INVALID;
    }
    if (sbuf_is_empty(uri->query)) {
        return 1;
    }

    new_q = sbuf_init(sbuf_len(uri->query));
    dec_key = sbuf_init(32);
    if (new_q == NULL || dec_key == NULL) {
        sbuf_kill(new_q);
        sbuf_kill(dec_key);
        return HTML_ERR_NOMEM;
    }

    q = sbuf_cstr(uri->query);
    removed = 0;

    while (*q != '\0') {
        const char *amp;
        const char *eq;
        size_t pair_len;
        size_t klen;

        amp = strchr(q, '&');
        pair_len = (amp != NULL) ? (size_t)(amp - q) : strlen(q);
        eq = (const char *)memchr(q, '=', pair_len);
        klen = (eq != NULL) ? (size_t)(eq - q) : pair_len;

        sbuf_clear(dec_key);
        html_uri_decode(q, klen, dec_key);
        if (strcmp(sbuf_cstr(dec_key), key) == 0) {
            removed = 1;
        } else {
            if (!sbuf_is_empty(new_q)) {
                sbuf_append_char(new_q, '&');
            }
            sbuf_append_mem(new_q, q, pair_len);
        }

        if (amp == NULL) {
            break;
        }
        q = amp + 1;
    }

    if (removed) {
        sbuf_clear(uri->query);
        sbuf_append_sbuf(uri->query, new_q);
    }

    sbuf_kill(new_q);
    sbuf_kill(dec_key);
    return removed ? 0 : 1;
}

int EXPORT html_uri_is_fetchable(const html_uri *uri)
{
    if (uri == NULL || uri->is_relative) {
        return 0;
    }
    return (sbuf_cmp_cstr(uri->scheme, "http") == 0 ||
            sbuf_cmp_cstr(uri->scheme, "https") == 0) ? 1 : 0;
}

int EXPORT html_uri_is_same_host(const html_uri *a, const html_uri *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }
    if (sbuf_is_empty(a->host) || sbuf_is_empty(b->host)) {
        return 0;
    }
    return (html_icmp_ascii(sbuf_cstr(a->host), sbuf_cstr(b->host)) == 0) ? 1 : 0;
}

int EXPORT html_uri_is_same_domain(const html_uri *candidate, const char *domain)
{
    const char *chost;
    size_t hlen;
    size_t dlen;

    if (candidate == NULL || domain == NULL || *domain == '\0') {
        return 0;
    }
    chost = sbuf_cstr(candidate->host);
    hlen = strlen(chost);
    dlen = strlen(domain);

    if (hlen < dlen) {
        return 0;
    }
    if (hlen == dlen) {
        return (html_icmp_ascii(chost, domain) == 0) ? 1 : 0;
    }
    if (chost[hlen - dlen - 1] == '.' &&
        html_icmp_ascii(chost + (hlen - dlen), domain) == 0) {
        return 1;
    }
    return 0;
}

int EXPORT html_uri_is_in_scope(const html_uri *root_scope, const html_uri *target)
{
    const char *rpath;
    const char *tpath;
    const char *last_slash;
    size_t dir_len;

    if (root_scope == NULL || target == NULL) {
        return 0;
    }
    if (!html_uri_is_same_host(root_scope, target)) {
        return 0;
    }

    rpath = sbuf_cstr(root_scope->path);
    tpath = sbuf_cstr(target->path);

    if (*rpath == '\0' || strcmp(rpath, "/") == 0) {
        return 1;
    }

    last_slash = strrchr(rpath, '/');
    if (last_slash == NULL) {
        return 1;
    }
    dir_len = (size_t)((last_slash + 1) - rpath);
    return (strncmp(rpath, tpath, dir_len) == 0) ? 1 : 0;
}

static char html_sanitize_fs_char(char c)
{
    if (c == ':' || c == '*' || c == '?' || c == '"' ||
        c == '<' || c == '>' || c == '|' || c == '\\') {
        return '_';
    }
    return c;
}

int EXPORT html_uri_to_local_path(const html_uri *uri, const char *root_dir,
                                  const char *default_index, sbuf *out_path)
{
    const char *idx_name;
    const char *host;
    const char *path;
    const char *last_slash;
    const char *dot;
    size_t i;

    if (uri == NULL || out_path == NULL) {
        return HTML_ERR_INVALID;
    }

    idx_name = (default_index != NULL && *default_index != '\0') ?
               default_index : "index.html";
    sbuf_clear(out_path);

    if (root_dir != NULL && *root_dir != '\0') {
        sbuf_append_cstr(out_path, root_dir);
        if (!sbuf_ends_with(out_path, "/")) {
            sbuf_append_char(out_path, '/');
        }
    }

    host = sbuf_cstr(uri->host);
    if (*host != '\0') {
        for (i = 0; host[i] != '\0'; i++) {
            sbuf_append_char(out_path, html_sanitize_fs_char(host[i]));
        }
        if (!sbuf_is_empty(uri->port)) {
            sbuf_append_char(out_path, '_');
            sbuf_append_sbuf(out_path, uri->port);
        }
    } else {
        sbuf_append_cstr(out_path, "local");
    }

    path = sbuf_cstr(uri->path);
    if (*path == '\0' || strcmp(path, "/") == 0) {
        sbuf_append_char(out_path, '/');
        sbuf_append_cstr(out_path, idx_name);
    } else {
        if (*path != '/') {
            sbuf_append_char(out_path, '/');
        }
        for (i = 0; path[i] != '\0'; i++) {
            if (path[i] == '/') {
                sbuf_append_char(out_path, '/');
            } else {
                sbuf_append_char(out_path, html_sanitize_fs_char(path[i]));
            }
        }
        if (sbuf_ends_with(out_path, "/")) {
            sbuf_append_cstr(out_path, idx_name);
        } else {
            last_slash = strrchr(sbuf_cstr(out_path), '/');
            dot = (last_slash != NULL) ? strchr(last_slash, '.') : NULL;
            if (dot == NULL && !sbuf_is_empty(uri->query)) {
                sbuf_append_cstr(out_path, ".html");
            }
        }
    }

    if (!sbuf_is_empty(uri->query)) {
        const char *q;

        sbuf_append_char(out_path, '@');
        q = sbuf_cstr(uri->query);
        for (i = 0; q[i] != '\0'; i++) {
            sbuf_append_char(out_path,
                             (q[i] == '/') ? '_' : html_sanitize_fs_char(q[i]));
        }
    }

    return HTML_OK;
}

int EXPORT html_uri_make_relative(const char *from_file, const char *to_file,
                                  sbuf *out_rel)
{
    const char *f;
    const char *t;
    const char *last_common;
    const char *scan;

    if (from_file == NULL || to_file == NULL || out_rel == NULL) {
        return HTML_ERR_INVALID;
    }

    sbuf_clear(out_rel);
    f = from_file;
    t = to_file;
    last_common = NULL;

    while (*f != '\0' && *t != '\0' && *f == *t) {
        if (*f == '/') {
            last_common = f;
        }
        f++;
        t++;
    }

    if (last_common != NULL) {
        size_t prefix_len;

        prefix_len = (size_t)((last_common + 1) - from_file);
        f = from_file + prefix_len;
        t = to_file + prefix_len;
    } else {
        f = from_file;
        t = to_file;
    }

    for (scan = f; *scan != '\0'; scan++) {
        if (*scan == '/') {
            if (sbuf_append_cstr(out_rel, "../") != 0) {
                return HTML_ERR_NOMEM;
            }
        }
    }

    if (sbuf_append_cstr(out_rel, t) != 0) {
        return HTML_ERR_NOMEM;
    }
    return HTML_OK;
}

/****************************************************************************
 * Bitset-Backed Crawler Filter & Visited-URL Deduplication Set
 ****************************************************************************/
static void html_free_htab_key(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    g_dg_alloc.free_fn(ptr);
}

html_crawl_set EXPORT *html_crawl_set_init(void)
{
    html_crawl_set *cs;

    cs = (html_crawl_set *)g_dg_alloc.calloc_fn(1, sizeof(html_crawl_set));
    if (cs == NULL) {
        return NULL;
    }

    cs->allowed_types = bitset_init(HTML_RES_COUNT);
    cs->visited_bits = bitset_init(256);
    cs->url_to_id = htab_init(128, NULL, NULL);
    cs->next_id = 1;

    if (cs->allowed_types == NULL || cs->visited_bits == NULL ||
        cs->url_to_id == NULL) {
        html_crawl_set_kill(cs);
        return NULL;
    }

    /* Enable all resource categories by default */
    bitset_set_all(cs->allowed_types);
    return cs;
}

void EXPORT html_crawl_set_kill(html_crawl_set *cs)
{
    if (cs == NULL) {
        return;
    }
    bitset_kill(cs->allowed_types);
    bitset_kill(cs->visited_bits);
    if (cs->url_to_id != NULL) {
        htab_kill(cs->url_to_id, html_free_htab_key, NULL, NULL);
    }
    g_dg_alloc.free_fn(cs);
}

int EXPORT html_crawl_set_allow_type(html_crawl_set *cs, html_res_type type, int enabled)
{
    if (cs == NULL || type < 0 || type >= HTML_RES_COUNT) {
        return -1;
    }
    if (enabled) {
        return bitset_set(cs->allowed_types, (size_t)type);
    }
    return bitset_clear_bit(cs->allowed_types, (size_t)type);
}

int EXPORT html_crawl_set_is_type_allowed(const html_crawl_set *cs, html_res_type type)
{
    if (cs == NULL || type < 0 || type >= HTML_RES_COUNT) {
        return 0;
    }
    return bitset_test(cs->allowed_types, (size_t)type);
}

int EXPORT html_crawl_set_mark_visited(html_crawl_set *cs, const char *url)
{
    void *existing;
    size_t id;
    size_t ulen;
    char *key_copy;

    if (cs == NULL || url == NULL || *url == '\0') {
        return -1;
    }

    existing = htab_search(cs->url_to_id, url);
    if (existing != NULL) {
        id = (size_t)existing;
        if (bitset_test(cs->visited_bits, id)) {
            return 0;
        }
        bitset_set_grow(cs->visited_bits, id);
        return 1;
    }

    id = cs->next_id++;
    ulen = strlen(url);
    key_copy = (char *)g_dg_alloc.malloc_fn(ulen + 1);
    if (key_copy == NULL) {
        return -1;
    }
    memcpy(key_copy, url, ulen + 1);

    if (htab_insert(cs->url_to_id, key_copy, (void *)id, NULL) < 0) {
        g_dg_alloc.free_fn(key_copy);
        return -1;
    }
    if (bitset_set_grow(cs->visited_bits, id) != 0) {
        return -1;
    }
    return 1;
}

int EXPORT html_crawl_set_has_visited(const html_crawl_set *cs, const char *url)
{
    void *existing;

    if (cs == NULL || url == NULL || *url == '\0') {
        return 0;
    }
    existing = htab_search(cs->url_to_id, url);
    if (existing == NULL) {
        return 0;
    }
    return bitset_test(cs->visited_bits, (size_t)existing);
}