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
 * @file csv.h
 * @brief RFC-4180 streaming (SAX) and tabular (DOM) CSV / TSV / DSV parser
 *        and serializer (strict ANSI C89).
 *
 * Features:
 *  - Configurable dialect via ::csv_options: custom field delimiter (@c ',',
 *    @c '\\t', @c ';', @c '|'), quote character, optional comment lines,
 *    header-row extraction, optional unquoted whitespace trimming, UTF-8 BOM
 *    skipping, and strict vs tolerant quoting.
 *  - Full RFC-4180 support for quoted fields containing delimiters, doubled
 *    escaped quotes (@c ""), and embedded multi-line @c \\n / @c \\r\\n breaks.
 *  - Zero-DOM streaming SAX engine reusing a single slab-pooled ::sbuf
 *    (csv_sax_parse_str(), csv_sax_parse_stream(), csv_sax_parse_file()).
 *  - Random-access tabular DOM (::csv_doc) with named-column lookup, typed
 *    getters (long / double), live mutation, and RFC-4180 serialization via
 *    csv_to_sbuf() and csv_save_file().
 */

#ifndef CSV_H
#define CSV_H

#include "libdglib.h"
#include "sbuf.h"
#include <stddef.h>
#include <stdio.h>

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @defgroup csv_errors Parse Status & Error Codes
 * @{
 */
#define CSV_OK             0  /**< Operation completed successfully. */
#define CSV_ERR_NOMEM     -1  /**< Heap allocation failed. */
#define CSV_ERR_IO        -2  /**< File open, read, or write failure. */
#define CSV_ERR_SYNTAX    -3  /**< Unterminated quoted field or strict quote syntax error. */
#define CSV_ERR_ABORTED   -4  /**< Parsing aborted early by non-zero SAX callback. */
#define CSV_ERR_INVALID   -5  /**< Invalid NULL argument or out-of-range index. */
/** @} */

/**
 * @struct csv_options
 * @brief Dialect and parsing behavior options (initialize via csv_options_default()).
 */
typedef struct csv_options {
    char delimiter;        /**< Field separator byte (default @c ','). */
    char quote;            /**< Field quote byte (default @c '"'; @c 0 disables quoting). */
    char comment;          /**< Optional comment-line prefix (default @c 0 = disabled). */
    int  has_header;       /**< Non-zero: first record becomes column header row in DOM. */
    int  trim_unquoted;    /**< Non-zero: trim ASCII spaces/tabs around unquoted fields. */
    int  skip_empty_lines; /**< Non-zero: skip completely blank lines (default 1). */
    int  strict_quotes;    /**< Non-zero: reject stray quotes or trailing chars after close quote. */
    int  skip_bom;         /**< Non-zero: skip leading UTF-8 BOM EF BB BF (default 1). */
} csv_options;

/**
 * @struct csv_error
 * @brief Diagnostic error details returned by CSV parse routines.
 */
typedef struct csv_error {
    int    code;         /**< @c CSV_OK or negative @c CSV_ERR_* code. */
    size_t line;         /**< 1-based physical line number of error. */
    size_t col;          /**< 1-based column offset of error. */
    char   message[128]; /**< Human-readable diagnostic description. */
} csv_error;

/**
 * @struct csv_sax_callbacks
 * @brief Event callback table for the zero-DOM streaming CSV SAX parser.
 *
 * Any callback may be @c NULL. Returning non-zero from @c on_row_start,
 * @c on_field, or @c on_row_end aborts parsing immediately with ::CSV_ERR_ABORTED.
 */
typedef struct csv_sax_callbacks {
    int (*on_row_start)(void *ctx, size_t row_idx); /**< Invoked at the start of each logical row. */
    int (*on_field)(void *ctx, size_t row_idx, size_t col_idx,
                    const char *val, size_t len, int was_quoted); /**< Invoked for each parsed field. */
    int (*on_row_end)(void *ctx, size_t row_idx, size_t col_count); /**< Invoked when a logical row completes. */
    void (*on_error)(void *ctx, int err_code, size_t line, size_t col,
                     const char *msg); /**< Optional syntax/IO error diagnostic callback. */
} csv_sax_callbacks;

/**
 * @struct csv_row
 * @brief Single parsed CSV record inside a ::csv_doc.
 */
typedef struct csv_row {
    char  **fields; /**< Array of @c count NUL-terminated heap strings. */
    size_t  count;  /**< Number of fields in this row. */
    size_t  cap;    /**< Allocated capacity of @c fields. */
} csv_row;

/**
 * @struct csv_doc
 * @brief Tabular DOM container holding optional headers and parsed ::csv_row records.
 */
typedef struct csv_doc {
    csv_row      headers;  /**< Column header row (populated when @c opts.has_header != 0). */
    csv_row     *rows;     /**< Dynamic array of @c row_count data rows. */
    size_t       row_count;/**< Number of data rows (excluding header row). */
    size_t       row_cap;  /**< Allocated capacity of @c rows. */
    csv_options  opts;     /**< Active dialect options used for parsing & serialization. */
    csv_error    last_err; /**< Last error status recorded on this document. */
    void        *user_ctx; /**< Mutable caller context pointer. */
} csv_doc;

/**
 * @brief Row visitor callback for csv_doc_foreach_row().
 * @return @c 0 to continue, or non-zero to stop early and return that value.
 */
typedef int (*csv_row_visit)(size_t row_idx, const csv_row *row, void *user_ctx);

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Options & Streaming SAX Parser
 * ========================================================================= */

/**
 * @brief Fill @p opts with standard RFC-4180 defaults (@c ',', @c '"', skip BOM & blank lines).
 */
void EXPORT csv_options_default(csv_options *opts);

/**
 * @brief Stream-parse a CSV/TSV memory buffer using SAX callbacks (zero DOM).
 *
 * @param data     Input byte buffer (may be @c NULL if @p len == 0).
 * @param len      Byte length of @p data.
 * @param opts     Optional dialect options (@c NULL uses RFC-4180 defaults).
 * @param cb       SAX callback table (must not be @c NULL).
 * @param user_ctx Opaque caller context pointer forwarded to all callbacks.
 * @param err_out  Optional error diagnostic output.
 * @return ::CSV_OK or negative @c CSV_ERR_* code.
 */
int EXPORT csv_sax_parse_str(const char *data, size_t len,
                             const csv_options *opts,
                             const csv_sax_callbacks *cb,
                             void *user_ctx,
                             csv_error *err_out);

/**
 * @brief Stream-parse an open @c FILE* stream using SAX callbacks (zero DOM).
 */
int EXPORT csv_sax_parse_stream(FILE *fp,
                                const csv_options *opts,
                                const csv_sax_callbacks *cb,
                                void *user_ctx,
                                csv_error *err_out);

/**
 * @brief Open and stream-parse a CSV/TSV file on disk using SAX callbacks.
 */
int EXPORT csv_sax_parse_file(const char *path,
                              const csv_options *opts,
                              const csv_sax_callbacks *cb,
                              void *user_ctx,
                              csv_error *err_out);

/* =========================================================================
 * Tabular DOM Construction, Parsing & Destruction
 * ========================================================================= */

/**
 * @brief Create an empty ::csv_doc for programmatic construction.
 * @param opts Optional dialect options (@c NULL uses RFC-4180 defaults).
 * @return Newly allocated ::csv_doc, or @c NULL on OOM.
 */
csv_doc EXPORT *csv_doc_create(const csv_options *opts);

/**
 * @brief Parse a memory buffer into a newly allocated tabular ::csv_doc.
 * @return Newly allocated ::csv_doc, or @c NULL on error (inspect @p err_out).
 */
csv_doc EXPORT *csv_parse_str(const char *data, size_t len,
                              const csv_options *opts,
                              csv_error *err_out);

/**
 * @brief Parse an open @c FILE* stream into a newly allocated tabular ::csv_doc.
 */
csv_doc EXPORT *csv_parse_stream(FILE *fp,
                                 const csv_options *opts,
                                 csv_error *err_out);

/**
 * @brief Open and parse a CSV/TSV file on disk into a tabular ::csv_doc.
 */
csv_doc EXPORT *csv_parse_file(const char *path,
                               const csv_options *opts,
                               csv_error *err_out);

/**
 * @brief Destroy @p doc and free all rows, headers, and cell strings.
 * @param doc Target document (NULL-safe).
 */
void EXPORT csv_doc_destroy(csv_doc *doc);

/* =========================================================================
 * DOM Inspection & Typed Accessors
 * ========================================================================= */

/** @brief Return the number of data rows in @p doc (excluding header row). */
size_t EXPORT csv_doc_row_count(const csv_doc *doc);

/** @brief Return the number of columns in data row @p row_idx (0 if out of range). */
size_t EXPORT csv_doc_col_count(const csv_doc *doc, size_t row_idx);

/** @brief Return the number of header columns (0 if no header row). */
size_t EXPORT csv_doc_header_count(const csv_doc *doc);

/** @brief Return the header column name at @p col_idx, or @c NULL if out of range. */
const char EXPORT *csv_doc_header(const csv_doc *doc, size_t col_idx);

/**
 * @brief Find the 0-based column index matching @p col_name (exact match).
 * @return Column index >= 0 if found, or @c -1 if not found.
 */
int EXPORT csv_doc_col_index(const csv_doc *doc, const char *col_name);

/**
 * @brief Return the cell string at (@p row_idx, @p col_idx), or @c NULL if out of range.
 */
const char EXPORT *csv_doc_get(const csv_doc *doc, size_t row_idx, size_t col_idx);

/**
 * @brief Return the cell string in @p row_idx under column @p col_name, or @c NULL.
 */
const char EXPORT *csv_doc_get_by_name(const csv_doc *doc, size_t row_idx,
                                       const char *col_name);

/**
 * @brief Parse cell (@p row_idx, @p col_idx) as a base-10 signed @c long.
 * @return @c 1 on success, @c 0 if missing or non-numeric.
 */
int EXPORT csv_doc_get_long(const csv_doc *doc, size_t row_idx, size_t col_idx,
                            long *out_val);

/**
 * @brief Parse cell (@p row_idx, @p col_idx) as a @c double.
 * @return @c 1 on success, @c 0 if missing or non-numeric.
 */
int EXPORT csv_doc_get_double(const csv_doc *doc, size_t row_idx, size_t col_idx,
                              double *out_val);

/**
 * @brief Visit every data row in @p doc in ascending order.
 * @return @c 0 on completion, ::CSV_ERR_INVALID on bad args, or @p visit's non-zero code.
 */
int EXPORT csv_doc_foreach_row(const csv_doc *doc, csv_row_visit visit, void *user_ctx);

/* =========================================================================
 * DOM Live Mutation & RFC-4180 Serialization
 * ========================================================================= */

/**
 * @brief Set or replace the header column names on @p doc (also sets @c has_header = 1).
 * @return ::CSV_OK or negative @c CSV_ERR_* code.
 */
int EXPORT csv_doc_set_headers(csv_doc *doc, const char *const *names, size_t count);

/**
 * @brief Append a new data row copying @p count NUL-terminated cell strings.
 * @return ::CSV_OK or negative @c CSV_ERR_* code.
 */
int EXPORT csv_doc_add_row(csv_doc *doc, const char *const *fields, size_t count);

/**
 * @brief Replace (or extend row to) cell (@p row_idx, @p col_idx) with a copy of @p val.
 * @return ::CSV_OK or negative @c CSV_ERR_* code.
 */
int EXPORT csv_doc_set_cell(csv_doc *doc, size_t row_idx, size_t col_idx,
                            const char *val);

/**
 * @brief Remove data row @p row_idx, shifting subsequent rows up.
 * @return ::CSV_OK or ::CSV_ERR_INVALID.
 */
int EXPORT csv_doc_remove_row(csv_doc *doc, size_t row_idx);

/**
 * @brief Serialize @p doc in RFC-4180 format into a ::sbuf (appending to @p out).
 *
 * Automatically quotes cells containing the delimiter, quote character,
 * @c '\\r', or @c '\\n' (or all cells when @p quote_all != 0), doubling
 * embedded quotes.
 *
 * @param doc       Source document.
 * @param out       Initialized target ::sbuf (cleared before writing).
 * @param quote_all Non-zero to quote every cell unconditionally.
 * @return ::CSV_OK or negative @c CSV_ERR_* code.
 */
int EXPORT csv_to_sbuf(const csv_doc *doc, sbuf *out, int quote_all);

/**
 * @brief Serialize @p doc in RFC-4180 format directly to a file on disk.
 * @return ::CSV_OK or negative @c CSV_ERR_* code.
 */
int EXPORT csv_save_file(const csv_doc *doc, const char *path, int quote_all);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_csv.c
 * Beginner walkthrough and benchmark for the RFC-4180 @c csv parser
 */
#endif /* CSV_H */
