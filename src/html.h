/**
 * @file html.h
 * @brief Comment-aware HTML DOM/SAX parser, resource extractor, and wget-style URI toolkit.
 *
 * Built on top of @c dom, @c mpool, @c sbuf, @c bitset, and @c htab in strict ANSI C89/C90.
 */
#ifndef HTML_H
#define HTML_H

#include "libdglib.h"

/** @name Parser Option Flags (Bitwise OR)
 * @{
 */
/** @brief Default parser behavior: preserve comments/doctypes, normalize tag/attr names to lowercase. */
#define HTML_OPT_DEFAULT          0x00
/** @brief Omit HTML comments from the constructed DOM tree. */
#define HTML_OPT_STRIP_COMMENTS   0x01
/** @brief Discard whitespace-only text nodes between elements in the DOM tree. */
#define HTML_OPT_STRIP_WHITESPACE 0x02
/** @brief Preserve original tag and attribute casing instead of normalizing to lowercase. */
#define HTML_OPT_PRESERVE_CASE    0x04
/** @brief Automatically resolve extracted resource URLs against the document base URI. */
#define HTML_OPT_RESOLVE_URLS     0x08
/** @} */

/** @name Status and Error Codes
 * @{
 */
/** @brief Operation completed successfully. */
#define HTML_OK              0
/** @brief Invalid argument, NULL pointer, or malformed input structure. */
#define HTML_ERR_INVALID    -1
/** @brief Heap or memory pool allocation failure. */
#define HTML_ERR_NOMEM      -2
/** @brief File or stream I/O failure. */
#define HTML_ERR_IO         -3
/** @brief Parsing aborted by a non-zero return from a SAX callback. */
#define HTML_ERR_ABORTED    -4
/** @brief Syntax error encountered in strict/URI parsing mode. */
#define HTML_ERR_SYNTAX     -5
/** @} */

/**
 * @brief DOM node types stored in @ref html_node.
 */
typedef enum html_node_type {
    HTML_DOCUMENT = 0, /**< Root document container node */
    HTML_DOCTYPE,      /**< Document type declaration (@c &lt;!DOCTYPE ...&gt;) */
    HTML_ELEMENT,      /**< HTML element (@c &lt;tag ...&gt; ... &lt;/tag&gt;) */
    HTML_ATTRIBUTE,    /**< Element attribute stored as an intrusive child node */
    HTML_TEXT,         /**< Decoded text content or raw script/style body */
    HTML_COMMENT,      /**< HTML comment (@c &lt;!-- ... --&gt;) */
    HTML_CDATA         /**< CDATA section (@c &lt;![CDATA[ ... ]]&gt;) */
} html_node_type;

/**
 * @brief Resource categories extracted for crawlers and asset indexers.
 */
typedef enum html_res_type {
    HTML_RES_LINK = 0,   /**< Hyperlink or navigation target (@c a, @c area, @c base, @c form) */
    HTML_RES_IMAGE,      /**< Image or media poster (@c img, @c source, @c video, @c link[rel=icon]) */
    HTML_RES_STYLESHEET, /**< External stylesheet (@c link[rel=stylesheet]) */
    HTML_RES_SCRIPT,     /**< External script (@c script[src]) */
    HTML_RES_FRAME,      /**< Embedded frame (@c iframe, @c frame, @c embed, @c object) */
    HTML_RES_MEDIA,      /**< Audio/video/track source (@c audio, @c video, @c track) */
    HTML_RES_COUNT       /**< Sentinel count of resource categories */
} html_res_type;

/**
 * @brief Payload stored inside each intrusive @c dom_node.
 */
typedef struct html_node {
    html_node_type type;   /**< Node classification */
    sbuf *name;            /**< Tag name (ELEMENT), attr name (ATTRIBUTE), or NULL */
    sbuf *value;           /**< Attr value (ATTRIBUTE), text/comment/doctype data, or NULL */
    size_t line;           /**< 1-based source line number where node started */
    int is_void;           /**< Non-zero if element is an HTML void/self-closing element */
} html_node;

/**
 * @brief Intrusive resource entry indexed during DOM parsing.
 */
typedef struct html_resource {
    html_res_type type;          /**< Resource category (link, image, stylesheet, etc.) */
    html_node *node;             /**< Owning @ref HTML_ELEMENT in the DOM (for in-place rewriting) */
    sbuf *tag;                   /**< Lowercase tag name (e.g. "a", "img", "link") */
    sbuf *attr;                  /**< Attribute carrying the URL (e.g. "href", "src", "srcset") */
    sbuf *url;                   /**< Raw extracted URL string */
    sbuf *resolved_url;          /**< Normalized absolute URL (if base URL was available) */
    size_t line;                 /**< 1-based line number in source HTML */
    struct html_resource *next_all;  /**< Next item in global document resource list */
    struct html_resource *next_type; /**< Next item in category-specific list (links/images/css) */
} html_resource;

/**
 * @brief Diagnostic error information populated on parse failure.
 */
typedef struct html_error {
    int code;      /**< Error status code (@ref HTML_ERR_IO, etc.) */
    size_t line;   /**< 1-based line number of error */
    size_t col;    /**< 1-based column number of error */
    char msg[160]; /**< Human-readable error description */
} html_error;

/**
 * @brief Complete parsed HTML document handle with DOM tree, resource lists, and ID index.
 */
typedef struct html_doc {
    dom_tree *tree;               /**< Underlying intrusive hierarchical DOM tree */
    mpool *res_pool;              /**< Fixed-block memory pool for @ref html_resource records */
    htab *id_index;               /**< Hash table mapping @c id attribute strings to @ref html_node */
    sbuf *base_url;               /**< Active document base URI (from caller or @c &lt;base href&gt;) */
    html_resource *all_head;      /**< Head of all extracted resources in document order */
    html_resource *all_tail;      /**< Tail of all extracted resources */
    html_resource *links_head;    /**< Head of extracted hyperlinks */
    html_resource *links_tail;    /**< Tail of extracted hyperlinks */
    html_resource *images_head;   /**< Head of extracted images */
    html_resource *images_tail;   /**< Tail of extracted images */
    html_resource *styles_head;   /**< Head of extracted stylesheets */
    html_resource *styles_tail;   /**< Tail of extracted stylesheets */
    html_resource *scripts_head;  /**< Head of extracted external scripts */
    html_resource *scripts_tail;  /**< Tail of extracted external scripts */
    size_t link_count;            /**< Total number of extracted hyperlinks */
    size_t image_count;           /**< Total number of extracted images */
    size_t style_count;           /**< Total number of extracted stylesheets */
    size_t script_count;          /**< Total number of extracted external scripts */
    void *user_ctx;               /**< Opaque caller context pointer */
} html_doc;

/**
 * @brief SAX streaming event callbacks (any unused callback may be NULL).
 *
 * Return 0 from any callback to continue parsing, or non-zero to abort immediately.
 */
typedef struct html_sax_callbacks {
    int (*on_doctype)(void *ctx, const char *doctype, size_t line); /**< Fired on @c &lt;!DOCTYPE ...&gt; */
    int (*on_elem_start)(void *ctx, const char *tag, size_t line);  /**< Fired when an opening tag begins */
    int (*on_attr)(void *ctx, const char *tag, const char *name,
                   const char *value, size_t line);                 /**< Fired for each parsed attribute */
    int (*on_elem_open_end)(void *ctx, const char *tag,
                            int is_void, size_t line);              /**< Fired at @c &gt; or @c /&gt; of start tag */
    int (*on_elem_end)(void *ctx, const char *tag, size_t line);    /**< Fired on closing tag or void end */
    int (*on_text)(void *ctx, const char *text, size_t len,
                   size_t line);                                    /**< Fired on decoded text runs */
    int (*on_comment)(void *ctx, const char *comment, size_t len,
                      size_t line);                                 /**< Fired on @c &lt;!-- ... --&gt; */
    int (*on_cdata)(void *ctx, const char *data, size_t len,
                    size_t line);                                   /**< Fired on @c &lt;![CDATA[ ... ]]&gt; */
    int (*on_script)(void *ctx, const char *src, const char *type,
                     const char *code, size_t code_len,
                     size_t line);                                  /**< Fired for external or inline @c &lt;script&gt; */
    int (*on_style)(void *ctx, const char *code, size_t code_len,
                    size_t line);                                   /**< Fired for inline @c &lt;style&gt; blocks */
    int (*on_link)(void *ctx, const char *tag, const char *attr,
                   const char *url, size_t line);                   /**< Fast callback for extracted links */
    int (*on_image)(void *ctx, const char *tag, const char *attr,
                    const char *url, size_t line);                  /**< Fast callback for extracted images */
    int (*on_stylesheet)(void *ctx, const char *href,
                         const char *media, size_t line);           /**< Fast callback for CSS stylesheets */
    void (*on_error)(void *ctx, int code, size_t line, size_t col,
                     const char *msg);                              /**< Diagnostic error callback */
} html_sax_callbacks;

/**
 * @brief Callback signature used by one-shot SAX resource extractors.
 * @param user_ctx Caller-supplied context pointer.
 * @param type Resource category.
 * @param tag Lowercase HTML tag name.
 * @param attr Attribute name holding the URL.
 * @param url Extracted URL string.
 * @param line 1-based source line number.
 * @return 0 to continue extraction, or non-zero to abort.
 */
typedef int (*html_res_visit_fn)(void *user_ctx, html_res_type type,
                                 const char *tag, const char *attr,
                                 const char *url, size_t line);

/**
 * @brief Parsed RFC 3986 URI components backed by pooled @c sbuf strings.
 */
typedef struct html_uri {
    sbuf *scheme;      /**< Scheme without ':' (e.g. "http", "https"), empty if relative */
    sbuf *userinfo;    /**< Optional "user" or "user:pass" without '@' */
    sbuf *host;        /**< Hostname or IPv6 literal (e.g. "example.com") */
    sbuf *port;        /**< Optional decimal port string (e.g. "8080") */
    sbuf *path;        /**< Path component (e.g. "/docs/index.html") */
    sbuf *query;       /**< Query string without leading '?' */
    sbuf *fragment;    /**< Fragment identifier without leading '#' */
    int port_num;      /**< Parsed numeric port, or -1 if unspecified */
    int has_authority; /**< Non-zero if URI contained "//authority" */
    int is_relative;   /**< Non-zero if URI has no scheme */
} html_uri;

/**
 * @brief Bitset-backed crawler filter and visited-URL deduplication tracker for wget-style bots.
 */
typedef struct html_crawl_set {
    bitset *allowed_types; /**< Bitmask of enabled @ref html_res_type categories */
    bitset *visited_bits;  /**< Dynamic bitset tracking visited URL IDs */
    htab *url_to_id;       /**< Hash table mapping canonical URL strings to 1-based IDs */
    size_t next_id;        /**< Monotonic URL ID counter */
    void *user_ctx;        /**< Opaque caller context pointer */
} html_crawl_set;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * 1. SAX Streaming Parsers & One-Shot SAX Resource Extractors
 * ========================================================================= */

/**
 * @brief Parse an in-memory HTML buffer using SAX event callbacks.
 * @param src Pointer to HTML source buffer.
 * @param len Byte length of @p src.
 * @param cb Callback table (any unused callback pointer may be NULL).
 * @param user_ctx Opaque user pointer forwarded to callbacks.
 * @param options Bitwise OR of @c HTML_OPT_* flags.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_sax_parse_str(const char *src, size_t len,
                              const html_sax_callbacks *cb, void *user_ctx,
                              int options);

/**
 * @brief Parse an open @c FILE stream using SAX event callbacks.
 * @param fp Readable stream positioned at start of HTML input.
 * @param cb Callback table.
 * @param user_ctx Opaque user pointer forwarded to callbacks.
 * @param options Bitwise OR of @c HTML_OPT_* flags.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_sax_parse_stream(FILE *fp,
                                 const html_sax_callbacks *cb, void *user_ctx,
                                 int options);

/**
 * @brief Parse an HTML file on disk using SAX event callbacks.
 * @param filename Path to HTML file.
 * @param cb Callback table.
 * @param user_ctx Opaque user pointer forwarded to callbacks.
 * @param options Bitwise OR of @c HTML_OPT_* flags.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_sax_parse_file(const char *filename,
                               const html_sax_callbacks *cb, void *user_ctx,
                               int options);

/**
 * @brief Stream an HTML buffer and invoke @p on_res for every hyperlink (@c a, @c area, @c base, @c form).
 * @param src HTML source buffer.
 * @param len Byte length of @p src.
 * @param on_res Visitor callback invoked per link.
 * @param user_ctx Opaque user context forwarded to @p on_res.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_sax_extract_links(const char *src, size_t len,
                                  html_res_visit_fn on_res, void *user_ctx);

/**
 * @brief Stream an HTML buffer and invoke @p on_res for every image resource (@c img, @c srcset, @c poster).
 * @param src HTML source buffer.
 * @param len Byte length of @p src.
 * @param on_res Visitor callback invoked per image URL.
 * @param user_ctx Opaque user context forwarded to @p on_res.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_sax_extract_images(const char *src, size_t len,
                                   html_res_visit_fn on_res, void *user_ctx);

/**
 * @brief Stream an HTML buffer and invoke @p on_res for every stylesheet link (@c link[rel=stylesheet]).
 * @param src HTML source buffer.
 * @param len Byte length of @p src.
 * @param on_res Visitor callback invoked per stylesheet URL.
 * @param user_ctx Opaque user context forwarded to @p on_res.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_sax_extract_stylesheets(const char *src, size_t len,
                                        html_res_visit_fn on_res, void *user_ctx);

/* =========================================================================
 * 2. DOM Document Parsing & Lifecycle
 * ========================================================================= */

/**
 * @brief Parse an in-memory HTML string into a pool-backed DOM document.
 * @param src HTML source buffer.
 * @param len Byte length of @p src.
 * @param base_url Optional base URL used to resolve relative links (may be NULL).
 * @param options Bitwise OR of @c HTML_OPT_* flags.
 * @param err Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @ref html_doc, or NULL on failure.
 */
html_doc EXPORT *html_parse_str(const char *src, size_t len,
                                const char *base_url, int options,
                                html_error *err);

/**
 * @brief Parse an open @c FILE stream into a pool-backed DOM document.
 * @param fp Readable stream containing HTML data.
 * @param base_url Optional base URL used to resolve relative links (may be NULL).
 * @param options Bitwise OR of @c HTML_OPT_* flags.
 * @param err Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @ref html_doc, or NULL on failure.
 */
html_doc EXPORT *html_parse_stream(FILE *fp, const char *base_url,
                                   int options, html_error *err);

/**
 * @brief Parse an HTML file from disk into a pool-backed DOM document.
 * @param filename Path to HTML file.
 * @param base_url Optional base URL used to resolve relative links (may be NULL).
 * @param options Bitwise OR of @c HTML_OPT_* flags.
 * @param err Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @ref html_doc, or NULL on failure.
 */
html_doc EXPORT *html_parse_file(const char *filename, const char *base_url,
                                 int options, html_error *err);

/**
 * @brief Release a single @ref html_node and its internal @c sbuf buffers back to the pool.
 * @param ptr Pointer to @ref html_node payload (NULL-safe).
 */
void EXPORT html_freenode(void *ptr);

/**
 * @brief ::dom_free adapter wrapping html_freenode() for dom_clear(), dom_kill(), and dom_delete().
 * @param ptr      Pointer to an @ref html_node (NULL-safe).
 * @param user_ctx Unused opaque context pointer.
 */
void EXPORT html_freenode_cb(void *ptr, void *user_ctx);

/**
 * @brief Destroy an @ref html_doc, its DOM tree, resource pool, and ID index.
 * @param doc Document handle to destroy (NULL-safe).
 */
void EXPORT html_kill(html_doc *doc);

/* =========================================================================
 * 3. DOM Resource Lists (Links, Images, Stylesheets, Scripts)
 * ========================================================================= */

/**
 * @brief Return the head of the intrusive linked list of all extracted hyperlinks.
 * @param doc Parsed HTML document.
 * @return First hyperlink @ref html_resource (walk via @c res->next_type), or NULL.
 */
const html_resource EXPORT *html_doc_links(const html_doc *doc);

/**
 * @brief Return the head of the intrusive linked list of all extracted images.
 * @param doc Parsed HTML document.
 * @return First image @ref html_resource (walk via @c res->next_type), or NULL.
 */
const html_resource EXPORT *html_doc_images(const html_doc *doc);

/**
 * @brief Return the head of the intrusive linked list of all extracted stylesheets.
 * @param doc Parsed HTML document.
 * @return First stylesheet @ref html_resource (walk via @c res->next_type), or NULL.
 */
const html_resource EXPORT *html_doc_stylesheets(const html_doc *doc);

/**
 * @brief Return the head of the intrusive linked list of all extracted external scripts.
 * @param doc Parsed HTML document.
 * @return First script @ref html_resource (walk via @c res->next_type), or NULL.
 */
const html_resource EXPORT *html_doc_scripts(const html_doc *doc);

/**
 * @brief Return the head of all extracted resources across every category in document order.
 * @param doc Parsed HTML document.
 * @return First @ref html_resource (walk via @c res->next_all), or NULL.
 */
const html_resource EXPORT *html_doc_all_resources(const html_doc *doc);

/**
 * @brief Rebuild all resource lists and re-resolve URLs against @p base_url (e.g. after DOM edits).
 * @param doc Parsed HTML document.
 * @param base_url Optional new base URL (pass NULL to keep existing @c doc->base_url).
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_doc_refresh_resources(html_doc *doc, const char *base_url);

/* =========================================================================
 * 4. DOM Node Constructors, Navigation, Attributes & Editable JS/CSS
 * ========================================================================= */

/**
 * @brief Allocate a new @ref HTML_ELEMENT node from the intrusive DOM pool.
 * @param tag Element tag name.
 * @return Newly allocated @ref html_node, or NULL on allocation failure.
 */
html_node EXPORT *html_new_element(const char *tag);

/**
 * @brief Allocate a new @ref HTML_ATTRIBUTE node.
 * @param name Attribute name.
 * @param value Attribute value (may be NULL for boolean attributes).
 * @return Newly allocated @ref html_node, or NULL on allocation failure.
 */
html_node EXPORT *html_new_attr(const char *name, const char *value);

/**
 * @brief Allocate a new @ref HTML_TEXT node.
 * @param text Text content.
 * @return Newly allocated @ref html_node, or NULL on allocation failure.
 */
html_node EXPORT *html_new_text(const char *text);

/**
 * @brief Allocate a new @ref HTML_COMMENT node.
 * @param comment Comment body without @c &lt;!-- and @c --&gt; delimiters.
 * @return Newly allocated @ref html_node, or NULL on allocation failure.
 */
html_node EXPORT *html_new_comment(const char *comment);

/**
 * @brief Return the root @ref HTML_DOCUMENT node of @p doc.
 * @param doc Parsed HTML document.
 * @return Document root node, or NULL if @p doc is NULL.
 */
html_node EXPORT *html_root(const html_doc *doc);

/**
 * @brief Find an element in @p doc by its @c id attribute in O(1) average time.
 * @param doc Parsed HTML document.
 * @param id Target @c id value.
 * @return Matching @ref html_node, or NULL if not found.
 */
html_node EXPORT *html_get_element_by_id(const html_doc *doc, const char *id);

/**
 * @brief Return the first @ref HTML_ATTRIBUTE child node of @p elem.
 * @param elem Target element node.
 * @return First attribute node, or NULL if @p elem has no attributes.
 */
html_node EXPORT *html_first_attr(const html_node *elem);

/**
 * @brief Advance to the next sibling @ref HTML_ATTRIBUTE node.
 * @param attr Current attribute node.
 * @return Next attribute node, or NULL at the end of attributes.
 */
html_node EXPORT *html_next_attr(const html_node *attr);

/**
 * @brief Look up an attribute node on @p elem by name (case-insensitive).
 * @param elem Target element node.
 * @param name Attribute name to search for.
 * @return Matching @ref HTML_ATTRIBUTE node, or NULL if absent.
 */
html_node EXPORT *html_get_attr(const html_node *elem, const char *name);

/**
 * @brief Return the string value of attribute @p name on @p elem, or @p fallback if absent.
 * @param elem Target element node.
 * @param name Attribute name.
 * @param fallback Fallback string returned when attribute is missing.
 * @return Attribute value string, or @p fallback.
 */
const char EXPORT *html_get_attr_cstr(const html_node *elem, const char *name,
                                      const char *fallback);

/**
 * @brief Set or update an attribute on @p elem (maintains the document's ID hash table).
 * @param doc Owning HTML document (may be NULL if detached).
 * @param elem Target element node.
 * @param name Attribute name.
 * @param value New attribute value (NULL for boolean attribute).
 * @return Created or updated @ref HTML_ATTRIBUTE node, or NULL on error.
 */
html_node EXPORT *html_set_attr(html_doc *doc, html_node *elem,
                                const char *name, const char *value);

/**
 * @brief Remove an attribute from @p elem by name.
 * @param doc Owning HTML document (may be NULL if detached).
 * @param elem Target element node.
 * @param name Attribute name to remove.
 * @return 0 if removed, or -1 if not found.
 */
int EXPORT html_remove_attr(html_doc *doc, html_node *elem, const char *name);

/**
 * @brief Return the first child @ref HTML_ELEMENT of @p parent (skipping attributes and text).
 * @param parent Parent container node.
 * @return First child element, or NULL.
 */
html_node EXPORT *html_first_child_elem(const html_node *parent);

/**
 * @brief Advance to the next sibling @ref HTML_ELEMENT.
 * @param elem Current element node.
 * @return Next sibling element, or NULL.
 */
html_node EXPORT *html_next_sibling_elem(const html_node *elem);

/**
 * @brief Depth-first search for the first descendant element matching @p tag_name (case-insensitive).
 * @param subtree_root Root node of subtree to search.
 * @param tag_name Target tag name (e.g. "body", "script", "title").
 * @return First matching element, or NULL.
 */
html_node EXPORT *html_find_elem(const html_node *subtree_root, const char *tag_name);

/**
 * @brief Collect concatenated inner text of @p elem into @p out.
 * @param elem Source element node.
 * @param out Destination string buffer.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_inner_text(const html_node *elem, sbuf *out);

/**
 * @brief Return the raw JavaScript source string inside an inline @c &lt;script&gt; element.
 * @param script_elem Element node with tag @c "script".
 * @return NUL-terminated JavaScript source string, or "" if empty/external.
 */
const char EXPORT *html_script_get_code(const html_node *script_elem);

/**
 * @brief Replace the inline JavaScript code inside a @c &lt;script&gt; element for round-trip serialization.
 * @param doc Owning HTML document.
 * @param script_elem Target @c &lt;script&gt; element node.
 * @param js_code New JavaScript source string to embed.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_script_set_code(html_doc *doc, html_node *script_elem,
                                const char *js_code);

/**
 * @brief Concatenate all inline @c &lt;script&gt; blocks in @p doc into a single editable @c sbuf.
 * @param doc Parsed HTML document.
 * @param out Destination string buffer.
 * @param separator Optional separator emitted between script blocks (e.g. "\n/ * --- * /\n").
 * @return Number of inline script blocks appended, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_doc_get_all_js(const html_doc *doc, sbuf *out, const char *separator);

/**
 * @brief Return the raw CSS source string inside an inline @c &lt;style&gt; element.
 * @param style_elem Element node with tag @c "style".
 * @return NUL-terminated CSS text, or "" if empty.
 */
const char EXPORT *html_style_get_code(const html_node *style_elem);

/**
 * @brief Replace the inline CSS source code inside a @c &lt;style&gt; element.
 * @param doc Owning HTML document.
 * @param style_elem Target @c &lt;style&gt; element node.
 * @param css_code New CSS source text.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_style_set_code(html_doc *doc, html_node *style_elem,
                               const char *css_code);

/* =========================================================================
 * 5. Serialization & Tree Inspection
 * ========================================================================= */

/**
 * @brief Serialize @p doc (including comments, doctypes, and edited scripts) into @p out.
 * @param doc Parsed HTML document.
 * @param out Destination string buffer.
 * @param pretty Non-zero to format with indentation and newlines; 0 for compact output.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_to_sbuf(const html_doc *doc, sbuf *out, int pretty);

/**
 * @brief Write serialized HTML output of @p doc to a file on disk.
 * @param doc Parsed HTML document.
 * @param filename Destination file path.
 * @param pretty Non-zero for indented formatting; 0 for compact output.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_save_file(const html_doc *doc, const char *filename, int pretty);

/**
 * @brief Print an ASCII directory-style hierarchy dump of @p doc to @p fp.
 * @param doc Parsed HTML document.
 * @param fp Output stream (e.g. @c stdout).
 */
void EXPORT html_dump_tree(const html_doc *doc, FILE *fp);

/* =========================================================================
 * 6. RFC 3986 URI Parsing, Normalization & wget-Style Crawler Toolkit
 * ========================================================================= */

/**
 * @brief Allocate and initialize an empty @ref html_uri structure.
 * @return Newly allocated @ref html_uri, or NULL on allocation failure.
 */
html_uri EXPORT *html_uri_init(void);

/**
 * @brief Reset all fields of @p uri to empty/default values without freeing the struct.
 * @param uri Target URI structure (NULL-safe).
 */
void EXPORT html_uri_clear(html_uri *uri);

/**
 * @brief Free all pooled string buffers and destroy @p uri.
 * @param uri Target URI structure (NULL-safe).
 */
void EXPORT html_uri_kill(html_uri *uri);

/**
 * @brief Parse an absolute or relative URI reference string into @p uri.
 * @param uri Destination URI structure.
 * @param str Input URI string.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_parse(html_uri *uri, const char *str);

/**
 * @brief Serialize @p uri back into a single URI string in @p out.
 * @param uri Source URI structure.
 * @param out Destination string buffer.
 * @param include_fragment Non-zero to append `#fragment` if present.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_compose(const html_uri *uri, sbuf *out, int include_fragment);

/**
 * @brief Resolve a relative URI reference @p rel against @p base per RFC 3986 Section 5.2.
 * @param base Base URI (must be absolute).
 * @param rel Relative or absolute target URI.
 * @param out Destination resolved URI structure.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_resolve(const html_uri *base, const html_uri *rel, html_uri *out);

/**
 * @brief Convenience string-to-string relative URL resolver.
 * @param base_url Base URL string.
 * @param rel_url Relative or absolute URL string found in HTML.
 * @param out_url Destination string buffer receiving the resolved URL.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_resolve_str(const char *base_url, const char *rel_url, sbuf *out_url);

/**
 * @brief Normalize @p uri in place (lowercase scheme/host, remove dot segments, strip default ports).
 * @param uri Target URI structure.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_normalize(html_uri *uri);

/**
 * @brief Percent-encode arbitrary bytes into URI-safe ASCII characters.
 * @param str Input byte buffer.
 * @param len Byte length of @p str.
 * @param out Destination string buffer.
 * @param encode_slash Non-zero to encode @c '/' as @c %2F (use 1 for query values, 0 for paths).
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_encode(const char *str, size_t len, sbuf *out, int encode_slash);

/**
 * @brief Decode percent-encoded (@c %XX) sequences in @p str into @p out.
 * @param str Input percent-encoded string.
 * @param len Byte length of @p str.
 * @param out Destination string buffer.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_decode(const char *str, size_t len, sbuf *out);

/**
 * @brief Retrieve and percent-decode a query parameter value by @p key.
 * @param uri Source URI structure.
 * @param key Query parameter name.
 * @param out_val Destination string buffer receiving decoded value.
 * @return 0 if found, 1 if absent, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_get_query_param(const html_uri *uri, const char *key, sbuf *out_val);

/**
 * @brief Insert or update a query parameter @p key=@p val in @p uri.
 * @param uri Target URI structure.
 * @param key Parameter name (will be percent-encoded).
 * @param val Parameter value (may be NULL for valueless flag parameter).
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_set_query_param(html_uri *uri, const char *key, const char *val);

/**
 * @brief Remove a query parameter matching @p key from @p uri.
 * @param uri Target URI structure.
 * @param key Parameter name to remove.
 * @return 0 if removed, 1 if not found, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_remove_query_param(html_uri *uri, const char *key);

/**
 * @brief Check whether @p uri uses a network-fetchable HTTP or HTTPS scheme.
 * @param uri Parsed URI structure.
 * @return 1 if scheme is @c "http" or @c "https", otherwise 0.
 */
int EXPORT html_uri_is_fetchable(const html_uri *uri);

/**
 * @brief Check whether two URIs share the exact same host (case-insensitive).
 * @param a First URI.
 * @param b Second URI.
 * @return 1 if hosts match, otherwise 0.
 */
int EXPORT html_uri_is_same_host(const html_uri *a, const html_uri *b);

/**
 * @brief Check whether @p candidate belongs to @p domain or any of its subdomains.
 * @param candidate Candidate URI to inspect.
 * @param domain Root domain suffix (e.g. "example.com").
 * @return 1 if @p candidate matches @p domain or ends with @c ".<domain>", otherwise 0.
 */
int EXPORT html_uri_is_same_domain(const html_uri *candidate, const char *domain);

/**
 * @brief Check whether @p target stays under @p root_scope directory prefix (wget @c --no-parent check).
 * @param root_scope Base directory URI defining crawl boundary.
 * @param target Candidate URI to test.
 * @return 1 if @p target is within @p root_scope, otherwise 0.
 */
int EXPORT html_uri_is_in_scope(const html_uri *root_scope, const html_uri *target);

/**
 * @brief Map a remote HTTP/HTTPS URI to a safe local filesystem mirror path (wget style).
 * @param uri Source remote URI.
 * @param root_dir Optional local output directory prefix (e.g. "./mirror", may be NULL).
 * @param default_index Filename used for directory paths ending in '/' (e.g. "index.html").
 * @param out_path Destination string buffer receiving the local file path.
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_to_local_path(const html_uri *uri, const char *root_dir,
                                  const char *default_index, sbuf *out_path);

/**
 * @brief Compute a relative path from @p from_file to @p to_file for offline HTML link rewriting.
 * @param from_file Local path of the referring HTML file (e.g. "site/docs/api.html").
 * @param to_file Local path of the target asset (e.g. "site/css/main.css").
 * @param out_rel Destination string buffer receiving relative link (e.g. "../css/main.css").
 * @return @ref HTML_OK on success, or a negative @c HTML_ERR_* code.
 */
int EXPORT html_uri_make_relative(const char *from_file, const char *to_file,
                                  sbuf *out_rel);

/**
 * @brief Create a bitset-backed crawler filter and visited-URL tracker.
 * @return Newly allocated @ref html_crawl_set, or NULL on allocation failure.
 */
html_crawl_set EXPORT *html_crawl_set_init(void);

/**
 * @brief Destroy a @ref html_crawl_set and release its bitsets and hash table.
 * @param cs Crawler set handle (NULL-safe).
 */
void EXPORT html_crawl_set_kill(html_crawl_set *cs);

/**
 * @brief Enable or disable extraction of a @ref html_res_type category in the crawler bitmask.
 * @param cs Crawler set handle.
 * @param type Resource category to configure.
 * @param enabled Non-zero to enable, 0 to disable.
 * @return 0 on success, or -1 on invalid arguments.
 */
int EXPORT html_crawl_set_allow_type(html_crawl_set *cs, html_res_type type, int enabled);

/**
 * @brief Test whether a @ref html_res_type category is enabled in the crawler bitmask.
 * @param cs Crawler set handle.
 * @param type Resource category to query.
 * @return 1 if enabled, otherwise 0.
 */
int EXPORT html_crawl_set_is_type_allowed(const html_crawl_set *cs, html_res_type type);

/**
 * @brief Atomically check and mark a canonical URL as visited in the dynamic bitset.
 * @param cs Crawler set handle.
 * @param url Canonical URL string.
 * @return 1 if @p url was newly marked (not seen before), 0 if already visited, or -1 on error.
 */
int EXPORT html_crawl_set_mark_visited(html_crawl_set *cs, const char *url);

/**
 * @brief Query whether a canonical URL has already been marked visited.
 * @param cs Crawler set handle.
 * @param url Canonical URL string.
 * @return 1 if already visited, otherwise 0.
 */
int EXPORT html_crawl_set_has_visited(const html_crawl_set *cs, const char *url);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_html.c
 * Beginner tutorial & benchmark for the libdglib SAX/DOM HTML parser
 */
#endif /* HTML_H */