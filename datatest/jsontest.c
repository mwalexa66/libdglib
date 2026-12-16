#include "config.h"

/* Example SAX callback context to stream large JSON files in O(1) memory */
typedef struct sax_stats {
    size_t objects;
    size_t arrays;
    size_t strings;
    double number_sum;
} sax_stats;

static int sax_on_obj(void *ctx)
{
    ((sax_stats *)ctx)->objects++;
    return 0;
}

static int sax_on_arr(void *ctx)
{
    ((sax_stats *)ctx)->arrays++;
    return 0;
}

static int sax_on_str(void *ctx, const char *val, size_t len)
{
    (void)val;
    (void)len;
    ((sax_stats *)ctx)->strings++;
    return 0;
}

static int sax_on_num(void *ctx, const char *raw, size_t len,
                      double num_val, long int_val, int is_int)
{
    (void)raw;
    (void)len;
    (void)int_val;
    (void)is_int;
    ((sax_stats *)ctx)->number_sum += num_val;
    return 0;
}

void json_test(void)
{
    /* Includes UTF-8 BOM + UTF-16 surrogate emoji + isolated Windows-1252 byte (0xE9 = 'é') */
    const char sample_json[] =
        "\xEF\xBB\xBF"
        "{\n"
        "  \"app\": \"C89 Toolkit \xE9\",\n"
        "  \"emoji\": \"\\uD83D\\uDE80\",\n"
        "  \"version\": 2,\n"
        "  \"active\": true,\n"
        "  \"scores\": [10.5, 20, 30.25]\n"
        "}";

    dom_tree *doc;
    json_node *root;
    json_node *scores;
    json_error err;
    json_sax_callbacks sax_cb;
    sax_stats stats;
    int rc;

    /* 1. DOM parsing (UTF-8 + BOM + ANSI auto-transcoding) */
    doc = json_parse_str(sample_json, sizeof(sample_json) - 1, JSON_ENC_AUTO, &err);
    if (doc == NULL) {
        printf("Parse error at %lu:%lu -> %s\n",
               (unsigned long)err.line, (unsigned long)err.col, err.msg);
        return;
    }

    printf("DOM hierarchy:\n");
    json_dump_tree(doc, stdout);

    root = json_root(doc);
    scores = json_object_get(root, "scores");
    printf("\napp      = %s\n", json_get_cstr(json_object_get(root, "app"), ""));
    printf("version  = %ld\n", json_get_int(json_object_get(root, "version"), 0));
    printf("score[2] = %g\n\n", json_get_num(json_array_get(scores, 2), 0.0));

    printf("Pretty-printed JSON:\n");
    json_dump(doc, stdout, 1);

    /* 2. SAX streaming pass (O(1) memory footprint) */
    memset(&sax_cb, 0, sizeof(sax_cb));
    memset(&stats, 0, sizeof(stats));
    sax_cb.on_object_start = sax_on_obj;
    sax_cb.on_array_start  = sax_on_arr;
    sax_cb.on_string       = sax_on_str;
    sax_cb.on_number       = sax_on_num;

    rc = json_sax_parse_str(sample_json, sizeof(sample_json) - 1,
                            &sax_cb, &stats, JSON_ENC_AUTO);
    if (rc == JSON_OK) {
        printf("\nSAX summary: objects=%lu, arrays=%lu, strings=%lu, sum=%g\n",
               (unsigned long)stats.objects,
               (unsigned long)stats.arrays,
               (unsigned long)stats.strings,
               stats.number_sum);
    }

    json_kill(doc);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
}