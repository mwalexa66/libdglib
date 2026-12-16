/* stress_ini.c */
#include "libdglib.h"
#include "ini.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", m); fails++; } } while (0)

static void roundtrip(const char *src)
{
    ini_error err;
    dom_tree *doc;
    sbuf *out;
    memset(&err, 0, sizeof(err));
    doc = ini_parse_str(src, strlen(src), &err);
    CHECK(doc != NULL, src);
    if (!doc) return;
    out = sbuf_init(256);
    CHECK(ini_to_sbuf(doc, out, 0) == INI_OK, "to_sbuf");
    ini_kill(doc);
    sbuf_kill(out);
}

int main(void)
{
    roundtrip("");
    roundtrip("; c\n\n[Sec]\nk=v\n");
    roundtrip("# h\n[S] ; i\nfoo=\"bar;baz\" # c\n");
    roundtrip("g=1\n\n[A]\nx=1\n[B]\ny=2\n");
    roundtrip("k=\"a\\nb\"\n");
    roundtrip("[S]\nhex=deadbeef\nb64=aGVsbG8=\n");

    {
        dom_tree *doc = ini_create();
        unsigned char raw[4] = {0xDE, 0xAD, 0xBE, 0xEF};
        unsigned char out[8];
        size_t n = 0;
        CHECK(doc != NULL, "create");
        CHECK(ini_set_str(doc, "S", "k", "v") != NULL, "set_str");
        CHECK(ini_set_int(doc, "S", "n", -42) != NULL, "set_int");
        CHECK(ini_set_bool(doc, NULL, "f", 1) != NULL, "set_bool");
        CHECK(ini_set_hex(doc, "S", "h", raw, 4, 1) != NULL, "set_hex");
        CHECK(ini_set_base64(doc, "S", "b", raw, 4) != NULL, "set_b64");
        CHECK(ini_get_hex(doc, "S", "h", out, sizeof(out), &n) == INI_OK && n == 4, "get_hex");
        CHECK(ini_add_comment(doc, "S", "note", ';') != NULL, "comment");
        CHECK(ini_delete_key(doc, "S", "k") == INI_OK, "del key");
        CHECK(ini_delete_section(doc, "S") == INI_OK, "del sec");
        ini_kill(doc);
    }

    {
        ini_error err;
        CHECK(ini_parse_str(NULL, 0, &err) == NULL, "null");
        CHECK(ini_parse_str("[bad", 4, &err) == NULL, "unterm");
        CHECK(ini_parse_str("=x", 2, &err) == NULL, "empty key");
    }

    {
        sbuf *e = sbuf_init(0);
        sbuf *d = sbuf_init(0);
        unsigned char raw[3] = {1, 2, 3};
        CHECK(ini_encode_hex(raw, 3, 0, e) == INI_OK, "enc hex");
        CHECK(ini_decode_hex(sbuf_cstr(e), sbuf_len(e), d) == INI_OK, "dec hex");
        sbuf_clear(e); sbuf_clear(d);
        CHECK(ini_encode_base64(raw, 3, e) == INI_OK, "enc b64");
        CHECK(ini_decode_base64(sbuf_cstr(e), sbuf_len(e), d) == INI_OK, "dec b64");
        sbuf_kill(e); sbuf_kill(d);
    }

    printf("INI stress done. Failures: %d\n", fails);
    return fails ? 1 : 0;
}