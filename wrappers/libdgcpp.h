/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 A. Antonini (Dogging God in Thailand)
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
 * @file libdgcpp.h
 * @brief Header-only C++11/14/17/20 object-oriented wrapper for all 60
 *        @c libdglib modules (100% inline, RAII handles, move semantics).
 *
 * Usage:
 * @code
 *   #include "libdgcpp.h"
 *   int main() {
 *       dg::LibraryGuard guard; // calls dglib_shutdown() automatically
 *       dg::StringBuf sb(dg::StringBuf::init(64));
 *       sb.append_cstr("Hello from C++!");
 *       return 0;
 *   }
 * @endcode
 *
 * All C routines from @c libdglib are wrapped as zero-overhead @c inline
 * methods inside @c namespace @c dg classes.
 */

#ifndef LIBDGCPP_H
#define LIBDGCPP_H

#ifndef __cplusplus
#  error "libdgcpp.h requires a C++ compiler (C++11 or later)."
#endif

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

/* Pull in all 54 libdglib C headers cleanly without C compat macro clashes */
#ifndef DG_STR_NO_COMPAT
#  define DG_STR_NO_COMPAT
#endif
#ifndef DG_GETLINE_NO_COMPAT
#  define DG_GETLINE_NO_COMPAT
#endif
#ifndef DG_GETOPT_NO_COMPAT
#  define DG_GETOPT_NO_COMPAT
#endif
#include "libdglib.h"

namespace dg {

/**
 * @brief RAII scope guard that invokes ::dglib_shutdown() on destruction.
 */
class LibraryGuard {
public:
    inline LibraryGuard() noexcept {}
    inline ~LibraryGuard() noexcept { ::dglib_shutdown(); }
    LibraryGuard(const LibraryGuard &) = delete;
    LibraryGuard &operator=(const LibraryGuard &) = delete;
};

// ===========================================================================
// Library (version.h - 4 wrapped routines)
// ===========================================================================
class Library {
public:
    static inline const char * getversion(char * buff) { return ::libdglib_getversion(buff); }
    static inline const char * getname(char * buff) { return ::libdglib_getname(buff); }
    static inline const char * getdescription(char * buff) { return ::libdglib_getdescription(buff); }
    static inline void shutdown() { ::dglib_shutdown(); }
};

// ===========================================================================
// Alloc (dgalloc.h - 6 wrapped zero-overhead direct allocator routines)
// ===========================================================================
class Alloc {
public:
    static inline void init() { ::dg_alloc_init(); }
    static inline void set(const dg_allocator * alloc) { ::dg_alloc_set(alloc); }
    static inline void set_hooks(dg_malloc_fn malloc_fn, dg_calloc_fn calloc_fn,
                                 dg_realloc_fn realloc_fn, dg_free_fn free_fn) {
        ::dg_alloc_set_hooks(malloc_fn, calloc_fn, realloc_fn, free_fn);
    }
    static inline void get(dg_allocator * out_alloc) { ::dg_alloc_get(out_alloc); }
    static inline void reset() { ::dg_alloc_reset(); }
    static inline bool is_custom() { return ::dg_alloc_is_custom() != 0; }
};

// ===========================================================================
// MemPool (mpool.h - 10 wrapped routines)
// ===========================================================================
class MemPool {
private:
    mpool *handle_;
    bool owned_;

public:
    inline explicit MemPool(mpool *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~MemPool() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::mpool_kill(handle_);
            handle_ = nullptr;
        }
    }

    MemPool(const MemPool &) = delete;
    MemPool &operator=(const MemPool &) = delete;

    inline MemPool(MemPool &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline MemPool &operator=(MemPool &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::mpool_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline mpool *raw() noexcept { return handle_; }
    inline const mpool *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline mpool *release() noexcept {
        mpool *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(mpool *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::mpool_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline mpool * init(size_t block_size, size_t blocks_per_chunk) { return ::mpool_init(block_size, blocks_per_chunk); }
    inline void clear() { ::mpool_clear(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::mpool_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline void * malloc(size_t size) { return ::mpool_malloc(handle_, size); }
    inline void * calloc(size_t nmemb, size_t size) { return ::mpool_calloc(handle_, nmemb, size); }
    inline void free(void * ptr) { ::mpool_free(handle_, ptr); }
    inline size_t block_size() const { return ::mpool_block_size(handle_); }
    inline size_t active_count() const { return ::mpool_active_count(handle_); }
    inline size_t capacity() const { return ::mpool_capacity(handle_); }
    inline int owns(const void * ptr) const { return ::mpool_owns(handle_, ptr); }
};

// ===========================================================================
// Arena (arena.h - 21 wrapped routines)
// ===========================================================================
class Arena {
private:
    arena *handle_;
    bool owned_;

public:
    inline explicit Arena(arena *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Arena() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::arena_kill(handle_);
            handle_ = nullptr;
        }
    }

    Arena(const Arena &) = delete;
    Arena &operator=(const Arena &) = delete;

    inline Arena(Arena &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Arena &operator=(Arena &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::arena_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline arena *raw() noexcept { return handle_; }
    inline const arena *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline arena *release() noexcept {
        arena *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(arena *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::arena_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline arena * init(size_t block_size) { return ::arena_init(block_size); }
    static inline arena * init_ex(size_t block_size, int auto_grow) { return ::arena_init_ex(block_size, auto_grow); }
    inline void clear() { ::arena_clear(handle_); }
    inline void trim() { ::arena_trim(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::arena_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline void * alloc(size_t size) { return ::arena_alloc(handle_, size); }
    inline void * calloc(size_t nmemb, size_t size) { return ::arena_calloc(handle_, nmemb, size); }
    inline void * alloc_aligned(size_t size, size_t alignment) { return ::arena_alloc_aligned(handle_, size, alignment); }
    inline void * realloc(void * ptr, size_t old_size, size_t new_size) { return ::arena_realloc(handle_, ptr, old_size, new_size); }
    inline void * realloc_zero(void * ptr, size_t old_size, size_t new_size) { return ::arena_realloc_zero(handle_, ptr, old_size, new_size); }
    inline char * strdup(const char * str) { return ::arena_strdup(handle_, str); }
    inline char * strndup(const char * str, size_t max_len) { return ::arena_strndup(handle_, str, max_len); }
    inline void * memdup(const void * src, size_t size) { return ::arena_memdup(handle_, src, size); }
    inline arena_mark save() const { return ::arena_save(handle_); }
    inline void restore(arena_mark mark) { ::arena_restore(handle_, mark); }
    inline int owns(const void * ptr) const { return ::arena_owns(handle_, ptr); }
    inline size_t allocated() const { return ::arena_allocated(handle_); }
    inline size_t capacity() const { return ::arena_capacity(handle_); }
    inline size_t remaining() const { return ::arena_remaining(handle_); }
    inline size_t block_count() const { return ::arena_block_count(handle_); }
    inline void get_stats(arena_stats * out_stats) const { ::arena_get_stats(handle_, out_stats); }
};

// ===========================================================================
// StringBuf (sbuf.h - 48 wrapped routines)
// ===========================================================================
class StringBuf {
private:
    sbuf *handle_;
    bool owned_;

public:
    inline explicit StringBuf(sbuf *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~StringBuf() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::sbuf_kill(handle_);
            handle_ = nullptr;
        }
    }

    StringBuf(const StringBuf &) = delete;
    StringBuf &operator=(const StringBuf &) = delete;

    inline StringBuf(StringBuf &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline StringBuf &operator=(StringBuf &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::sbuf_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline sbuf *raw() noexcept { return handle_; }
    inline const sbuf *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline sbuf *release() noexcept {
        sbuf *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(sbuf *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::sbuf_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline sbuf * init(size_t initial_capacity) { return ::sbuf_init(initial_capacity); }
    static inline sbuf * from_cstr(const char * str) { return ::sbuf_from_cstr(str); }
    static inline sbuf * from_mem(const void * data, size_t len) { return ::sbuf_from_mem(data, len); }
    inline sbuf * clone() const { return ::sbuf_clone(handle_); }
    inline sbuf * substr(size_t pos, size_t len) const { return ::sbuf_substr(handle_, pos, len); }
    inline void clear() { ::sbuf_clear(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::sbuf_kill(handle_); handle_ = nullptr; owned_ = false; } }
    static inline void pool_shutdown() { ::sbuf_pool_shutdown(); }
    inline int reserve(size_t additional) { return ::sbuf_reserve(handle_, additional); }
    inline int shrink_to_fit() { return ::sbuf_shrink_to_fit(handle_); }
    inline int append_char(char c) { return ::sbuf_append_char(handle_, c); }
    inline int append_cstr(const char * str) { return ::sbuf_append_cstr(handle_, str); }
    inline int append_mem(const void * data, size_t len) { return ::sbuf_append_mem(handle_, data, len); }
    inline int append_sbuf(const sbuf * other) { return ::sbuf_append_sbuf(handle_, other); }
    inline int append_int(long val) { return ::sbuf_append_int(handle_, val); }
    inline int append_uint(unsigned long val) { return ::sbuf_append_uint(handle_, val); }
    template <typename... Args>
    inline int append_fmt(const char * fmt, Args &&...args) { return ::sbuf_append_fmt(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline int append_fmt_raw(sbuf * sb, const char * fmt, Args &&...args) { return ::sbuf_append_fmt(sb, fmt, std::forward<Args>(args)...); }
    inline int insert(size_t pos, const char * str) { return ::sbuf_insert(handle_, pos, str); }
    inline int erase(size_t pos, size_t count) { return ::sbuf_erase(handle_, pos, count); }
    inline void truncate(size_t new_len) { ::sbuf_truncate(handle_, new_len); }
    inline void trim() { ::sbuf_trim(handle_); }
    inline void left_trim() { ::sbuf_left_trim(handle_); }
    inline void right_trim() { ::sbuf_right_trim(handle_); }
    inline void left(size_t count) { ::sbuf_left(handle_, count); }
    inline void right(size_t count) { ::sbuf_right(handle_, count); }
    inline void mid(size_t start, size_t count) { ::sbuf_mid(handle_, start, count); }
    inline int left_justify(const size_t spaces) { return ::sbuf_left_justify(handle_, spaces); }
    inline int center(const size_t spaces) { return ::sbuf_center(handle_, spaces); }
    inline int right_justify(const size_t spaces) { return ::sbuf_right_justify(handle_, spaces); }
    inline void to_lower() { ::sbuf_to_lower(handle_); }
    inline void to_upper() { ::sbuf_to_upper(handle_); }
    inline int replace(const char * old_sub, const char * new_sub) { return ::sbuf_replace(handle_, old_sub, new_sub); }
    inline const char * cstr() const { return ::sbuf_cstr(handle_); }
    inline char * data() { return ::sbuf_data(handle_); }
    inline size_t len() const { return ::sbuf_len(handle_); }
    inline size_t capacity() const { return ::sbuf_capacity(handle_); }
    inline int is_empty() const { return ::sbuf_is_empty(handle_); }
    inline int is_pooled() const { return ::sbuf_is_pooled(handle_); }
    inline int cmp(const sbuf * b) const { return ::sbuf_cmp(handle_, b); }
    inline int cmp_cstr(const char * str) const { return ::sbuf_cmp_cstr(handle_, str); }
    inline int starts_with(const char * prefix) const { return ::sbuf_starts_with(handle_, prefix); }
    inline int ends_with(const char * suffix) const { return ::sbuf_ends_with(handle_, suffix); }
    inline char * strstr(const char * needle) const { return ::sbuf_strstr(handle_, needle); }
    inline char * strchr(int ch) const { return ::sbuf_strchr(handle_, ch); }
    inline char * strrchr(int ch) const { return ::sbuf_strrchr(handle_, ch); }
    inline char * strpbrk(const char * accept) const { return ::sbuf_strpbrk(handle_, accept); }
    inline size_t strspn(const char * accept) const { return ::sbuf_strspn(handle_, accept); }
    inline size_t strcspn(const char * reject) const { return ::sbuf_strcspn(handle_, reject); }
    inline ssize_t find(const char * needle, size_t start_pos) const { return ::sbuf_find(handle_, needle, start_pos); }
    inline ssize_t rfind(const char * needle) const { return ::sbuf_rfind(handle_, needle); }
    inline ssize_t find_char(char ch, size_t start_pos) const { return ::sbuf_find_char(handle_, ch, start_pos); }
    inline ssize_t rfind_char(char ch) const { return ::sbuf_rfind_char(handle_, ch); }
    inline char * strtok(const char * delims, size_t * cursor) { return ::sbuf_strtok(handle_, delims, cursor); }
    inline int next_token(const char * delims, size_t * cursor, sbuf * out_tok) const { return ::sbuf_next_token(handle_, delims, cursor, out_tok); }
    inline int next_field(char delim, size_t * cursor, sbuf * out_field) const { return ::sbuf_next_field(handle_, delim, cursor, out_field); }
    inline int split_kv(char sep, sbuf * out_key, sbuf * out_val) const { return ::sbuf_split_kv(handle_, sep, out_key, out_val); }

    inline std::string to_std_string() const {
        if (handle_ == nullptr) return std::string();
        const char *p = ::sbuf_data(handle_);
        std::size_t n = ::sbuf_len(handle_);
        return (p != nullptr && n > 0) ? std::string(p, n) : std::string();
    }
};

// ===========================================================================
// SbufW (sbuf_w.h - 58 wrapped native wchar_t routines)
// ===========================================================================
class SbufW {
private:
    sbuf_w *handle_;
    bool owned_;

public:
    inline SbufW() noexcept : handle_(nullptr), owned_(false) {}
    inline explicit SbufW(size_t initial_capacity) : handle_(::sbuf_init_w(initial_capacity)), owned_(handle_ != nullptr) {}
    inline explicit SbufW(const wchar_t *str) : handle_(::sbuf_from_cstr_w(str)), owned_(handle_ != nullptr) {}
    inline explicit SbufW(const std::wstring &str) : handle_(::sbuf_from_mem_w(str.c_str(), str.size())), owned_(handle_ != nullptr) {}
    inline explicit SbufW(sbuf_w *raw_handle, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}
    inline ~SbufW() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::sbuf_kill_w(handle_);
        }
    }
    SbufW(const SbufW &) = delete;
    SbufW &operator=(const SbufW &) = delete;
    inline SbufW(SbufW &&other) noexcept : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }
    inline SbufW &operator=(SbufW &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::sbuf_kill_w(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline sbuf_w *raw() noexcept { return handle_; }
    inline const sbuf_w *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline sbuf_w *release() noexcept {
        sbuf_w *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(sbuf_w *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::sbuf_kill_w(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline sbuf_w * init(size_t initial_capacity) { return ::sbuf_init_w(initial_capacity); }
    static inline sbuf_w * from_cstr(const wchar_t * str) { return ::sbuf_from_cstr_w(str); }
    static inline sbuf_w * from_mem(const wchar_t * data, size_t len) { return ::sbuf_from_mem_w(data, len); }
    static inline SbufW from_utf8(const char * utf8) { return SbufW(::sbuf_from_utf8_w(utf8), true); }
    inline StringBuf to_utf8() const { return StringBuf(::sbuf_to_utf8_w(handle_), true); }
    inline sbuf_w * clone() const { return ::sbuf_clone_w(handle_); }
    inline sbuf_w * substr(size_t pos, size_t len) const { return ::sbuf_substr_w(handle_, pos, len); }
    inline void clear() { ::sbuf_clear_w(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::sbuf_kill_w(handle_); handle_ = nullptr; owned_ = false; } }
    static inline void pool_shutdown() { ::sbuf_pool_shutdown_w(); }
    inline int reserve(size_t additional) { return ::sbuf_reserve_w(handle_, additional); }
    inline int shrink_to_fit() { return ::sbuf_shrink_to_fit_w(handle_); }
    inline int append_char(wchar_t c) { return ::sbuf_append_char_w(handle_, c); }
    inline int append_cstr(const wchar_t * str) { return ::sbuf_append_cstr_w(handle_, str); }
    inline int append_mem(const wchar_t * data, size_t len) { return ::sbuf_append_mem_w(handle_, data, len); }
    inline int append_sbuf(const sbuf_w * other) { return ::sbuf_append_sbuf_w(handle_, other); }
    inline int append_int(long val) { return ::sbuf_append_int_w(handle_, val); }
    inline int append_uint(unsigned long val) { return ::sbuf_append_uint_w(handle_, val); }
    template <typename... Args>
    inline int append_fmt(const wchar_t * fmt, Args &&...args) { return ::sbuf_append_fmt_w(handle_, fmt, std::forward<Args>(args)...); }
    inline int insert(size_t pos, const wchar_t * str) { return ::sbuf_insert_w(handle_, pos, str); }
    inline int erase(size_t pos, size_t count) { return ::sbuf_erase_w(handle_, pos, count); }
    inline void truncate(size_t new_len) { ::sbuf_truncate_w(handle_, new_len); }
    inline void trim() { ::sbuf_trim_w(handle_); }
    inline void left_trim() { ::sbuf_left_trim_w(handle_); }
    inline void right_trim() { ::sbuf_right_trim_w(handle_); }
    inline void left(size_t count) { ::sbuf_left_w(handle_, count); }
    inline void right(size_t count) { ::sbuf_right_w(handle_, count); }
    inline void mid(size_t start, size_t count) { ::sbuf_mid_w(handle_, start, count); }
    inline int left_justify(const size_t spaces) { return ::sbuf_left_justify_w(handle_, spaces); }
    inline int center(const size_t spaces) { return ::sbuf_center_w(handle_, spaces); }
    inline int right_justify(const size_t spaces) { return ::sbuf_right_justify_w(handle_, spaces); }
    inline void to_lower() { ::sbuf_to_lower_w(handle_); }
    inline void to_upper() { ::sbuf_to_upper_w(handle_); }
    inline int replace(const wchar_t * old_sub, const wchar_t * new_sub) { return ::sbuf_replace_w(handle_, old_sub, new_sub); }
    inline const wchar_t * cstr() const { return ::sbuf_cstr_w(handle_); }
    inline wchar_t * data() { return ::sbuf_data_w(handle_); }
    inline size_t len() const { return ::sbuf_len_w(handle_); }
    inline size_t capacity() const { return ::sbuf_capacity_w(handle_); }
    inline int is_empty() const { return ::sbuf_is_empty_w(handle_); }
    inline int is_pooled() const { return ::sbuf_is_pooled_w(handle_); }
    inline int cmp(const sbuf_w * b) const { return ::sbuf_cmp_w(handle_, b); }
    inline int cmp_cstr(const wchar_t * str) const { return ::sbuf_cmp_cstr_w(handle_, str); }
    inline int starts_with(const wchar_t * prefix) const { return ::sbuf_starts_with_w(handle_, prefix); }
    inline int ends_with(const wchar_t * suffix) const { return ::sbuf_ends_with_w(handle_, suffix); }
    inline wchar_t * strstr(const wchar_t * needle) const { return ::sbuf_strstr_w(handle_, needle); }
    inline wchar_t * strchr(wchar_t ch) const { return ::sbuf_strchr_w(handle_, ch); }
    inline wchar_t * strrchr(wchar_t ch) const { return ::sbuf_strrchr_w(handle_, ch); }
    inline wchar_t * strpbrk(const wchar_t * accept) const { return ::sbuf_strpbrk_w(handle_, accept); }
    inline size_t strspn(const wchar_t * accept) const { return ::sbuf_strspn_w(handle_, accept); }
    inline size_t strcspn(const wchar_t * reject) const { return ::sbuf_strcspn_w(handle_, reject); }
    inline ssize_t find(const wchar_t * needle, size_t start_pos) const { return ::sbuf_find_w(handle_, needle, start_pos); }
    inline ssize_t rfind(const wchar_t * needle) const { return ::sbuf_rfind_w(handle_, needle); }
    inline ssize_t find_char(wchar_t ch, size_t start_pos) const { return ::sbuf_find_char_w(handle_, ch, start_pos); }
    inline ssize_t rfind_char(wchar_t ch) const { return ::sbuf_rfind_char_w(handle_, ch); }
    inline wchar_t * strtok(const wchar_t * delims, size_t * cursor) { return ::sbuf_strtok_w(handle_, delims, cursor); }
    inline int next_token(const wchar_t * delims, size_t * cursor, sbuf_w * out_tok) const { return ::sbuf_next_token_w(handle_, delims, cursor, out_tok); }
    inline int next_field(wchar_t delim, size_t * cursor, sbuf_w * out_field) const { return ::sbuf_next_field_w(handle_, delim, cursor, out_field); }
    inline int split_kv(wchar_t sep, sbuf_w * out_key, sbuf_w * out_val) const { return ::sbuf_split_kv_w(handle_, sep, out_key, out_val); }

    inline std::wstring to_std_wstring() const {
        if (handle_ == nullptr) return std::wstring();
        const wchar_t *p = ::sbuf_data_w(handle_);
        std::size_t n = ::sbuf_len_w(handle_);
        return (p != nullptr && n > 0) ? std::wstring(p, n) : std::wstring();
    }
};

using StringBufW = SbufW;

// ===========================================================================
// PtrArray (parray.h - 37 wrapped routines)
// ===========================================================================
class PtrArray {
private:
    parray *handle_;
    bool owned_;

public:
    inline explicit PtrArray(parray *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~PtrArray() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::parray_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    PtrArray(const PtrArray &) = delete;
    PtrArray &operator=(const PtrArray &) = delete;

    inline PtrArray(PtrArray &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline PtrArray &operator=(PtrArray &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::parray_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline parray *raw() noexcept { return handle_; }
    inline const parray *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline parray *release() noexcept {
        parray *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(parray *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::parray_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline parray * init(parray_cmp cmp, parray_dupes dupes) { return ::parray_init(cmp, dupes); }
    static inline parray * init_pooled(parray_cmp cmp, parray_dupes dupes) { return ::parray_init_pooled(cmp, dupes); }
    inline int use_pool(int use_pool) { return ::parray_use_pool(handle_, use_pool); }
    inline int is_pooled() const { return ::parray_is_pooled(handle_); }
    static inline void pool_shutdown() { ::parray_pool_shutdown(); }
    inline void clear(parray_free_fn free_fn, void * user_ctx = nullptr) { ::parray_clear(handle_, free_fn, user_ctx); }
    inline void kill(parray_free_fn free_fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::parray_kill(handle_, free_fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline int set_sorted(int sorted) { return ::parray_set_sorted(handle_, sorted); }
    inline int is_sorted() const { return ::parray_is_sorted(handle_); }
    inline int set_dupes(parray_dupes dupes) { return ::parray_set_dupes(handle_, dupes); }
    inline parray_dupes get_dupes() const { return ::parray_get_dupes(handle_); }
    inline int set_cmp(parray_cmp cmp) { return ::parray_set_cmp(handle_, cmp); }
    inline void set_auto_shrink(int enable) { ::parray_set_auto_shrink(handle_, enable); }
    inline int reserve(size_t min_capacity) { return ::parray_reserve(handle_, min_capacity); }
    inline int shrink_to_fit() { return ::parray_shrink_to_fit(handle_); }
    inline size_t count() const { return ::parray_count(handle_); }
    inline size_t capacity() const { return ::parray_capacity(handle_); }
    inline int is_empty() const { return ::parray_is_empty(handle_); }
    inline void * get_c(size_t index) const { return ::parray_get(handle_, index); }
    inline void * first() const { return ::parray_first(handle_); }
    inline void * last() const { return ::parray_last(handle_); }
    inline void * const * data() const { return ::parray_data(handle_); }
    inline int add(void * item, size_t * out_index) { return ::parray_add(handle_, item, out_index); }
    inline int insert(size_t index, void * item) { return ::parray_insert(handle_, index, item); }
    inline int set(size_t index, void * item, void ** out_old) { return ::parray_set(handle_, index, item, out_old); }
    inline void * delete_(size_t index) { return ::parray_delete(handle_, index); }
    inline void * remove(const void * key) { return ::parray_remove(handle_, key); }
    inline void * pop() { return ::parray_pop(handle_); }
    inline int swap(size_t idx1, size_t idx2) { return ::parray_swap(handle_, idx1, idx2); }
    inline int reverse() { return ::parray_reverse(handle_); }
    static inline void seed(unsigned long seed) { ::parray_seed(seed); }
    inline int shuffle() { return ::parray_shuffle(handle_); }
    inline int bsearch(const void * key, size_t * out_index) const { return ::parray_bsearch(handle_, key, out_index); }
    inline int find(const void * key, size_t * out_index) const { return ::parray_find(handle_, key, out_index); }
    inline int sort() { return ::parray_sort(handle_); }
    inline int sort_by(parray_cmp cmp, void * user_ctx = nullptr) { return ::parray_sort_by(handle_, cmp, user_ctx); }
    inline int foreach(parray_visit_fn visit, void * user_ctx) const { return ::parray_foreach(handle_, visit, user_ctx); }
};

// ===========================================================================
// Bitset (bitset.h - 32 wrapped routines)
// ===========================================================================
class Bitset {
private:
    bitset *handle_;
    bool owned_;

public:
    inline explicit Bitset(bitset *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Bitset() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::bitset_kill(handle_);
            handle_ = nullptr;
        }
    }

    Bitset(const Bitset &) = delete;
    Bitset &operator=(const Bitset &) = delete;

    inline Bitset(Bitset &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Bitset &operator=(Bitset &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::bitset_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline bitset *raw() noexcept { return handle_; }
    inline const bitset *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline bitset *release() noexcept {
        bitset *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(bitset *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::bitset_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline bitset * init(size_t num_bits) { return ::bitset_init(num_bits); }
    inline bitset * clone() const { return ::bitset_clone(handle_); }
    inline int resize(size_t new_num_bits) { return ::bitset_resize(handle_, new_num_bits); }
    inline void clear() { ::bitset_clear(handle_); }
    inline void set_all() { ::bitset_set_all(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::bitset_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline int set(size_t bit) { return ::bitset_set(handle_, bit); }
    inline int set_grow(size_t bit) { return ::bitset_set_grow(handle_, bit); }
    inline int clear_bit(size_t bit) { return ::bitset_clear_bit(handle_, bit); }
    inline int toggle(size_t bit) { return ::bitset_toggle(handle_, bit); }
    inline int test(size_t bit) const { return ::bitset_test(handle_, bit); }
    inline int set_range(size_t start, size_t end) { return ::bitset_set_range(handle_, start, end); }
    inline int clear_range(size_t start, size_t end) { return ::bitset_clear_range(handle_, start, end); }
    inline size_t size() const { return ::bitset_size(handle_); }
    inline size_t count() const { return ::bitset_count(handle_); }
    inline int any() const { return ::bitset_any(handle_); }
    inline int none() const { return ::bitset_none(handle_); }
    inline int all() const { return ::bitset_all(handle_); }
    inline int equals(const bitset * b) const { return ::bitset_equals(handle_, b); }
    inline int is_subset(const bitset * super) const { return ::bitset_is_subset(handle_, super); }
    inline size_t find_first() const { return ::bitset_find_first(handle_); }
    inline size_t find_next(size_t pos) const { return ::bitset_find_next(handle_, pos); }
    inline size_t find_first_zero() const { return ::bitset_find_first_zero(handle_); }
    inline int for_each(bitset_visit_fn visit, void * user_ctx) const { return ::bitset_for_each(handle_, visit, user_ctx); }
    inline int copy(const bitset * src) { return ::bitset_copy(handle_, src); }
    inline int and_(const bitset * src) { return ::bitset_and(handle_, src); }
    inline int or_(const bitset * src) { return ::bitset_or(handle_, src); }
    inline int xor_(const bitset * src) { return ::bitset_xor(handle_, src); }
    inline int diff(const bitset * src) { return ::bitset_diff(handle_, src); }
    inline void not_() { ::bitset_not(handle_); }
    inline size_t to_str(char * buf, size_t buf_size) const { return ::bitset_to_str(handle_, buf, buf_size); }
    static inline bitset * from_str(const char * str) { return ::bitset_from_str(str); }
};

// ===========================================================================
// BloomFilter (bloom.h - 17 wrapped routines)
// ===========================================================================
class BloomFilter {
private:
    bloom_filter *handle_;
    bool owned_;

public:
    inline explicit BloomFilter(bloom_filter *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~BloomFilter() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::bloom_kill(handle_);
            handle_ = nullptr;
        }
    }

    BloomFilter(const BloomFilter &) = delete;
    BloomFilter &operator=(const BloomFilter &) = delete;

    inline BloomFilter(BloomFilter &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline BloomFilter &operator=(BloomFilter &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::bloom_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline bloom_filter *raw() noexcept { return handle_; }
    inline const bloom_filter *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline bloom_filter *release() noexcept {
        bloom_filter *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(bloom_filter *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::bloom_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline bloom_filter * init(size_t expected_items, double fp_rate) { return ::bloom_init(expected_items, fp_rate); }
    static inline bloom_filter * init_raw(size_t num_bits, unsigned int num_hashes) { return ::bloom_init_raw(num_bits, num_hashes); }
    inline bloom_filter * clone() const { return ::bloom_clone(handle_); }
    inline void clear() { ::bloom_clear(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::bloom_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline int add(const void * data, size_t len) { return ::bloom_add(handle_, data, len); }
    inline int add_cstr(const char * str) { return ::bloom_add_cstr(handle_, str); }
    inline int check(const void * data, size_t len) const { return ::bloom_check(handle_, data, len); }
    inline int check_cstr(const char * str) const { return ::bloom_check_cstr(handle_, str); }
    inline int union_(const bloom_filter * src) { return ::bloom_union(handle_, src); }
    inline int intersect(const bloom_filter * src) { return ::bloom_intersect(handle_, src); }
    inline size_t bit_count() const { return ::bloom_bit_count(handle_); }
    inline unsigned int hash_count() const { return ::bloom_hash_count(handle_); }
    inline size_t popcount() const { return ::bloom_popcount(handle_); }
    inline double fill_ratio() const { return ::bloom_fill_ratio(handle_); }
    inline double est_fp_rate() const { return ::bloom_est_fp_rate(handle_); }
    inline size_t est_count() const { return ::bloom_est_count(handle_); }
};

// ===========================================================================
// DisjointSet (dsu.h - 13 wrapped routines)
// ===========================================================================
class DisjointSet {
private:
    dsu *handle_;
    bool owned_;

public:
    inline explicit DisjointSet(dsu *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~DisjointSet() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dsu_kill(handle_);
            handle_ = nullptr;
        }
    }

    DisjointSet(const DisjointSet &) = delete;
    DisjointSet &operator=(const DisjointSet &) = delete;

    inline DisjointSet(DisjointSet &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline DisjointSet &operator=(DisjointSet &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dsu_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dsu *raw() noexcept { return handle_; }
    inline const dsu *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dsu *release() noexcept {
        dsu *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dsu *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dsu_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dsu * init(size_t n) { return ::dsu_init(n); }
    inline dsu * clone() const { return ::dsu_clone(handle_); }
    inline void reset_c() { ::dsu_reset(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::dsu_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline int reserve(size_t min_cap) { return ::dsu_reserve(handle_, min_cap); }
    inline size_t make_set() { return ::dsu_make_set(handle_); }
    inline size_t find(size_t x) { return ::dsu_find(handle_, x); }
    inline int union_(size_t a, size_t b) { return ::dsu_union(handle_, a, b); }
    inline int connected(size_t a, size_t b) { return ::dsu_connected(handle_, a, b); }
    inline size_t set_size(size_t x) { return ::dsu_set_size(handle_, x); }
    inline size_t count() const { return ::dsu_count(handle_); }
    inline size_t components() const { return ::dsu_components(handle_); }
    inline int foreach_root(dsu_root_visit visit, void * user_ctx) const { return ::dsu_foreach_root(handle_, visit, user_ctx); }
};

// ===========================================================================
// SList (slist.h - 16 wrapped routines)
// ===========================================================================
class SList {
private:
    list *handle_;
    bool owned_;

public:
    inline explicit SList(list *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~SList() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::list_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    SList(const SList &) = delete;
    SList &operator=(const SList &) = delete;

    inline SList(SList &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline SList &operator=(SList &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::list_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline list *raw() noexcept { return handle_; }
    inline const list *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline list *release() noexcept {
        list *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(list *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::list_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline list * init() { return ::list_init(); }
    inline void clear(list_free fn, void * user_ctx = nullptr) { ::list_clear(handle_, fn, user_ctx); }
    inline void kill(list_free fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::list_kill(handle_, fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline void * push_front(void * data) { return ::list_push_front(handle_, data); }
    inline void * push_back(void * data) { return ::list_push_back(handle_, data); }
    inline void * pop_back() { return ::list_pop_back(handle_); }
    inline void * pop_front() { return ::list_pop_front(handle_); }
    inline void * insert_before(void * d, void * a) { return ::list_insert_before(handle_, d, a); }
    inline void * insert_after(void * data, void * b) { return ::list_insert_after(handle_, data, b); }
    inline void * delete_next(void * td, void * a) { return ::list_delete_next(handle_, td, a); }
    static inline void * newnode(size_t size) { return ::list_newnode(size); }
    static inline void freenode(void * ptr) { ::list_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::list_freenode_cb(ptr, user_ctx); }
    inline void * first() { return ::list_first(handle_); }
    static inline void * next(void * prev) { return ::list_next(prev); }
    inline void sort(list_cmp cmp, void * user_ctx = nullptr) { ::list_sort(handle_, cmp, user_ctx); }
    static inline void *userspace(list_node *n) noexcept { return LIST_USERSPACE(n); }
    static inline list_node *header(void *p) noexcept { return LIST_HEADER(p); }
};

// ===========================================================================
// DList (dlist.h - 19 wrapped routines)
// ===========================================================================
class DList {
private:
    dlist *handle_;
    bool owned_;

public:
    inline explicit DList(dlist *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~DList() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dlist_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    DList(const DList &) = delete;
    DList &operator=(const DList &) = delete;

    inline DList(DList &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline DList &operator=(DList &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dlist_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dlist *raw() noexcept { return handle_; }
    inline const dlist *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dlist *release() noexcept {
        dlist *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dlist *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dlist_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dlist * init() { return ::dlist_init(); }
    inline void clear(dlist_free fn, void * user_ctx = nullptr) { ::dlist_clear(handle_, fn, user_ctx); }
    inline void kill(dlist_free fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::dlist_kill(handle_, fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline void * push_front(void * data) { return ::dlist_push_front(handle_, data); }
    inline void * push_back(void * data) { return ::dlist_push_back(handle_, data); }
    inline void * pop_front() { return ::dlist_pop_front(handle_); }
    inline void * pop_back() { return ::dlist_pop_back(handle_); }
    inline void * insert_before(void * d, void * a) { return ::dlist_insert_before(handle_, d, a); }
    inline void * insert_after(void * data, void * b) { return ::dlist_insert_after(handle_, data, b); }
    inline void * delete_next(void * td, void * a) { return ::dlist_delete_next(handle_, td, a); }
    inline void * remove(void * data) { return ::dlist_remove(handle_, data); }
    static inline void * newnode(size_t size) { return ::dlist_newnode(size); }
    static inline void freenode(void * ptr) { ::dlist_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::dlist_freenode_cb(ptr, user_ctx); }
    inline void * first() { return ::dlist_first(handle_); }
    inline void * last() { return ::dlist_last(handle_); }
    static inline void * next(void * prev) { return ::dlist_next(prev); }
    static inline void * prev(void * curr) { return ::dlist_prev(curr); }
    inline void sort(dlist_cmp cmp, void * user_ctx = nullptr) { ::dlist_sort(handle_, cmp, user_ctx); }
    static inline void *userspace(dlist_node *n) noexcept { return DLST_USERSPACE(n); }
    static inline dlist_node *header(void *p) noexcept { return DLST_HEADER(p); }
};

// ===========================================================================
// Stack (stack.h - 12 wrapped routines)
// ===========================================================================
class Stack {
private:
    stack *handle_;
    bool owned_;

public:
    inline explicit Stack(stack *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Stack() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::stack_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    Stack(const Stack &) = delete;
    Stack &operator=(const Stack &) = delete;

    inline Stack(Stack &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Stack &operator=(Stack &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::stack_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline stack *raw() noexcept { return handle_; }
    inline const stack *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline stack *release() noexcept {
        stack *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(stack *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::stack_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline stack * init() { return ::stack_init(); }
    static inline void * newnode(int size) { return ::stack_newnode(size); }
    inline void clear(stack_free free_node, void * user_ctx = nullptr) { ::stack_clear(handle_, free_node, user_ctx); }
    inline void kill(stack_free free_node, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::stack_kill(handle_, free_node, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void freenode(void * ptr) { ::stack_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::stack_freenode_cb(ptr, user_ctx); }
    inline void push(void * ptr) { ::stack_push(handle_, ptr); }
    inline void * pop() { return ::stack_pop(handle_); }
    inline void * popfirst() { return ::stack_popfirst(handle_); }
    inline void * popnext() { return ::stack_popnext(handle_); }
    inline void * first() { return ::stack_first(handle_); }
    static inline void * next(void * prev) { return ::stack_next(prev); }
    static inline void *userspace(stack_node *n) noexcept { return STACK_USERSPACE(n); }
    static inline stack_node *header(void *p) noexcept { return STACK_HEADER(p); }
};

// ===========================================================================
// Queue (queue.h - 12 wrapped routines)
// ===========================================================================
class Queue {
private:
    queue *handle_;
    bool owned_;

public:
    inline explicit Queue(queue *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Queue() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::queue_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    Queue(const Queue &) = delete;
    Queue &operator=(const Queue &) = delete;

    inline Queue(Queue &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Queue &operator=(Queue &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::queue_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline queue *raw() noexcept { return handle_; }
    inline const queue *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline queue *release() noexcept {
        queue *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(queue *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::queue_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline queue * init() { return ::queue_init(); }
    inline void kill(queue_free fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::queue_kill(handle_, fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newnode(int size) { return ::queue_newnode(size); }
    static inline void freenode(void * ptr) { ::queue_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::queue_freenode_cb(ptr, user_ctx); }
    inline void clear(queue_free fn, void * user_ctx = nullptr) { ::queue_clear(handle_, fn, user_ctx); }
    inline void push(void * ptr) { ::queue_push(handle_, ptr); }
    inline void * pop() { return ::queue_pop(handle_); }
    inline void * popfirst() { return ::queue_popfirst(handle_); }
    inline void * popnext() { return ::queue_popnext(handle_); }
    inline void * first() { return ::queue_first(handle_); }
    static inline void * next(void * prev) { return ::queue_next(prev); }
    static inline void *userspace(queue_node *n) noexcept { return QUEUE_USERSPACE(n); }
    static inline queue_node *header(void *p) noexcept { return QUEUE_HEADER(p); }
};

// ===========================================================================
// RingBuffer (rbuf.h - 12 wrapped routines)
// ===========================================================================
class RingBuffer {
private:
    rbuf *handle_;
    bool owned_;

public:
    inline explicit RingBuffer(rbuf *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~RingBuffer() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::rbuf_kill(handle_);
            handle_ = nullptr;
        }
    }

    RingBuffer(const RingBuffer &) = delete;
    RingBuffer &operator=(const RingBuffer &) = delete;

    inline RingBuffer(RingBuffer &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline RingBuffer &operator=(RingBuffer &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::rbuf_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline rbuf *raw() noexcept { return handle_; }
    inline const rbuf *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline rbuf *release() noexcept {
        rbuf *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(rbuf *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::rbuf_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline rbuf * init(size_t capacity, size_t elem_size) { return ::rbuf_init(capacity, elem_size); }
    inline void clear() { ::rbuf_clear(handle_); }
    inline void kill() { if (handle_ != nullptr) { ::rbuf_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline int push(const void * elem) { return ::rbuf_push(handle_, elem); }
    inline int push_overwrite(const void * elem) { return ::rbuf_push_overwrite(handle_, elem); }
    inline int pop(void * out_elem) { return ::rbuf_pop(handle_, out_elem); }
    inline void * peek() const { return ::rbuf_peek(handle_); }
    inline void * at(size_t index) const { return ::rbuf_at(handle_, index); }
    inline size_t size() const { return ::rbuf_size(handle_); }
    inline size_t capacity() const { return ::rbuf_capacity(handle_); }
    inline int is_empty() const { return ::rbuf_is_empty(handle_); }
    inline int is_full() const { return ::rbuf_is_full(handle_); }
};

// ===========================================================================
// Heap (heap.h - 19 wrapped routines)
// ===========================================================================
class Heap {
private:
    heap *handle_;
    bool owned_;

public:
    inline explicit Heap(heap *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Heap() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::heap_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    Heap(const Heap &) = delete;
    Heap &operator=(const Heap &) = delete;

    inline Heap(Heap &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Heap &operator=(Heap &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::heap_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline heap *raw() noexcept { return handle_; }
    inline const heap *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline heap *release() noexcept {
        heap *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(heap *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::heap_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline heap * init(size_t initial_capacity, heap_cmp cmp) { return ::heap_init(initial_capacity, cmp); }
    inline void clear(heap_free freenode, void * user_ctx = nullptr) { ::heap_clear(handle_, freenode, user_ctx); }
    inline void kill(heap_free freenode, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::heap_kill(handle_, freenode, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newnode(size_t size) { return ::heap_newnode(size); }
    static inline void freenode(void * ptr) { ::heap_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::heap_freenode_cb(ptr, user_ctx); }
    inline void * push(void * data) { return ::heap_push(handle_, data); }
    inline void * pop() { return ::heap_pop(handle_); }
    inline void * peek() const { return ::heap_peek(handle_); }
    inline void * update(void * data) { return ::heap_update(handle_, data); }
    inline void * remove(void * data) { return ::heap_remove(handle_, data); }
    inline size_t size() const { return ::heap_size(handle_); }
    inline size_t capacity() const { return ::heap_capacity(handle_); }
    inline int is_empty() const { return ::heap_is_empty(handle_); }
    inline void * at(size_t index) const { return ::heap_at(handle_, index); }
    inline void * first() const { return ::heap_first(handle_); }
    inline void * next(const void * prev) const { return ::heap_next(handle_, prev); }
    inline void dump(FILE * fp, heap_print_fn print_fn, void * user_ctx = nullptr) const { ::heap_dump(handle_, fp, print_fn, user_ctx); }
    inline int dumptofile(const char * filename, const wchar_t * wfilename, heap_print_fn print_fn, void * user_ctx = nullptr) const { return ::heap_dumptofile(handle_, filename, wfilename, print_fn, user_ctx); }
    static inline void *userspace(heap_node *n) noexcept { return HEAP_USERSPACE(n); }
    static inline heap_node *header(void *p) noexcept { return HEAP_HEADER(p); }
};

// ===========================================================================
// AvlTree (avl.h - 18 wrapped routines)
// ===========================================================================
class AvlTree {
private:
    avltree *handle_;
    bool owned_;

public:
    inline explicit AvlTree(avltree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~AvlTree() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::avl_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    AvlTree(const AvlTree &) = delete;
    AvlTree &operator=(const AvlTree &) = delete;

    inline AvlTree(AvlTree &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline AvlTree &operator=(AvlTree &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::avl_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline avltree *raw() noexcept { return handle_; }
    inline const avltree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline avltree *release() noexcept {
        avltree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(avltree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::avl_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline avltree * init(avl_cmp cmp) { return ::avl_init(cmp); }
    inline void clear(avl_free fn, void * user_ctx = nullptr) { ::avl_clear(handle_, fn, user_ctx); }
    inline void kill(avl_free fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::avl_kill(handle_, fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newnode(size_t size) { return ::avl_newnode(size); }
    static inline void freenode(void * ptr) { ::avl_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::avl_freenode_cb(ptr, user_ctx); }
    inline void * insert(void * data) { return ::avl_insert(handle_, data); }
    inline void * search(const void * key) const { return ::avl_search(handle_, key); }
    inline void * delete_(const void * key) { return ::avl_delete(handle_, key); }
    inline void * remove(void * data) { return ::avl_remove(handle_, data); }
    inline size_t size() const { return ::avl_size(handle_); }
    inline void * getfirst() const { return ::avl_getfirst(handle_); }
    inline void * getlast() const { return ::avl_getlast(handle_); }
    static inline void * getnext(void * prev) { return ::avl_getnext(prev); }
    static inline void * getprev(void * curr) { return ::avl_getprev(curr); }
    inline int traverse(int order, avl_visit_fn visit, void * user_ctx) const { return ::avl_traverse(handle_, order, visit, user_ctx); }
    inline void dump(FILE * fp, avl_print_fn print_fn, void * user_ctx = nullptr) const { ::avl_dump(handle_, fp, print_fn, user_ctx); }
    inline int dumptofile(const char * filename, const wchar_t * wfilename, avl_print_fn print_fn, void * user_ctx = nullptr) const { return ::avl_dumptofile(handle_, filename, wfilename, print_fn, user_ctx); }
    static inline void *userspace(avl_node *n) noexcept { return AVL_USERSPACE(n); }
    static inline avl_node *header(void *p) noexcept { return AVL_HEADER(p); }
};

// ===========================================================================
// AvlSet (avlset.h - 35 wrapped routines)
// ===========================================================================
class AvlSet {
private:
    avlset *handle_;
    bool owned_;

public:
    inline explicit AvlSet(avlset *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~AvlSet() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::avlset_kill(handle_, nullptr);
            handle_ = nullptr;
        }
    }

    AvlSet(const AvlSet &) = delete;
    AvlSet &operator=(const AvlSet &) = delete;

    inline AvlSet(AvlSet &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline AvlSet &operator=(AvlSet &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::avlset_kill(handle_, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline avlset *raw() noexcept { return handle_; }
    inline const avlset *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline avlset *release() noexcept {
        avlset *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(avlset *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::avlset_kill(handle_, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline avlset * init(avlset_cmp cmp, avlset_copy copy_fn, avlset_free free_fn) { return ::avlset_init(cmp, copy_fn, free_fn); }
    inline void clear(void * user_ctx = nullptr) { ::avlset_clear(handle_, user_ctx); }
    inline void kill(void * user_ctx = nullptr) { if (handle_ != nullptr) { ::avlset_kill(handle_, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline avlset * clone() const { return ::avlset_clone(handle_); }
    inline int add(void * elem) { return ::avlset_add(handle_, elem); }
    inline int add_copy(const void * elem) { return ::avlset_add_copy(handle_, elem); }
    inline int contains(const void * key) const { return ::avlset_contains(handle_, key); }
    inline void * find(const void * key) const { return ::avlset_find(handle_, key); }
    inline int remove(const void * key) { return ::avlset_remove(handle_, key); }
    inline void * extract(const void * key) { return ::avlset_extract(handle_, key); }
    inline size_t size() const { return ::avlset_size(handle_); }
    inline int is_empty() const { return ::avlset_is_empty(handle_); }
    inline void * min() const { return ::avlset_min(handle_); }
    inline void * max() const { return ::avlset_max(handle_); }
    inline void * lower_bound(const void * key) const { return ::avlset_lower_bound(handle_, key); }
    inline void * upper_bound(const void * key) const { return ::avlset_upper_bound(handle_, key); }
    inline int first(avlset_iter * it) const { return ::avlset_first(handle_, it); }
    inline int last(avlset_iter * it) const { return ::avlset_last(handle_, it); }
    static inline int next(avlset_iter * it) { return ::avlset_next(it); }
    static inline int prev(avlset_iter * it) { return ::avlset_prev(it); }
    static inline void * iter_get(const avlset_iter * it) { return ::avlset_iter_get(it); }
    inline int foreach(int descending, avlset_visit visit, void * user_ctx) const { return ::avlset_foreach(handle_, descending, visit, user_ctx); }
    inline int range(const void * lo, const void * hi, avlset_visit visit, void * user_ctx) const { return ::avlset_range(handle_, lo, hi, visit, user_ctx); }
    inline int equals(const avlset * b) const { return ::avlset_equals(handle_, b); }
    inline int is_subset(const avlset * b) const { return ::avlset_is_subset(handle_, b); }
    inline int is_proper_subset(const avlset * b) const { return ::avlset_is_proper_subset(handle_, b); }
    inline int is_superset(const avlset * b) const { return ::avlset_is_superset(handle_, b); }
    inline int is_disjoint(const avlset * b) const { return ::avlset_is_disjoint(handle_, b); }
    inline avlset * union_(const avlset * b) const { return ::avlset_union(handle_, b); }
    inline avlset * intersection(const avlset * b) const { return ::avlset_intersection(handle_, b); }
    inline avlset * difference(const avlset * b) const { return ::avlset_difference(handle_, b); }
    inline avlset * sym_diff(const avlset * b) const { return ::avlset_sym_diff(handle_, b); }
    inline int update_union(const avlset * src) { return ::avlset_update_union(handle_, src); }
    inline int update_intersection(const avlset * src) { return ::avlset_update_intersection(handle_, src); }
    inline int update_difference(const avlset * src) { return ::avlset_update_difference(handle_, src); }
};

// ===========================================================================
// RbTree (rbtree.h - 18 wrapped routines)
// ===========================================================================
class RbTree {
private:
    rbtree *handle_;
    bool owned_;

public:
    inline explicit RbTree(rbtree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~RbTree() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::rb_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    RbTree(const RbTree &) = delete;
    RbTree &operator=(const RbTree &) = delete;

    inline RbTree(RbTree &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline RbTree &operator=(RbTree &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::rb_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline rbtree *raw() noexcept { return handle_; }
    inline const rbtree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline rbtree *release() noexcept {
        rbtree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(rbtree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::rb_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline rbtree * init(rb_cmp cmp) { return ::rb_init(cmp); }
    inline void clear(rb_free fn, void * user_ctx = nullptr) { ::rb_clear(handle_, fn, user_ctx); }
    inline void kill(rb_free fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::rb_kill(handle_, fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newnode(size_t size) { return ::rb_newnode(size); }
    static inline void freenode(void * ptr) { ::rb_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::rb_freenode_cb(ptr, user_ctx); }
    inline void * insert(void * data) { return ::rb_insert(handle_, data); }
    inline void * search(const void * key) const { return ::rb_search(handle_, key); }
    inline void * delete_(const void * key) { return ::rb_delete(handle_, key); }
    inline void * remove(void * data) { return ::rb_remove(handle_, data); }
    inline size_t size() const { return ::rb_size(handle_); }
    inline void * getfirst() const { return ::rb_getfirst(handle_); }
    inline void * getlast() const { return ::rb_getlast(handle_); }
    static inline void * getnext(void * prev) { return ::rb_getnext(prev); }
    static inline void * getprev(void * curr) { return ::rb_getprev(curr); }
    inline int traverse(int order, rb_visit_fn visit, void * user_ctx) const { return ::rb_traverse(handle_, order, visit, user_ctx); }
    inline void dump(FILE * fp, rb_print_fn print_fn, void * user_ctx = nullptr) const { ::rb_dump(handle_, fp, print_fn, user_ctx); }
    inline int dumptofile(const char * filename, const wchar_t * wfilename, rb_print_fn print_fn, void * user_ctx = nullptr) const { return ::rb_dumptofile(handle_, filename, wfilename, print_fn, user_ctx); }
    static inline void *userspace(rb_node *n) noexcept { return RB_USERSPACE(n); }
    static inline rb_node *header(void *p) noexcept { return RB_HEADER(p); }
};

// ===========================================================================
// BTree (btree.h - 17 wrapped routines)
// ===========================================================================
class BTree {
private:
    btree *handle_;
    bool owned_;

public:
    inline explicit BTree(btree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~BTree() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::btree_kill(handle_, nullptr);
            handle_ = nullptr;
        }
    }

    BTree(const BTree &) = delete;
    BTree &operator=(const BTree &) = delete;

    inline BTree(BTree &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline BTree &operator=(BTree &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::btree_kill(handle_, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline btree *raw() noexcept { return handle_; }
    inline const btree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline btree *release() noexcept {
        btree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(btree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::btree_kill(handle_, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline btree * init(int min_degree, btree_cmp cmp, btree_free free_fn) { return ::btree_init(min_degree, cmp, free_fn); }
    inline void clear(void * user_ctx = nullptr) { ::btree_clear(handle_, user_ctx); }
    inline void kill(void * user_ctx = nullptr) { if (handle_ != nullptr) { ::btree_kill(handle_, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline int insert(void * key, void * val) { return ::btree_insert(handle_, key, val); }
    inline int upsert(void * key, void * val, void ** old_val_out) { return ::btree_upsert(handle_, key, val, old_val_out); }
    inline int contains(const void * key) const { return ::btree_contains(handle_, key); }
    inline void * get_c(const void * key) const { return ::btree_get(handle_, key); }
    inline int lookup(const void * key, void ** out_key, void ** out_val) const { return ::btree_lookup(handle_, key, out_key, out_val); }
    inline int delete_(const void * key) { return ::btree_delete(handle_, key); }
    inline int extract(const void * key, void ** out_key, void ** out_val) { return ::btree_extract(handle_, key, out_key, out_val); }
    inline int min(void ** out_key, void ** out_val) const { return ::btree_min(handle_, out_key, out_val); }
    inline int max(void ** out_key, void ** out_val) const { return ::btree_max(handle_, out_key, out_val); }
    inline size_t size() const { return ::btree_size(handle_); }
    inline int height() const { return ::btree_height(handle_); }
    inline int is_empty() const { return ::btree_is_empty(handle_); }
    inline int foreach(int descending, btree_visit visit, void * user_ctx) const { return ::btree_foreach(handle_, descending, visit, user_ctx); }
    inline int range(const void * lo, const void * hi, btree_visit visit, void * user_ctx) const { return ::btree_range(handle_, lo, hi, visit, user_ctx); }
};

// ===========================================================================
// SkipList (skiplist.h - 26 wrapped routines)
// ===========================================================================
class SkipList {
private:
    skiplist *handle_;
    bool owned_;

public:
    inline explicit SkipList(skiplist *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~SkipList() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::skiplist_kill(handle_, nullptr);
            handle_ = nullptr;
        }
    }

    SkipList(const SkipList &) = delete;
    SkipList &operator=(const SkipList &) = delete;

    inline SkipList(SkipList &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline SkipList &operator=(SkipList &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::skiplist_kill(handle_, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline skiplist *raw() noexcept { return handle_; }
    inline const skiplist *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline skiplist *release() noexcept {
        skiplist *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(skiplist *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::skiplist_kill(handle_, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline skiplist * init(skiplist_cmp cmp, skiplist_free free_fn) { return ::skiplist_init(cmp, free_fn); }
    inline void seed(unsigned long seed) { ::skiplist_seed(handle_, seed); }
    inline void clear(void * user_ctx = nullptr) { ::skiplist_clear(handle_, user_ctx); }
    inline void kill(void * user_ctx = nullptr) { if (handle_ != nullptr) { ::skiplist_kill(handle_, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline int insert(void * key, void * val) { return ::skiplist_insert(handle_, key, val); }
    inline int upsert(void * key, void * val, void ** old_val_out) { return ::skiplist_upsert(handle_, key, val, old_val_out); }
    inline int contains(const void * key) const { return ::skiplist_contains(handle_, key); }
    inline void * get_c(const void * key) const { return ::skiplist_get(handle_, key); }
    inline int lookup(const void * key, void ** out_key, void ** out_val) const { return ::skiplist_lookup(handle_, key, out_key, out_val); }
    inline int delete_(const void * key) { return ::skiplist_delete(handle_, key); }
    inline int extract(const void * key, void ** out_key, void ** out_val) { return ::skiplist_extract(handle_, key, out_key, out_val); }
    inline int pop_min(void ** out_key, void ** out_val) { return ::skiplist_pop_min(handle_, out_key, out_val); }
    inline int pop_max(void ** out_key, void ** out_val) { return ::skiplist_pop_max(handle_, out_key, out_val); }
    inline size_t size() const { return ::skiplist_size(handle_); }
    inline int is_empty() const { return ::skiplist_is_empty(handle_); }
    inline int level() const { return ::skiplist_level(handle_); }
    inline sl_node * first() const { return ::skiplist_first(handle_); }
    inline sl_node * last() const { return ::skiplist_last(handle_); }
    static inline sl_node * next(const sl_node * node) { return ::skiplist_next(node); }
    static inline sl_node * prev(const sl_node * node) { return ::skiplist_prev(node); }
    static inline void * node_key(const sl_node * node) { return ::skiplist_node_key(node); }
    static inline void * node_val(const sl_node * node) { return ::skiplist_node_val(node); }
    inline sl_node * lower_bound(const void * key) const { return ::skiplist_lower_bound(handle_, key); }
    inline sl_node * upper_bound(const void * key) const { return ::skiplist_upper_bound(handle_, key); }
    inline int foreach(int descending, skiplist_visit visit, void * user_ctx) const { return ::skiplist_foreach(handle_, descending, visit, user_ctx); }
    inline int range(const void * lo, const void * hi, skiplist_visit visit, void * user_ctx) const { return ::skiplist_range(handle_, lo, hi, visit, user_ctx); }
};

// ===========================================================================
// KdTree (kdtree.h - 18 wrapped routines)
// ===========================================================================
class KdTree {
private:
    kdtree *handle_;
    bool owned_;

public:
    inline explicit KdTree(kdtree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~KdTree() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::kdtree_kill(handle_, nullptr);
            handle_ = nullptr;
        }
    }

    KdTree(const KdTree &) = delete;
    KdTree &operator=(const KdTree &) = delete;

    inline KdTree(KdTree &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline KdTree &operator=(KdTree &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::kdtree_kill(handle_, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline kdtree *raw() noexcept { return handle_; }
    inline const kdtree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline kdtree *release() noexcept {
        kdtree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(kdtree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::kdtree_kill(handle_, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline kdtree * init(int dims, kd_free free_fn) { return ::kdtree_init(dims, free_fn); }
    inline void clear(void * user_ctx = nullptr) { ::kdtree_clear(handle_, user_ctx); }
    inline void kill(void * user_ctx = nullptr) { if (handle_ != nullptr) { ::kdtree_kill(handle_, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline int insert(const double * coords, void * data) { return ::kdtree_insert(handle_, coords, data); }
    inline int rebalance() { return ::kdtree_rebalance(handle_); }
    inline size_t size() const { return ::kdtree_size(handle_); }
    inline int dims() const { return ::kdtree_dims(handle_); }
    inline int is_empty() const { return ::kdtree_is_empty(handle_); }
    inline int nearest(const double * target, kd_result * out) const { return ::kdtree_nearest(handle_, target, out); }
    inline size_t knn(const double * target, size_t k, kd_result * out) const { return ::kdtree_knn(handle_, target, k, out); }
    inline int radius(const double * center, double radius, kd_visit visit, void * user_ctx) const { return ::kdtree_radius(handle_, center, radius, visit, user_ctx); }
    inline int range_box(const double * min_bounds, const double * max_bounds, kd_visit visit, void * user_ctx) const { return ::kdtree_range_box(handle_, min_bounds, max_bounds, visit, user_ctx); }
    inline int foreach(kd_visit visit, void * user_ctx) const { return ::kdtree_foreach(handle_, visit, user_ctx); }
    static inline void geo_to_ecef(double lat_deg, double lon_deg, double out_xyz[3]) { ::kdtree_geo_to_ecef(lat_deg, lon_deg, out_xyz); }
    static inline double haversine_km(double lat1_deg, double lon1_deg, double lat2_deg, double lon2_deg) { return ::kdtree_haversine_km(lat1_deg, lon1_deg, lat2_deg, lon2_deg); }
    static inline double haversine_nm(double lat1_deg, double lon1_deg, double lat2_deg, double lon2_deg) { return ::kdtree_haversine_nm(lat1_deg, lon1_deg, lat2_deg, lon2_deg); }
    static inline double km_to_chord(double km) { return ::kdtree_km_to_chord(km); }
    static inline double chord_to_km(double chord) { return ::kdtree_chord_to_km(chord); }
};

// ===========================================================================
// HashTable (htab.h - 18 wrapped routines)
// ===========================================================================
class HashTable {
private:
    htab *handle_;
    bool owned_;

public:
    inline explicit HashTable(htab *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~HashTable() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::htab_kill(handle_, nullptr, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    HashTable(const HashTable &) = delete;
    HashTable &operator=(const HashTable &) = delete;

    inline HashTable(HashTable &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline HashTable &operator=(HashTable &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::htab_kill(handle_, nullptr, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline htab *raw() noexcept { return handle_; }
    inline const htab *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline htab *release() noexcept {
        htab *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(htab *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::htab_kill(handle_, nullptr, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline size_t hash_pjw64(const void * key, void * user_ctx) { return ::hash_pjw64(key, user_ctx); }
    static inline htab * init(size_t initial_capacity, htab_hash_fn hash_fn, htab_cmp_fn cmp_fn) { return ::htab_init(initial_capacity, hash_fn, cmp_fn); }
    static inline htab * init_pooled(size_t initial_capacity, htab_hash_fn hash_fn, htab_cmp_fn cmp_fn) { return ::htab_init_pooled(initial_capacity, hash_fn, cmp_fn); }
    inline int use_pool(int use_pool) { return ::htab_use_pool(handle_, use_pool); }
    inline int is_pooled() const { return ::htab_is_pooled(handle_); }
    static inline void pool_shutdown() { ::htab_pool_shutdown(); }
    inline void clear(htab_free_fn free_key, htab_free_fn free_val, void * user_ctx = nullptr) { ::htab_clear(handle_, free_key, free_val, user_ctx); }
    inline void kill(htab_free_fn free_key, htab_free_fn free_val, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::htab_kill(handle_, free_key, free_val, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline int insert(void * key, void * value, void ** old_value) { return ::htab_insert(handle_, key, value, old_value); }
    inline void * search(const void * key) const { return ::htab_search(handle_, key); }
    inline int contains(const void * key) const { return ::htab_contains(handle_, key); }
    inline void * delete_(const void * key, void ** out_key) { return ::htab_delete(handle_, key, out_key); }
    inline ssize_t first() const { return ::htab_first(handle_); }
    inline ssize_t next(ssize_t prev_idx) const { return ::htab_next(handle_, prev_idx); }
    inline void * bucket_key(ssize_t idx) const { return ::htab_bucket_key(handle_, idx); }
    inline void * bucket_val(ssize_t idx) const { return ::htab_bucket_val(handle_, idx); }
    inline size_t size() const { return ::htab_size(handle_); }
    inline size_t capacity() const { return ::htab_capacity(handle_); }
};

// ===========================================================================
// MultiMap (mmap.h - 37 wrapped routines)
// ===========================================================================
class MultiMap {
private:
    multimap *handle_;
    bool owned_;

public:
    inline explicit MultiMap(multimap *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~MultiMap() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::mmap_kill(handle_, nullptr);
            handle_ = nullptr;
        }
    }

    MultiMap(const MultiMap &) = delete;
    MultiMap &operator=(const MultiMap &) = delete;

    inline MultiMap(MultiMap &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline MultiMap &operator=(MultiMap &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::mmap_kill(handle_, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline multimap *raw() noexcept { return handle_; }
    inline const multimap *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline multimap *release() noexcept {
        multimap *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(multimap *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::mmap_kill(handle_, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline multimap * init(mmap_cmp_fn cmp, mmap_free_fn freekey, mmap_free_fn freeval) { return ::mmap_init(cmp, freekey, freeval); }
    inline void clear(void * user_ctx = nullptr) { ::mmap_clear(handle_, user_ctx); }
    inline void kill(void * user_ctx = nullptr) { if (handle_ != nullptr) { ::mmap_kill(handle_, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newkey(size_t size) { return ::mmap_newkey(size); }
    static inline void freekey(void * key) { ::mmap_freekey(key); }
    static inline void freekey_cb(void * key, void * user_ctx) { ::mmap_freekey_cb(key, user_ctx); }
    static inline void * newval(size_t size) { return ::mmap_newval(size); }
    static inline void freeval(void * val) { ::mmap_freeval(val); }
    static inline void freeval_cb(void * val, void * user_ctx) { ::mmap_freeval_cb(val, user_ctx); }
    inline void * insert(void * key, void * val) { return ::mmap_insert(handle_, key, val); }
    inline void * prepend(void * key, void * val) { return ::mmap_prepend(handle_, key, val); }
    inline void * insert_copy(const void * key, size_t key_size, const void * val, size_t val_size) { return ::mmap_insert_copy(handle_, key, key_size, val, val_size); }
    inline void * insert_before_val(void * sibling_val, void * new_val) { return ::mmap_insert_before_val(handle_, sibling_val, new_val); }
    inline void * insert_after_val(void * sibling_val, void * new_val) { return ::mmap_insert_after_val(handle_, sibling_val, new_val); }
    inline void * find(const void * key) const { return ::mmap_find(handle_, key); }
    inline void * find_first(const void * key) const { return ::mmap_find_first(handle_, key); }
    inline void * find_last(const void * key) const { return ::mmap_find_last(handle_, key); }
    inline void * lower_bound(const void * key) const { return ::mmap_lower_bound(handle_, key); }
    inline void * upper_bound(const void * key) const { return ::mmap_upper_bound(handle_, key); }
    inline void * detach_val(void * val, int * key_removed) { return ::mmap_detach_val(handle_, val, key_removed); }
    inline int erase_val(void * val) { return ::mmap_erase_val(handle_, val); }
    inline int erase_key(const void * key) { return ::mmap_erase_key(handle_, key); }
    inline void * getfirst() const { return ::mmap_getfirst(handle_); }
    inline void * getlast() const { return ::mmap_getlast(handle_); }
    static inline void * getnext(const void * key) { return ::mmap_getnext(key); }
    static inline void * getprev(const void * key) { return ::mmap_getprev(key); }
    static inline void * getfirstchild(const void * key) { return ::mmap_getfirstchild(key); }
    static inline void * getlastchild(const void * key) { return ::mmap_getlastchild(key); }
    static inline void * getnextchild(const void * val) { return ::mmap_getnextchild(val); }
    static inline void * getprevchild(const void * val) { return ::mmap_getprevchild(val); }
    static inline void * parent_key(const void * val) { return ::mmap_parent_key(val); }
    inline size_t key_count() const { return ::mmap_key_count(handle_); }
    inline size_t count() const { return ::mmap_count(handle_); }
    static inline size_t child_count(const void * key) { return ::mmap_child_count(key); }
    inline int is_empty() const { return ::mmap_is_empty(handle_); }
    inline int height() const { return ::mmap_height(handle_); }
    inline void dump(FILE * fp, mmap_print_fn print_key, mmap_print_fn print_val, void * user_ctx = nullptr) const { ::mmap_dump(handle_, fp, print_key, print_val, user_ctx); }
    static inline void *key_userspace(mmap_key_node *n) noexcept { return MMAP_KEY_USERSPACE(n); }
    static inline mmap_key_node *key_header(void *p) noexcept { return MMAP_KEY_HEADER(p); }
    static inline void *val_userspace(mmap_val_node *n) noexcept { return MMAP_VAL_USERSPACE(n); }
    static inline mmap_val_node *val_header(void *p) noexcept { return MMAP_VAL_HEADER(p); }
};

// ===========================================================================
// LruCache (lru.h - 33 wrapped routines)
// ===========================================================================
class LruCache {
private:
    lru *handle_;
    bool owned_;

public:
    inline explicit LruCache(lru *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~LruCache() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::lru_kill(handle_, nullptr);
            handle_ = nullptr;
        }
    }

    LruCache(const LruCache &) = delete;
    LruCache &operator=(const LruCache &) = delete;

    inline LruCache(LruCache &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline LruCache &operator=(LruCache &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::lru_kill(handle_, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline lru *raw() noexcept { return handle_; }
    inline const lru *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline lru *release() noexcept {
        lru *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(lru *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::lru_kill(handle_, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline lru * init(size_t max_entries, lru_hash_fn hash_fn, lru_cmp_fn cmp_fn, lru_free_fn free_key, lru_free_fn free_val) { return ::lru_init(max_entries, hash_fn, cmp_fn, free_key, free_val); }
    static inline lru * init_ex(size_t max_entries, size_t slab_blocks, lru_hash_fn hash_fn, lru_cmp_fn cmp_fn, lru_free_fn free_key, lru_free_fn free_val) { return ::lru_init_ex(max_entries, slab_blocks, hash_fn, cmp_fn, free_key, free_val); }
    inline void set_evict_cb(lru_evict_fn on_evict, void * user_ctx) { ::lru_set_evict_cb(handle_, on_evict, user_ctx); }
    inline void clear(void * user_ctx = nullptr) { ::lru_clear(handle_, user_ctx); }
    inline void kill(void * user_ctx = nullptr) { if (handle_ != nullptr) { ::lru_kill(handle_, user_ctx); handle_ = nullptr; owned_ = false; } }
    inline int resize(size_t new_max_entries) { return ::lru_resize(handle_, new_max_entries); }
    inline int put(void * key, void * value, void ** old_value) { return ::lru_put(handle_, key, value, old_value); }
    inline void * get_c(const void * key) { return ::lru_get(handle_, key); }
    inline int get_found(const void * key, void ** out_value) { return ::lru_get_found(handle_, key, out_value); }
    inline void * peek(const void * key) const { return ::lru_peek(handle_, key); }
    inline int contains(const void * key) const { return ::lru_contains(handle_, key); }
    inline int touch(const void * key) { return ::lru_touch(handle_, key); }
    inline int delete_(const void * key) { return ::lru_delete(handle_, key); }
    inline void * extract(const void * key, void ** out_key) { return ::lru_extract(handle_, key, out_key); }
    inline int evict_oldest() { return ::lru_evict_oldest(handle_); }
    inline size_t evict_n(size_t count) { return ::lru_evict_n(handle_, count); }
    inline void * mru_key() const { return ::lru_mru_key(handle_); }
    inline void * mru_val() const { return ::lru_mru_val(handle_); }
    inline void * lru_key() const { return ::lru_lru_key(handle_); }
    inline void * lru_val() const { return ::lru_lru_val(handle_); }
    inline const lru_entry * first_mru() const { return ::lru_first_mru(handle_); }
    inline const lru_entry * last_lru() const { return ::lru_last_lru(handle_); }
    static inline const lru_entry * next_older(const lru_entry * curr) { return ::lru_next_older(curr); }
    static inline const lru_entry * prev_newer(const lru_entry * curr) { return ::lru_prev_newer(curr); }
    inline int foreach_mru(lru_visit_fn visit, void * user_ctx) const { return ::lru_foreach_mru(handle_, visit, user_ctx); }
    inline int foreach_lru(lru_visit_fn visit, void * user_ctx) const { return ::lru_foreach_lru(handle_, visit, user_ctx); }
    inline size_t size() const { return ::lru_size(handle_); }
    inline size_t capacity() const { return ::lru_capacity(handle_); }
    inline int is_empty() const { return ::lru_is_empty(handle_); }
    inline int is_full() const { return ::lru_is_full(handle_); }
    inline double hit_rate() const { return ::lru_hit_rate(handle_); }
    inline void get_stats(lru_stats * out_stats) const { ::lru_get_stats(handle_, out_stats); }
    inline void reset_stats() { ::lru_reset_stats(handle_); }
};

// ===========================================================================
// Trie (trie.h - 43 wrapped routines)
// ===========================================================================
class Trie {
private:
    trie *handle_;
    bool owned_;

public:
    inline explicit Trie(trie *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Trie() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::trie_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    Trie(const Trie &) = delete;
    Trie &operator=(const Trie &) = delete;

    inline Trie(Trie &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Trie &operator=(Trie &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::trie_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline trie *raw() noexcept { return handle_; }
    inline const trie *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline trie *release() noexcept {
        trie *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(trie *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::trie_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline trie * init() { return ::trie_init(); }
    inline void clear(trie_free fn, void * user_ctx = nullptr) { ::trie_clear(handle_, fn, user_ctx); }
    inline void kill(trie_free fn, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::trie_kill(handle_, fn, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newnode(size_t size) { return ::trie_newnode(size); }
    static inline void freenode(void * ptr) { ::trie_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::trie_freenode_cb(ptr, user_ctx); }
    inline void * insert(const char * key, void * data) { return ::trie_insert(handle_, key, data); }
    inline void * insert_mem(const void * key, size_t len, void * data) { return ::trie_insert_mem(handle_, key, len, data); }
    inline void * upsert(const char * key, void * data, void ** old_data) { return ::trie_upsert(handle_, key, data, old_data); }
    inline void * upsert_mem(const void * key, size_t len, void * data, void ** old_data) { return ::trie_upsert_mem(handle_, key, len, data, old_data); }
    inline void * search(const char * key) const { return ::trie_search(handle_, key); }
    inline void * search_mem(const void * key, size_t len) const { return ::trie_search_mem(handle_, key, len); }
    inline int contains(const char * key) const { return ::trie_contains(handle_, key); }
    inline int contains_mem(const void * key, size_t len) const { return ::trie_contains_mem(handle_, key, len); }
    inline void * delete_(const char * key) { return ::trie_delete(handle_, key); }
    inline void * delete_mem(const void * key, size_t len) { return ::trie_delete_mem(handle_, key, len); }
    inline void * remove(void * data) { return ::trie_remove(handle_, data); }
    inline int has_prefix(const char * prefix) const { return ::trie_has_prefix(handle_, prefix); }
    inline int has_prefix_mem(const void * prefix, size_t len) const { return ::trie_has_prefix_mem(handle_, prefix, len); }
    inline void * longest_prefix(const char * query, size_t * match_len) const { return ::trie_longest_prefix(handle_, query, match_len); }
    inline void * longest_prefix_mem(const void * query, size_t len, size_t * match_len) const { return ::trie_longest_prefix_mem(handle_, query, len, match_len); }
    inline size_t count_prefix(const char * prefix) const { return ::trie_count_prefix(handle_, prefix); }
    inline size_t count_prefix_mem(const void * prefix, size_t len) const { return ::trie_count_prefix_mem(handle_, prefix, len); }
    inline size_t delete_prefix(const char * prefix, trie_free fn, void * user_ctx = nullptr) { return ::trie_delete_prefix(handle_, prefix, fn, user_ctx); }
    inline size_t delete_prefix_mem(const void * prefix, size_t len, trie_free fn, void * user_ctx = nullptr) { return ::trie_delete_prefix_mem(handle_, prefix, len, fn, user_ctx); }
    static inline size_t key_len(const void * data) { return ::trie_key_len(data); }
    static inline size_t get_key(const void * data, char * buf, size_t buf_size) { return ::trie_get_key(data, buf, buf_size); }
    static inline size_t get_key_mem(const void * data, void * buf, size_t buf_size) { return ::trie_get_key_mem(data, buf, buf_size); }
    inline void * getfirst() const { return ::trie_getfirst(handle_); }
    inline void * getlast() const { return ::trie_getlast(handle_); }
    static inline void * getnext(const void * prev) { return ::trie_getnext(prev); }
    static inline void * getprev(const void * curr) { return ::trie_getprev(curr); }
    inline void * prefix_first(const char * prefix) const { return ::trie_prefix_first(handle_, prefix); }
    inline void * prefix_first_mem(const void * prefix, size_t len) const { return ::trie_prefix_first_mem(handle_, prefix, len); }
    inline void * prefix_next(const char * prefix, const void * prev) const { return ::trie_prefix_next(handle_, prefix, prev); }
    inline void * prefix_next_mem(const void * prefix, size_t len, const void * prev) const { return ::trie_prefix_next_mem(handle_, prefix, len, prev); }
    inline int traverse(int order, trie_visit_fn visit, void * user_ctx) const { return ::trie_traverse(handle_, order, visit, user_ctx); }
    inline int prefix_foreach(const char * prefix, trie_visit_fn visit, void * user_ctx) const { return ::trie_prefix_foreach(handle_, prefix, visit, user_ctx); }
    inline int prefix_foreach_mem(const void * prefix, size_t len, trie_visit_fn visit, void * user_ctx) const { return ::trie_prefix_foreach_mem(handle_, prefix, len, visit, user_ctx); }
    inline size_t size() const { return ::trie_size(handle_); }
    inline int is_empty() const { return ::trie_is_empty(handle_); }
    inline size_t max_depth() const { return ::trie_max_depth(handle_); }
    inline void dump(FILE * fp, trie_print_fn print_fn, void * user_ctx = nullptr) const { ::trie_dump(handle_, fp, print_fn, user_ctx); }
    static inline void *userspace(trie_node *n) noexcept { return TRIE_USERSPACE(n); }
    static inline trie_node *header(void *p) noexcept { return TRIE_HEADER(p); }
};

// ===========================================================================
// DomTree (dom.h - 39 wrapped routines)
// ===========================================================================
class DomTree {
private:
    dom_tree *handle_;
    bool owned_;

public:
    inline explicit DomTree(dom_tree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~DomTree() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dom_kill(handle_, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    DomTree(const DomTree &) = delete;
    DomTree &operator=(const DomTree &) = delete;

    inline DomTree(DomTree &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline DomTree &operator=(DomTree &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dom_kill(handle_, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dom_tree *raw() noexcept { return handle_; }
    inline const dom_tree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dom_tree *release() noexcept {
        dom_tree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dom_tree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dom_kill(handle_, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dom_tree * init() { return ::dom_init(); }
    inline void clear(dom_free freenode, void * user_ctx = nullptr) { ::dom_clear(handle_, freenode, user_ctx); }
    inline void kill(dom_free freenode, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::dom_kill(handle_, freenode, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void pool_shutdown() { ::dom_pool_shutdown(); }
    static inline void * newnode(size_t size) { return ::dom_newnode(size); }
    static inline void freenode(void * ptr) { ::dom_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::dom_freenode_cb(ptr, user_ctx); }
    inline void * set_root(void * data) { return ::dom_set_root(handle_, data); }
    inline void * append_child(void * parent, void * child) { return ::dom_append_child(handle_, parent, child); }
    inline void * prepend_child(void * parent, void * child) { return ::dom_prepend_child(handle_, parent, child); }
    inline void * insert_before(void * sibling, void * new_node) { return ::dom_insert_before(handle_, sibling, new_node); }
    inline void * insert_after(void * sibling, void * new_node) { return ::dom_insert_after(handle_, sibling, new_node); }
    inline void * wrap_node(void * target, void * new_parent) { return ::dom_wrap_node(handle_, target, new_parent); }
    inline void * detach(void * node) { return ::dom_detach(handle_, node); }
    inline int delete_(void * node, dom_free freenode, void * user_ctx = nullptr) { return ::dom_delete(handle_, node, freenode, user_ctx); }
    inline int delete_children(void * parent, dom_free freenode, void * user_ctx = nullptr) { return ::dom_delete_children(handle_, parent, freenode, user_ctx); }
    inline void * root() const { return ::dom_root(handle_); }
    static inline void * parent(const void * node) { return ::dom_parent(node); }
    static inline void * first_child(const void * node) { return ::dom_first_child(node); }
    static inline void * last_child(const void * node) { return ::dom_last_child(node); }
    static inline void * next_sibling(const void * node) { return ::dom_next_sibling(node); }
    static inline void * prev_sibling(const void * node) { return ::dom_prev_sibling(node); }
    inline size_t size() const { return ::dom_size(handle_); }
    static inline size_t child_count(const void * parent) { return ::dom_child_count(parent); }
    static inline size_t depth(const void * node) { return ::dom_depth(node); }
    static inline int is_ancestor(const void * ancestor, const void * node) { return ::dom_is_ancestor(ancestor, node); }
    static inline void iter_children(dom_iter * it, const void * parent) { ::dom_iter_children(it, parent); }
    static inline void iter_children_rev(dom_iter * it, const void * parent) { ::dom_iter_children_rev(it, parent); }
    static inline void iter_siblings(dom_iter * it, const void * node, int include_self) { ::dom_iter_siblings(it, node, include_self); }
    static inline void * iter_next(dom_iter * it) { return ::dom_iter_next(it); }
    static inline void * find(const void * subtree_root, dom_pred_fn pred, const void * ctx) { return ::dom_find(subtree_root, pred, ctx); }
    static inline void * find_child(const void * parent, dom_pred_fn pred, const void * ctx) { return ::dom_find_child(parent, pred, ctx); }
    static inline void * find_sibling(const void * node, dom_pred_fn pred, const void * ctx) { return ::dom_find_sibling(node, pred, ctx); }
    static inline void * find_ancestor(const void * node, dom_pred_fn pred, const void * ctx) { return ::dom_find_ancestor(node, pred, ctx); }
    static inline size_t find_all(const void * subtree_root, dom_pred_fn pred, const void * ctx, dom_visit_fn on_match, void * visit_ctx) { return ::dom_find_all(subtree_root, pred, ctx, on_match, visit_ctx); }
    static inline int traverse(const void * subtree_root, int order, dom_visit_fn visit, void * user_ctx) { return ::dom_traverse(subtree_root, order, visit, user_ctx); }
    inline void dump(FILE * fp, dom_print_fn print_fn, void * user_ctx = nullptr) const { ::dom_dump(handle_, fp, print_fn, user_ctx); }
    static inline void dump_subtree(const void * subtree_root, FILE * fp, dom_print_fn print_fn, void * user_ctx = nullptr) { ::dom_dump_subtree(subtree_root, fp, print_fn, user_ctx); }
    inline int dumptofile(const char * filename, const wchar_t * wfilename, dom_print_fn print_fn, void * user_ctx = nullptr) const { return ::dom_dumptofile(handle_, filename, wfilename, print_fn, user_ctx); }
    static inline void *userspace(dom_node *n) noexcept { return DOM_USERSPACE(n); }
    static inline dom_node *header(void *p) noexcept { return DOM_HEADER(p); }
};

// ===========================================================================
// Digraph (digraph.h - 42 wrapped routines)
// ===========================================================================
class Digraph {
private:
    digraph *handle_;
    bool owned_;

public:
    inline explicit Digraph(digraph *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Digraph() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_kill(handle_, nullptr, nullptr, nullptr);
            handle_ = nullptr;
        }
    }

    Digraph(const Digraph &) = delete;
    Digraph &operator=(const Digraph &) = delete;

    inline Digraph(Digraph &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Digraph &operator=(Digraph &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dg_kill(handle_, nullptr, nullptr, nullptr);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline digraph *raw() noexcept { return handle_; }
    inline const digraph *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline digraph *release() noexcept {
        digraph *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(digraph *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_kill(handle_, nullptr, nullptr, nullptr);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline digraph * init(dg_cmp cmp) { return ::dg_init(cmp); }
    inline void clear(dg_free free_v, dg_free free_e, void * user_ctx = nullptr) { ::dg_clear(handle_, free_v, free_e, user_ctx); }
    inline void kill(dg_free free_v, dg_free free_e, void * user_ctx = nullptr) { if (handle_ != nullptr) { ::dg_kill(handle_, free_v, free_e, user_ctx); handle_ = nullptr; owned_ = false; } }
    static inline void * newvertex(size_t size) { return ::dg_newvertex(size); }
    static inline void freevertex(void * ptr) { ::dg_freevertex(ptr); }
    static inline void freevertex_cb(void * ptr, void * user_ctx) { ::dg_freevertex_cb(ptr, user_ctx); }
    static inline void * newedge(size_t size) { return ::dg_newedge(size); }
    static inline void freeedge(void * ptr) { ::dg_freeedge(ptr); }
    static inline void freeedge_cb(void * ptr, void * user_ctx) { ::dg_freeedge_cb(ptr, user_ctx); }
    inline void * add_vertex(void * vdata) { return ::dg_add_vertex(handle_, vdata); }
    inline void * search(const void * key) const { return ::dg_search(handle_, key); }
    inline void * remove_vertex(void * vdata, dg_free free_e, void * user_ctx = nullptr) { return ::dg_remove_vertex(handle_, vdata, free_e, user_ctx); }
    inline size_t vertex_count() const { return ::dg_vertex_count(handle_); }
    inline void * add_edge(void * from_v, void * to_v, double weight, void * edata) { return ::dg_add_edge(handle_, from_v, to_v, weight, edata); }
    inline void * find_edge(const void * from_v, const void * to_v) const { return ::dg_find_edge(handle_, from_v, to_v); }
    inline void * find_min_edge(const void * from_v, const void * to_v) const { return ::dg_find_min_edge(handle_, from_v, to_v); }
    inline void * remove_edge(void * edata) { return ::dg_remove_edge(handle_, edata); }
    inline size_t edge_count() const { return ::dg_edge_count(handle_); }
    static inline double edge_weight(const void * edata) { return ::dg_edge_weight(edata); }
    static inline void set_edge_weight(void * edata, double weight) { ::dg_set_edge_weight(edata, weight); }
    static inline void * edge_from(const void * edata) { return ::dg_edge_from(edata); }
    static inline void * edge_to(const void * edata) { return ::dg_edge_to(edata); }
    inline void * getfirst() const { return ::dg_getfirst(handle_); }
    inline void * getlast() const { return ::dg_getlast(handle_); }
    static inline void * getnext(const void * vdata) { return ::dg_getnext(vdata); }
    static inline void * getprev(const void * vdata) { return ::dg_getprev(vdata); }
    static inline void * first_out(const void * vdata) { return ::dg_first_out(vdata); }
    static inline void * last_out(const void * vdata) { return ::dg_last_out(vdata); }
    static inline void * next_out(const void * edata) { return ::dg_next_out(edata); }
    static inline void * prev_out(const void * edata) { return ::dg_prev_out(edata); }
    static inline size_t out_degree(const void * vdata) { return ::dg_out_degree(vdata); }
    static inline void * first_in(const void * vdata) { return ::dg_first_in(vdata); }
    static inline void * last_in(const void * vdata) { return ::dg_last_in(vdata); }
    static inline void * next_in(const void * edata) { return ::dg_next_in(edata); }
    static inline void * prev_in(const void * edata) { return ::dg_prev_in(edata); }
    static inline size_t in_degree(const void * vdata) { return ::dg_in_degree(vdata); }
    inline int shortest_path(void * start_v, void * goal_v, dg_path * out_path) const { return ::dg_shortest_path(handle_, start_v, goal_v, out_path); }
    static inline void path_free(dg_path * path) { ::dg_path_free(path); }
    inline int tsp_solve(void * const * waypoints, size_t count, int mode, dg_tsp_result * out_result) const { return ::dg_tsp_solve(handle_, waypoints, count, mode, out_result); }
    static inline void tsp_free(dg_tsp_result * res) { ::dg_tsp_free(res); }
    inline void dump(FILE * fp, dg_print_fn print_v, dg_print_fn print_e, void * user_ctx = nullptr) const { ::dg_dump(handle_, fp, print_v, print_e, user_ctx); }
    inline int dumptofile(const char * filename, const wchar_t * wfilename, dg_print_fn print_v, dg_print_fn print_e, void * user_ctx = nullptr) const { return ::dg_dumptofile(handle_, filename, wfilename, print_v, print_e, user_ctx); }
    static inline void *v_userspace(dg_vertex *n) noexcept { return DG_V_USERSPACE(n); }
    static inline dg_vertex *v_header(void *p) noexcept { return DG_V_HEADER(p); }
    static inline void *e_userspace(dg_edge *n) noexcept { return DG_E_USERSPACE(n); }
    static inline dg_edge *e_header(void *p) noexcept { return DG_E_HEADER(p); }
};

// ===========================================================================
// Str (dgstr.h - 76 wrapped routines)
// ===========================================================================
class Str {
public:
    static inline char * strend(const char * s) { return ::dg_strend(s); }
    static inline wchar_t * strend_w(const wchar_t * s) { return ::dg_strend_w(s); }
    static inline size_t strnlen(const char * s, size_t maxlen) { return ::dg_strnlen(s, maxlen); }
    static inline size_t strnlen_w(const wchar_t * s, size_t maxlen) { return ::dg_strnlen_w(s, maxlen); }
    static inline size_t wcslen(const wchar_t * s) { return ::dg_wcslen(s); }
    static inline int wcscmp(const wchar_t * a, const wchar_t * b) { return ::dg_wcscmp(a, b); }
    static inline int wcsncmp(const wchar_t * a, const wchar_t * b, size_t n) { return ::dg_wcsncmp(a, b, n); }
    static inline wchar_t * wcschr(const wchar_t * s, wchar_t ch) { return ::dg_wcschr(s, ch); }
    static inline wchar_t * wcsrchr(const wchar_t * s, wchar_t ch) { return ::dg_wcsrchr(s, ch); }
    static inline wchar_t * wcsstr(const wchar_t * haystack, const wchar_t * needle) { return ::dg_wcsstr(haystack, needle); }
    static inline char * strchrnul(const char * s, int ch) { return ::dg_strchrnul(s, ch); }
    static inline wchar_t * strchrnul_w(const wchar_t * s, wchar_t ch) { return ::dg_strchrnul_w(s, ch); }
    static inline char * stpcpy(char * dst, const char * src) { return ::dg_stpcpy(dst, src); }
    static inline wchar_t * stpcpy_w(wchar_t * dst, const wchar_t * src) { return ::dg_stpcpy_w(dst, src); }
    static inline char * stpncpy(char * dst, const char * src, size_t n) { return ::dg_stpncpy(dst, src, n); }
    static inline wchar_t * stpncpy_w(wchar_t * dst, const wchar_t * src, size_t n) { return ::dg_stpncpy_w(dst, src, n); }
    static inline size_t strlcpy(char * dst, const char * src, size_t dst_size) { return ::dg_strlcpy(dst, src, dst_size); }
    static inline size_t strlcpy_w(wchar_t * dst, const wchar_t * src, size_t dst_units) { return ::dg_strlcpy_w(dst, src, dst_units); }
    static inline size_t strlcat(char * dst, const char * src, size_t dst_size) { return ::dg_strlcat(dst, src, dst_size); }
    static inline size_t strlcat_w(wchar_t * dst, const wchar_t * src, size_t dst_units) { return ::dg_strlcat_w(dst, src, dst_units); }
    static inline char * strdup(const char * s) { return ::dg_strdup(s); }
    static inline wchar_t * strdup_w(const wchar_t * s) { return ::dg_strdup_w(s); }
    static inline char * strndup(const char * s, size_t n) { return ::dg_strndup(s, n); }
    static inline wchar_t * strndup_w(const wchar_t * s, size_t n) { return ::dg_strndup_w(s, n); }
    static inline void * memdup(const void * src, size_t n) { return ::dg_memdup(src, n); }
    static inline void strfree(void * ptr) { ::dg_strfree(ptr); }
    static inline char * strtok_r(char * str, const char * delim, char ** saveptr) { return ::dg_strtok_r(str, delim, saveptr); }
    static inline wchar_t * strtok_r_w(wchar_t * str, const wchar_t * delim, wchar_t ** saveptr) { return ::dg_strtok_r_w(str, delim, saveptr); }
    static inline char * strtok(char * str, const char * delim) { return ::dg_strtok(str, delim); }
    static inline wchar_t * strtok_w(wchar_t * str, const wchar_t * delim) { return ::dg_strtok_w(str, delim); }
    static inline char * strsep(char ** stringp, const char * delim) { return ::dg_strsep(stringp, delim); }
    static inline wchar_t * strsep_w(wchar_t ** stringp, const wchar_t * delim) { return ::dg_strsep_w(stringp, delim); }
    static inline int strcasecmp(const char * a, const char * b) { return ::dg_strcasecmp(a, b); }
    static inline int strcasecmp_w(const wchar_t * a, const wchar_t * b) { return ::dg_strcasecmp_w(a, b); }
    static inline int strncasecmp(const char * a, const char * b, size_t n) { return ::dg_strncasecmp(a, b, n); }
    static inline int strncasecmp_w(const wchar_t * a, const wchar_t * b, size_t n) { return ::dg_strncasecmp_w(a, b, n); }
    static inline char * strcasestr(const char * haystack, const char * needle) { return ::dg_strcasestr(haystack, needle); }
    static inline wchar_t * strcasestr_w(const wchar_t * haystack, const wchar_t * needle) { return ::dg_strcasestr_w(haystack, needle); }
    static inline char * strrstr(const char * haystack, const char * needle) { return ::dg_strrstr(haystack, needle); }
    static inline wchar_t * strrstr_w(const wchar_t * haystack, const wchar_t * needle) { return ::dg_strrstr_w(haystack, needle); }
    static inline int strstartswith(const char * s, const char * prefix) { return ::dg_strstartswith(s, prefix); }
    static inline int strstartswith_w(const wchar_t * s, const wchar_t * prefix) { return ::dg_strstartswith_w(s, prefix); }
    static inline int strendswith(const char * s, const char * suffix) { return ::dg_strendswith(s, suffix); }
    static inline int strendswith_w(const wchar_t * s, const wchar_t * suffix) { return ::dg_strendswith_w(s, suffix); }
    static inline void * memmem(const void * haystack, size_t haystack_len, const void * needle, size_t needle_len) { return ::dg_memmem(haystack, haystack_len, needle, needle_len); }
    static inline void * memrchr(const void * buf, int c, size_t n) { return ::dg_memrchr(buf, c, n); }
    static inline char * strlwr(char * s) { return ::dg_strlwr(s); }
    static inline wchar_t * strlwr_w(wchar_t * s) { return ::dg_strlwr_w(s); }
    static inline char * strupr(char * s) { return ::dg_strupr(s); }
    static inline wchar_t * strupr_w(wchar_t * s) { return ::dg_strupr_w(s); }
    static inline char * strrev(char * s) { return ::dg_strrev(s); }
    static inline wchar_t * strrev_w(wchar_t * s) { return ::dg_strrev_w(s); }
    static inline char * strtrim(char * s) { return ::dg_strtrim(s); }
    static inline wchar_t * strtrim_w(wchar_t * s) { return ::dg_strtrim_w(s); }
    static inline char * strtrimleft(char * s) { return ::dg_strtrimleft(s); }
    static inline wchar_t * strtrimleft_w(wchar_t * s) { return ::dg_strtrimleft_w(s); }
    static inline char * strtrimright(char * s) { return ::dg_strtrimright(s); }
    static inline wchar_t * strtrimright_w(wchar_t * s) { return ::dg_strtrimright_w(s); }
    static inline char * strleft_ip(char * s, size_t count) { return ::dg_strleft_ip(s, count); }
    static inline wchar_t * strleft_ip_w(wchar_t * s, size_t count) { return ::dg_strleft_ip_w(s, count); }
    static inline char * strright_ip(char * s, size_t count) { return ::dg_strright_ip(s, count); }
    static inline wchar_t * strright_ip_w(wchar_t * s, size_t count) { return ::dg_strright_ip_w(s, count); }
    static inline char * strmid_ip(char * s, size_t start, size_t count) { return ::dg_strmid_ip(s, start, count); }
    static inline wchar_t * strmid_ip_w(wchar_t * s, size_t start, size_t count) { return ::dg_strmid_ip_w(s, start, count); }
    static inline char * strinsert_ip(char * dst, size_t dst_size, size_t pos, const char * ins) { return ::dg_strinsert_ip(dst, dst_size, pos, ins); }
    static inline wchar_t * strinsert_ip_w(wchar_t * dst, size_t dst_units, size_t pos, const wchar_t * ins) { return ::dg_strinsert_ip_w(dst, dst_units, pos, ins); }
    static inline char * strerase_ip(char * s, size_t pos, size_t count) { return ::dg_strerase_ip(s, pos, count); }
    static inline wchar_t * strerase_ip_w(wchar_t * s, size_t pos, size_t count) { return ::dg_strerase_ip_w(s, pos, count); }
    static inline char * strleft(const char * s, size_t count) { return ::dg_strleft(s, count); }
    static inline wchar_t * strleft_w(const wchar_t * s, size_t count) { return ::dg_strleft_w(s, count); }
    static inline char * strright(const char * s, size_t count) { return ::dg_strright(s, count); }
    static inline wchar_t * strright_w(const wchar_t * s, size_t count) { return ::dg_strright_w(s, count); }
    static inline char * strmid(const char * s, size_t start, size_t count) { return ::dg_strmid(s, start, count); }
    static inline wchar_t * strmid_w(const wchar_t * s, size_t start, size_t count) { return ::dg_strmid_w(s, start, count); }
    static inline char * strinsert(const char * s, size_t pos, const char * ins) { return ::dg_strinsert(s, pos, ins); }
    static inline wchar_t * strinsert_w(const wchar_t * s, size_t pos, const wchar_t * ins) { return ::dg_strinsert_w(s, pos, ins); }
    static inline void strfree_w(wchar_t * ptr) { ::dg_strfree_w(ptr); }
    static inline char * strleft_justify_ip(char * dst, size_t dst_size, const size_t spaces) { return ::dg_strleft_justify_ip(dst, dst_size, spaces); }
    static inline wchar_t * strleft_justify_ip_w(wchar_t * dst, size_t dst_units, const size_t spaces) { return ::dg_strleft_justify_ip_w(dst, dst_units, spaces); }
    static inline char * strcenter_ip(char * dst, size_t dst_size, const size_t spaces) { return ::dg_strcenter_ip(dst, dst_size, spaces); }
    static inline wchar_t * strcenter_ip_w(wchar_t * dst, size_t dst_units, const size_t spaces) { return ::dg_strcenter_ip_w(dst, dst_units, spaces); }
    static inline char * strright_justify_ip(char * dst, size_t dst_size, const size_t spaces) { return ::dg_strright_justify_ip(dst, dst_size, spaces); }
    static inline wchar_t * strright_justify_ip_w(wchar_t * dst, size_t dst_units, const size_t spaces) { return ::dg_strright_justify_ip_w(dst, dst_units, spaces); }
    static inline char * strleft_justify(const char * s, const size_t spaces) { return ::dg_strleft_justify(s, spaces); }
    static inline wchar_t * strleft_justify_w(const wchar_t * s, const size_t spaces) { return ::dg_strleft_justify_w(s, spaces); }
    static inline char * strcenter(const char * s, const size_t spaces) { return ::dg_strcenter(s, spaces); }
    static inline wchar_t * strcenter_w(const wchar_t * s, const size_t spaces) { return ::dg_strcenter_w(s, spaces); }
    static inline char * strright_justify(const char * s, const size_t spaces) { return ::dg_strright_justify(s, spaces); }
    static inline wchar_t * strright_justify_w(const wchar_t * s, const size_t spaces) { return ::dg_strright_justify_w(s, spaces); }
};

// ===========================================================================
// Charset (cconv.h - 27 wrapped routines)
// ===========================================================================
class Charset {
public:
    static inline cconv_encoding parse_name(const char * name) { return ::dg_cconv_parse_name(name); }
    static inline const char * encoding_name(cconv_encoding enc) { return ::dg_cconv_encoding_name(enc); }
    static inline size_t nul_width(cconv_encoding enc) { return ::dg_cconv_nul_width(enc); }
    static inline int detect_bom(const void * buf, size_t byte_len, cconv_encoding * out_enc, size_t * out_bom_bytes) { return ::dg_cconv_detect_bom(buf, byte_len, out_enc, out_bom_bytes); }
    static inline int write_bom(cconv_encoding enc, void * dst, size_t dst_cap, size_t * out_written) { return ::dg_cconv_write_bom(enc, dst, dst_cap, out_written); }
    static inline int decode_cp(cconv_encoding enc, const unsigned char * src, size_t len, unsigned long * out_cp, size_t * out_consumed) { return ::dg_cconv_decode_cp(enc, src, len, out_cp, out_consumed); }
    static inline int encode_cp(cconv_encoding enc, unsigned long cp, unsigned char * dst, size_t cap, size_t * out_written) { return ::dg_cconv_encode_cp(enc, cp, dst, cap, out_written); }
    static inline int validate(cconv_encoding enc, const void * src, size_t src_bytes, size_t * out_cp_count, size_t * out_err_offset) { return ::dg_cconv_validate(enc, src, src_bytes, out_cp_count, out_err_offset); }
    static inline int convert(cconv_encoding src_enc, const void * src, size_t src_bytes, cconv_encoding dst_enc, void * dst, size_t dst_cap, size_t * out_bytes, int flags) { return ::dg_cconv_convert(src_enc, src, src_bytes, dst_enc, dst, dst_cap, out_bytes, flags); }
    static inline int to_sbuf(cconv_encoding src_enc, const void * src, size_t src_bytes, cconv_encoding dst_enc, sbuf * out, int flags) { return ::dg_cconv_to_sbuf(src_enc, src, src_bytes, dst_enc, out, flags); }
    static inline char * alloc_utf8(cconv_encoding src_enc, const void * src, size_t src_bytes, size_t * out_len, int flags) { return ::dg_cconv_alloc_utf8(src_enc, src, src_bytes, out_len, flags); }
    static inline dg_cconv_u16 * alloc_utf16(cconv_encoding src_enc, const void * src, size_t src_bytes, size_t * out_units, int flags) { return ::dg_cconv_alloc_utf16(src_enc, src, src_bytes, out_units, flags); }
    static inline dg_cconv_u32 * alloc_utf32(cconv_encoding src_enc, const void * src, size_t src_bytes, size_t * out_units, int flags) { return ::dg_cconv_alloc_utf32(src_enc, src, src_bytes, out_units, flags); }
    static inline char * alloc_cstr(cconv_encoding src_enc, const void * src, size_t src_bytes, cconv_encoding dst_enc, size_t * out_len, int flags) { return ::dg_cconv_alloc_cstr(src_enc, src, src_bytes, dst_enc, out_len, flags); }
    static inline wchar_t * alloc_wchar(cconv_encoding src_enc, const void * src, size_t src_bytes, size_t * out_wchars, int flags) { return ::dg_cconv_alloc_wchar(src_enc, src, src_bytes, out_wchars, flags); }
    static inline char * from_wchar_utf8(const wchar_t * wstr, size_t wlen, size_t * out_len, int flags) { return ::dg_cconv_from_wchar_utf8(wstr, wlen, out_len, flags); }
    static inline void free(void * ptr) { ::dg_cconv_free(ptr); }
    static inline dg_cconv_u16 * dg_utf8_toutf16(const char * utf8, size_t utf8_len, size_t * out_units, int flags) { return ::dg_utf8_toutf16(utf8, utf8_len, out_units, flags); }
    static inline char * dg_utf16_toutf8(const dg_cconv_u16 * utf16, size_t utf16_units, size_t * out_len, int flags) { return ::dg_utf16_toutf8(utf16, utf16_units, out_len, flags); }
    static inline dg_cconv_u32 * dg_utf8_toutf32(const char * utf8, size_t utf8_len, size_t * out_units, int flags) { return ::dg_utf8_toutf32(utf8, utf8_len, out_units, flags); }
    static inline char * dg_utf32_toutf8(const dg_cconv_u32 * utf32, size_t utf32_units, size_t * out_len, int flags) { return ::dg_utf32_toutf8(utf32, utf32_units, out_len, flags); }
    static inline char * dg_utf8_toansi(const char * utf8, size_t utf8_len, cconv_encoding ansi_enc, size_t * out_len, int flags) { return ::dg_utf8_toansi(utf8, utf8_len, ansi_enc, out_len, flags); }
    static inline char * dg_ansi_toutf8(const char * ansi, size_t ansi_len, cconv_encoding ansi_enc, size_t * out_len, int flags) { return ::dg_ansi_toutf8(ansi, ansi_len, ansi_enc, out_len, flags); }
    static inline char * dg_utf16_toansi(const dg_cconv_u16 * utf16, size_t utf16_units, cconv_encoding ansi_enc, size_t * out_len, int flags) { return ::dg_utf16_toansi(utf16, utf16_units, ansi_enc, out_len, flags); }
    static inline dg_cconv_u16 * dg_ansi_toutf16(const char * ansi, size_t ansi_len, cconv_encoding ansi_enc, size_t * out_units, int flags) { return ::dg_ansi_toutf16(ansi, ansi_len, ansi_enc, out_units, flags); }
    static inline wchar_t * dg_utf8_towchar(const char * utf8, size_t utf8_len, size_t * out_wchars, int flags) { return ::dg_utf8_towchar(utf8, utf8_len, out_wchars, flags); }
    static inline char * dg_wchar_toutf8(const wchar_t * wstr, size_t wlen, size_t * out_len, int flags) { return ::dg_wchar_toutf8(wstr, wlen, out_len, flags); }
};

// ===========================================================================
// FileMap (dgfilemap.h - 26 wrapped routines)
// ===========================================================================
class FileMap {
private:
    dg_filemap *handle_;
    bool owned_;

public:
    inline explicit FileMap(dg_filemap *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~FileMap() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_mclose(handle_);
            handle_ = nullptr;
        }
    }

    FileMap(const FileMap &) = delete;
    FileMap &operator=(const FileMap &) = delete;

    inline FileMap(FileMap &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline FileMap &operator=(FileMap &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dg_mclose(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dg_filemap *raw() noexcept { return handle_; }
    inline const dg_filemap *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dg_filemap *release() noexcept {
        dg_filemap *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dg_filemap *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_mclose(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dg_filemap * mopen(const char * path) { return ::dg_mopen(path); }
    static inline dg_filemap * mopen_w(const wchar_t * path) { return ::dg_mopen_w(path); }
    static inline dg_filemap * mopen_mem(const void * buf, size_t len) { return ::dg_mopen_mem(buf, len); }
    inline void mclose() { if (handle_ != nullptr) { ::dg_mclose(handle_); handle_ = nullptr; owned_ = false; } }
    inline int mseek(dg_s64 offset, int whence) { return ::dg_mseek(handle_, offset, whence); }
    inline int mskip(size_t bytes) { return ::dg_mskip(handle_, bytes); }
    inline void mrewind() { ::dg_mrewind(handle_); }
    inline size_t mtell() const { return ::dg_mtell(handle_); }
    inline size_t msize() const { return ::dg_msize(handle_); }
    inline size_t mremaining() const { return ::dg_mremaining(handle_); }
    inline int meof() const { return ::dg_meof(handle_); }
    inline const unsigned char * mdata() const { return ::dg_mdata(handle_); }
    inline const unsigned char * mptr() const { return ::dg_mptr(handle_); }
    inline void mset_endian(int endian) { ::dg_mset_endian(handle_, endian); }
    inline int mget_endian() const { return ::dg_mget_endian(handle_); }
    inline size_t mread(void * dst, size_t len) { return ::dg_mread(handle_, dst, len); }
    inline int mread_exact(void * dst, size_t len) { return ::dg_mread_exact(handle_, dst, len); }
    inline const void * mview(size_t len) { return ::dg_mview(handle_, len); }
    inline int mpeek1(dg_u8 * out) const { return ::dg_mpeek1(handle_, out); }
    inline int mget1(dg_u8 * out) { return ::dg_mget1(handle_, out); }
    inline int mget2(dg_u16 * out) { return ::dg_mget2(handle_, out); }
    inline int mget4(dg_u32 * out) { return ::dg_mget4(handle_, out); }
    inline int mget8(dg_u64 * out) { return ::dg_mget8(handle_, out); }
    inline int mgetfloat(float * out) { return ::dg_mgetfloat(handle_, out); }
    inline int mgetdouble(double * out) { return ::dg_mgetdouble(handle_, out); }
    inline const char * mgetcstr(size_t * out_len) { return ::dg_mgetcstr(handle_, out_len); }
};

// ===========================================================================
// MapLine (dgmapline.h - 13 wrapped routines)
// ===========================================================================
class MapLine {
private:
    dg_mapfile *handle_;
    bool owned_;

public:
    inline explicit MapLine(dg_mapfile *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~MapLine() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_mapfile_close(handle_);
            handle_ = nullptr;
        }
    }

    MapLine(const MapLine &) = delete;
    MapLine &operator=(const MapLine &) = delete;

    inline MapLine(MapLine &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline MapLine &operator=(MapLine &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dg_mapfile_close(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dg_mapfile *raw() noexcept { return handle_; }
    inline const dg_mapfile *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dg_mapfile *release() noexcept {
        dg_mapfile *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dg_mapfile *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_mapfile_close(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dg_mapfile * open(const char * path) { return ::dg_mapfile_open(path); }
    static inline dg_mapfile * open_w(const wchar_t * path) { return ::dg_mapfile_open_w(path); }
    static inline dg_mapfile * from_mem(const void * buf, size_t len) { return ::dg_mapfile_from_mem(buf, len); }
    inline void close() { if (handle_ != nullptr) { ::dg_mapfile_close(handle_); handle_ = nullptr; owned_ = false; } }
    inline void rewind() { ::dg_mapfile_rewind(handle_); }
    inline size_t size() const { return ::dg_mapfile_size(handle_); }
    inline size_t tell() const { return ::dg_mapfile_tell(handle_); }
    inline int eof() const { return ::dg_mapfile_eof(handle_); }
    inline const char * next_slice(size_t * out_len) { return ::dg_mapfile_next_slice(handle_, out_len); }
    static inline ssize_t mapline(char ** lineptr, size_t * n, dg_mapfile * mf) { return ::dg_mapline(lineptr, n, mf); }
    static inline ssize_t mapline_to_sbuf(sbuf * out, dg_mapfile * mf) { return ::dg_mapline_to_sbuf(out, mf); }
    static inline ssize_t mapline_w(wchar_t ** lineptr, size_t * n, dg_mapfile * mf) { return ::dg_mapline_w(lineptr, n, mf); }
    static inline void mapline_free(void * ptr) { ::dg_mapline_free(ptr); }
};

// ===========================================================================
// GetLine (dggetline.h - 7 wrapped routines)
// ===========================================================================
class GetLine {
public:
    static inline ssize_t getdelim(char ** lineptr, size_t * n, int delim, FILE * stream) { return ::dg_getdelim(lineptr, n, delim, stream); }
    static inline ssize_t getline(char ** lineptr, size_t * n, FILE * stream) { return ::dg_getline(lineptr, n, stream); }
    static inline ssize_t getdelim_to_sbuf(sbuf * out, int delim, FILE * stream) { return ::dg_getdelim_to_sbuf(out, delim, stream); }
    static inline ssize_t getline_to_sbuf(sbuf * out, FILE * stream) { return ::dg_getline_to_sbuf(out, stream); }
    static inline ssize_t getdelim_w(wchar_t ** lineptr, size_t * n, wchar_t delim, FILE * stream) { return ::dg_getdelim_w(lineptr, n, delim, stream); }
    static inline ssize_t getline_w(wchar_t ** lineptr, size_t * n, FILE * stream) { return ::dg_getline_w(lineptr, n, stream); }
    static inline void getline_free(void * ptr) { ::dg_getline_free(ptr); }
};

// ===========================================================================
// DateTime (dgdatetime.h - 96 wrapped routines)
// ===========================================================================
class DateTime {
public:
    static inline int is_leap_year(int year) { return ::dg_dt_is_leap_year(year); }
    static inline int is_leap_year_julian(int year) { return ::dg_dt_is_leap_year_julian(year); }
    static inline int days_in_month(int year, int month) { return ::dg_dt_days_in_month(year, month); }
    static inline int days_in_year(int year) { return ::dg_dt_days_in_year(year); }
    static inline int is_valid_date(int year, int month, int day) { return ::dg_dt_is_valid_date(year, month, day); }
    static inline int is_valid_time(int hour, int minute, int second, int ms) { return ::dg_dt_is_valid_time(hour, minute, second, ms); }
    static inline int is_valid_datetime(int year, int month, int day, int hour, int minute, int second, int ms) { return ::dg_dt_is_valid_datetime(year, month, day, hour, minute, second, ms); }
    static inline int encode_date(int year, int month, int day, dg_datetime * out) { return ::dg_dt_encode_date(year, month, day, out); }
    static inline int encode_time(int hour, int minute, int second, int ms, dg_datetime * out) { return ::dg_dt_encode_time(hour, minute, second, ms, out); }
    static inline int encode_datetime(int year, int month, int day, int hour, int minute, int second, int ms, dg_datetime * out) { return ::dg_dt_encode_datetime(year, month, day, hour, minute, second, ms, out); }
    static inline void decode_date(dg_datetime dt, int * year, int * month, int * day) { ::dg_dt_decode_date(dt, year, month, day); }
    static inline void decode_time(dg_datetime dt, int * hour, int * minute, int * second, int * ms) { ::dg_dt_decode_time(dt, hour, minute, second, ms); }
    static inline void decode(dg_datetime dt, dg_dt_parts * out) { ::dg_dt_decode(dt, out); }
    static inline dg_datetime now_utc() { return ::dg_dt_now_utc(); }
    static inline dg_datetime now_local() { return ::dg_dt_now_local(); }
    static inline dg_datetime today() { return ::dg_dt_today(); }
    static inline dg_datetime from_unix(double unix_sec) { return ::dg_dt_from_unix(unix_sec); }
    static inline double to_unix(dg_datetime dt) { return ::dg_dt_to_unix(dt); }
    static inline dg_datetime from_unix_ms(dg_dt_i64 unix_ms) { return ::dg_dt_from_unix_ms(unix_ms); }
    static inline dg_dt_i64 to_unix_ms(dg_datetime dt) { return ::dg_dt_to_unix_ms(dt); }
    static inline int from_tm(const struct tm * tm_val, int ms, dg_datetime * out) { return ::dg_dt_from_tm(tm_val, ms, out); }
    static inline int to_tm(dg_datetime dt, struct tm * out_tm) { return ::dg_dt_to_tm(dt, out_tm); }
    static inline dg_datetime from_time_t(time_t t) { return ::dg_dt_from_time_t(t); }
    static inline time_t to_time_t(dg_datetime dt) { return ::dg_dt_to_time_t(dt); }
    static inline dg_dt_u64 tick_count64() { return ::dg_dt_tick_count64(); }
    static inline dg_dt_u64 tick_us64() { return ::dg_dt_tick_us64(); }
    static inline double to_julian_day(dg_datetime dt) { return ::dg_dt_to_julian_day(dt); }
    static inline dg_datetime from_julian_day(double jd) { return ::dg_dt_from_julian_day(jd); }
    static inline double to_mjd(dg_datetime dt) { return ::dg_dt_to_mjd(dt); }
    static inline dg_datetime from_mjd(double mjd) { return ::dg_dt_from_mjd(mjd); }
    static inline int encode_julian_cal(int year, int month, int day, dg_datetime * out) { return ::dg_dt_encode_julian_cal(year, month, day, out); }
    static inline void decode_julian_cal(dg_datetime dt, int * year, int * month, int * day) { ::dg_dt_decode_julian_cal(dt, year, month, day); }
    static inline int day_of_week(dg_datetime dt) { return ::dg_dt_day_of_week(dt); }
    static inline int iso_day_of_week(dg_datetime dt) { return ::dg_dt_iso_day_of_week(dt); }
    static inline int day_of_year(dg_datetime dt) { return ::dg_dt_day_of_year(dt); }
    static inline void iso_week(dg_datetime dt, int * out_iso_year, int * out_iso_week, int * out_iso_dow) { ::dg_dt_iso_week(dt, out_iso_year, out_iso_week, out_iso_dow); }
    static inline dg_datetime date_of(dg_datetime dt) { return ::dg_dt_date_of(dt); }
    static inline dg_datetime time_of(dg_datetime dt) { return ::dg_dt_time_of(dt); }
    static inline dg_datetime start_of_day(dg_datetime dt) { return ::dg_dt_start_of_day(dt); }
    static inline dg_datetime end_of_day(dg_datetime dt) { return ::dg_dt_end_of_day(dt); }
    static inline dg_datetime start_of_month(dg_datetime dt) { return ::dg_dt_start_of_month(dt); }
    static inline dg_datetime end_of_month(dg_datetime dt) { return ::dg_dt_end_of_month(dt); }
    static inline dg_datetime start_of_year(dg_datetime dt) { return ::dg_dt_start_of_year(dt); }
    static inline dg_datetime end_of_year(dg_datetime dt) { return ::dg_dt_end_of_year(dt); }
    static inline int compare(dg_datetime a, dg_datetime b) { return ::dg_dt_compare(a, b); }
    static inline int compare_date(dg_datetime a, dg_datetime b) { return ::dg_dt_compare_date(a, b); }
    static inline int same_day(dg_datetime a, dg_datetime b) { return ::dg_dt_same_day(a, b); }
    static inline dg_datetime inc_year(dg_datetime dt, int years) { return ::dg_dt_inc_year(dt, years); }
    static inline dg_datetime inc_month(dg_datetime dt, int months) { return ::dg_dt_inc_month(dt, months); }
    static inline dg_datetime inc_week(dg_datetime dt, dg_dt_i64 weeks) { return ::dg_dt_inc_week(dt, weeks); }
    static inline dg_datetime inc_day(dg_datetime dt, dg_dt_i64 days) { return ::dg_dt_inc_day(dt, days); }
    static inline dg_datetime inc_hour(dg_datetime dt, dg_dt_i64 hours) { return ::dg_dt_inc_hour(dt, hours); }
    static inline dg_datetime inc_minute(dg_datetime dt, dg_dt_i64 minutes) { return ::dg_dt_inc_minute(dt, minutes); }
    static inline dg_datetime inc_second(dg_datetime dt, dg_dt_i64 seconds) { return ::dg_dt_inc_second(dt, seconds); }
    static inline dg_datetime inc_ms(dg_datetime dt, dg_dt_i64 ms) { return ::dg_dt_inc_ms(dt, ms); }
    static inline dg_datetime offset(dg_datetime dt, int years, int months, dg_dt_i64 days) { return ::dg_dt_offset(dt, years, months, days); }
    static inline dg_datetime offset_full(dg_datetime dt, int years, int months, dg_dt_i64 days, dg_dt_i64 hours, dg_dt_i64 minutes, dg_dt_i64 seconds, dg_dt_i64 ms) { return ::dg_dt_offset_full(dt, years, months, days, hours, minutes, seconds, ms); }
    static inline dg_datetime offset_days(dg_datetime dt, dg_dt_i64 days) { return ::dg_dt_offset_days(dt, days); }
    static inline dg_datetime offset_months(dg_datetime dt, int months) { return ::dg_dt_offset_months(dt, months); }
    static inline dg_datetime offset_years(dg_datetime dt, int years) { return ::dg_dt_offset_years(dt, years); }
    static inline dg_datetime offset_now(int years, int months, dg_dt_i64 days) { return ::dg_dt_offset_now(years, months, days); }
    static inline dg_datetime offset_utc_now(int years, int months, dg_dt_i64 days) { return ::dg_dt_offset_utc_now(years, months, days); }
    static inline dg_dt_i64 years_between(dg_datetime a, dg_datetime b) { return ::dg_dt_years_between(a, b); }
    static inline dg_dt_i64 months_between(dg_datetime a, dg_datetime b) { return ::dg_dt_months_between(a, b); }
    static inline dg_dt_i64 weeks_between(dg_datetime a, dg_datetime b) { return ::dg_dt_weeks_between(a, b); }
    static inline dg_dt_i64 days_between(dg_datetime a, dg_datetime b) { return ::dg_dt_days_between(a, b); }
    static inline dg_dt_i64 hours_between(dg_datetime a, dg_datetime b) { return ::dg_dt_hours_between(a, b); }
    static inline dg_dt_i64 minutes_between(dg_datetime a, dg_datetime b) { return ::dg_dt_minutes_between(a, b); }
    static inline dg_dt_i64 seconds_between(dg_datetime a, dg_datetime b) { return ::dg_dt_seconds_between(a, b); }
    static inline dg_dt_i64 ms_between(dg_datetime a, dg_datetime b) { return ::dg_dt_ms_between(a, b); }
    static inline double year_span(dg_datetime a, dg_datetime b) { return ::dg_dt_year_span(a, b); }
    static inline double month_span(dg_datetime a, dg_datetime b) { return ::dg_dt_month_span(a, b); }
    static inline double week_span(dg_datetime a, dg_datetime b) { return ::dg_dt_week_span(a, b); }
    static inline double day_span(dg_datetime a, dg_datetime b) { return ::dg_dt_day_span(a, b); }
    static inline double hour_span(dg_datetime a, dg_datetime b) { return ::dg_dt_hour_span(a, b); }
    static inline double minute_span(dg_datetime a, dg_datetime b) { return ::dg_dt_minute_span(a, b); }
    static inline double second_span(dg_datetime a, dg_datetime b) { return ::dg_dt_second_span(a, b); }
    static inline double ms_span(dg_datetime a, dg_datetime b) { return ::dg_dt_ms_span(a, b); }
    static inline dg_dt_i64 days_to(dg_datetime from, dg_datetime to) { return ::dg_dt_days_to(from, to); }
    static inline dg_dt_i64 days_since(dg_datetime past, dg_datetime ref) { return ::dg_dt_days_since(past, ref); }
    static inline dg_dt_i64 ms_to(dg_datetime from, dg_datetime to) { return ::dg_dt_ms_to(from, to); }
    static inline dg_dt_i64 ms_since(dg_datetime past, dg_datetime ref) { return ::dg_dt_ms_since(past, ref); }
    static inline dg_dt_i64 years_to(dg_datetime from, dg_datetime to) { return ::dg_dt_years_to(from, to); }
    static inline dg_dt_i64 years_since(dg_datetime past, dg_datetime ref) { return ::dg_dt_years_since(past, ref); }
    static inline dg_dt_i64 months_to(dg_datetime from, dg_datetime to) { return ::dg_dt_months_to(from, to); }
    static inline dg_dt_i64 months_since(dg_datetime past, dg_datetime ref) { return ::dg_dt_months_since(past, ref); }
    static inline dg_dt_i64 days_to_now(dg_datetime target) { return ::dg_dt_days_to_now(target); }
    static inline dg_dt_i64 days_since_now(dg_datetime past) { return ::dg_dt_days_since_now(past); }
    static inline dg_dt_i64 years_to_now(dg_datetime target) { return ::dg_dt_years_to_now(target); }
    static inline dg_dt_i64 years_since_now(dg_datetime past) { return ::dg_dt_years_since_now(past); }
    static inline dg_datetime easter(int year) { return ::dg_dt_easter(year); }
    static inline dg_datetime easter_orthodox(int year) { return ::dg_dt_easter_orthodox(year); }
    static inline int moon_phase(dg_datetime dt, dg_moon_info * out) { return ::dg_dt_moon_phase(dt, out); }
    static inline const char * moon_phase_name(int phase_id) { return ::dg_dt_moon_phase_name(phase_id); }
    static inline size_t format_iso(dg_datetime dt, char * buf, size_t cap, int include_ms) { return ::dg_dt_format_iso(dt, buf, cap, include_ms); }
    static inline int parse_iso(const char * str, dg_datetime * out) { return ::dg_dt_parse_iso(str, out); }
};

// ===========================================================================
// Path (dgpath.h - 81 wrapped routines)
// ===========================================================================
class Path {
public:
    static inline char * combine(const char * p1, const char * p2, char sep) { return ::dg_path_combine(p1, p2, sep); }
    static inline char * get_dir(const char * path, char sep) { return ::dg_path_get_dir(path, sep); }
    static inline char * get_filename(const char * path, char sep) { return ::dg_path_get_filename(path, sep); }
    static inline char * get_stem(const char * path, char sep) { return ::dg_path_get_stem(path, sep); }
    static inline char * get_ext(const char * path, char sep) { return ::dg_path_get_ext(path, sep); }
    static inline char * change_ext(const char * path, const char * new_ext, char sep) { return ::dg_path_change_ext(path, new_ext, sep); }
    static inline int has_trailing_sep(const char * path, char sep) { return ::dg_path_has_trailing_sep(path, sep); }
    static inline char * add_trailing_sep(const char * path, char sep) { return ::dg_path_add_trailing_sep(path, sep); }
    static inline char * remove_trailing_sep(const char * path, char sep) { return ::dg_path_remove_trailing_sep(path, sep); }
    static inline int is_absolute(const char * path, char sep) { return ::dg_path_is_absolute(path, sep); }
    static inline int is_unc(const char * path, char sep) { return ::dg_path_is_unc(path, sep); }
    static inline size_t combine_buf(const char * p1, const char * p2, char sep, char * out, size_t out_cap) { return ::dg_path_combine_buf(p1, p2, sep, out, out_cap); }
    static inline size_t get_dir_buf(const char * path, char sep, char * out, size_t out_cap) { return ::dg_path_get_dir_buf(path, sep, out, out_cap); }
    static inline size_t get_filename_buf(const char * path, char sep, char * out, size_t out_cap) { return ::dg_path_get_filename_buf(path, sep, out, out_cap); }
    static inline size_t get_stem_buf(const char * path, char sep, char * out, size_t out_cap) { return ::dg_path_get_stem_buf(path, sep, out, out_cap); }
    static inline size_t get_ext_buf(const char * path, char sep, char * out, size_t out_cap) { return ::dg_path_get_ext_buf(path, sep, out, out_cap); }
    static inline size_t change_ext_buf(const char * path, const char * new_ext, char sep, char * out, size_t out_cap) { return ::dg_path_change_ext_buf(path, new_ext, sep, out, out_cap); }
    static inline size_t add_trailing_sep_buf(const char * path, char sep, char * out, size_t out_cap) { return ::dg_path_add_trailing_sep_buf(path, sep, out, out_cap); }
    static inline size_t remove_trailing_sep_buf(const char * path, char sep, char * out, size_t out_cap) { return ::dg_path_remove_trailing_sep_buf(path, sep, out, out_cap); }
    static inline wchar_t * combine_w(const wchar_t * p1, const wchar_t * p2, wchar_t sep) { return ::dg_path_combine_w(p1, p2, sep); }
    static inline wchar_t * get_dir_w(const wchar_t * path, wchar_t sep) { return ::dg_path_get_dir_w(path, sep); }
    static inline wchar_t * get_filename_w(const wchar_t * path, wchar_t sep) { return ::dg_path_get_filename_w(path, sep); }
    static inline wchar_t * get_stem_w(const wchar_t * path, wchar_t sep) { return ::dg_path_get_stem_w(path, sep); }
    static inline wchar_t * get_ext_w(const wchar_t * path, wchar_t sep) { return ::dg_path_get_ext_w(path, sep); }
    static inline wchar_t * change_ext_w(const wchar_t * path, const wchar_t * new_ext, wchar_t sep) { return ::dg_path_change_ext_w(path, new_ext, sep); }
    static inline int has_trailing_sep_w(const wchar_t * path, wchar_t sep) { return ::dg_path_has_trailing_sep_w(path, sep); }
    static inline wchar_t * add_trailing_sep_w(const wchar_t * path, wchar_t sep) { return ::dg_path_add_trailing_sep_w(path, sep); }
    static inline wchar_t * remove_trailing_sep_w(const wchar_t * path, wchar_t sep) { return ::dg_path_remove_trailing_sep_w(path, sep); }
    static inline int is_absolute_w(const wchar_t * path, wchar_t sep) { return ::dg_path_is_absolute_w(path, sep); }
    static inline int is_unc_w(const wchar_t * path, wchar_t sep) { return ::dg_path_is_unc_w(path, sep); }
    static inline wchar_t * to_extended_w(const wchar_t * path) { return ::dg_path_to_extended_w(path); }
    static inline wchar_t * from_extended_w(const wchar_t * path) { return ::dg_path_from_extended_w(path); }
    static inline size_t combine_buf_w(const wchar_t * p1, const wchar_t * p2, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_combine_buf_w(p1, p2, sep, out, out_units); }
    static inline size_t get_dir_buf_w(const wchar_t * path, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_get_dir_buf_w(path, sep, out, out_units); }
    static inline size_t get_filename_buf_w(const wchar_t * path, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_get_filename_buf_w(path, sep, out, out_units); }
    static inline size_t get_stem_buf_w(const wchar_t * path, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_get_stem_buf_w(path, sep, out, out_units); }
    static inline size_t get_ext_buf_w(const wchar_t * path, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_get_ext_buf_w(path, sep, out, out_units); }
    static inline size_t change_ext_buf_w(const wchar_t * path, const wchar_t * new_ext, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_change_ext_buf_w(path, new_ext, sep, out, out_units); }
    static inline size_t add_trailing_sep_buf_w(const wchar_t * path, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_add_trailing_sep_buf_w(path, sep, out, out_units); }
    static inline size_t remove_trailing_sep_buf_w(const wchar_t * path, wchar_t sep, wchar_t * out, size_t out_units) { return ::dg_path_remove_trailing_sep_buf_w(path, sep, out, out_units); }
    static inline size_t from_extended_buf_w(const wchar_t * path, wchar_t * out, size_t out_units) { return ::dg_path_from_extended_buf_w(path, out, out_units); }
    static inline int exists(const char * path) { return ::dg_path_exists(path); }
    static inline int exists_w(const wchar_t * path) { return ::dg_path_exists_w(path); }
    static inline int file_exists(const char * path) { return ::dg_path_file_exists(path); }
    static inline int file_exists_w(const wchar_t * path) { return ::dg_path_file_exists_w(path); }
    static inline int dir_exists(const char * path) { return ::dg_path_dir_exists(path); }
    static inline int dir_exists_w(const wchar_t * path) { return ::dg_path_dir_exists_w(path); }
    static inline int mkdir(const char * path) { return ::dg_path_mkdir(path); }
    static inline int mkdir_w(const wchar_t * path) { return ::dg_path_mkdir_w(path); }
    static inline int mkdir_p(const char * path, char sep) { return ::dg_path_mkdir_p(path, sep); }
    static inline int mkdir_p_w(const wchar_t * path, wchar_t sep) { return ::dg_path_mkdir_p_w(path, sep); }
    static inline int rmdir(const char * path) { return ::dg_path_rmdir(path); }
    static inline int rmdir_w(const wchar_t * path) { return ::dg_path_rmdir_w(path); }
    static inline int rmdir_r(const char * path) { return ::dg_path_rmdir_r(path); }
    static inline int rmdir_r_w(const wchar_t * path) { return ::dg_path_rmdir_r_w(path); }
    static inline char * get_user_dir(dg_path_folder folder) { return ::dg_path_get_user_dir(folder); }
    static inline wchar_t * get_user_dir_w(dg_path_folder folder) { return ::dg_path_get_user_dir_w(folder); }
    static inline char * get_current_dir() { return ::dg_path_get_current_dir(); }
    static inline wchar_t * get_current_dir_w() { return ::dg_path_get_current_dir_w(); }
    static inline char * get_home_dir() { return ::dg_path_get_home_dir(); }
    static inline wchar_t * get_home_dir_w() { return ::dg_path_get_home_dir_w(); }
    static inline char * get_downloads_dir() { return ::dg_path_get_downloads_dir(); }
    static inline wchar_t * get_downloads_dir_w() { return ::dg_path_get_downloads_dir_w(); }
    static inline char * get_documents_dir() { return ::dg_path_get_documents_dir(); }
    static inline wchar_t * get_documents_dir_w() { return ::dg_path_get_documents_dir_w(); }
    static inline char * get_pictures_dir() { return ::dg_path_get_pictures_dir(); }
    static inline wchar_t * get_pictures_dir_w() { return ::dg_path_get_pictures_dir_w(); }
    static inline char * get_desktop_dir() { return ::dg_path_get_desktop_dir(); }
    static inline wchar_t * get_desktop_dir_w() { return ::dg_path_get_desktop_dir_w(); }
    static inline char * get_music_dir() { return ::dg_path_get_music_dir(); }
    static inline wchar_t * get_music_dir_w() { return ::dg_path_get_music_dir_w(); }
    static inline char * get_videos_dir() { return ::dg_path_get_videos_dir(); }
    static inline wchar_t * get_videos_dir_w() { return ::dg_path_get_videos_dir_w(); }
    static inline char * get_config_dir() { return ::dg_path_get_config_dir(); }
    static inline wchar_t * get_config_dir_w() { return ::dg_path_get_config_dir_w(); }
    static inline char * get_cache_dir() { return ::dg_path_get_cache_dir(); }
    static inline wchar_t * get_cache_dir_w() { return ::dg_path_get_cache_dir_w(); }
    static inline char * get_data_dir() { return ::dg_path_get_data_dir(); }
    static inline wchar_t * get_data_dir_w() { return ::dg_path_get_data_dir_w(); }
    static inline char * get_temp_dir() { return ::dg_path_get_temp_dir(); }
    static inline wchar_t * get_temp_dir_w() { return ::dg_path_get_temp_dir_w(); }
};

// ===========================================================================
// Mem (dgmem.h - 8 wrapped routines)
// ===========================================================================
class Mem {
public:
    static inline size_t page_size() { return ::dg_mem_page_size(); }
    static inline int get_info(dg_mem_info * info) { return ::dg_mem_get_info(info); }
    static inline dg_mem_u64 avail_phys64() { return ::dg_mem_avail_phys64(); }
    static inline dg_mem_u64 total_phys64() { return ::dg_mem_total_phys64(); }
    static inline size_t avail_phys() { return ::dg_mem_avail_phys(); }
    static inline size_t total_phys() { return ::dg_mem_total_phys(); }
    static inline int compact_heap() { return ::dg_mem_compact_heap(); }
    static inline int defrag(size_t amount_to_defrag, size_t cur_avail, size_t max_avail) { return ::dg_defrag(amount_to_defrag, cur_avail, max_avail); }
};

// ===========================================================================
// GetOpt (dggetopt.h - 19 wrapped routines)
// ===========================================================================
class GetOpt {
public:
    static inline dg_getopt_data * global_state() { return ::dg_getopt_global_state(); }
    static inline dg_getopt_data_w * global_state_w() { return ::dg_getopt_global_state_w(); }
    static inline void init(dg_getopt_data * d) { ::dg_getopt_init(d); }
    static inline void init_w(dg_getopt_data_w * d) { ::dg_getopt_init_w(d); }
    static inline int getopt(int argc, char * const argv[], const char * optstring) { return ::dg_getopt(argc, argv, optstring); }
    static inline int long_(int argc, char * const argv[], const char * optstring, const dgoption * longopts, int * longindex) { return ::dg_getopt_long(argc, argv, optstring, longopts, longindex); }
    static inline int long_only(int argc, char * const argv[], const char * optstring, const dgoption * longopts, int * longindex) { return ::dg_getopt_long_only(argc, argv, optstring, longopts, longindex); }
    static inline int r(int argc, char * const argv[], const char * optstring, dg_getopt_data * d) { return ::dg_getopt_r(argc, argv, optstring, d); }
    static inline int long_r(int argc, char * const argv[], const char * optstring, const dgoption * longopts, int * longindex, dg_getopt_data * d) { return ::dg_getopt_long_r(argc, argv, optstring, longopts, longindex, d); }
    static inline int long_only_r(int argc, char * const argv[], const char * optstring, const dgoption * longopts, int * longindex, dg_getopt_data * d) { return ::dg_getopt_long_only_r(argc, argv, optstring, longopts, longindex, d); }
    static inline int w(int argc, wchar_t * const argv[], const wchar_t * optstring) { return ::dg_getopt_w(argc, argv, optstring); }
    static inline int long_w(int argc, wchar_t * const argv[], const wchar_t * optstring, const dgoption_w * longopts, int * longindex) { return ::dg_getopt_long_w(argc, argv, optstring, longopts, longindex); }
    static inline int long_only_w(int argc, wchar_t * const argv[], const wchar_t * optstring, const dgoption_w * longopts, int * longindex) { return ::dg_getopt_long_only_w(argc, argv, optstring, longopts, longindex); }
    static inline int r_w(int argc, wchar_t * const argv[], const wchar_t * optstring, dg_getopt_data_w * d) { return ::dg_getopt_r_w(argc, argv, optstring, d); }
    static inline int long_r_w(int argc, wchar_t * const argv[], const wchar_t * optstring, const dgoption_w * longopts, int * longindex, dg_getopt_data_w * d) { return ::dg_getopt_long_r_w(argc, argv, optstring, longopts, longindex, d); }
    static inline int long_only_r_w(int argc, wchar_t * const argv[], const wchar_t * optstring, const dgoption_w * longopts, int * longindex, dg_getopt_data_w * d) { return ::dg_getopt_long_only_r_w(argc, argv, optstring, longopts, longindex, d); }
    static inline void print_help(FILE * stream, const char * prog_name, const char * usage_suffix, const dgoption * longopts) { ::dg_getopt_print_help(stream, prog_name, usage_suffix, longopts); }
    static inline void print_help_w(FILE * stream, const wchar_t * prog_name, const wchar_t * usage_suffix, const dgoption_w * longopts) { ::dg_getopt_print_help_w(stream, prog_name, usage_suffix, longopts); }
    static inline size_t format_help_w(wchar_t * buf, size_t cap, const wchar_t * prog_name, const wchar_t * usage_suffix, const dgoption_w * longopts) { return ::dg_getopt_format_help_w(buf, cap, prog_name, usage_suffix, longopts); }
};

// ===========================================================================
// Complex (dgfft.h - 16 wrapped complex arithmetic routines)
// ===========================================================================
class Complex {
public:
    static inline dg_complex make(double re, double im) { return ::dg_complex_make(re, im); }
    static inline dg_complex from_polar(double mag, double phase_rad) { return ::dg_complex_from_polar(mag, phase_rad); }
    static inline dg_complex add(dg_complex a, dg_complex b) { return ::dg_complex_add(a, b); }
    static inline dg_complex sub(dg_complex a, dg_complex b) { return ::dg_complex_sub(a, b); }
    static inline dg_complex mul(dg_complex a, dg_complex b) { return ::dg_complex_mul(a, b); }
    static inline dg_complex div(dg_complex a, dg_complex b) { return ::dg_complex_div(a, b); }
    static inline int div_safe(dg_complex a, dg_complex b, dg_complex * out) { return ::dg_complex_div_safe(a, b, out); }
    static inline dg_complex scale(dg_complex a, double s) { return ::dg_complex_scale(a, s); }
    static inline dg_complex neg(dg_complex a) { return ::dg_complex_neg(a); }
    static inline dg_complex conj(dg_complex a) { return ::dg_complex_conj(a); }
    static inline double abs(dg_complex a) { return ::dg_complex_abs(a); }
    static inline double norm(dg_complex a) { return ::dg_complex_norm(a); }
    static inline double arg(dg_complex a) { return ::dg_complex_arg(a); }
    static inline dg_complex sqrt(dg_complex a) { return ::dg_complex_sqrt(a); }
    static inline dg_complex exp(dg_complex a) { return ::dg_complex_exp(a); }
    static inline bool eq(dg_complex a, dg_complex b, double eps = 1.0e-12) { return ::dg_complex_eq(a, b, eps) != 0; }
};

// ===========================================================================
// Fft (dgfft.h - 14 wrapped FFT routines)
// ===========================================================================
class Fft {
public:
    static inline int is_pow2(size_t n) { return ::dg_fft_is_pow2(n); }
    static inline size_t next_pow2(size_t n) { return ::dg_fft_next_pow2(n); }
    static inline dg_fft_plan * plan_create(size_t n) { return ::dg_fft_plan_create(n); }
    static inline void plan_destroy(dg_fft_plan * plan) { ::dg_fft_plan_destroy(plan); }
    static inline size_t plan_size(const dg_fft_plan * plan) { return ::dg_fft_plan_size(plan); }
    static inline int exec(dg_fft_plan * plan, const dg_complex * in, dg_complex * out, int dir) { return ::dg_fft_exec(plan, in, out, dir); }
    static inline int dg_fft(dg_complex * data, size_t n) { return ::dg_fft(data, n); }
    static inline int dg_ifft(dg_complex * data, size_t n) { return ::dg_ifft(data, n); }
    static inline int real(const double * in, dg_complex * out, size_t n) { return ::dg_fft_real(in, out, n); }
    static inline int dg_ifft_real(const dg_complex * in, double * out, size_t n) { return ::dg_ifft_real(in, out, n); }
    static inline int magnitude(const dg_complex * spec, double * out_mag, size_t n) { return ::dg_fft_magnitude(spec, out_mag, n); }
    static inline int power(const dg_complex * spec, double * out_pow, size_t n) { return ::dg_fft_power(spec, out_pow, n); }
    static inline int apply_window(double * samples, size_t n, int window_type) { return ::dg_fft_apply_window(samples, n, window_type); }
    static inline int convolve(const double * a, size_t na, const double * b, size_t nb, double * out, size_t out_len) { return ::dg_fft_convolve(a, na, b, nb, out, out_len); }
};

// ===========================================================================
// Matrix2D & Matrix3D (dgmatrix.h - poolable dense/sparse 2D & 3D matrices)
// ===========================================================================
class Matrix2D {
private:
    dg_mat2d *handle_;
    bool owned_;
public:
    inline explicit Matrix2D(dg_mat2d *raw = nullptr, bool take_ownership = true) noexcept
        : handle_(raw), owned_(take_ownership && raw != nullptr) {}
    inline ~Matrix2D() noexcept { if (owned_ && handle_ != nullptr) { ::dg_mat2d_kill(handle_); } }
    Matrix2D(const Matrix2D &) = delete;
    Matrix2D &operator=(const Matrix2D &) = delete;
    inline Matrix2D(Matrix2D &&o) noexcept : handle_(o.handle_), owned_(o.owned_) { o.handle_ = nullptr; o.owned_ = false; }
    inline Matrix2D &operator=(Matrix2D &&o) noexcept {
        if (this != &o) {
            if (owned_ && handle_ != nullptr) ::dg_mat2d_kill(handle_);
            handle_ = o.handle_; owned_ = o.owned_;
            o.handle_ = nullptr; o.owned_ = false;
        }
        return *this;
    }

    inline dg_mat2d *raw() noexcept { return handle_; }
    inline const dg_mat2d *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dg_mat2d *release() noexcept { dg_mat2d *p = handle_; handle_ = nullptr; owned_ = false; return p; }

    static inline void pool_shutdown() { ::dg_matrix_pool_shutdown(); }
    static inline Matrix2D init(size_t rows, size_t cols, dg_mat_storage st = DG_MAT_DENSE) { return Matrix2D(::dg_mat2d_init(rows, cols, st)); }
    static inline Matrix2D init_pooled(size_t rows, size_t cols, dg_mat_storage st = DG_MAT_DENSE) { return Matrix2D(::dg_mat2d_init_pooled(rows, cols, st)); }
    static inline Matrix2D from_array(size_t rows, size_t cols, const double *vals, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_from_array(rows, cols, vals, st, pooled ? 1 : 0)); }
    static inline Matrix2D null_matrix(size_t rows, size_t cols, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_null(rows, cols, st, pooled ? 1 : 0)); }
    static inline Matrix2D identity(size_t n, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_identity(n, st, pooled ? 1 : 0)); }
    static inline Matrix2D scalar(size_t n, double value, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_scalar(n, value, st, pooled ? 1 : 0)); }
    static inline Matrix2D diagonal(const double *diag, size_t n, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_diagonal(diag, n, st, pooled ? 1 : 0)); }
    static inline Matrix2D upper_tri(size_t rows, size_t cols, const double *vals, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_upper_tri(rows, cols, vals, st, pooled ? 1 : 0)); }
    static inline Matrix2D lower_tri(size_t rows, size_t cols, const double *vals, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_lower_tri(rows, cols, vals, st, pooled ? 1 : 0)); }
    static inline Matrix2D symmetric(size_t n, const double *vals, bool from_upper = true, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_symmetric(n, vals, from_upper ? 1 : 0, st, pooled ? 1 : 0)); }
    static inline Matrix2D antisymmetric(size_t n, const double *vals, bool from_upper = true, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix2D(::dg_mat2d_antisymmetric(n, vals, from_upper ? 1 : 0, st, pooled ? 1 : 0)); }

    inline int use_pool(bool enable) { return ::dg_mat2d_use_pool(handle_, enable ? 1 : 0); }
    inline bool is_pooled() const { return ::dg_mat2d_is_pooled(handle_) != 0; }
    inline Matrix2D clone() const { return Matrix2D(::dg_mat2d_clone(handle_)); }
    inline size_t rows() const { return ::dg_mat2d_rows(handle_); }
    inline size_t cols() const { return ::dg_mat2d_cols(handle_); }
    inline size_t nnz() const { return ::dg_mat2d_nnz(handle_); }
    inline double density() const { return ::dg_mat2d_density(handle_); }
    inline bool is_sparse() const { return ::dg_mat2d_is_sparse(handle_) != 0; }
    inline bool is_dense() const { return ::dg_mat2d_is_dense(handle_) != 0; }
    inline const double *data() const { return ::dg_mat2d_data(handle_); }
    inline double get(size_t r, size_t c) const { return ::dg_mat2d_get(handle_, r, c); }
    inline int set(size_t r, size_t c, double v) { return ::dg_mat2d_set(handle_, r, c, v); }
    inline void clear() { ::dg_mat2d_clear(handle_); }
    inline int fill(double v) { return ::dg_mat2d_fill(handle_, v); }
    inline Matrix2D to_sparse(double eps = DG_MAT_DEFAULT_EPS) const { return Matrix2D(::dg_mat2d_to_sparse(handle_, eps)); }
    inline Matrix2D to_dense() const { return Matrix2D(::dg_mat2d_to_dense(handle_)); }
    inline bool bsearch_row(size_t row, double target, size_t *out_col = nullptr, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_bsearch_row(handle_, row, target, eps, out_col) != 0; }

    inline unsigned int classify(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_classify(handle_, eps); }
    inline bool is_square() const { return ::dg_mat2d_is_square(handle_) != 0; }
    inline bool is_null(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_null(handle_, eps) != 0; }
    inline bool is_diagonal(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_diagonal(handle_, eps) != 0; }
    inline bool is_scalar(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_scalar(handle_, eps) != 0; }
    inline bool is_identity(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_identity(handle_, eps) != 0; }
    inline bool is_upper_tri(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_upper_tri(handle_, eps) != 0; }
    inline bool is_lower_tri(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_lower_tri(handle_, eps) != 0; }
    inline bool is_staircase(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_staircase(handle_, eps) != 0; }
    inline bool is_symmetric(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_symmetric(handle_, eps) != 0; }
    inline bool is_antisymmetric(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_antisymmetric(handle_, eps) != 0; }
    inline bool is_transpose_of(const Matrix2D &other, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_transpose_of(handle_, other.raw(), eps) != 0; }
    inline bool is_invertible(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_is_invertible(handle_, eps) != 0; }

    inline Matrix2D add(const Matrix2D &b) const { return Matrix2D(::dg_mat2d_add(handle_, b.raw())); }
    inline Matrix2D sub(const Matrix2D &b) const { return Matrix2D(::dg_mat2d_sub(handle_, b.raw())); }
    inline Matrix2D scale(double s) const { return Matrix2D(::dg_mat2d_scale(handle_, s)); }
    inline void scale_inplace(double s) { ::dg_mat2d_scale_inplace(handle_, s); }
    inline Matrix2D mul(const Matrix2D &b) const { return Matrix2D(::dg_mat2d_mul(handle_, b.raw())); }
    inline int mul_vec(const double *vec, double *out_vec) const { return ::dg_mat2d_mul_vec(handle_, vec, out_vec); }
    inline Matrix2D transpose() const { return Matrix2D(::dg_mat2d_transpose(handle_)); }
    inline int transpose_inplace() { return ::dg_mat2d_transpose_inplace(handle_); }
    inline double trace() const { return ::dg_mat2d_trace(handle_); }
    inline double frobenius_norm() const { return ::dg_mat2d_frobenius_norm(handle_); }
    inline int det(double *out_det, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_det(handle_, eps, out_det); }
    inline Matrix2D inverse(double eps = DG_MAT_DEFAULT_EPS) const { return Matrix2D(::dg_mat2d_inverse(handle_, eps)); }
    inline int solve(const double *b, double *x_out, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_solve(handle_, b, x_out, eps); }
    inline Matrix2D to_staircase(double eps = DG_MAT_DEFAULT_EPS) const { return Matrix2D(::dg_mat2d_to_staircase(handle_, eps)); }
    inline size_t rank(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_rank(handle_, eps); }
    inline bool equals(const Matrix2D &b, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat2d_equals(handle_, b.raw(), eps) != 0; }
    inline void dump(FILE *fp = stdout) const { ::dg_mat2d_dump(handle_, fp); }
};

class Matrix3D {
private:
    dg_mat3d *handle_;
    bool owned_;
public:
    inline explicit Matrix3D(dg_mat3d *raw = nullptr, bool take_ownership = true) noexcept
        : handle_(raw), owned_(take_ownership && raw != nullptr) {}
    inline ~Matrix3D() noexcept { if (owned_ && handle_ != nullptr) { ::dg_mat3d_kill(handle_); } }
    Matrix3D(const Matrix3D &) = delete;
    Matrix3D &operator=(const Matrix3D &) = delete;
    inline Matrix3D(Matrix3D &&o) noexcept : handle_(o.handle_), owned_(o.owned_) { o.handle_ = nullptr; o.owned_ = false; }
    inline Matrix3D &operator=(Matrix3D &&o) noexcept {
        if (this != &o) {
            if (owned_ && handle_ != nullptr) ::dg_mat3d_kill(handle_);
            handle_ = o.handle_; owned_ = o.owned_;
            o.handle_ = nullptr; o.owned_ = false;
        }
        return *this;
    }

    inline dg_mat3d *raw() noexcept { return handle_; }
    inline const dg_mat3d *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }

    static inline Matrix3D init(size_t depth, size_t rows, size_t cols, dg_mat_storage st = DG_MAT_DENSE) { return Matrix3D(::dg_mat3d_init(depth, rows, cols, st)); }
    static inline Matrix3D init_pooled(size_t depth, size_t rows, size_t cols, dg_mat_storage st = DG_MAT_DENSE) { return Matrix3D(::dg_mat3d_init_pooled(depth, rows, cols, st)); }
    static inline Matrix3D from_array(size_t depth, size_t rows, size_t cols, const double *vals, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix3D(::dg_mat3d_from_array(depth, rows, cols, vals, st, pooled ? 1 : 0)); }
    static inline Matrix3D identity(size_t depth, size_t n, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix3D(::dg_mat3d_identity(depth, n, st, pooled ? 1 : 0)); }
    static inline Matrix3D scalar(size_t depth, size_t n, double value, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix3D(::dg_mat3d_scalar(depth, n, value, st, pooled ? 1 : 0)); }
    static inline Matrix3D diagonal(size_t depth, const double *diag, size_t n, dg_mat_storage st = DG_MAT_DENSE, bool pooled = false) { return Matrix3D(::dg_mat3d_diagonal(depth, diag, n, st, pooled ? 1 : 0)); }

    inline int use_pool(bool enable) { return ::dg_mat3d_use_pool(handle_, enable ? 1 : 0); }
    inline bool is_pooled() const { return ::dg_mat3d_is_pooled(handle_) != 0; }
    inline size_t depth() const { return ::dg_mat3d_depth(handle_); }
    inline size_t rows() const { return ::dg_mat3d_rows(handle_); }
    inline size_t cols() const { return ::dg_mat3d_cols(handle_); }
    inline size_t nnz() const { return ::dg_mat3d_nnz(handle_); }
    inline double density() const { return ::dg_mat3d_density(handle_); }
    inline bool is_sparse() const { return ::dg_mat3d_is_sparse(handle_) != 0; }
    inline bool is_dense() const { return ::dg_mat3d_is_dense(handle_) != 0; }
    inline double get(size_t z, size_t r, size_t c) const { return ::dg_mat3d_get(handle_, z, r, c); }
    inline int set(size_t z, size_t r, size_t c, double v) { return ::dg_mat3d_set(handle_, z, r, c, v); }
    inline void clear() { ::dg_mat3d_clear(handle_); }
    inline Matrix3D to_sparse(double eps = DG_MAT_DEFAULT_EPS) const { return Matrix3D(::dg_mat3d_to_sparse(handle_, eps)); }
    inline Matrix3D to_dense() const { return Matrix3D(::dg_mat3d_to_dense(handle_)); }
    inline bool bsearch_row(size_t z, size_t row, double target, size_t *out_col = nullptr, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat3d_bsearch_row(handle_, z, row, target, eps, out_col) != 0; }
    inline Matrix2D extract_slice(size_t z) const { return Matrix2D(::dg_mat3d_extract_slice(handle_, z)); }
    inline int set_slice(size_t z, const Matrix2D &slice) { return ::dg_mat3d_set_slice(handle_, z, slice.raw()); }
    inline Matrix3D add(const Matrix3D &b) const { return Matrix3D(::dg_mat3d_add(handle_, b.raw())); }
    inline Matrix3D sub(const Matrix3D &b) const { return Matrix3D(::dg_mat3d_sub(handle_, b.raw())); }
    inline Matrix3D hadamard(const Matrix3D &b) const { return Matrix3D(::dg_mat3d_hadamard(handle_, b.raw())); }
    inline Matrix3D batch_mul(const Matrix3D &b) const { return Matrix3D(::dg_mat3d_batch_mul(handle_, b.raw())); }
    inline Matrix3D transpose_slices() const { return Matrix3D(::dg_mat3d_transpose_slices(handle_)); }
    inline Matrix3D permute(int a0, int a1, int a2) const { return Matrix3D(::dg_mat3d_permute(handle_, a0, a1, a2)); }
    inline Matrix3D inverse_slices(double eps = DG_MAT_DEFAULT_EPS) const { return Matrix3D(::dg_mat3d_inverse_slices(handle_, eps)); }
    inline double frobenius_norm() const { return ::dg_mat3d_frobenius_norm(handle_); }
    inline bool equals(const Matrix3D &b, double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat3d_equals(handle_, b.raw(), eps) != 0; }
    inline unsigned int classify(double eps = DG_MAT_DEFAULT_EPS) const { return ::dg_mat3d_classify(handle_, eps); }
    inline void dump(FILE *fp = stdout) const { ::dg_mat3d_dump(handle_, fp); }
};

// ===========================================================================
// Hash (dghash.h - 34 wrapped routines)
// ===========================================================================
class Hash {
public:
    static inline dg_hash_u32 crc32_update(dg_hash_u32 crc, const void * data, size_t len) { return ::dg_crc32_update(crc, data, len); }
    static inline dg_hash_u32 crc32(const void * data, size_t len) { return ::dg_crc32(data, len); }
    static inline dg_hash_u32 adler32_update(dg_hash_u32 adler, const void * data, size_t len) { return ::dg_adler32_update(adler, data, len); }
    static inline dg_hash_u32 adler32(const void * data, size_t len) { return ::dg_adler32(data, len); }
    static inline dg_hash_u32 fnv1a_32(const void * data, size_t len) { return ::dg_fnv1a_32(data, len); }
    static inline dg_hash_u64 fnv1a_64(const void * data, size_t len) { return ::dg_fnv1a_64(data, len); }
    static inline void md5_init(dg_md5_ctx * ctx) { ::dg_md5_init(ctx); }
    static inline void md5_update(dg_md5_ctx * ctx, const void * data, size_t len) { ::dg_md5_update(ctx, data, len); }
    static inline void md5_final(dg_md5_ctx * ctx, unsigned char out[DG_MD5_DIGEST_LEN]) { ::dg_md5_final(ctx, out); }
    static inline void md5(const void * data, size_t len, unsigned char out[DG_MD5_DIGEST_LEN]) { ::dg_md5(data, len, out); }
    static inline void md5_hex(const void * data, size_t len, char out_hex[DG_MD5_HEX_LEN]) { ::dg_md5_hex(data, len, out_hex); }
    static inline void sha1_init(dg_sha1_ctx * ctx) { ::dg_sha1_init(ctx); }
    static inline void sha1_update(dg_sha1_ctx * ctx, const void * data, size_t len) { ::dg_sha1_update(ctx, data, len); }
    static inline void sha1_final(dg_sha1_ctx * ctx, unsigned char out[DG_SHA1_DIGEST_LEN]) { ::dg_sha1_final(ctx, out); }
    static inline void sha1(const void * data, size_t len, unsigned char out[DG_SHA1_DIGEST_LEN]) { ::dg_sha1(data, len, out); }
    static inline void sha1_hex(const void * data, size_t len, char out_hex[DG_SHA1_HEX_LEN]) { ::dg_sha1_hex(data, len, out_hex); }
    static inline void sha256_init(dg_sha256_ctx * ctx) { ::dg_sha256_init(ctx); }
    static inline void sha256_update(dg_sha256_ctx * ctx, const void * data, size_t len) { ::dg_sha256_update(ctx, data, len); }
    static inline void sha256_final(dg_sha256_ctx * ctx, unsigned char out[DG_SHA256_DIGEST_LEN]) { ::dg_sha256_final(ctx, out); }
    static inline void sha256(const void * data, size_t len, unsigned char out[DG_SHA256_DIGEST_LEN]) { ::dg_sha256(data, len, out); }
    static inline void sha256_hex(const void * data, size_t len, char out_hex[DG_SHA256_HEX_LEN]) { ::dg_sha256_hex(data, len, out_hex); }
    static inline void hmac_sha256(const void * key, size_t key_len, const void * data, size_t data_len, unsigned char out[DG_SHA256_DIGEST_LEN]) { ::dg_hmac_sha256(key, key_len, data, data_len, out); }
    static inline void hmac_sha256_hex(const void * key, size_t key_len, const void * data, size_t data_len, char out_hex[DG_SHA256_HEX_LEN]) { ::dg_hmac_sha256_hex(key, key_len, data, data_len, out_hex); }
    static inline void hash_to_hex(const unsigned char * bytes, size_t len, char * out_hex, int uppercase) { ::dg_hash_to_hex(bytes, len, out_hex, uppercase); }
    static inline int hash_from_hex(const char * hex, unsigned char * out_bytes, size_t max_len) { return ::dg_hash_from_hex(hex, out_bytes, max_len); }
    static inline int hash_consttime_eq(const void * a, const void * b, size_t len) { return ::dg_hash_consttime_eq(a, b, len); }
    static inline void guid_seed(dg_hash_u64 seed) { ::dg_guid_seed(seed); }
    static inline int rand_bytes(void * out, size_t len, const char * salt) { return ::dg_rand_bytes(out, len, salt); }
    static inline int guid_generate(dg_guid * out, const char * salt) { return ::dg_guid_generate(out, salt); }
    static inline int guid_from_name(dg_guid * out, const char * salt, const char * name) { return ::dg_guid_from_name(out, salt, name); }
    static inline size_t guid_format(const dg_guid * g, char * buf, size_t cap, int flags) { return ::dg_guid_format(g, buf, cap, flags); }
    static inline int guid_parse(const char * str, dg_guid * out) { return ::dg_guid_parse(str, out); }
    static inline int guid_compare(const dg_guid * a, const dg_guid * b) { return ::dg_guid_compare(a, b); }
    static inline int guid_is_nil(const dg_guid * g) { return ::dg_guid_is_nil(g); }
};

// ===========================================================================
// Threading (dgthread.h - 34 wrapped routines)
// ===========================================================================
class Threading {
public:
    static inline dg_mutex * mutex_create() { return ::dg_mutex_create(); }
    static inline void mutex_destroy(dg_mutex * mtx) { ::dg_mutex_destroy(mtx); }
    static inline void mutex_lock(dg_mutex * mtx) { ::dg_mutex_lock(mtx); }
    static inline int mutex_trylock(dg_mutex * mtx) { return ::dg_mutex_trylock(mtx); }
    static inline void mutex_unlock(dg_mutex * mtx) { ::dg_mutex_unlock(mtx); }
    static inline dg_event * event_create(int manual_reset, int initial_state) { return ::dg_event_create(manual_reset, initial_state); }
    static inline void event_destroy(dg_event * ev) { ::dg_event_destroy(ev); }
    static inline int event_set(dg_event * ev) { return ::dg_event_set(ev); }
    static inline int event_reset(dg_event * ev) { return ::dg_event_reset(ev); }
    static inline int event_wait(dg_event * ev, unsigned long timeout_ms) { return ::dg_event_wait(ev, timeout_ms); }
    static inline void thread_config_init(dg_thread_config * cfg) { ::dg_thread_config_init(cfg); }
    static inline dg_thread * thread_create(const dg_thread_config * cfg) { return ::dg_thread_create(cfg); }
    static inline dg_thread * thread_create_oneshot(dg_thread_fn work_fn, dg_thread_notify_fn notify_fn, void * user_ctx, int start_suspended) { return ::dg_thread_create_oneshot(work_fn, notify_fn, user_ctx, start_suspended); }
    static inline dg_thread * thread_create_timer(dg_thread_fn work_fn, dg_thread_notify_fn notify_fn, void * user_ctx, unsigned long interval_ms, int start_suspended) { return ::dg_thread_create_timer(work_fn, notify_fn, user_ctx, interval_ms, start_suspended); }
    static inline int thread_resume(dg_thread * th) { return ::dg_thread_resume(th); }
    static inline int thread_start(dg_thread * th) { return ::dg_thread_start(th); }
    static inline int thread_suspend(dg_thread * th) { return ::dg_thread_suspend(th); }
    static inline int thread_trigger(dg_thread * th) { return ::dg_thread_trigger(th); }
    static inline int thread_set_interval(dg_thread * th, unsigned long interval_ms) { return ::dg_thread_set_interval(th, interval_ms); }
    static inline int thread_stop(dg_thread * th, unsigned long timeout_ms) { return ::dg_thread_stop(th, timeout_ms); }
    static inline int thread_join(dg_thread * th, unsigned long timeout_ms) { return ::dg_thread_join(th, timeout_ms); }
    static inline void thread_destroy(dg_thread * th) { ::dg_thread_destroy(th); }
    static inline int thread_should_stop(const dg_thread * th) { return ::dg_thread_should_stop(th); }
    static inline int thread_state(const dg_thread * th) { return ::dg_thread_state(th); }
    static inline int thread_exit_code(const dg_thread * th) { return ::dg_thread_exit_code(th); }
    static inline unsigned long thread_id(const dg_thread * th) { return ::dg_thread_id(th); }
    static inline void thread_lock(dg_thread * th) { ::dg_thread_lock(th); }
    static inline void thread_unlock(dg_thread * th) { ::dg_thread_unlock(th); }
    static inline void thread_set_ctx(dg_thread * th, void * user_ctx) { ::dg_thread_set_ctx(th, user_ctx); }
    static inline void * thread_get_ctx(const dg_thread * th) { return ::dg_thread_get_ctx(th); }
    static inline int thread_get_perf(const dg_thread * th, dg_thread_perf * out) { return ::dg_thread_get_perf(th, out); }
    static inline void thread_reset_perf(dg_thread * th) { ::dg_thread_reset_perf(th); }
    static inline void thread_sleep_ms(unsigned long ms) { ::dg_thread_sleep_ms(ms); }
    static inline unsigned long thread_current_id() { return ::dg_thread_current_id(); }
};

// ===========================================================================
// Logger (dglog.h - 42 wrapped routines)
// ===========================================================================
class Logger {
private:
    dg_logger *handle_;
    bool owned_;

public:
    inline explicit Logger(dg_logger *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Logger() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_log_destroy(handle_);
            handle_ = nullptr;
        }
    }

    Logger(const Logger &) = delete;
    Logger &operator=(const Logger &) = delete;

    inline Logger(Logger &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Logger &operator=(Logger &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dg_log_destroy(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dg_logger *raw() noexcept { return handle_; }
    inline const dg_logger *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dg_logger *release() noexcept {
        dg_logger *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dg_logger *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_log_destroy(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dg_logger * create() { return ::dg_log_create(); }
    inline void destroy() { if (handle_ != nullptr) { ::dg_log_destroy(handle_); handle_ = nullptr; owned_ = false; } }
    static inline dg_logger * default_() { return ::dg_log_default(); }
    static inline void global_shutdown() { ::dg_log_global_shutdown(); }
    inline int create_file(const char * filename, int append_existing) { return ::dg_log_create_file(handle_, filename, append_existing); }
    inline int create_file_w(const wchar_t * filename, int append_existing) { return ::dg_log_create_file_w(handle_, filename, append_existing); }
    inline int flush() { return ::dg_log_flush(handle_); }
    inline void finish() { ::dg_log_finish(handle_); }
    inline void lock() { ::dg_log_lock(handle_); }
    inline void unlock() { ::dg_log_unlock(handle_); }
    inline void set_enabled(int enabled) { ::dg_log_set_enabled(handle_, enabled); }
    inline int get_enabled() const { return ::dg_log_get_enabled(handle_); }
    inline void set_verbose(int enabled) { ::dg_log_set_verbose(handle_, enabled); }
    inline int get_verbose() const { return ::dg_log_get_verbose(handle_); }
    inline void set_debug(int enabled) { ::dg_log_set_debug(handle_, enabled); }
    inline int get_debug() const { return ::dg_log_get_debug(handle_); }
    inline void set_warning(int enabled) { ::dg_log_set_warning(handle_, enabled); }
    inline int get_warning() const { return ::dg_log_get_warning(handle_); }
    inline void set_to_console(int enabled) { ::dg_log_set_to_console(handle_, enabled); }
    inline int get_to_console() const { return ::dg_log_get_to_console(handle_); }
    inline void set_to_file(int enabled, int append) { ::dg_log_set_to_file(handle_, enabled, append); }
    inline int get_to_file() const { return ::dg_log_get_to_file(handle_); }
    inline int get_file_append() const { return ::dg_log_get_file_append(handle_); }
    inline void set_callback(dg_log_fn fn) { ::dg_log_set_callback(handle_, fn); }
    inline dg_log_fn get_callback() const { return ::dg_log_get_callback(handle_); }
    inline void set_user_ctx(void * user_ctx) { ::dg_log_set_user_ctx(handle_, user_ctx); }
    inline void * get_user_ctx() const { return ::dg_log_get_user_ctx(handle_); }
    static inline size_t syserror_msg(unsigned long sys_err, char * buf, size_t buf_size) { return ::dg_log_syserror_msg(sys_err, buf, buf_size); }
    inline void write(dg_log_level level, const char * msg) { ::dg_log_write(handle_, level, msg); }
    template <typename... Args>
    inline void info(const char * fmt, Args &&...args) { ::dg_log_info(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void info_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_info(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void verbose(const char * fmt, Args &&...args) { ::dg_log_verbose(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void verbose_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_verbose(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void debug(const char * fmt, Args &&...args) { ::dg_log_debug(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void debug_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_debug(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void warning(const char * fmt, Args &&...args) { ::dg_log_warning(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void warning_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_warning(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void error(unsigned long sys_err, const char * fmt, Args &&...args) { ::dg_log_error(handle_, sys_err, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void error_raw(dg_logger * log, unsigned long sys_err, const char * fmt, Args &&...args) { ::dg_log_error(log, sys_err, fmt, std::forward<Args>(args)...); }
    inline void error_str(unsigned long sys_err, const char * msg) { ::dg_log_error_str(handle_, sys_err, msg); }
    inline void safe_write(dg_log_level level, const char * msg) { ::dg_log_safe_write(handle_, level, msg); }
    template <typename... Args>
    inline void safe_info(const char * fmt, Args &&...args) { ::dg_log_safe_info(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void safe_info_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_safe_info(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void safe_verbose(const char * fmt, Args &&...args) { ::dg_log_safe_verbose(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void safe_verbose_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_safe_verbose(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void safe_debug(const char * fmt, Args &&...args) { ::dg_log_safe_debug(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void safe_debug_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_safe_debug(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void safe_warning(const char * fmt, Args &&...args) { ::dg_log_safe_warning(handle_, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void safe_warning_raw(dg_logger * log, const char * fmt, Args &&...args) { ::dg_log_safe_warning(log, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    inline void safe_error(unsigned long sys_err, const char * fmt, Args &&...args) { ::dg_log_safe_error(handle_, sys_err, fmt, std::forward<Args>(args)...); }
    template <typename... Args>
    static inline void safe_error_raw(dg_logger * log, unsigned long sys_err, const char * fmt, Args &&...args) { ::dg_log_safe_error(log, sys_err, fmt, std::forward<Args>(args)...); }
    inline void safe_error_str(unsigned long sys_err, const char * msg) { ::dg_log_safe_error_str(handle_, sys_err, msg); }
};

// ===========================================================================
// Net (dgnet.h - 53 wrapped routines)
// ===========================================================================
class Net {
public:
    static inline int init() { return ::dg_net_init(); }
    static inline void shutdown() { ::dg_net_shutdown(); }
    static inline int last_error() { return ::dg_net_last_error(); }
    static inline dg_tcp_client * tcp_client_connect(const char * host, unsigned short port, unsigned long timeout_ms) { return ::dg_tcp_client_connect(host, port, timeout_ms); }
    static inline int tcp_client_set_timeouts(dg_tcp_client * client, unsigned long recv_timeout_ms, unsigned long send_timeout_ms) { return ::dg_tcp_client_set_timeouts(client, recv_timeout_ms, send_timeout_ms); }
    static inline int tcp_client_set_nodelay(dg_tcp_client * client, int nodelay) { return ::dg_tcp_client_set_nodelay(client, nodelay); }
    static inline ssize_t tcp_client_send(dg_tcp_client * client, const void * data, size_t len) { return ::dg_tcp_client_send(client, data, len); }
    static inline int tcp_client_send_all(dg_tcp_client * client, const void * data, size_t len) { return ::dg_tcp_client_send_all(client, data, len); }
    static inline ssize_t tcp_client_recv(dg_tcp_client * client, void * buf, size_t cap) { return ::dg_tcp_client_recv(client, buf, cap); }
    static inline ssize_t tcp_client_recv_exact(dg_tcp_client * client, void * buf, size_t len) { return ::dg_tcp_client_recv_exact(client, buf, len); }
    static inline ssize_t tcp_client_recv_line(dg_tcp_client * client, char * buf, size_t cap) { return ::dg_tcp_client_recv_line(client, buf, cap); }
    static inline int tcp_client_get_peer(const dg_tcp_client * client, dg_net_addr * out) { return ::dg_tcp_client_get_peer(client, out); }
    static inline int tcp_client_get_local(const dg_tcp_client * client, dg_net_addr * out) { return ::dg_tcp_client_get_local(client, out); }
    static inline int tcp_client_is_connected(const dg_tcp_client * client) { return ::dg_tcp_client_is_connected(client); }
    static inline void tcp_client_close(dg_tcp_client * client) { ::dg_tcp_client_close(client); }
    static inline void tcp_server_config_init(dg_tcp_server_config * cfg) { ::dg_tcp_server_config_init(cfg); }
    static inline dg_tcp_server * tcp_server_create(const dg_tcp_server_config * cfg) { return ::dg_tcp_server_create(cfg); }
    static inline int tcp_server_start(dg_tcp_server * srv) { return ::dg_tcp_server_start(srv); }
    static inline void tcp_server_stop(dg_tcp_server * srv) { ::dg_tcp_server_stop(srv); }
    static inline void tcp_server_destroy(dg_tcp_server * srv) { ::dg_tcp_server_destroy(srv); }
    static inline int tcp_server_is_running(const dg_tcp_server * srv) { return ::dg_tcp_server_is_running(srv); }
    static inline unsigned short tcp_server_port(const dg_tcp_server * srv) { return ::dg_tcp_server_port(srv); }
    static inline int tcp_server_get_stats(const dg_tcp_server * srv, dg_tcp_stats * out) { return ::dg_tcp_server_get_stats(srv, out); }
    static inline void tcp_server_set_user_ctx(dg_tcp_server * srv, void * user_ctx) { ::dg_tcp_server_set_user_ctx(srv, user_ctx); }
    static inline void * tcp_server_get_user_ctx(const dg_tcp_server * srv) { return ::dg_tcp_server_get_user_ctx(srv); }
    static inline ssize_t tcp_conn_send(dg_tcp_conn * conn, const void * data, size_t len) { return ::dg_tcp_conn_send(conn, data, len); }
    static inline int tcp_conn_send_all(dg_tcp_conn * conn, const void * data, size_t len) { return ::dg_tcp_conn_send_all(conn, data, len); }
    static inline ssize_t tcp_conn_recv(dg_tcp_conn * conn, void * buf, size_t cap) { return ::dg_tcp_conn_recv(conn, buf, cap); }
    static inline ssize_t tcp_conn_recv_exact(dg_tcp_conn * conn, void * buf, size_t len) { return ::dg_tcp_conn_recv_exact(conn, buf, len); }
    static inline ssize_t tcp_conn_recv_line(dg_tcp_conn * conn, char * buf, size_t cap) { return ::dg_tcp_conn_recv_line(conn, buf, cap); }
    static inline int tcp_conn_get_peer(const dg_tcp_conn * conn, dg_net_addr * out) { return ::dg_tcp_conn_get_peer(conn, out); }
    static inline int tcp_conn_should_stop(const dg_tcp_conn * conn) { return ::dg_tcp_conn_should_stop(conn); }
    static inline void tcp_conn_close(dg_tcp_conn * conn) { ::dg_tcp_conn_close(conn); }
    static inline dg_udp_client * udp_client_create(int family) { return ::dg_udp_client_create(family); }
    static inline int udp_client_bind(dg_udp_client * client, const char * bind_addr, unsigned short port) { return ::dg_udp_client_bind(client, bind_addr, port); }
    static inline int udp_client_set_timeouts(dg_udp_client * client, unsigned long recv_timeout_ms, unsigned long send_timeout_ms) { return ::dg_udp_client_set_timeouts(client, recv_timeout_ms, send_timeout_ms); }
    static inline int udp_client_set_broadcast(dg_udp_client * client, int enable) { return ::dg_udp_client_set_broadcast(client, enable); }
    static inline ssize_t udp_client_sendto(dg_udp_client * client, const char * host, unsigned short port, const void * data, size_t len) { return ::dg_udp_client_sendto(client, host, port, data, len); }
    static inline ssize_t udp_client_recvfrom(dg_udp_client * client, void * buf, size_t cap, dg_net_addr * out_sender) { return ::dg_udp_client_recvfrom(client, buf, cap, out_sender); }
    static inline int udp_client_get_local(const dg_udp_client * client, dg_net_addr * out) { return ::dg_udp_client_get_local(client, out); }
    static inline void udp_client_close(dg_udp_client * client) { ::dg_udp_client_close(client); }
    static inline void udp_server_config_init(dg_udp_server_config * cfg) { ::dg_udp_server_config_init(cfg); }
    static inline dg_udp_server * udp_server_create(const dg_udp_server_config * cfg) { return ::dg_udp_server_create(cfg); }
    static inline int udp_server_start(dg_udp_server * srv) { return ::dg_udp_server_start(srv); }
    static inline void udp_server_stop(dg_udp_server * srv) { ::dg_udp_server_stop(srv); }
    static inline void udp_server_destroy(dg_udp_server * srv) { ::dg_udp_server_destroy(srv); }
    static inline ssize_t udp_server_sendto(dg_udp_server * srv, const dg_net_addr * dest, const void * data, size_t len) { return ::dg_udp_server_sendto(srv, dest, data, len); }
    static inline ssize_t udp_server_sendto_host(dg_udp_server * srv, const char * host, unsigned short port, const void * data, size_t len) { return ::dg_udp_server_sendto_host(srv, host, port, data, len); }
    static inline int udp_server_is_running(const dg_udp_server * srv) { return ::dg_udp_server_is_running(srv); }
    static inline unsigned short udp_server_port(const dg_udp_server * srv) { return ::dg_udp_server_port(srv); }
    static inline int udp_server_get_stats(const dg_udp_server * srv, dg_udp_stats * out) { return ::dg_udp_server_get_stats(srv, out); }
    static inline void udp_server_set_user_ctx(dg_udp_server * srv, void * user_ctx) { ::dg_udp_server_set_user_ctx(srv, user_ctx); }
    static inline void * udp_server_get_user_ctx(const dg_udp_server * srv) { return ::dg_udp_server_get_user_ctx(srv); }
};

// ===========================================================================
// Scanner (dgscan.h - 16 wrapped routines)
// ===========================================================================
class Scanner {
private:
    dg_scanner *handle_;
    bool owned_;

public:
    inline explicit Scanner(dg_scanner *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Scanner() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_scan_destroy(handle_);
            handle_ = nullptr;
        }
    }

    Scanner(const Scanner &) = delete;
    Scanner &operator=(const Scanner &) = delete;

    inline Scanner(Scanner &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Scanner &operator=(Scanner &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dg_scan_destroy(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dg_scanner *raw() noexcept { return handle_; }
    inline const dg_scanner *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dg_scanner *release() noexcept {
        dg_scanner *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dg_scanner *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_scan_destroy(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int ipv4_parse(const char * str, dg_scan_ipv4 * out_ip) { return ::dg_scan_ipv4_parse(str, out_ip); }
    static inline size_t ipv4_format(dg_scan_ipv4 ip, char * buf, size_t cap) { return ::dg_scan_ipv4_format(ip, buf, cap); }
    static inline int parse_cidr(const char * cidr, dg_scan_ipv4 * out_start, dg_scan_ipv4 * out_end) { return ::dg_scan_parse_cidr(cidr, out_start, out_end); }
    static inline int parse_range(const char * spec, dg_scan_ipv4 * out_start, dg_scan_ipv4 * out_end) { return ::dg_scan_parse_range(spec, out_start, out_end); }
    static inline int parse_ports(const char * spec, unsigned short * out_ports, size_t max_ports, size_t * out_count) { return ::dg_scan_parse_ports(spec, out_ports, max_ports, out_count); }
    static inline void config_init(dg_scan_config * cfg) { ::dg_scan_config_init(cfg); }
    static inline dg_scanner * create(const dg_scan_config * cfg) { return ::dg_scan_create(cfg); }
    inline void destroy() { if (handle_ != nullptr) { ::dg_scan_destroy(handle_); handle_ = nullptr; owned_ = false; } }
    inline int start() { return ::dg_scan_start(handle_); }
    inline int run() { return ::dg_scan_run(handle_); }
    inline void cancel() { ::dg_scan_cancel(handle_); }
    inline int wait(unsigned long timeout_ms) { return ::dg_scan_wait(handle_, timeout_ms); }
    inline int is_running() const { return ::dg_scan_is_running(handle_); }
    inline int get_stats(dg_scan_stats * out) const { return ::dg_scan_get_stats(handle_, out); }
    inline void set_user_ctx(void * user_ctx) { ::dg_scan_set_user_ctx(handle_, user_ctx); }
    inline void * get_user_ctx() const { return ::dg_scan_get_user_ctx(handle_); }
};

// ===========================================================================
// Sort (dgsort.h - 9 wrapped routines)
// ===========================================================================
class Sort {
public:
    static inline int qsort(void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_qsort(base, nmemb, size, cmp, user_ctx); }
    static inline int shellsort(void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_shellsort(base, nmemb, size, cmp, user_ctx); }
    static inline int mergesort(void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_mergesort(base, nmemb, size, cmp, user_ctx); }
    static inline int mergesort_buf(void * base, size_t nmemb, size_t size, void * scratch, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_mergesort_buf(base, nmemb, size, scratch, cmp, user_ctx); }
    static inline void * bsearch(const void * key, const void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_bsearch(key, base, nmemb, size, cmp, user_ctx); }
    static inline size_t bsearch_index(const void * key, const void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_bsearch_index(key, base, nmemb, size, cmp, user_ctx); }
    static inline size_t lower_bound(const void * key, const void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_lower_bound(key, base, nmemb, size, cmp, user_ctx); }
    static inline size_t upper_bound(const void * key, const void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_upper_bound(key, base, nmemb, size, cmp, user_ctx); }
    static inline int is_sorted(const void * base, size_t nmemb, size_t size, dg_sort_cmp_fn cmp, void * user_ctx = nullptr) { return ::dg_is_sorted(base, nmemb, size, cmp, user_ctx); }
};

// ===========================================================================
// DirList (dgdirlist.h - 10 wrapped routines)
// ===========================================================================
class DirList {
public:
    static inline void options_init(dg_dirlist_options * opts) { ::dg_dirlist_options_init(opts); }
    static inline void options_init_w(dg_dirlist_options_w * opts) { ::dg_dirlist_options_init_w(opts); }
    static inline int scan(const char * root_dir, const dg_dirlist_options * opts = nullptr, dg_dirlist_stats * out_stats = nullptr) { return ::dg_dirlist_scan(root_dir, opts, out_stats); }
    static inline int scan_w(const wchar_t * root_dir, const dg_dirlist_options_w * opts = nullptr, dg_dirlist_stats * out_stats = nullptr) { return ::dg_dirlist_scan_w(root_dir, opts, out_stats); }
    static inline int list(const char * root_dir, const char * pattern, unsigned int flags, dg_dirlist_on_directory_found on_dir, dg_dirlist_on_file_found on_file, void * user_ctx = nullptr) { return ::dg_dirlist_list(root_dir, pattern, flags, on_dir, on_file, user_ctx); }
    static inline int list_w(const wchar_t * root_dir, const wchar_t * pattern, unsigned int flags, dg_dirlist_on_directory_found_w on_dir, dg_dirlist_on_file_found_w on_file, void * user_ctx = nullptr) { return ::dg_dirlist_list_w(root_dir, pattern, flags, on_dir, on_file, user_ctx); }
    static inline int match(const char * pattern, const char * str, int icase = 0) { return ::dg_dirlist_match(pattern, str, icase); }
    static inline int match_w(const wchar_t * pattern, const wchar_t * str, int icase = 0) { return ::dg_dirlist_match_w(pattern, str, icase); }
    static inline char * format_mode(unsigned int mode, char * buf) { return ::dg_dirlist_format_mode(mode, buf); }
    static inline char * format_size(dg_dl_u64 bytes, char * buf, size_t cap) { return ::dg_dirlist_format_size(bytes, buf, cap); }
};

// ===========================================================================
// E6B (e6b.h - 73 wrapped routines)
// ===========================================================================
class E6B {
public:
    static inline double ground_speed(const double distance_in_nm, const double flight_time_in_ms) { return ::e6b_ground_speed(distance_in_nm, flight_time_in_ms); }
    static inline double distance(const double speed_in_kts, const double flight_time_in_ms) { return ::e6b_distance(speed_in_kts, flight_time_in_ms); }
    static inline double endurance_and_range(const double fuel_on_board_in_pounds, const double fuel_flow_in_pounds_per_hour, const double ground_speed_in_kts, double * endurance_in_ms) { return ::e6b_endurance_and_range(fuel_on_board_in_pounds, fuel_flow_in_pounds_per_hour, ground_speed_in_kts, endurance_in_ms); }
    static inline double fuel_consumption(const double flight_time_in_ms, const double fuel_flow_in_pph) { return ::e6b_fuel_consumption(flight_time_in_ms, fuel_flow_in_pph); }
    static inline double magnetic_and_compass_heading(const double true_heading_in_radians, const double variation_in_radians, const double deviation_in_radians, double * compass_heading_in_radians) { return ::e6b_magnetic_and_compass_heading(true_heading_in_radians, variation_in_radians, deviation_in_radians, compass_heading_in_radians); }
    static inline double true_airspeed(const double pressure_altitude_ft, const double outside_air_temp_degc, const double indicated_airspeed) { return ::e6b_true_airspeed(pressure_altitude_ft, outside_air_temp_degc, indicated_airspeed); }
    static inline double indicated_airspeed(const double pressure_altitude_ft, const double outside_air_temp_degc, const double true_airspeed) { return ::e6b_indicated_airspeed(pressure_altitude_ft, outside_air_temp_degc, true_airspeed); }
    static inline double dewpoint(const double air_temp, const int is_celsius, const double relative_humidity_pct) { return ::e6b_dewpoint(air_temp, is_celsius, relative_humidity_pct); }
    static inline double relative_humidity(const double air_temp, const int is_celsius, const double dewpoint) { return ::e6b_relative_humidity(air_temp, is_celsius, dewpoint); }
    static inline double gcdist(const double lat1, const double lon1, const double lat2, const double lon2, double * bearing) { return ::e6b_gcdist(lat1, lon1, lat2, lon2, bearing); }
    static inline int gcoffset(double * lat2, double * lon2, const double lat1, const double lon1, const double heading, const double dist) { return ::e6b_gcoffset(lat2, lon2, lat1, lon1, heading, dist); }
    static inline double fuel_weight(const double val_in_pounds, const double density) { return ::e6b_fuel_weight(val_in_pounds, density); }
    static inline double wind_correction_angle(const double true_course_radians, const double true_air_speed_knots, const double wind_direction_radians, const double wind_speed_knots, double * heading_radians, double * ground_speed_knots) { return ::e6b_wind_correction_angle(true_course_radians, true_air_speed_knots, wind_direction_radians, wind_speed_knots, heading_radians, ground_speed_knots); }
    static inline double wind_direction(const double heading_radians, const double course_radians, const double true_airspeed_knots, const double ground_speed_knots, double * wind_speed_knots) { return ::e6b_wind_direction(heading_radians, course_radians, true_airspeed_knots, ground_speed_knots, wind_speed_knots); }
    static inline int format_elapsed_time(const double elapsed_time_milliseconds, e6b_i64 * centuries, int * years, int * months, int * days, int * hours, int * minutes, int * seconds, int * milliseconds) { return ::e6b_format_elapsed_time(elapsed_time_milliseconds, centuries, years, months, days, hours, minutes, seconds, milliseconds); }
    static inline int format_elapsed_time_u64(const e6b_u64 elapsed_time_milliseconds, e6b_i64 * centuries, int * years, int * months, int * days, int * hours, int * minutes, int * seconds, int * milliseconds) { return ::e6b_format_elapsed_time_u64(elapsed_time_milliseconds, centuries, years, months, days, hours, minutes, seconds, milliseconds); }
    static inline int decode_metar(const char * buffer, e6b_metar * out) { return ::e6b_decode_metar(buffer, out); }
    static inline int ctos(const double x, const double y, const double z, double * lat, double * lon, double * r) { return ::e6b_ctos(x, y, z, lat, lon, r); }
    static inline int stoc(double * x, double * y, double * z, const double lat, const double lon, const double r) { return ::e6b_stoc(x, y, z, lat, lon, r); }
    static inline int stoce(double * x, double * y, double * z, const double lat, const double lon) { return ::e6b_stoce(x, y, z, lat, lon); }
    static inline int gcdist_interpolate(const double lat1, const double lon1, const double lat2, const double lon2, const double percent, double * lat3, double * lon3) { return ::e6b_gcdist_interpolate(lat1, lon1, lat2, lon2, percent, lat3, lon3); }
    static inline int midpoint(const double slat, const double slon, const double elat, const double elon, double * mlat, double * mlon) { return ::e6b_midpoint(slat, slon, elat, elon, mlat, mlon); }
    static inline double normalize_angle(const double value, const double minval, const double maxval) { return ::e6b_normalize_angle(value, minval, maxval); }
    static inline int get_wind_correction_angle(const double tas, const double crs, const double winddir, const double windspeed, double * wca, double * gs, double * hdg) { return ::e6b_get_wind_correction_angle(tas, crs, winddir, windspeed, wca, gs, hdg); }
    static inline double ang(const double dx, const double dy) { return ::e6b_ang(dx, dy); }
    static inline int c2p(const double dx, const double dy, const double dz, double * daz, double * del) { return ::e6b_c2p(dx, dy, dz, daz, del); }
    static inline int p2c(const double daz, const double del, double * dx, double * dy, double * dz) { return ::e6b_p2c(daz, del, dx, dy, dz); }
    static inline int get_sun_data(const double lat, const double lon, const int tzn, const int month, const int day, const int hour, const int min, double * azimuth, double * elevation) { return ::e6b_get_sun_data(lat, lon, tzn, month, day, hour, min, azimuth, elevation); }
    static inline double gcbearing(const double lat1, const double lon1, const double lat2, const double lon2) { return ::e6b_gcbearing(lat1, lon1, lat2, lon2); }
    static inline double pcorr_from_alt(const double alt_m) { return ::e6b_pcorr_from_alt(alt_m); }
    static inline double mach_from_tas_oat(const double oat_c, const double tas_kts) { return ::e6b_mach_from_tas_oat(oat_c, tas_kts); }
    static inline double tas_from_mach_oat(const double oat_c, const double mach) { return ::e6b_tas_from_mach_oat(oat_c, mach); }
    static inline double ias_from_mach(const double alt_m, const double mach) { return ::e6b_ias_from_mach(alt_m, mach); }
    static inline double mach_from_ias(const double alt_m, const double ias_kts) { return ::e6b_mach_from_ias(alt_m, ias_kts); }
    static inline int tas_to_gs(const double tas_kts, const double mag_var_rad, const double course_rad, const double wind_speed_kts, const double wind_dir_rad, double * wca_rad, double * gs_kts, double * mag_hdg_rad) { return ::e6b_tas_to_gs(tas_kts, mag_var_rad, course_rad, wind_speed_kts, wind_dir_rad, wca_rad, gs_kts, mag_hdg_rad); }
    static inline double isa_temp(const double alt_m) { return ::e6b_isa_temp(alt_m); }
    static inline double isa_deviation(const double alt_m, const double oat_c) { return ::e6b_isa_deviation(alt_m, oat_c); }
    static inline double pressure_altitude(const double field_elev_m, const double qnh_hpa) { return ::e6b_pressure_altitude(field_elev_m, qnh_hpa); }
    static inline double density_altitude(const double pa_m, const double oat_c, const double dewpoint_c) { return ::e6b_density_altitude(pa_m, oat_c, dewpoint_c); }
    static inline double true_altitude(const double ind_alt_m, const double station_elev_m, const double oat_c) { return ::e6b_true_altitude(ind_alt_m, station_elev_m, oat_c); }
    static inline double cloud_base(const double oat_c, const double dewpoint_c) { return ::e6b_cloud_base(oat_c, dewpoint_c); }
    static inline double freezing_level(const double alt_m, const double oat_c) { return ::e6b_freezing_level(alt_m, oat_c); }
    static inline double tat_from_sat_mach(const double sat_c, const double mach, const double recovery) { return ::e6b_tat_from_sat_mach(sat_c, mach, recovery); }
    static inline double sat_from_tat_mach(const double tat_c, const double mach, const double recovery) { return ::e6b_sat_from_tat_mach(tat_c, mach, recovery); }
    static inline double qfe_from_qnh(const double qnh_hpa, const double field_elev_m, const double oat_c) { return ::e6b_qfe_from_qnh(qnh_hpa, field_elev_m, oat_c); }
    static inline double qnh_from_qfe(const double qfe_hpa, const double field_elev_m, const double oat_c) { return ::e6b_qnh_from_qfe(qfe_hpa, field_elev_m, oat_c); }
    static inline int wind_components(const double runway_hdg_rad, const double wind_dir_rad, const double wind_speed_kts, double * headwind_kts, double * crosswind_kts) { return ::e6b_wind_components(runway_hdg_rad, wind_dir_rad, wind_speed_kts, headwind_kts, crosswind_kts); }
    static inline double flight_time(const double distance_in_nm, const double ground_speed_in_kts) { return ::e6b_flight_time(distance_in_nm, ground_speed_in_kts); }
    static inline int top_of_descent(const double start_alt_m, const double target_alt_m, const double gs_kts, const double descent_angle_rad, double * dist_nm, double * vs_mps, double * time_ms) { return ::e6b_top_of_descent(start_alt_m, target_alt_m, gs_kts, descent_angle_rad, dist_nm, vs_mps, time_ms); }
    static inline double climb_gradient_to_roc(const double gradient_pct, const double gs_kts) { return ::e6b_climb_gradient_to_roc(gradient_pct, gs_kts); }
    static inline int turn_performance(const double tas_kts, const double bank_rad, double * radius_m, double * rate_rad_s, double * load_factor) { return ::e6b_turn_performance(tas_kts, bank_rad, radius_m, rate_rad_s, load_factor); }
    static inline double standard_rate_bank(const double tas_kts) { return ::e6b_standard_rate_bank(tas_kts); }
    static inline int weight_and_balance(const double * weights, const double * arms, const size_t count, double * total_weight, double * cg_arm) { return ::e6b_weight_and_balance(weights, arms, count, total_weight, cg_arm); }
    static inline int cross_track_error(const double lat1, const double lon1, const double lat2, const double lon2, const double cur_lat, const double cur_lon, double * xte_m, double * atd_m) { return ::e6b_cross_track_error(lat1, lon1, lat2, lon2, cur_lat, cur_lon, xte_m, atd_m); }
    static inline int gc_intersection(const double lat1, const double lon1, const double brg1_rad, const double lat2, const double lon2, const double brg2_rad, double * ilat, double * ilon) { return ::e6b_gc_intersection(lat1, lon1, brg1_rad, lat2, lon2, brg2_rad, ilat, ilon); }
    static inline int equal_time_point(const double total_dist_nm, const double gs_out_kts, const double gs_back_kts, double * etp_dist_nm, double * etp_time_ms) { return ::e6b_equal_time_point(total_dist_nm, gs_out_kts, gs_back_kts, etp_dist_nm, etp_time_ms); }
    static inline int point_of_no_return(const double endurance_ms, const double gs_out_kts, const double gs_home_kts, double * pnr_dist_nm, double * pnr_time_ms) { return ::e6b_point_of_no_return(endurance_ms, gs_out_kts, gs_home_kts, pnr_dist_nm, pnr_time_ms); }
    static inline double radio_horizon(const double tx_alt_m, const double rx_alt_m) { return ::e6b_radio_horizon(tx_alt_m, rx_alt_m); }
    static inline double slant_to_ground_dist(const double slant_dist_m, const double alt_diff_m) { return ::e6b_slant_to_ground_dist(slant_dist_m, alt_diff_m); }
    static inline int sunrise_sunset(const double lat, const double lon, const int tzn, const int month, const int day, double * sunrise_hr, double * sunset_hr, double * civil_dawn_hr, double * civil_dusk_hr) { return ::e6b_sunrise_sunset(lat, lon, tzn, month, day, sunrise_hr, sunset_hr, civil_dawn_hr, civil_dusk_hr); }
    static inline void aircraft_init(e6b_aircraft * aircraft) { ::e6b_aircraft_init(aircraft); }
    static inline int perf_cost_index_adjust(const double cost_index, const double base_mach, const double max_mach, double * eff_mach, double * ff_scale) { return ::e6b_perf_cost_index_adjust(cost_index, base_mach, max_mach, eff_mach, ff_scale); }
    static inline int perf_key_cmp(const void * a, const void * b, void * user_ctx) { return ::e6b_perf_key_cmp(a, b, user_ctx); }
    static inline multimap * perf_table_create() { return ::e6b_perf_table_create(); }
    static inline int perf_table_add(multimap * table, const e6b_perf_key * key, const e6b_perf_point * point) { return ::e6b_perf_table_add(table, key, point); }
    static inline int perf_interpolate(const multimap * table, const double flight_level, const double gross_weight_kg, const double cruise_mach, const double cost_index, const double wind_component_kts, const double isa_dev_c, double * tas_kts, double * gs_kts, double * fuel_flow_kgh, double * vs_fpm) { return ::e6b_perf_interpolate(table, flight_level, gross_weight_kg, cruise_mach, cost_index, wind_component_kts, isa_dev_c, tas_kts, gs_kts, fuel_flow_kgh, vs_fpm); }
    static inline double calc_flight_range(const e6b_aircraft * aircraft, const multimap * climb_table, const multimap * cruise_table, const multimap * descent_table, e6b_range_result * out_result) { return ::e6b_calc_flight_range(aircraft, climb_table, cruise_table, descent_table, out_result); }
    static inline unsigned long ymd_to_julian_day(const int year, const int month, const int day) { return ::e6b_ymd_to_julian_day(year, month, day); }
    static inline int calc_magvar(const double lat_deg, const double lon_deg, const double alt_m, const double decimal_year, const e6b_wmm_model model, e6b_magvar_result * out_result) { return ::e6b_calc_magvar(lat_deg, lon_deg, alt_m, decimal_year, model, out_result); }
    static inline int calc_magvar_ymd(const double lat_deg, const double lon_deg, const double alt_m, const int year, const int month, const int day, const e6b_wmm_model model, e6b_magvar_result * out_result) { return ::e6b_calc_magvar_ymd(lat_deg, lon_deg, alt_m, year, month, day, model, out_result); }
    static inline int calc_magvar_jd(const double lat_deg, const double lon_deg, const double alt_m, const unsigned long julian_day, const e6b_wmm_model model, e6b_magvar_result * out_result) { return ::e6b_calc_magvar_jd(lat_deg, lon_deg, alt_m, julian_day, model, out_result); }
    static inline double get_magvar(const double lat_deg, const double lon_deg, const double alt_m, const int year, const int month, const int day, const e6b_wmm_model model) { return ::e6b_get_magvar(lat_deg, lon_deg, alt_m, year, month, day, model); }
    static inline double get_magvar_now(const double lat_deg, const double lon_deg, const double alt_m, const e6b_wmm_model model) { return ::e6b_get_magvar_now(lat_deg, lon_deg, alt_m, model); }
};

// ===========================================================================
// Regex (regexp.h - 94 wrapped routines)
// ===========================================================================
class Regex {
private:
    dg_pcre2_code *handle_;
    bool owned_;

public:
    inline explicit Regex(dg_pcre2_code *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Regex() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_regfree(handle_);
            handle_ = nullptr;
        }
    }

    Regex(const Regex &) = delete;
    Regex &operator=(const Regex &) = delete;

    inline Regex(Regex &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Regex &operator=(Regex &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::dg_regfree(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dg_pcre2_code *raw() noexcept { return handle_; }
    inline const dg_pcre2_code *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dg_pcre2_code *release() noexcept {
        dg_pcre2_code *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dg_pcre2_code *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::dg_regfree(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dg_pcre2_general_context * general_context_create(void *(*private_malloc)(dg_pcre2_size, void *), void(*private_free)(void *, void *), void * memory_data) { return ::dg_pcre2_general_context_create(private_malloc, private_free, memory_data); }
    static inline dg_pcre2_general_context * general_context_copy(dg_pcre2_general_context * gcontext) { return ::dg_pcre2_general_context_copy(gcontext); }
    static inline void general_context_free(dg_pcre2_general_context * gcontext) { ::dg_pcre2_general_context_free(gcontext); }
    static inline dg_pcre2_compile_context * compile_context_create(dg_pcre2_general_context * gcontext) { return ::dg_pcre2_compile_context_create(gcontext); }
    static inline dg_pcre2_compile_context * compile_context_copy(dg_pcre2_compile_context * ccontext) { return ::dg_pcre2_compile_context_copy(ccontext); }
    static inline void compile_context_free(dg_pcre2_compile_context * ccontext) { ::dg_pcre2_compile_context_free(ccontext); }
    static inline int set_newline(dg_pcre2_compile_context * ccontext, dg_pcre2_uint32 value) { return ::dg_pcre2_set_newline(ccontext, value); }
    static inline int set_parens_nest_limit(dg_pcre2_compile_context * ccontext, dg_pcre2_uint32 value) { return ::dg_pcre2_set_parens_nest_limit(ccontext, value); }
    static inline dg_pcre2_match_context * match_context_create(dg_pcre2_general_context * gcontext) { return ::dg_pcre2_match_context_create(gcontext); }
    static inline dg_pcre2_match_context * match_context_copy(dg_pcre2_match_context * mcontext) { return ::dg_pcre2_match_context_copy(mcontext); }
    static inline void match_context_free(dg_pcre2_match_context * mcontext) { ::dg_pcre2_match_context_free(mcontext); }
    static inline int set_match_limit(dg_pcre2_match_context * mcontext, dg_pcre2_uint32 value) { return ::dg_pcre2_set_match_limit(mcontext, value); }
    static inline int set_depth_limit(dg_pcre2_match_context * mcontext, dg_pcre2_uint32 value) { return ::dg_pcre2_set_depth_limit(mcontext, value); }
    static inline dg_pcre2_code * compile(dg_pcre2_sptr pattern, dg_pcre2_size length, dg_pcre2_uint32 options, int * errorcode, dg_pcre2_size * erroroffset, dg_pcre2_compile_context * ccontext) { return ::dg_pcre2_compile(pattern, length, options, errorcode, erroroffset, ccontext); }
    inline dg_pcre2_code * code_copy() const { return ::dg_pcre2_code_copy(handle_); }
    inline void code_free() { if (handle_ != nullptr) { ::dg_pcre2_code_free(handle_); handle_ = nullptr; owned_ = false; } }
    inline int pattern_info(dg_pcre2_uint32 what, void * where) const { return ::dg_pcre2_pattern_info(handle_, what, where); }
    static inline dg_pcre2_match_data * match_data_create(dg_pcre2_uint32 ovecsize, dg_pcre2_general_context * gcontext) { return ::dg_pcre2_match_data_create(ovecsize, gcontext); }
    inline dg_pcre2_match_data * match_data_create_from_pattern(dg_pcre2_general_context * gcontext) const { return ::dg_pcre2_match_data_create_from_pattern(handle_, gcontext); }
    static inline void match_data_free(dg_pcre2_match_data * match_data) { ::dg_pcre2_match_data_free(match_data); }
    static inline dg_pcre2_size * get_ovector_pointer(dg_pcre2_match_data * match_data) { return ::dg_pcre2_get_ovector_pointer(match_data); }
    static inline dg_pcre2_uint32 get_ovector_count(dg_pcre2_match_data * match_data) { return ::dg_pcre2_get_ovector_count(match_data); }
    static inline dg_pcre2_size get_startchar(dg_pcre2_match_data * match_data) { return ::dg_pcre2_get_startchar(match_data); }
    inline int match(dg_pcre2_sptr subject, dg_pcre2_size length, dg_pcre2_size startoffset, dg_pcre2_uint32 options, dg_pcre2_match_data * match_data, dg_pcre2_match_context * mcontext) const { return ::dg_pcre2_match(handle_, subject, length, startoffset, options, match_data, mcontext); }
    inline int dfa_match(dg_pcre2_sptr subject, dg_pcre2_size length, dg_pcre2_size startoffset, dg_pcre2_uint32 options, dg_pcre2_match_data * match_data, dg_pcre2_match_context * mcontext, int * workspace, dg_pcre2_size wscount) const { return ::dg_pcre2_dfa_match(handle_, subject, length, startoffset, options, match_data, mcontext, workspace, wscount); }
    inline int substring_number_from_name(dg_pcre2_sptr name) const { return ::dg_pcre2_substring_number_from_name(handle_, name); }
    static inline int substring_length_bynumber(dg_pcre2_match_data * match_data, dg_pcre2_uint32 number, dg_pcre2_size * length) { return ::dg_pcre2_substring_length_bynumber(match_data, number, length); }
    static inline int substring_length_byname(dg_pcre2_match_data * match_data, dg_pcre2_sptr name, dg_pcre2_size * length) { return ::dg_pcre2_substring_length_byname(match_data, name, length); }
    static inline int substring_copy_bynumber(dg_pcre2_match_data * match_data, dg_pcre2_uint32 number, dg_pcre2_uchar * buffer, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_copy_bynumber(match_data, number, buffer, bufflen); }
    static inline int substring_copy_byname(dg_pcre2_match_data * match_data, dg_pcre2_sptr name, dg_pcre2_uchar * buffer, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_copy_byname(match_data, name, buffer, bufflen); }
    static inline int substring_get_bynumber(dg_pcre2_match_data * match_data, dg_pcre2_uint32 number, dg_pcre2_uchar ** bufferptr, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_get_bynumber(match_data, number, bufferptr, bufflen); }
    static inline int substring_get_byname(dg_pcre2_match_data * match_data, dg_pcre2_sptr name, dg_pcre2_uchar ** bufferptr, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_get_byname(match_data, name, bufferptr, bufflen); }
    static inline void substring_free(dg_pcre2_uchar * buffer) { ::dg_pcre2_substring_free(buffer); }
    inline int substitute(dg_pcre2_sptr subject, dg_pcre2_size length, dg_pcre2_size startoffset, dg_pcre2_uint32 options, dg_pcre2_match_data * match_data, dg_pcre2_match_context * mcontext, dg_pcre2_sptr replacement, dg_pcre2_size rlength, dg_pcre2_uchar * outputbuffer, dg_pcre2_size * outlengthptr) const { return ::dg_pcre2_substitute(handle_, subject, length, startoffset, options, match_data, mcontext, replacement, rlength, outputbuffer, outlengthptr); }
    static inline int get_error_message(int errorcode, dg_pcre2_uchar * buffer, dg_pcre2_size bufflen) { return ::dg_pcre2_get_error_message(errorcode, buffer, bufflen); }
    static inline int config(dg_pcre2_uint32 what, void * where) { return ::dg_pcre2_config(what, where); }
    static inline dg_pcre2_code * compile(const char * pattern, dg_pcre2_uint32 options, dg_regexp_error * err) { return ::dg_regcompile(pattern, options, err); }
    inline void free() { if (handle_ != nullptr) { ::dg_regfree(handle_); handle_ = nullptr; owned_ = false; } }
    inline int capture_count() const { return ::dg_regcapture_count(handle_); }
    inline int named_group(const char * name) const { return ::dg_regnamed_group(handle_, name); }
    inline void set_match_limit(unsigned long max_steps) { ::dg_regset_match_limit(handle_, max_steps); }
    inline void set_dfa_cache_limit(unsigned long max_states) { ::dg_regset_dfa_cache_limit(handle_, max_states); }
    inline int match_dfa(const char * subject, size_t len, size_t start_offset, dg_pcre2_uint32 exec_opts, size_t * out_start, size_t * out_end) const { return ::dg_regmatch_dfa(handle_, subject, len, start_offset, exec_opts, out_start, out_end); }
    inline int search(const char * subject, size_t len, size_t start_offset, dg_pcre2_uint32 exec_opts, dg_regexp_match * match) const { return ::dg_regsearch(handle_, subject, len, start_offset, exec_opts, match); }
    inline int search_cstr(const char * subject, dg_regexp_match * match) const { return ::dg_regsearch_cstr(handle_, subject, match); }
    inline int match_start(const char * subject, size_t len, dg_pcre2_uint32 exec_opts, dg_regexp_match * match) const { return ::dg_regmatch_start(handle_, subject, len, exec_opts, match); }
    inline int find_all(const char * subject, size_t len, dg_pcre2_uint32 exec_opts, dg_regexp_iter_fn cb, void * user_ctx) const { return ::dg_regfind_all(handle_, subject, len, exec_opts, cb, user_ctx); }
    static inline int group_slice(const dg_regexp_match * match, int group, const char * subject, const char ** out_ptr, size_t * out_len) { return ::dg_reggroup_slice(match, group, subject, out_ptr, out_len); }
    static inline int group_copy(const dg_regexp_match * match, int group, const char * subject, char * dst, size_t dst_size) { return ::dg_reggroup_copy(match, group, subject, dst, dst_size); }
    inline char * replace(const char * subject, size_t len, const char * replacement, int global, dg_pcre2_uint32 exec_opts, size_t * out_len) const { return ::dg_regreplace(handle_, subject, len, replacement, global, exec_opts, out_len); }
    inline char * replace_cb(const char * subject, size_t len, dg_regexp_replace_fn cb, void * user_ctx, int global, dg_pcre2_uint32 exec_opts, size_t * out_len) const { return ::dg_regreplace_cb(handle_, subject, len, cb, user_ctx, global, exec_opts, out_len); }
    inline char ** split(const char * subject, size_t len, size_t max_splits, dg_pcre2_uint32 exec_opts, size_t * out_count) const { return ::dg_regsplit(handle_, subject, len, max_splits, exec_opts, out_count); }
    static inline void split_free(char ** parts, size_t count) { ::dg_regsplit_free(parts, count); }
    static inline char * escape(const char * literal, size_t len, size_t * out_len) { return ::dg_regescape(literal, len, out_len); }
    static inline void strfree(char * str) { ::dg_regstrfree(str); }
    static inline int utf8_validate(const unsigned char * src, size_t len, size_t * err_offset) { return ::dg_utf8_validate(src, len, err_offset); }
    static inline int utf16_validate(const dg_pcre2_uchar16 * src, size_t len, size_t * err_offset) { return ::dg_utf16_validate(src, len, err_offset); }
    static inline int utf8_decode_one(const unsigned char * src, size_t len, dg_pcre2_uint32 * out_cp) { return ::dg_utf8_decode_one(src, len, out_cp); }
    static inline int utf8_encode_one(dg_pcre2_uint32 cp, unsigned char * dst) { return ::dg_utf8_encode_one(cp, dst); }
    static inline int utf16_decode_one(const dg_pcre2_uchar16 * src, size_t len, dg_pcre2_uint32 * out_cp) { return ::dg_utf16_decode_one(src, len, out_cp); }
    static inline int utf16_encode_one(dg_pcre2_uint32 cp, dg_pcre2_uchar16 * dst) { return ::dg_utf16_encode_one(cp, dst); }
    static inline int utf8_to_utf16(const unsigned char * src, size_t src_len, dg_pcre2_uchar16 * dst, size_t * dst_len, dg_pcre2_uint32 flags) { return ::dg_utf8_to_utf16(src, src_len, dst, dst_len, flags); }
    static inline int utf16_to_utf8(const dg_pcre2_uchar16 * src, size_t src_len, unsigned char * dst, size_t * dst_len, dg_pcre2_uint32 flags) { return ::dg_utf16_to_utf8(src, src_len, dst, dst_len, flags); }
    static inline int utf8_to_utf32(const unsigned char * src, size_t src_len, dg_pcre2_uchar32 * dst, size_t * dst_len, dg_pcre2_uint32 flags) { return ::dg_utf8_to_utf32(src, src_len, dst, dst_len, flags); }
    static inline int utf32_to_utf8(const dg_pcre2_uchar32 * src, size_t src_len, unsigned char * dst, size_t * dst_len, dg_pcre2_uint32 flags) { return ::dg_utf32_to_utf8(src, src_len, dst, dst_len, flags); }
    static inline int utf16_to_utf32(const dg_pcre2_uchar16 * src, size_t src_len, dg_pcre2_uchar32 * dst, size_t * dst_len, dg_pcre2_uint32 flags) { return ::dg_utf16_to_utf32(src, src_len, dst, dst_len, flags); }
    static inline int utf32_to_utf16(const dg_pcre2_uchar32 * src, size_t src_len, dg_pcre2_uchar16 * dst, size_t * dst_len, dg_pcre2_uint32 flags) { return ::dg_utf32_to_utf16(src, src_len, dst, dst_len, flags); }
    static inline dg_pcre2_uchar16 * utf8_to_utf16_alloc(const unsigned char * src, size_t src_len, size_t * out_len, dg_pcre2_uint32 flags) { return ::dg_utf8_to_utf16_alloc(src, src_len, out_len, flags); }
    static inline unsigned char * utf16_to_utf8_alloc(const dg_pcre2_uchar16 * src, size_t src_len, size_t * out_len, dg_pcre2_uint32 flags) { return ::dg_utf16_to_utf8_alloc(src, src_len, out_len, flags); }
    static inline wchar_t * utf8_to_wstr_alloc(const char * src, size_t src_len, size_t * out_len, dg_pcre2_uint32 flags) { return ::dg_utf8_to_wstr_alloc(src, src_len, out_len, flags); }
    static inline char * wstr_to_utf8_alloc(const wchar_t * src, size_t src_len, size_t * out_len, dg_pcre2_uint32 flags) { return ::dg_wstr_to_utf8_alloc(src, src_len, out_len, flags); }
    static inline void utf16_swap_endian(dg_pcre2_uchar16 * buf, size_t len) { ::dg_utf16_swap_endian(buf, len); }
    static inline void utf_free(void * ptr) { ::dg_utf_free(ptr); }
    static inline dg_pcre2_code_16 * compile_16(dg_pcre2_sptr16 pattern, dg_pcre2_size length, dg_pcre2_uint32 options, int * errorcode, dg_pcre2_size * erroroffset, dg_pcre2_compile_context * ccontext) { return ::dg_pcre2_compile_16(pattern, length, options, errorcode, erroroffset, ccontext); }
    static inline dg_pcre2_code_16 * code_copy_16(const dg_pcre2_code_16 * code) { return ::dg_pcre2_code_copy_16(code); }
    static inline void code_free_16(dg_pcre2_code_16 * code) { ::dg_pcre2_code_free_16(code); }
    static inline int pattern_info_16(const dg_pcre2_code_16 * code, dg_pcre2_uint32 what, void * where) { return ::dg_pcre2_pattern_info_16(code, what, where); }
    static inline dg_pcre2_match_data_16 * match_data_create_16(dg_pcre2_uint32 ovecsize, dg_pcre2_general_context * gcontext) { return ::dg_pcre2_match_data_create_16(ovecsize, gcontext); }
    static inline dg_pcre2_match_data_16 * match_data_create_from_pattern_16(const dg_pcre2_code_16 * code, dg_pcre2_general_context * gcontext) { return ::dg_pcre2_match_data_create_from_pattern_16(code, gcontext); }
    static inline void match_data_free_16(dg_pcre2_match_data_16 * match_data) { ::dg_pcre2_match_data_free_16(match_data); }
    static inline dg_pcre2_size * get_ovector_pointer_16(dg_pcre2_match_data_16 * match_data) { return ::dg_pcre2_get_ovector_pointer_16(match_data); }
    static inline dg_pcre2_uint32 get_ovector_count_16(dg_pcre2_match_data_16 * match_data) { return ::dg_pcre2_get_ovector_count_16(match_data); }
    static inline dg_pcre2_size get_startchar_16(dg_pcre2_match_data_16 * match_data) { return ::dg_pcre2_get_startchar_16(match_data); }
    static inline int match_16(const dg_pcre2_code_16 * code, dg_pcre2_sptr16 subject, dg_pcre2_size length, dg_pcre2_size startoffset, dg_pcre2_uint32 options, dg_pcre2_match_data_16 * match_data, dg_pcre2_match_context * mcontext) { return ::dg_pcre2_match_16(code, subject, length, startoffset, options, match_data, mcontext); }
    static inline int substring_number_from_name_16(const dg_pcre2_code_16 * code, dg_pcre2_sptr16 name) { return ::dg_pcre2_substring_number_from_name_16(code, name); }
    static inline int substring_length_bynumber_16(dg_pcre2_match_data_16 * match_data, dg_pcre2_uint32 number, dg_pcre2_size * length) { return ::dg_pcre2_substring_length_bynumber_16(match_data, number, length); }
    static inline int substring_length_byname_16(dg_pcre2_match_data_16 * match_data, dg_pcre2_sptr16 name, dg_pcre2_size * length) { return ::dg_pcre2_substring_length_byname_16(match_data, name, length); }
    static inline int substring_copy_bynumber_16(dg_pcre2_match_data_16 * match_data, dg_pcre2_uint32 number, dg_pcre2_uchar16 * buffer, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_copy_bynumber_16(match_data, number, buffer, bufflen); }
    static inline int substring_copy_byname_16(dg_pcre2_match_data_16 * match_data, dg_pcre2_sptr16 name, dg_pcre2_uchar16 * buffer, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_copy_byname_16(match_data, name, buffer, bufflen); }
    static inline int substring_get_bynumber_16(dg_pcre2_match_data_16 * match_data, dg_pcre2_uint32 number, dg_pcre2_uchar16 ** bufferptr, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_get_bynumber_16(match_data, number, bufferptr, bufflen); }
    static inline int substring_get_byname_16(dg_pcre2_match_data_16 * match_data, dg_pcre2_sptr16 name, dg_pcre2_uchar16 ** bufferptr, dg_pcre2_size * bufflen) { return ::dg_pcre2_substring_get_byname_16(match_data, name, bufferptr, bufflen); }
    static inline void substring_free_16(dg_pcre2_uchar16 * buffer) { ::dg_pcre2_substring_free_16(buffer); }
    static inline int substitute_16(const dg_pcre2_code_16 * code, dg_pcre2_sptr16 subject, dg_pcre2_size length, dg_pcre2_size startoffset, dg_pcre2_uint32 options, dg_pcre2_match_data_16 * match_data, dg_pcre2_match_context * mcontext, dg_pcre2_sptr16 replacement, dg_pcre2_size rlength, dg_pcre2_uchar16 * outputbuffer, dg_pcre2_size * outlengthptr) { return ::dg_pcre2_substitute_16(code, subject, length, startoffset, options, match_data, mcontext, replacement, rlength, outputbuffer, outlengthptr); }
    static inline int get_error_message_16(int errorcode, dg_pcre2_uchar16 * buffer, dg_pcre2_size bufflen) { return ::dg_pcre2_get_error_message_16(errorcode, buffer, bufflen); }
};

// ===========================================================================
// Json (json.h - 20 wrapped routines)
// ===========================================================================
class Json {
private:
    dom_tree *handle_;
    bool owned_;

public:
    inline explicit Json(dom_tree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Json() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::json_kill(handle_);
            handle_ = nullptr;
        }
    }

    Json(const Json &) = delete;
    Json &operator=(const Json &) = delete;

    inline Json(Json &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Json &operator=(Json &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::json_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dom_tree *raw() noexcept { return handle_; }
    inline const dom_tree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dom_tree *release() noexcept {
        dom_tree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dom_tree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::json_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int sax_parse_str(const char * src, size_t len, const json_sax_callbacks * cb, void * user_ctx, int encoding) { return ::json_sax_parse_str(src, len, cb, user_ctx, encoding); }
    static inline int sax_parse_stream(FILE * fp, const json_sax_callbacks * cb, void * user_ctx, int encoding) { return ::json_sax_parse_stream(fp, cb, user_ctx, encoding); }
    static inline int sax_parse_file(const char * filename, const wchar_t * wfilename, const json_sax_callbacks * cb, void * user_ctx, int encoding) { return ::json_sax_parse_file(filename, wfilename, cb, user_ctx, encoding); }
    static inline dom_tree * parse_str(const char * src, size_t len, int encoding, json_error * err) { return ::json_parse_str(src, len, encoding, err); }
    static inline dom_tree * parse_stream(FILE * fp, int encoding, json_error * err) { return ::json_parse_stream(fp, encoding, err); }
    static inline dom_tree * parse_file(const char * filename, const wchar_t * wfilename, int encoding, json_error * err) { return ::json_parse_file(filename, wfilename, encoding, err); }
    static inline void freenode(void * ptr) { ::json_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::json_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::json_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline json_node * root() const { return ::json_root(handle_); }
    static inline json_node * object_get(const json_node * obj, const char * key) { return ::json_object_get(obj, key); }
    static inline json_node * array_get(const json_node * arr, size_t index) { return ::json_array_get(arr, index); }
    static inline const char * get_cstr(const json_node * node, const char * fallback) { return ::json_get_cstr(node, fallback); }
    static inline double get_num(const json_node * node, double fallback) { return ::json_get_num(node, fallback); }
    static inline long get_int(const json_node * node, long fallback) { return ::json_get_int(node, fallback); }
    static inline int get_bool(const json_node * node, int fallback) { return ::json_get_bool(node, fallback); }
    inline int to_sbuf(sbuf * out, int pretty) const { return ::json_to_sbuf(handle_, out, pretty); }
    inline int dump(FILE * fp, int pretty) const { return ::json_dump(handle_, fp, pretty); }
    inline void dump_tree(FILE * fp) const { ::json_dump_tree(handle_, fp); }
    inline int dump_tofile(const char * astr, const wchar_t * wstr, int pretty) const { return ::json_dump_tofile(handle_, astr, wstr, pretty); }
};

// ===========================================================================
// Ini (ini.h - 37 wrapped routines)
// ===========================================================================
class Ini {
private:
    dom_tree *handle_;
    bool owned_;

public:
    inline explicit Ini(dom_tree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Ini() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::ini_kill(handle_);
            handle_ = nullptr;
        }
    }

    Ini(const Ini &) = delete;
    Ini &operator=(const Ini &) = delete;

    inline Ini(Ini &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Ini &operator=(Ini &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::ini_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dom_tree *raw() noexcept { return handle_; }
    inline const dom_tree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dom_tree *release() noexcept {
        dom_tree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dom_tree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::ini_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dom_tree * create() { return ::ini_create(); }
    static inline dom_tree * parse_str(const char * src, size_t len, ini_error * err) { return ::ini_parse_str(src, len, err); }
    static inline dom_tree * parse_stream(FILE * fp, ini_error * err) { return ::ini_parse_stream(fp, err); }
    static inline dom_tree * parse_file(const char * filename, const wchar_t * wfilename, ini_error * err) { return ::ini_parse_file(filename, wfilename, err); }
    inline int to_sbuf(sbuf * out, int crlf) const { return ::ini_to_sbuf(handle_, out, crlf); }
    inline int save_stream(FILE * fp, int crlf) const { return ::ini_save_stream(handle_, fp, crlf); }
    inline int save_file(const char * filename, const wchar_t * wfilename, int crlf) const { return ::ini_save_file(handle_, filename, wfilename, crlf); }
    static inline void freenode(void * ptr) { ::ini_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::ini_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::ini_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline void dump_tree(FILE * fp) const { ::ini_dump_tree(handle_, fp); }
    inline ini_node * find_section(const char * section) const { return ::ini_find_section(handle_, section); }
    inline ini_node * ensure_section(const char * section) { return ::ini_ensure_section(handle_, section); }
    inline ini_node * find_entry(const char * section, const char * key) const { return ::ini_find_entry(handle_, section, key); }
    inline int delete_key(const char * section, const char * key) { return ::ini_delete_key(handle_, section, key); }
    inline int delete_section(const char * section) { return ::ini_delete_section(handle_, section); }
    inline ini_node * add_comment(const char * section, const char * comment, char comment_char) { return ::ini_add_comment(handle_, section, comment, comment_char); }
    inline ini_node * insert_comment_before(ini_node * target, const char * comment, char comment_char) { return ::ini_insert_comment_before(handle_, target, comment, comment_char); }
    static inline int set_inline_comment(ini_node * node, const char * comment, char comment_char) { return ::ini_set_inline_comment(node, comment, comment_char); }
    inline const char * get_str(const char * section, const char * key, const char * fallback) const { return ::ini_get_str(handle_, section, key, fallback); }
    inline long get_int(const char * section, const char * key, long fallback) const { return ::ini_get_int(handle_, section, key, fallback); }
    inline double get_double(const char * section, const char * key, double fallback) const { return ::ini_get_double(handle_, section, key, fallback); }
    inline int get_bool(const char * section, const char * key, int fallback) const { return ::ini_get_bool(handle_, section, key, fallback); }
    inline ini_node * set_str(const char * section, const char * key, const char * value) { return ::ini_set_str(handle_, section, key, value); }
    inline ini_node * set_int(const char * section, const char * key, long value) { return ::ini_set_int(handle_, section, key, value); }
    inline ini_node * set_double(const char * section, const char * key, double value) { return ::ini_set_double(handle_, section, key, value); }
    inline ini_node * set_bool(const char * section, const char * key, int value) { return ::ini_set_bool(handle_, section, key, value); }
    inline ini_node * set_hex(const char * section, const char * key, const void * data, size_t len, int uppercase) { return ::ini_set_hex(handle_, section, key, data, len, uppercase); }
    inline int get_hex(const char * section, const char * key, void * out_buf, size_t max_len, size_t * out_len) const { return ::ini_get_hex(handle_, section, key, out_buf, max_len, out_len); }
    inline int get_hex_sbuf(const char * section, const char * key, sbuf * out_bin) const { return ::ini_get_hex_sbuf(handle_, section, key, out_bin); }
    inline ini_node * set_base64(const char * section, const char * key, const void * data, size_t len) { return ::ini_set_base64(handle_, section, key, data, len); }
    inline int get_base64(const char * section, const char * key, void * out_buf, size_t max_len, size_t * out_len) const { return ::ini_get_base64(handle_, section, key, out_buf, max_len, out_len); }
    inline int get_base64_sbuf(const char * section, const char * key, sbuf * out_bin) const { return ::ini_get_base64_sbuf(handle_, section, key, out_bin); }
    static inline int encode_hex(const void * data, size_t len, int uppercase, sbuf * out) { return ::ini_encode_hex(data, len, uppercase, out); }
    static inline int decode_hex(const char * hex_str, size_t hex_len, sbuf * out_bin) { return ::ini_decode_hex(hex_str, hex_len, out_bin); }
    static inline int encode_base64(const void * data, size_t len, sbuf * out) { return ::ini_encode_base64(data, len, out); }
    static inline int decode_base64(const char * b64_str, size_t b64_len, sbuf * out_bin) { return ::ini_decode_base64(b64_str, b64_len, out_bin); }
};

// ===========================================================================
// Xml (xml.h - 31 wrapped routines)
// ===========================================================================
class Xml {
private:
    dom_tree *handle_;
    bool owned_;

public:
    inline explicit Xml(dom_tree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Xml() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::xml_kill(handle_);
            handle_ = nullptr;
        }
    }

    Xml(const Xml &) = delete;
    Xml &operator=(const Xml &) = delete;

    inline Xml(Xml &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Xml &operator=(Xml &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::xml_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dom_tree *raw() noexcept { return handle_; }
    inline const dom_tree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dom_tree *release() noexcept {
        dom_tree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dom_tree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::xml_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int sax_parse_str(const char * src, size_t len, const xml_sax_callbacks * cb, void * user_ctx, int encoding, int options) { return ::xml_sax_parse_str(src, len, cb, user_ctx, encoding, options); }
    static inline int sax_parse_stream(FILE * fp, const xml_sax_callbacks * cb, void * user_ctx, int encoding, int options) { return ::xml_sax_parse_stream(fp, cb, user_ctx, encoding, options); }
    static inline int sax_parse_file(const char * filename, const xml_sax_callbacks * cb, void * user_ctx, int encoding, int options) { return ::xml_sax_parse_file(filename, cb, user_ctx, encoding, options); }
    static inline dom_tree * parse_str(const char * src, size_t len, int encoding, int options, xml_error * err) { return ::xml_parse_str(src, len, encoding, options, err); }
    static inline dom_tree * parse_stream(FILE * fp, int encoding, int options, xml_error * err) { return ::xml_parse_stream(fp, encoding, options, err); }
    static inline dom_tree * parse_file(const char * filename, int encoding, int options, xml_error * err) { return ::xml_parse_file(filename, encoding, options, err); }
    static inline xml_node * new_element(const char * name) { return ::xml_new_element(name); }
    static inline xml_node * new_attr(const char * name, const char * value) { return ::xml_new_attr(name, value); }
    static inline xml_node * new_text(const char * text) { return ::xml_new_text(text); }
    static inline xml_node * new_cdata(const char * data) { return ::xml_new_cdata(data); }
    static inline xml_node * new_comment(const char * text) { return ::xml_new_comment(text); }
    static inline xml_node * new_pi(const char * target, const char * data) { return ::xml_new_pi(target, data); }
    static inline void freenode(void * ptr) { ::xml_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::xml_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::xml_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline xml_node * root() const { return ::xml_root(handle_); }
    static inline xml_node * first_attr(const xml_node * elem) { return ::xml_first_attr(elem); }
    static inline xml_node * next_attr(const xml_node * attr) { return ::xml_next_attr(attr); }
    static inline xml_node * get_attr(const xml_node * elem, const char * name) { return ::xml_get_attr(elem, name); }
    static inline const char * get_attr_cstr(const xml_node * elem, const char * name, const char * fallback) { return ::xml_get_attr_cstr(elem, name, fallback); }
    inline xml_node * set_attr(xml_node * elem, const char * name, const char * value) { return ::xml_set_attr(handle_, elem, name, value); }
    inline int remove_attr(xml_node * elem, const char * name) { return ::xml_remove_attr(handle_, elem, name); }
    static inline xml_node * first_child_elem(const xml_node * parent) { return ::xml_first_child_elem(parent); }
    static inline xml_node * next_sibling_elem(const xml_node * elem) { return ::xml_next_sibling_elem(elem); }
    static inline xml_node * find_elem(const xml_node * parent, const char * tag_name) { return ::xml_find_elem(parent, tag_name); }
    static inline int elem_text(const xml_node * elem, sbuf * out) { return ::xml_elem_text(elem, out); }
    static inline const char * elem_text_cstr(const xml_node * elem, const char * fallback) { return ::xml_elem_text_cstr(elem, fallback); }
    inline int to_sbuf(sbuf * out, int pretty) const { return ::xml_to_sbuf(handle_, out, pretty); }
    inline int dump(FILE * fp, int pretty) const { return ::xml_dump(handle_, fp, pretty); }
    inline void dump_tree(FILE * fp) const { ::xml_dump_tree(handle_, fp); }
    inline int dump_tofile(const char * filename, const wchar_t * wfilename, int pretty) const { return ::xml_dump_tofile(handle_, filename, wfilename, pretty); }
};

// ===========================================================================
// Html (html.h - 67 wrapped routines)
// ===========================================================================
class Html {
private:
    html_doc *handle_;
    bool owned_;

public:
    inline explicit Html(html_doc *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Html() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::html_kill(handle_);
            handle_ = nullptr;
        }
    }

    Html(const Html &) = delete;
    Html &operator=(const Html &) = delete;

    inline Html(Html &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Html &operator=(Html &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::html_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline html_doc *raw() noexcept { return handle_; }
    inline const html_doc *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline html_doc *release() noexcept {
        html_doc *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(html_doc *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::html_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int sax_parse_str(const char * src, size_t len, const html_sax_callbacks * cb, void * user_ctx, int options) { return ::html_sax_parse_str(src, len, cb, user_ctx, options); }
    static inline int sax_parse_stream(FILE * fp, const html_sax_callbacks * cb, void * user_ctx, int options) { return ::html_sax_parse_stream(fp, cb, user_ctx, options); }
    static inline int sax_parse_file(const char * filename, const html_sax_callbacks * cb, void * user_ctx, int options) { return ::html_sax_parse_file(filename, cb, user_ctx, options); }
    static inline int sax_extract_links(const char * src, size_t len, html_res_visit_fn on_res, void * user_ctx) { return ::html_sax_extract_links(src, len, on_res, user_ctx); }
    static inline int sax_extract_images(const char * src, size_t len, html_res_visit_fn on_res, void * user_ctx) { return ::html_sax_extract_images(src, len, on_res, user_ctx); }
    static inline int sax_extract_stylesheets(const char * src, size_t len, html_res_visit_fn on_res, void * user_ctx) { return ::html_sax_extract_stylesheets(src, len, on_res, user_ctx); }
    static inline html_doc * parse_str(const char * src, size_t len, const char * base_url, int options, html_error * err) { return ::html_parse_str(src, len, base_url, options, err); }
    static inline html_doc * parse_stream(FILE * fp, const char * base_url, int options, html_error * err) { return ::html_parse_stream(fp, base_url, options, err); }
    static inline html_doc * parse_file(const char * filename, const char * base_url, int options, html_error * err) { return ::html_parse_file(filename, base_url, options, err); }
    static inline void freenode(void * ptr) { ::html_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::html_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::html_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline const html_resource * doc_links() const { return ::html_doc_links(handle_); }
    inline const html_resource * doc_images() const { return ::html_doc_images(handle_); }
    inline const html_resource * doc_stylesheets() const { return ::html_doc_stylesheets(handle_); }
    inline const html_resource * doc_scripts() const { return ::html_doc_scripts(handle_); }
    inline const html_resource * doc_all_resources() const { return ::html_doc_all_resources(handle_); }
    inline int doc_refresh_resources(const char * base_url) { return ::html_doc_refresh_resources(handle_, base_url); }
    static inline html_node * new_element(const char * tag) { return ::html_new_element(tag); }
    static inline html_node * new_attr(const char * name, const char * value) { return ::html_new_attr(name, value); }
    static inline html_node * new_text(const char * text) { return ::html_new_text(text); }
    static inline html_node * new_comment(const char * comment) { return ::html_new_comment(comment); }
    inline html_node * root() const { return ::html_root(handle_); }
    inline html_node * get_element_by_id(const char * id) const { return ::html_get_element_by_id(handle_, id); }
    static inline html_node * first_attr(const html_node * elem) { return ::html_first_attr(elem); }
    static inline html_node * next_attr(const html_node * attr) { return ::html_next_attr(attr); }
    static inline html_node * get_attr(const html_node * elem, const char * name) { return ::html_get_attr(elem, name); }
    static inline const char * get_attr_cstr(const html_node * elem, const char * name, const char * fallback) { return ::html_get_attr_cstr(elem, name, fallback); }
    inline html_node * set_attr(html_node * elem, const char * name, const char * value) { return ::html_set_attr(handle_, elem, name, value); }
    inline int remove_attr(html_node * elem, const char * name) { return ::html_remove_attr(handle_, elem, name); }
    static inline html_node * first_child_elem(const html_node * parent) { return ::html_first_child_elem(parent); }
    static inline html_node * next_sibling_elem(const html_node * elem) { return ::html_next_sibling_elem(elem); }
    static inline html_node * find_elem(const html_node * subtree_root, const char * tag_name) { return ::html_find_elem(subtree_root, tag_name); }
    static inline int inner_text(const html_node * elem, sbuf * out) { return ::html_inner_text(elem, out); }
    static inline const char * script_get_code(const html_node * script_elem) { return ::html_script_get_code(script_elem); }
    inline int script_set_code(html_node * script_elem, const char * js_code) { return ::html_script_set_code(handle_, script_elem, js_code); }
    inline int doc_get_all_js(sbuf * out, const char * separator) const { return ::html_doc_get_all_js(handle_, out, separator); }
    static inline const char * style_get_code(const html_node * style_elem) { return ::html_style_get_code(style_elem); }
    inline int style_set_code(html_node * style_elem, const char * css_code) { return ::html_style_set_code(handle_, style_elem, css_code); }
    inline int to_sbuf(sbuf * out, int pretty) const { return ::html_to_sbuf(handle_, out, pretty); }
    inline int save_file(const char * filename, int pretty) const { return ::html_save_file(handle_, filename, pretty); }
    inline void dump_tree(FILE * fp) const { ::html_dump_tree(handle_, fp); }
    static inline html_uri * uri_init() { return ::html_uri_init(); }
    static inline void uri_clear(html_uri * uri) { ::html_uri_clear(uri); }
    static inline void uri_kill(html_uri * uri) { ::html_uri_kill(uri); }
    static inline int uri_parse(html_uri * uri, const char * str) { return ::html_uri_parse(uri, str); }
    static inline int uri_compose(const html_uri * uri, sbuf * out, int include_fragment) { return ::html_uri_compose(uri, out, include_fragment); }
    static inline int uri_resolve(const html_uri * base, const html_uri * rel, html_uri * out) { return ::html_uri_resolve(base, rel, out); }
    static inline int uri_resolve_str(const char * base_url, const char * rel_url, sbuf * out_url) { return ::html_uri_resolve_str(base_url, rel_url, out_url); }
    static inline int uri_normalize(html_uri * uri) { return ::html_uri_normalize(uri); }
    static inline int uri_encode(const char * str, size_t len, sbuf * out, int encode_slash) { return ::html_uri_encode(str, len, out, encode_slash); }
    static inline int uri_decode(const char * str, size_t len, sbuf * out) { return ::html_uri_decode(str, len, out); }
    static inline int uri_get_query_param(const html_uri * uri, const char * key, sbuf * out_val) { return ::html_uri_get_query_param(uri, key, out_val); }
    static inline int uri_set_query_param(html_uri * uri, const char * key, const char * val) { return ::html_uri_set_query_param(uri, key, val); }
    static inline int uri_remove_query_param(html_uri * uri, const char * key) { return ::html_uri_remove_query_param(uri, key); }
    static inline int uri_is_fetchable(const html_uri * uri) { return ::html_uri_is_fetchable(uri); }
    static inline int uri_is_same_host(const html_uri * a, const html_uri * b) { return ::html_uri_is_same_host(a, b); }
    static inline int uri_is_same_domain(const html_uri * candidate, const char * domain) { return ::html_uri_is_same_domain(candidate, domain); }
    static inline int uri_is_in_scope(const html_uri * root_scope, const html_uri * target) { return ::html_uri_is_in_scope(root_scope, target); }
    static inline int uri_to_local_path(const html_uri * uri, const char * root_dir, const char * default_index, sbuf * out_path) { return ::html_uri_to_local_path(uri, root_dir, default_index, out_path); }
    static inline int uri_make_relative(const char * from_file, const char * to_file, sbuf * out_rel) { return ::html_uri_make_relative(from_file, to_file, out_rel); }
    static inline html_crawl_set * crawl_set_init() { return ::html_crawl_set_init(); }
    static inline void crawl_set_kill(html_crawl_set * cs) { ::html_crawl_set_kill(cs); }
    static inline int crawl_set_allow_type(html_crawl_set * cs, html_res_type type, int enabled) { return ::html_crawl_set_allow_type(cs, type, enabled); }
    static inline int crawl_set_is_type_allowed(const html_crawl_set * cs, html_res_type type) { return ::html_crawl_set_is_type_allowed(cs, type); }
    static inline int crawl_set_mark_visited(html_crawl_set * cs, const char * url) { return ::html_crawl_set_mark_visited(cs, url); }
    static inline int crawl_set_has_visited(const html_crawl_set * cs, const char * url) { return ::html_crawl_set_has_visited(cs, url); }
};

// ===========================================================================
// Css (css.h - 23 wrapped routines)
// ===========================================================================
class Css {
private:
    dom_tree *handle_;
    bool owned_;

public:
    inline explicit Css(dom_tree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Css() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::css_kill(handle_);
            handle_ = nullptr;
        }
    }

    Css(const Css &) = delete;
    Css &operator=(const Css &) = delete;

    inline Css(Css &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Css &operator=(Css &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::css_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dom_tree *raw() noexcept { return handle_; }
    inline const dom_tree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dom_tree *release() noexcept {
        dom_tree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dom_tree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::css_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dom_tree * parse_str(const char * src, size_t len, int options, css_error * err) { return ::css_parse_str(src, len, options, err); }
    static inline dom_tree * parse_stream(FILE * fp, int options, css_error * err) { return ::css_parse_stream(fp, options, err); }
    static inline dom_tree * parse_file(const char * filename, const wchar_t * wfilename, int options, css_error * err) { return ::css_parse_file(filename, wfilename, options, err); }
    static inline css_node * new_stylesheet() { return ::css_new_stylesheet(); }
    static inline css_node * new_rule(const char * selector) { return ::css_new_rule(selector); }
    static inline css_node * new_declaration(const char * prop, const char * value, int important) { return ::css_new_declaration(prop, value, important); }
    static inline css_node * new_at_rule(const char * name, const char * prelude, int is_block) { return ::css_new_at_rule(name, prelude, is_block); }
    static inline css_node * new_comment(const char * text) { return ::css_new_comment(text); }
    static inline void freenode(void * ptr) { ::css_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::css_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::css_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline css_node * root() const { return ::css_root(handle_); }
    static inline int selector_list_match(const char * selector_list, const char * single_selector) { return ::css_selector_list_match(selector_list, single_selector); }
    static inline css_node * find_rule(const css_node * scope, const char * selector) { return ::css_find_rule(scope, selector); }
    static inline css_node * find_at_rule(const css_node * scope, const char * name, const char * prelude_substr) { return ::css_find_at_rule(scope, name, prelude_substr); }
    static inline css_node * get_decl(const css_node * rule_or_at, const char * prop) { return ::css_get_decl(rule_or_at, prop); }
    static inline const char * get_prop(const css_node * rule_or_at, const char * prop, const char * fallback) { return ::css_get_prop(rule_or_at, prop, fallback); }
    inline css_node * set_prop(css_node * rule_or_at, const char * prop, const char * value, int important) { return ::css_set_prop(handle_, rule_or_at, prop, value, important); }
    inline int remove_prop(css_node * rule_or_at, const char * prop) { return ::css_remove_prop(handle_, rule_or_at, prop); }
    inline int to_sbuf(sbuf * out, int pretty) const { return ::css_to_sbuf(handle_, out, pretty); }
    inline int save_stream(FILE * fp, int pretty) const { return ::css_save_stream(handle_, fp, pretty); }
    inline int save_file(const char * filename, const wchar_t * wfilename, int pretty) const { return ::css_save_file(handle_, filename, wfilename, pretty); }
    inline void dump_tree(FILE * fp) const { ::css_dump_tree(handle_, fp); }
};

// ===========================================================================
// Csv (csv.h - 25 wrapped routines)
// ===========================================================================
class Csv {
private:
    csv_doc *handle_;
    bool owned_;

public:
    inline explicit Csv(csv_doc *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Csv() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::csv_doc_destroy(handle_);
            handle_ = nullptr;
        }
    }

    Csv(const Csv &) = delete;
    Csv &operator=(const Csv &) = delete;

    inline Csv(Csv &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Csv &operator=(Csv &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::csv_doc_destroy(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline csv_doc *raw() noexcept { return handle_; }
    inline const csv_doc *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline csv_doc *release() noexcept {
        csv_doc *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(csv_doc *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::csv_doc_destroy(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline void options_default(csv_options * opts) { ::csv_options_default(opts); }
    static inline int sax_parse_str(const char * data, size_t len, const csv_options * opts, const csv_sax_callbacks * cb, void * user_ctx, csv_error * err_out) { return ::csv_sax_parse_str(data, len, opts, cb, user_ctx, err_out); }
    static inline int sax_parse_stream(FILE * fp, const csv_options * opts, const csv_sax_callbacks * cb, void * user_ctx, csv_error * err_out) { return ::csv_sax_parse_stream(fp, opts, cb, user_ctx, err_out); }
    static inline int sax_parse_file(const char * path, const csv_options * opts, const csv_sax_callbacks * cb, void * user_ctx, csv_error * err_out) { return ::csv_sax_parse_file(path, opts, cb, user_ctx, err_out); }
    static inline csv_doc * doc_create(const csv_options * opts) { return ::csv_doc_create(opts); }
    static inline csv_doc * parse_str(const char * data, size_t len, const csv_options * opts, csv_error * err_out) { return ::csv_parse_str(data, len, opts, err_out); }
    static inline csv_doc * parse_stream(FILE * fp, const csv_options * opts, csv_error * err_out) { return ::csv_parse_stream(fp, opts, err_out); }
    static inline csv_doc * parse_file(const char * path, const csv_options * opts, csv_error * err_out) { return ::csv_parse_file(path, opts, err_out); }
    inline void doc_destroy() { if (handle_ != nullptr) { ::csv_doc_destroy(handle_); handle_ = nullptr; owned_ = false; } }
    inline size_t doc_row_count() const { return ::csv_doc_row_count(handle_); }
    inline size_t doc_col_count(size_t row_idx) const { return ::csv_doc_col_count(handle_, row_idx); }
    inline size_t doc_header_count() const { return ::csv_doc_header_count(handle_); }
    inline const char * doc_header(size_t col_idx) const { return ::csv_doc_header(handle_, col_idx); }
    inline int doc_col_index(const char * col_name) const { return ::csv_doc_col_index(handle_, col_name); }
    inline const char * doc_get(size_t row_idx, size_t col_idx) const { return ::csv_doc_get(handle_, row_idx, col_idx); }
    inline const char * doc_get_by_name(size_t row_idx, const char * col_name) const { return ::csv_doc_get_by_name(handle_, row_idx, col_name); }
    inline int doc_get_long(size_t row_idx, size_t col_idx, long * out_val) const { return ::csv_doc_get_long(handle_, row_idx, col_idx, out_val); }
    inline int doc_get_double(size_t row_idx, size_t col_idx, double * out_val) const { return ::csv_doc_get_double(handle_, row_idx, col_idx, out_val); }
    inline int doc_foreach_row(csv_row_visit visit, void * user_ctx) const { return ::csv_doc_foreach_row(handle_, visit, user_ctx); }
    inline int doc_set_headers(const char *const * names, size_t count) { return ::csv_doc_set_headers(handle_, names, count); }
    inline int doc_add_row(const char *const * fields, size_t count) { return ::csv_doc_add_row(handle_, fields, count); }
    inline int doc_set_cell(size_t row_idx, size_t col_idx, const char * val) { return ::csv_doc_set_cell(handle_, row_idx, col_idx, val); }
    inline int doc_remove_row(size_t row_idx) { return ::csv_doc_remove_row(handle_, row_idx); }
    inline int to_sbuf(sbuf * out, int quote_all) const { return ::csv_to_sbuf(handle_, out, quote_all); }
    inline int save_file(const char * path, int quote_all) const { return ::csv_save_file(handle_, path, quote_all); }
};

// ===========================================================================
// Netrc (netrc.h - 30 wrapped routines)
// ===========================================================================
class Netrc {
private:
    dom_tree *handle_;
    bool owned_;

public:
    inline explicit Netrc(dom_tree *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~Netrc() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::netrc_kill(handle_);
            handle_ = nullptr;
        }
    }

    Netrc(const Netrc &) = delete;
    Netrc &operator=(const Netrc &) = delete;

    inline Netrc(Netrc &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline Netrc &operator=(Netrc &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::netrc_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline dom_tree *raw() noexcept { return handle_; }
    inline const dom_tree *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline dom_tree *release() noexcept {
        dom_tree *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(dom_tree *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::netrc_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline dom_tree * parse_str(const char * src, size_t len, int options, netrc_error * err) { return ::netrc_parse_str(src, len, options, err); }
    static inline dom_tree * parse_stream(FILE * fp, int options, netrc_error * err) { return ::netrc_parse_stream(fp, options, err); }
    static inline dom_tree * parse_file(const char * filename, const wchar_t * wfilename, int options, netrc_error * err) { return ::netrc_parse_file(filename, wfilename, options, err); }
    static inline netrc_node * new_root() { return ::netrc_new_root(); }
    static inline netrc_node * new_machine(const char * hostname) { return ::netrc_new_machine(hostname); }
    static inline netrc_node * new_default() { return ::netrc_new_default(); }
    static inline netrc_node * new_field(netrc_type type, const char * value) { return ::netrc_new_field(type, value); }
    static inline netrc_node * new_macdef(const char * name, const char * body) { return ::netrc_new_macdef(name, body); }
    static inline netrc_node * new_comment(const char * text) { return ::netrc_new_comment(text); }
    static inline netrc_node * new_blank() { return ::netrc_new_blank(); }
    static inline void freenode(void * ptr) { ::netrc_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::netrc_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::netrc_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline netrc_node * root() const { return ::netrc_root(handle_); }
    inline netrc_node * find_machine(const char * hostname) const { return ::netrc_find_machine(handle_, hostname); }
    inline netrc_node * find_default() const { return ::netrc_find_default(handle_); }
    inline netrc_node * lookup(const char * hostname) const { return ::netrc_lookup(handle_, hostname); }
    static inline const char * get_login(const netrc_node * machine) { return ::netrc_get_login(machine); }
    static inline const char * get_password(const netrc_node * machine) { return ::netrc_get_password(machine); }
    static inline const char * get_account(const netrc_node * machine) { return ::netrc_get_account(machine); }
    static inline const char * get_macdef(const netrc_node * machine, const char * macro_name) { return ::netrc_get_macdef(machine, macro_name); }
    inline int get_credentials(const char * hostname, const char ** out_login, const char ** out_password, const char ** out_account) const { return ::netrc_get_credentials(handle_, hostname, out_login, out_password, out_account); }
    inline int set_field(netrc_node * machine, netrc_type type, const char * value) { return ::netrc_set_field(handle_, machine, type, value); }
    inline netrc_node * set_machine(const char * hostname, const char * login, const char * password, const char * account) { return ::netrc_set_machine(handle_, hostname, login, password, account); }
    inline netrc_node * set_default(const char * login, const char * password, const char * account) { return ::netrc_set_default(handle_, login, password, account); }
    inline int remove_machine(const char * hostname) { return ::netrc_remove_machine(handle_, hostname); }
    inline int to_sbuf(sbuf * out) const { return ::netrc_to_sbuf(handle_, out); }
    inline int save_stream(FILE * fp) const { return ::netrc_save_stream(handle_, fp); }
    inline int save_file(const char * filename, const wchar_t * wfilename) const { return ::netrc_save_file(handle_, filename, wfilename); }
    inline void dump_tree(FILE * fp, int mask_secrets) const { ::netrc_dump_tree(handle_, fp, mask_secrets); }
};

// ===========================================================================
// HttpdConf (httpconf.h - 23 wrapped routines)
// ===========================================================================
class HttpdConf {
private:
    httpd_conf *handle_;
    bool owned_;

public:
    inline explicit HttpdConf(httpd_conf *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~HttpdConf() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::httpd_kill(handle_);
            handle_ = nullptr;
        }
    }

    HttpdConf(const HttpdConf &) = delete;
    HttpdConf &operator=(const HttpdConf &) = delete;

    inline HttpdConf(HttpdConf &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline HttpdConf &operator=(HttpdConf &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::httpd_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline httpd_conf *raw() noexcept { return handle_; }
    inline const httpd_conf *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline httpd_conf *release() noexcept {
        httpd_conf *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(httpd_conf *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::httpd_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int sax_parse_str(const char * src, size_t len, const char * base_dir, const httpd_sax_callbacks * cb, void * user_ctx, int options, httpd_error * err) { return ::httpd_sax_parse_str(src, len, base_dir, cb, user_ctx, options, err); }
    static inline int sax_parse_file(const char * filename, const wchar_t * wfilename, const httpd_sax_callbacks * cb, void * user_ctx, int options, httpd_error * err) { return ::httpd_sax_parse_file(filename, wfilename, cb, user_ctx, options, err); }
    static inline httpd_conf * parse_str(const char * src, size_t len, const char * base_dir, int options, httpd_error * err) { return ::httpd_parse_str(src, len, base_dir, options, err); }
    static inline httpd_conf * parse_file(const char * filename, const wchar_t * wfilename, int options, httpd_error * err) { return ::httpd_parse_file(filename, wfilename, options, err); }
    inline void kill() { if (handle_ != nullptr) { ::httpd_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline httpd_node * root() const { return ::httpd_root(handle_); }
    inline httpd_node * find_first(const char * name) const { return ::httpd_find_first(handle_, name); }
    static inline httpd_node * next_match(const httpd_node * node) { return ::httpd_next_match(node); }
    inline const httpd_file * node_file(const httpd_node * node) const { return ::httpd_node_file(handle_, node); }
    static inline const char * get_arg(const httpd_node * node, size_t idx) { return ::httpd_get_arg(node, idx); }
    static inline httpd_node * new_directive(const char * name, const char ** argv, size_t argc) { return ::httpd_new_directive(name, argv, argc); }
    static inline httpd_node * new_section(const char * name, const char ** argv, size_t argc) { return ::httpd_new_section(name, argv, argc); }
    static inline httpd_node * new_comment(const char * text) { return ::httpd_new_comment(text); }
    static inline httpd_node * new_blank() { return ::httpd_new_blank(); }
    static inline void freenode(void * ptr) { ::httpd_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::httpd_freenode_cb(ptr, user_ctx); }
    inline int append_node(httpd_node * parent, httpd_node * child) { return ::httpd_append_node(handle_, parent, child); }
    inline int set_directive_args(httpd_node * node, const char ** argv, size_t argc) { return ::httpd_set_directive_args(handle_, node, argv, argc); }
    inline int remove_node(httpd_node * node) { return ::httpd_remove_node(handle_, node); }
    inline int to_sbuf(const httpd_node * subtree, sbuf * out, int expand_includes) const { return ::httpd_to_sbuf(handle_, subtree, out, expand_includes); }
    inline int save_file(const char * filename, const wchar_t * wfilename, int expand_includes) const { return ::httpd_save_file(handle_, filename, wfilename, expand_includes); }
    inline int save_dirty() { return ::httpd_save_dirty(handle_); }
    inline void dump_tree(FILE * fp) const { ::httpd_dump_tree(handle_, fp); }
};

// ===========================================================================
// SmbConf (smbconf.h - 29 wrapped routines)
// ===========================================================================
class SmbConf {
private:
    smb_conf *handle_;
    bool owned_;

public:
    inline explicit SmbConf(smb_conf *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~SmbConf() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::smb_kill(handle_);
            handle_ = nullptr;
        }
    }

    SmbConf(const SmbConf &) = delete;
    SmbConf &operator=(const SmbConf &) = delete;

    inline SmbConf(SmbConf &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline SmbConf &operator=(SmbConf &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::smb_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline smb_conf *raw() noexcept { return handle_; }
    inline const smb_conf *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline smb_conf *release() noexcept {
        smb_conf *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(smb_conf *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::smb_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int sax_parse_str(const char * src, size_t len, const char * base_dir, const smb_sax_callbacks * cb, void * user_ctx, int options, smb_error * err) { return ::smb_sax_parse_str(src, len, base_dir, cb, user_ctx, options, err); }
    static inline int sax_parse_file(const char * filename, const wchar_t * wfilename, const smb_sax_callbacks * cb, void * user_ctx, int options, smb_error * err) { return ::smb_sax_parse_file(filename, wfilename, cb, user_ctx, options, err); }
    static inline smb_conf * create() { return ::smb_create(); }
    static inline smb_conf * parse_str(const char * src, size_t len, const char * base_dir, int options, smb_error * err) { return ::smb_parse_str(src, len, base_dir, options, err); }
    static inline smb_conf * parse_file(const char * filename, const wchar_t * wfilename, int options, smb_error * err) { return ::smb_parse_file(filename, wfilename, options, err); }
    static inline void freenode(void * ptr) { ::smb_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::smb_freenode_cb(ptr, user_ctx); }
    inline void kill() { if (handle_ != nullptr) { ::smb_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline smb_node * root() const { return ::smb_root(handle_); }
    inline const smb_file * node_file(const smb_node * node) const { return ::smb_node_file(handle_, node); }
    inline smb_node * find_section(const char * section) const { return ::smb_find_section(handle_, section); }
    inline smb_node * find_param(const char * section, const char * key) const { return ::smb_find_param(handle_, section, key); }
    inline const char * get_str(const char * section, const char * key, const char * fallback) const { return ::smb_get_str(handle_, section, key, fallback); }
    inline const char * get_str_effective(const char * section, const char * key, const char * fallback) const { return ::smb_get_str_effective(handle_, section, key, fallback); }
    inline long get_int(const char * section, const char * key, long fallback) const { return ::smb_get_int(handle_, section, key, fallback); }
    inline int get_bool(const char * section, const char * key, int fallback) const { return ::smb_get_bool(handle_, section, key, fallback); }
    inline smb_node * ensure_section(const char * section) { return ::smb_ensure_section(handle_, section); }
    inline smb_node * set_str(const char * section, const char * key, const char * value) { return ::smb_set_str(handle_, section, key, value); }
    inline smb_node * set_int(const char * section, const char * key, long value) { return ::smb_set_int(handle_, section, key, value); }
    inline smb_node * set_octal(const char * section, const char * key, unsigned long value) { return ::smb_set_octal(handle_, section, key, value); }
    inline smb_node * set_bool(const char * section, const char * key, int value) { return ::smb_set_bool(handle_, section, key, value); }
    inline smb_node * add_comment(const char * section, const char * text, char comment_char) { return ::smb_add_comment(handle_, section, text, comment_char); }
    inline smb_node * insert_comment_before(smb_node * target, const char * text, char comment_char) { return ::smb_insert_comment_before(handle_, target, text, comment_char); }
    inline int delete_param(const char * section, const char * key) { return ::smb_delete_param(handle_, section, key); }
    inline int delete_section(const char * section) { return ::smb_delete_section(handle_, section); }
    inline int to_sbuf(const smb_node * subtree, sbuf * out, int expand_includes) const { return ::smb_to_sbuf(handle_, subtree, out, expand_includes); }
    inline int save_file(const char * filename, const wchar_t * wfilename, int expand_includes) const { return ::smb_save_file(handle_, filename, wfilename, expand_includes); }
    inline int save_dirty() { return ::smb_save_dirty(handle_); }
    inline void dump_tree(FILE * fp) const { ::smb_dump_tree(handle_, fp); }
};

// ===========================================================================
// SquidConf (sqconf.h - 26 wrapped routines)
// ===========================================================================
class SquidConf {
private:
    squid_conf *handle_;
    bool owned_;

public:
    inline explicit SquidConf(squid_conf *raw_handle = nullptr, bool take_ownership = true) noexcept
        : handle_(raw_handle), owned_(take_ownership && raw_handle != nullptr) {}

    inline ~SquidConf() noexcept {
        if (owned_ && handle_ != nullptr) {
            ::squid_kill(handle_);
            handle_ = nullptr;
        }
    }

    SquidConf(const SquidConf &) = delete;
    SquidConf &operator=(const SquidConf &) = delete;

    inline SquidConf(SquidConf &&other) noexcept
        : handle_(other.handle_), owned_(other.owned_) {
        other.handle_ = nullptr;
        other.owned_ = false;
    }

    inline SquidConf &operator=(SquidConf &&other) noexcept {
        if (this != &other) {
            if (owned_ && handle_ != nullptr) {
                ::squid_kill(handle_);
            }
            handle_ = other.handle_;
            owned_ = other.owned_;
            other.handle_ = nullptr;
            other.owned_ = false;
        }
        return *this;
    }

    inline squid_conf *raw() noexcept { return handle_; }
    inline const squid_conf *raw() const noexcept { return handle_; }
    inline explicit operator bool() const noexcept { return handle_ != nullptr; }
    inline squid_conf *release() noexcept {
        squid_conf *p = handle_;
        handle_ = nullptr;
        owned_ = false;
        return p;
    }
    inline void reset(squid_conf *new_handle = nullptr, bool take_ownership = true) noexcept {
        if (owned_ && handle_ != nullptr) {
            ::squid_kill(handle_);
        }
        handle_ = new_handle;
        owned_ = take_ownership && new_handle != nullptr;
    }

    static inline int sax_parse_str(const char * src, size_t len, const char * base_dir, const squid_sax_callbacks * cb, void * user_ctx, int options, squid_error * err) { return ::squid_sax_parse_str(src, len, base_dir, cb, user_ctx, options, err); }
    static inline int sax_parse_file(const char * filename, const wchar_t * wfilename, const squid_sax_callbacks * cb, void * user_ctx, int options, squid_error * err) { return ::squid_sax_parse_file(filename, wfilename, cb, user_ctx, options, err); }
    static inline squid_conf * parse_str(const char * src, size_t len, const char * base_dir, int options, squid_error * err) { return ::squid_parse_str(src, len, base_dir, options, err); }
    static inline squid_conf * parse_file(const char * filename, const wchar_t * wfilename, int options, squid_error * err) { return ::squid_parse_file(filename, wfilename, options, err); }
    inline void kill() { if (handle_ != nullptr) { ::squid_kill(handle_); handle_ = nullptr; owned_ = false; } }
    inline squid_node * root() const { return ::squid_root(handle_); }
    inline squid_node * find_first(const char * name) const { return ::squid_find_first(handle_, name); }
    static inline squid_node * next_match(const squid_node * node) { return ::squid_next_match(node); }
    inline squid_node * find_acl(const char * acl_name) const { return ::squid_find_acl(handle_, acl_name); }
    static inline squid_node * next_acl(const squid_node * acl_node) { return ::squid_next_acl(acl_node); }
    inline const squid_file * node_file(const squid_node * node) const { return ::squid_node_file(handle_, node); }
    static inline const char * get_arg(const squid_node * node, size_t idx) { return ::squid_get_arg(node, idx); }
    static inline squid_node * new_directive(const char * name, const char ** argv, size_t argc) { return ::squid_new_directive(name, argv, argc); }
    static inline squid_node * new_if(const char ** argv, size_t argc) { return ::squid_new_if(argv, argc); }
    static inline squid_node * new_comment(const char * text) { return ::squid_new_comment(text); }
    static inline squid_node * new_blank() { return ::squid_new_blank(); }
    static inline void freenode(void * ptr) { ::squid_freenode(ptr); }
    static inline void freenode_cb(void * ptr, void * user_ctx) { ::squid_freenode_cb(ptr, user_ctx); }
    inline int append_node(squid_node * parent, squid_node * child) { return ::squid_append_node(handle_, parent, child); }
    inline int set_directive_args(squid_node * node, const char ** argv, size_t argc) { return ::squid_set_directive_args(handle_, node, argv, argc); }
    inline int set_inline_comment(squid_node * node, const char * comment) { return ::squid_set_inline_comment(handle_, node, comment); }
    inline int remove_node(squid_node * node) { return ::squid_remove_node(handle_, node); }
    inline int to_sbuf(const squid_node * subtree, sbuf * out, int expand_includes) const { return ::squid_to_sbuf(handle_, subtree, out, expand_includes); }
    inline int save_file(const char * filename, const wchar_t * wfilename, int expand_includes) const { return ::squid_save_file(handle_, filename, wfilename, expand_includes); }
    inline int save_dirty() { return ::squid_save_dirty(handle_); }
    inline void dump_tree(FILE * fp) const { ::squid_dump_tree(handle_, fp); }
};

// ===========================================================================
// Ergonomic RAII Wrappers for Threading & Networking Handles
// ===========================================================================
class Mutex {
    dg_mutex *m_;
public:
    inline Mutex() noexcept : m_(::dg_mutex_create()) {}
    inline ~Mutex() noexcept { if (m_) ::dg_mutex_destroy(m_); }
    Mutex(const Mutex &) = delete;
    Mutex &operator=(const Mutex &) = delete;
    inline void lock() noexcept { ::dg_mutex_lock(m_); }
    inline bool try_lock() noexcept { return ::dg_mutex_trylock(m_) != 0; }
    inline void unlock() noexcept { ::dg_mutex_unlock(m_); }
    inline dg_mutex *raw() noexcept { return m_; }
};

class LockGuard {
    dg_mutex *m_;
public:
    inline explicit LockGuard(Mutex &mtx) noexcept : m_(mtx.raw()) { ::dg_mutex_lock(m_); }
    inline explicit LockGuard(dg_mutex *mtx) noexcept : m_(mtx) { ::dg_mutex_lock(m_); }
    inline ~LockGuard() noexcept { ::dg_mutex_unlock(m_); }
    LockGuard(const LockGuard &) = delete;
    LockGuard &operator=(const LockGuard &) = delete;
};

class Event {
    dg_event *ev_;
public:
    inline explicit Event(bool manual_reset = false, bool initial_state = false) noexcept
        : ev_(::dg_event_create(manual_reset ? 1 : 0, initial_state ? 1 : 0)) {}
    inline ~Event() noexcept { if (ev_) ::dg_event_destroy(ev_); }
    Event(const Event &) = delete;
    Event &operator=(const Event &) = delete;
    inline int set() noexcept { return ::dg_event_set(ev_); }
    inline int reset() noexcept { return ::dg_event_reset(ev_); }
    inline int wait(unsigned long timeout_ms = DG_WAIT_INFINITE) noexcept { return ::dg_event_wait(ev_, timeout_ms); }
    inline dg_event *raw() noexcept { return ev_; }
};

class Thread {
    dg_thread *th_;
public:
    inline explicit Thread(dg_thread *raw_th = nullptr) noexcept : th_(raw_th) {}
    inline ~Thread() noexcept { if (th_) ::dg_thread_destroy(th_); }
    Thread(const Thread &) = delete;
    Thread &operator=(const Thread &) = delete;
    inline Thread(Thread &&o) noexcept : th_(o.th_) { o.th_ = nullptr; }
    inline Thread &operator=(Thread &&o) noexcept {
        if (this != &o) { if (th_) ::dg_thread_destroy(th_); th_ = o.th_; o.th_ = nullptr; }
        return *this;
    }
    inline int start() noexcept { return ::dg_thread_start(th_); }
    inline int resume() noexcept { return ::dg_thread_resume(th_); }
    inline int suspend() noexcept { return ::dg_thread_suspend(th_); }
    inline int trigger() noexcept { return ::dg_thread_trigger(th_); }
    inline int stop(unsigned long timeout_ms = DG_WAIT_INFINITE) noexcept { return ::dg_thread_stop(th_, timeout_ms); }
    inline int join(unsigned long timeout_ms = DG_WAIT_INFINITE) noexcept { return ::dg_thread_join(th_, timeout_ms); }
    inline dg_thread *raw() noexcept { return th_; }
};

class TcpClient {
    dg_tcp_client *c_;
public:
    inline explicit TcpClient(dg_tcp_client *raw_c = nullptr) noexcept : c_(raw_c) {}
    inline ~TcpClient() noexcept { if (c_) ::dg_tcp_client_close(c_); }
    TcpClient(const TcpClient &) = delete;
    TcpClient &operator=(const TcpClient &) = delete;
    inline TcpClient(TcpClient &&o) noexcept : c_(o.c_) { o.c_ = nullptr; }
    inline TcpClient &operator=(TcpClient &&o) noexcept {
        if (this != &o) { if (c_) ::dg_tcp_client_close(c_); c_ = o.c_; o.c_ = nullptr; }
        return *this;
    }
    static inline TcpClient connect(const char *host, unsigned short port, unsigned long timeout_ms = 0) noexcept {
        return TcpClient(::dg_tcp_client_connect(host, port, timeout_ms));
    }
    inline explicit operator bool() const noexcept { return c_ != nullptr; }
    inline int set_timeouts(unsigned long r_ms, unsigned long s_ms) noexcept { return ::dg_tcp_client_set_timeouts(c_, r_ms, s_ms); }
    inline int send_all(const void *data, std::size_t len) noexcept { return ::dg_tcp_client_send_all(c_, data, len); }
    inline ssize_t recv(void *buf, std::size_t cap) noexcept { return ::dg_tcp_client_recv(c_, buf, cap); }
    inline ssize_t recv_line(char *buf, std::size_t cap) noexcept { return ::dg_tcp_client_recv_line(c_, buf, cap); }
    inline void close() noexcept { if (c_) { ::dg_tcp_client_close(c_); c_ = nullptr; } }
    inline dg_tcp_client *raw() noexcept { return c_; }
};

class TcpServer {
    dg_tcp_server *s_;
public:
    inline explicit TcpServer(dg_tcp_server *raw_s = nullptr) noexcept : s_(raw_s) {}
    inline explicit TcpServer(const dg_tcp_server_config &cfg) noexcept : s_(::dg_tcp_server_create(&cfg)) {}
    inline ~TcpServer() noexcept { if (s_) ::dg_tcp_server_destroy(s_); }
    TcpServer(const TcpServer &) = delete;
    TcpServer &operator=(const TcpServer &) = delete;
    inline explicit operator bool() const noexcept { return s_ != nullptr; }
    inline int start() noexcept { return ::dg_tcp_server_start(s_); }
    inline void stop() noexcept { ::dg_tcp_server_stop(s_); }
    inline unsigned short port() const noexcept { return ::dg_tcp_server_port(s_); }
    inline int get_stats(dg_tcp_stats *out) const noexcept { return ::dg_tcp_server_get_stats(s_, out); }
    inline dg_tcp_server *raw() noexcept { return s_; }
};

class UdpClient {
    dg_udp_client *c_;
public:
    inline explicit UdpClient(int family = DG_NET_AF_IPV4) noexcept : c_(::dg_udp_client_create(family)) {}
    inline ~UdpClient() noexcept { if (c_) ::dg_udp_client_close(c_); }
    UdpClient(const UdpClient &) = delete;
    UdpClient &operator=(const UdpClient &) = delete;
    inline explicit operator bool() const noexcept { return c_ != nullptr; }
    inline int set_timeouts(unsigned long r_ms, unsigned long s_ms) noexcept { return ::dg_udp_client_set_timeouts(c_, r_ms, s_ms); }
    inline ssize_t sendto(const char *host, unsigned short port, const void *data, std::size_t len) noexcept { return ::dg_udp_client_sendto(c_, host, port, data, len); }
    inline ssize_t recvfrom(void *buf, std::size_t cap, dg_net_addr *sender = nullptr) noexcept { return ::dg_udp_client_recvfrom(c_, buf, cap, sender); }
    inline dg_udp_client *raw() noexcept { return c_; }
};

class UdpServer {
    dg_udp_server *s_;
public:
    inline explicit UdpServer(const dg_udp_server_config &cfg) noexcept : s_(::dg_udp_server_create(&cfg)) {}
    inline ~UdpServer() noexcept { if (s_) ::dg_udp_server_destroy(s_); }
    UdpServer(const UdpServer &) = delete;
    UdpServer &operator=(const UdpServer &) = delete;
    inline explicit operator bool() const noexcept { return s_ != nullptr; }
    inline int start() noexcept { return ::dg_udp_server_start(s_); }
    inline void stop() noexcept { ::dg_udp_server_stop(s_); }
    inline unsigned short port() const noexcept { return ::dg_udp_server_port(s_); }
    inline ssize_t sendto(const dg_net_addr *dest, const void *data, std::size_t len) noexcept { return ::dg_udp_server_sendto(s_, dest, data, len); }
    inline int get_stats(dg_udp_stats *out) const noexcept { return ::dg_udp_server_get_stats(s_, out); }
    inline dg_udp_server *raw() noexcept { return s_; }
};

class Password {
public:
    static inline void generate(char *strongbuf, std::size_t strongbuf_len,
                                char *easybuf, std::size_t easybuf_len,
                                int easypwd_salt = DG_PASSWD_SALT_NONE) noexcept {
        ::dg_password_generate(strongbuf, strongbuf_len, easybuf, easybuf_len, easypwd_salt);
    }
    static inline void generate_w(wchar_t *strongbuf, std::size_t strongbuf_len,
                                  wchar_t *easybuf, std::size_t easybuf_len,
                                  int easypwd_salt = DG_PASSWD_SALT_NONE) noexcept {
        ::dg_password_generate_w(strongbuf, strongbuf_len, easybuf, easybuf_len, easypwd_salt);
    }
    static inline std::string strong(std::size_t length = 16) {
        std::string out(length, '\0');
        if (length > 0) {
            ::dg_password_generate(&out[0], length + 1, nullptr, 0, DG_PASSWD_SALT_NONE);
        }
        return out;
    }
    static inline std::string easy(std::size_t length = 12, int salt = DG_PASSWD_SALT_NONE) {
        std::string out(length, '\0');
        if (length > 0) {
            ::dg_password_generate(nullptr, 0, &out[0], length + 1, salt);
        }
        return out;
    }
    static inline std::wstring strong_w(std::size_t length = 16) {
        std::wstring out(length, L'\0');
        if (length > 0) {
            ::dg_password_generate_w(&out[0], length + 1, nullptr, 0, DG_PASSWD_SALT_NONE);
        }
        return out;
    }
    static inline std::wstring easy_w(std::size_t length = 12, int salt = DG_PASSWD_SALT_NONE) {
        std::wstring out(length, L'\0');
        if (length > 0) {
            ::dg_password_generate_w(nullptr, 0, &out[0], length + 1, salt);
        }
        return out;
    }
    static inline double entropy(const char *pwd) noexcept {
        return ::dg_password_entropy(pwd);
    }
    static inline double entropy(const std::string &pwd) noexcept {
        return ::dg_password_entropy(pwd.c_str());
    }
    static inline double entropy_w(const wchar_t *pwd) noexcept {
        return ::dg_password_entropy_w(pwd);
    }
    static inline double entropy_w(const std::wstring &pwd) noexcept {
        return ::dg_password_entropy_w(pwd.c_str());
    }
};

class RegexW {
    dg_regexp_w *re_;
public:
    inline explicit RegexW(dg_regexp_w *raw_re = nullptr) noexcept : re_(raw_re) {}
    inline explicit RegexW(const wchar_t *pattern, dg_pcre2_uint32 options = 0,
                           dg_regexp_error_w *err = nullptr) noexcept
        : re_(::dg_regcompile_w(pattern, options, err)) {}
    inline explicit RegexW(const std::wstring &pattern, dg_pcre2_uint32 options = 0,
                           dg_regexp_error_w *err = nullptr) noexcept
        : re_(::dg_regcompile_len_w(pattern.c_str(), pattern.size(), options, err)) {}
    inline ~RegexW() noexcept { if (re_) ::dg_regfree_w(re_); }
    RegexW(const RegexW &) = delete;
    RegexW &operator=(const RegexW &) = delete;
    inline RegexW(RegexW &&o) noexcept : re_(o.re_) { o.re_ = nullptr; }
    inline RegexW &operator=(RegexW &&o) noexcept {
        if (this != &o) { if (re_) ::dg_regfree_w(re_); re_ = o.re_; o.re_ = nullptr; }
        return *this;
    }
    inline explicit operator bool() const noexcept { return re_ != nullptr; }
    inline int capture_count() const noexcept { return ::dg_regcapture_count_w(re_); }
    inline int named_group(const wchar_t *name) const noexcept { return ::dg_regnamed_group_w(re_, name); }
    inline void set_match_limit(unsigned long max_steps) noexcept { ::dg_regset_match_limit_w(re_, max_steps); }
    inline void set_dfa_cache_limit(unsigned long max_states) noexcept { ::dg_regset_dfa_cache_limit_w(re_, max_states); }
    inline bool is_dfa_eligible() const noexcept { return ::dg_regis_dfa_eligible_w(re_) != 0; }
    inline int match_dfa(const wchar_t *subject, std::size_t len = DG_REGEXP_W_NT,
                         std::size_t start_offset = 0, dg_pcre2_uint32 exec_opts = 0,
                         std::size_t *out_start = nullptr, std::size_t *out_end = nullptr) const noexcept {
        return ::dg_regmatch_dfa_w(re_, subject, len, start_offset, exec_opts, out_start, out_end);
    }
    inline int search(const wchar_t *subject, std::size_t len = DG_REGEXP_W_NT,
                      std::size_t start_offset = 0, dg_pcre2_uint32 exec_opts = 0,
                      dg_regexp_match_w *match = nullptr) const noexcept {
        return ::dg_regsearch_w(re_, subject, len, start_offset, exec_opts, match);
    }
    inline int search(const std::wstring &subject, dg_regexp_match_w *match = nullptr) const noexcept {
        return ::dg_regsearch_w(re_, subject.c_str(), subject.size(), 0, 0, match);
    }
    inline int match_start(const wchar_t *subject, std::size_t len = DG_REGEXP_W_NT,
                           dg_pcre2_uint32 exec_opts = 0, dg_regexp_match_w *match = nullptr) const noexcept {
        return ::dg_regmatch_start_w(re_, subject, len, exec_opts, match);
    }
    inline int find_all(const wchar_t *subject, std::size_t len, dg_pcre2_uint32 exec_opts,
                        dg_regexp_iter_fn_w cb, void *user_ctx = nullptr) const noexcept {
        return ::dg_regfind_all_w(re_, subject, len, exec_opts, cb, user_ctx);
    }
    inline std::wstring replace(const std::wstring &subject, const std::wstring &replacement,
                                bool global = true, dg_pcre2_uint32 exec_opts = 0) const {
        std::size_t out_len = 0;
        wchar_t *raw_out = ::dg_regreplace_w(re_, subject.c_str(), subject.size(),
                                             replacement.c_str(), global ? 1 : 0, exec_opts, &out_len);
        if (!raw_out) return std::wstring();
        std::wstring res(raw_out, out_len);
        ::dg_regstrfree_w(raw_out);
        return res;
    }
    static inline std::wstring escape(const std::wstring &literal) {
        std::size_t out_len = 0;
        wchar_t *raw_out = ::dg_regescape_w(literal.c_str(), literal.size(), &out_len);
        if (!raw_out) return std::wstring();
        std::wstring res(raw_out, out_len);
        ::dg_regstrfree_w(raw_out);
        return res;
    }
    inline dg_regexp_w *raw() noexcept { return re_; }
    inline const dg_regexp_w *raw() const noexcept { return re_; }
};

} // namespace dg

#endif // LIBDGCPP_H
