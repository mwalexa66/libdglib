//! Low-level `extern "C"` FFI declarations for `libdglib` (Dogging God 89 Library).
//!
//! Covers version/teardown, `sbuf`, `dghash`, `dgpasswd`, `regexp` (8-bit),
//! `regexp_w` (native `wchar_t`), `e6b`, `dgdatetime`, `dgpath`, `dgsort`,
//! `json`, and `xml`.

#![allow(non_camel_case_types, non_snake_case, dead_code)]

use std::ffi::{c_char, c_double, c_int, c_long, c_uchar, c_uint, c_ulong, c_void};

/// Native C `wchar_t` code unit (`u16` UTF-16 on Windows NT, `i32` UTF-32 on POSIX).
#[cfg(windows)]
pub type WChar = u16;
#[cfg(not(windows))]
pub type WChar = i32;

pub const DG_REGEXP_MAX_CAPTURES: usize = 64;
pub const DG_PCRE2_ZERO_TERMINATED: usize = usize::MAX;
pub const DG_PCRE2_UNSET: usize = usize::MAX;
pub const DG_REGEXP_NT: usize = DG_PCRE2_ZERO_TERMINATED;
pub const DG_REGEXP_W_NT: usize = DG_PCRE2_ZERO_TERMINATED;

// Regex compile & execution option flags (regexp.h & regexp_w.h)
pub const DG_PCRE2_ANCHORED: u32 = 0x8000_0000;
pub const DG_PCRE2_ENDANCHORED: u32 = 0x2000_0000;
pub const DG_PCRE2_CASELESS: u32 = 0x0000_0008;
pub const DG_PCRE2_DOLLAR_ENDONLY: u32 = 0x0000_0010;
pub const DG_PCRE2_DOTALL: u32 = 0x0000_0020;
pub const DG_PCRE2_DUPNAMES: u32 = 0x0000_0040;
pub const DG_PCRE2_EXTENDED: u32 = 0x0000_0080;
pub const DG_PCRE2_MULTILINE: u32 = 0x0000_0400;
pub const DG_PCRE2_NO_AUTO_CAPTURE: u32 = 0x0000_1000;
pub const DG_PCRE2_UNGREEDY: u32 = 0x0004_0000;
pub const DG_PCRE2_UTF: u32 = 0x0008_0000;
pub const DG_PCRE2_NOTBOL: u32 = 0x0000_0001;
pub const DG_PCRE2_NOTEOL: u32 = 0x0000_0002;
pub const DG_PCRE2_NOTEMPTY: u32 = 0x0000_0004;
pub const DG_PCRE2_DFA_SHORTEST: u32 = 0x0000_0040;
pub const DG_PCRE2_NO_DFA: u32 = 0x0000_8000;

// Password salt flags (dgpasswd.h)
pub const DG_PASSWD_SALT_NONE: c_int = 0x00;
pub const DG_PASSWD_SALT_ALL: c_int = 0x01;
pub const DG_PASSWD_SALT_UPPER: c_int = 0x02;
pub const DG_PASSWD_SALT_DIGIT: c_int = 0x04;
pub const DG_PASSWD_SALT_SYMBOL: c_int = 0x08;

// GUID format flags (dghash.h)
pub const DG_GUID_FMT_LOWER: c_int = 0;
pub const DG_GUID_FMT_UPPER: c_int = 1;
pub const DG_GUID_FMT_BRACES: c_int = 2;

// WMM model selectors (e6b.h)
pub const E6B_WMM_AUTO: c_int = 0;
pub const E6B_WMM_2005: c_int = 1;
pub const E6B_WMM_2020: c_int = 2;
pub const E6B_WMM_2025: c_int = 3;

// Opaque C handles
#[repr(C)]
pub struct sbuf {
    _private: [u8; 0],
}
#[repr(C)]
pub struct sbuf_w {
    _private: [u8; 0],
}
#[repr(C)]
pub struct dom_tree {
    _private: [u8; 0],
}
#[repr(C)]
pub struct dg_pcre2_code {
    _private: [u8; 0],
}
#[repr(C)]
pub struct dg_regexp_w {
    _private: [u8; 0],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct dg_guid {
    pub bytes: [c_uchar; 16],
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct dg_regexp_error {
    pub code: c_int,
    pub offset: usize,
    pub msg: [c_char; 128],
}

impl Default for dg_regexp_error {
    fn default() -> Self {
        Self { code: 100, offset: 0, msg: [0; 128] }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct dg_regexp_match {
    pub count: c_int,
    pub start: [usize; DG_REGEXP_MAX_CAPTURES],
    pub end: [usize; DG_REGEXP_MAX_CAPTURES],
}

impl Default for dg_regexp_match {
    fn default() -> Self {
        Self {
            count: 0,
            start: [DG_PCRE2_UNSET; DG_REGEXP_MAX_CAPTURES],
            end: [DG_PCRE2_UNSET; DG_REGEXP_MAX_CAPTURES],
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct dg_regexp_error_w {
    pub code: c_int,
    pub offset: usize,
    pub msg: [WChar; 128],
}

impl Default for dg_regexp_error_w {
    fn default() -> Self {
        Self { code: 100, offset: 0, msg: [0; 128] }
    }
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct dg_regexp_match_w {
    pub count: c_int,
    pub start: [usize; DG_REGEXP_MAX_CAPTURES],
    pub end: [usize; DG_REGEXP_MAX_CAPTURES],
}

impl Default for dg_regexp_match_w {
    fn default() -> Self {
        Self {
            count: 0,
            start: [DG_PCRE2_UNSET; DG_REGEXP_MAX_CAPTURES],
            end: [DG_PCRE2_UNSET; DG_REGEXP_MAX_CAPTURES],
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct e6b_magvar_result {
    pub magvar_rad: c_double,
    pub dip_rad: c_double,
    pub field: [c_double; 6],
    pub total_intensity_nt: c_double,
    pub horiz_intensity_nt: c_double,
    pub model_used: c_int,
}

pub type dg_regexp_iter_fn = Option<
    unsafe extern "C" fn(
        match_: *const dg_regexp_match,
        subject: *const c_char,
        user_ctx: *mut c_void,
    ) -> c_int,
>;

pub type dg_regexp_iter_fn_w = Option<
    unsafe extern "C" fn(
        match_: *const dg_regexp_match_w,
        subject: *const WChar,
        user_ctx: *mut c_void,
    ) -> c_int,
>;

pub type dg_regexp_replace_fn_w = Option<
    unsafe extern "C" fn(
        match_: *const dg_regexp_match_w,
        subject: *const WChar,
        out_repl_len: *mut usize,
        user_ctx: *mut c_void,
    ) -> *mut WChar,
>;

pub type dg_malloc_fn = Option<unsafe extern "C" fn(size: usize) -> *mut c_void>;
pub type dg_calloc_fn = Option<unsafe extern "C" fn(nmemb: usize, size: usize) -> *mut c_void>;
pub type dg_realloc_fn = Option<unsafe extern "C" fn(ptr: *mut c_void, size: usize) -> *mut c_void>;
pub type dg_free_fn = Option<unsafe extern "C" fn(ptr: *mut c_void)>;

#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct dg_allocator {
    pub malloc_fn: dg_malloc_fn,
    pub calloc_fn: dg_calloc_fn,
    pub realloc_fn: dg_realloc_fn,
    pub free_fn: dg_free_fn,
}

pub type dg_sort_cmp_fn = Option<
    unsafe extern "C" fn(a: *const c_void, b: *const c_void, user_ctx: *mut c_void) -> c_int,
>;

extern "C" {
    // --- version.h ---
    pub fn libdglib_getname(buff: *mut c_char) -> *const c_char;
    pub fn libdglib_getdescription(buff: *mut c_char) -> *const c_char;
    pub fn libdglib_getversion(buff: *mut c_char) -> *const c_char;
    pub fn dglib_shutdown();

    // --- dgalloc.h ---
    pub fn dg_alloc_init();
    pub fn dg_alloc_set(alloc: *const dg_allocator);
    pub fn dg_alloc_set_hooks(
        malloc_fn: dg_malloc_fn,
        calloc_fn: dg_calloc_fn,
        realloc_fn: dg_realloc_fn,
        free_fn: dg_free_fn,
    );
    pub fn dg_alloc_get(out_alloc: *mut dg_allocator);
    pub fn dg_alloc_reset();
    pub fn dg_alloc_is_custom() -> c_int;

    // --- sbuf.h ---
    pub fn sbuf_init(initial_capacity: usize) -> *mut sbuf;
    pub fn sbuf_from_cstr(str_: *const c_char) -> *mut sbuf;
    pub fn sbuf_kill(sb: *mut sbuf);
    pub fn sbuf_clear(sb: *mut sbuf);
    pub fn sbuf_append_cstr(sb: *mut sbuf, str_: *const c_char) -> c_int;
    pub fn sbuf_cstr(sb: *const sbuf) -> *const c_char;
    pub fn sbuf_len(sb: *const sbuf) -> usize;
    pub fn sbuf_trim(sb: *mut sbuf);
    pub fn sbuf_left_trim(sb: *mut sbuf);
    pub fn sbuf_right_trim(sb: *mut sbuf);
    pub fn sbuf_left(sb: *mut sbuf, count: usize);
    pub fn sbuf_right(sb: *mut sbuf, count: usize);
    pub fn sbuf_mid(sb: *mut sbuf, start: usize, count: usize);
    pub fn sbuf_left_justify(sb: *mut sbuf, spaces: usize) -> c_int;
    pub fn sbuf_center(sb: *mut sbuf, spaces: usize) -> c_int;
    pub fn sbuf_right_justify(sb: *mut sbuf, spaces: usize) -> c_int;

    // --- sbuf_w.h ---
    pub fn sbuf_init_w(initial_capacity: usize) -> *mut sbuf_w;
    pub fn sbuf_from_cstr_w(str_: *const WChar) -> *mut sbuf_w;
    pub fn sbuf_from_mem_w(data: *const WChar, len: usize) -> *mut sbuf_w;
    pub fn sbuf_from_utf8_w(utf8: *const c_char) -> *mut sbuf_w;
    pub fn sbuf_to_utf8_w(sb: *const sbuf_w) -> *mut sbuf;
    pub fn sbuf_kill_w(sb: *mut sbuf_w);
    pub fn sbuf_clear_w(sb: *mut sbuf_w);
    pub fn sbuf_append_cstr_w(sb: *mut sbuf_w, str_: *const WChar) -> c_int;
    pub fn sbuf_cstr_w(sb: *const sbuf_w) -> *const WChar;
    pub fn sbuf_len_w(sb: *const sbuf_w) -> usize;
    pub fn sbuf_trim_w(sb: *mut sbuf_w);
    pub fn sbuf_left_trim_w(sb: *mut sbuf_w);
    pub fn sbuf_right_trim_w(sb: *mut sbuf_w);
    pub fn sbuf_left_w(sb: *mut sbuf_w, count: usize);
    pub fn sbuf_right_w(sb: *mut sbuf_w, count: usize);
    pub fn sbuf_mid_w(sb: *mut sbuf_w, start: usize, count: usize);
    pub fn sbuf_left_justify_w(sb: *mut sbuf_w, spaces: usize) -> c_int;
    pub fn sbuf_center_w(sb: *mut sbuf_w, spaces: usize) -> c_int;
    pub fn sbuf_right_justify_w(sb: *mut sbuf_w, spaces: usize) -> c_int;
    pub fn sbuf_to_lower_w(sb: *mut sbuf_w);
    pub fn sbuf_to_upper_w(sb: *mut sbuf_w);
    pub fn sbuf_replace_w(sb: *mut sbuf_w, old_sub: *const WChar, new_sub: *const WChar) -> c_int;

    // --- dgstr.h ---
    pub fn dg_strfree(ptr: *mut c_void);
    pub fn dg_strfree_w(ptr: *mut WChar);
    pub fn dg_wcslen(s: *const WChar) -> usize;
    pub fn dg_strleft_justify(s: *const c_char, spaces: usize) -> *mut c_char;
    pub fn dg_strleft_justify_w(s: *const WChar, spaces: usize) -> *mut WChar;
    pub fn dg_strcenter(s: *const c_char, spaces: usize) -> *mut c_char;
    pub fn dg_strcenter_w(s: *const WChar, spaces: usize) -> *mut WChar;
    pub fn dg_strright_justify(s: *const c_char, spaces: usize) -> *mut c_char;
    pub fn dg_strright_justify_w(s: *const WChar, spaces: usize) -> *mut WChar;

    // --- dghash.h ---
    pub fn dg_crc32(data: *const c_void, len: usize) -> u32;
    pub fn dg_adler32(data: *const c_void, len: usize) -> u32;
    pub fn dg_fnv1a_32(data: *const c_void, len: usize) -> u32;
    pub fn dg_fnv1a_64(data: *const c_void, len: usize) -> u64;
    pub fn dg_md5_hex(data: *const c_void, len: usize, out_hex: *mut c_char);
    pub fn dg_sha1_hex(data: *const c_void, len: usize, out_hex: *mut c_char);
    pub fn dg_sha256_hex(data: *const c_void, len: usize, out_hex: *mut c_char);
    pub fn dg_hmac_sha256_hex(
        key: *const c_void,
        key_len: usize,
        data: *const c_void,
        data_len: usize,
        out_hex: *mut c_char,
    );
    pub fn dg_rand_bytes(out: *mut c_void, len: usize, salt: *const c_char) -> c_int;
    pub fn dg_guid_generate(out: *mut dg_guid, salt: *const c_char) -> c_int;
    pub fn dg_guid_from_name(
        out: *mut dg_guid,
        salt: *const c_char,
        name: *const c_char,
    ) -> c_int;
    pub fn dg_guid_format(
        g: *const dg_guid,
        buf: *mut c_char,
        cap: usize,
        flags: c_int,
    ) -> usize;
    pub fn dg_guid_parse(str_: *const c_char, out: *mut dg_guid) -> c_int;

    // --- dgpasswd.h ---
    pub fn dg_password_generate(
        strongbuf: *mut c_char,
        strongbuf_len: usize,
        easybuf: *mut c_char,
        easybuf_len: usize,
        easypwd_salt: c_int,
    );
    pub fn dg_password_generate_w(
        strongbuf: *mut WChar,
        strongbuf_len: usize,
        easybuf: *mut WChar,
        easybuf_len: usize,
        easypwd_salt: c_int,
    );
    pub fn dg_password_entropy(pwd: *const c_char) -> c_double;
    pub fn dg_password_entropy_w(pwd: *const WChar) -> c_double;

    // --- regexp.h (narrow 8-bit) ---
    pub fn dg_regcompile(
        pattern: *const c_char,
        options: u32,
        err: *mut dg_regexp_error,
    ) -> *mut dg_pcre2_code;
    pub fn dg_regfree(re: *mut dg_pcre2_code);
    pub fn dg_regcapture_count(re: *const dg_pcre2_code) -> c_int;
    pub fn dg_regnamed_group(re: *const dg_pcre2_code, name: *const c_char) -> c_int;
    pub fn dg_regmatch_dfa(
        re: *const dg_pcre2_code,
        subject: *const c_char,
        len: usize,
        start_offset: usize,
        exec_opts: u32,
        out_start: *mut usize,
        out_end: *mut usize,
    ) -> c_int;
    pub fn dg_regsearch(
        re: *const dg_pcre2_code,
        subject: *const c_char,
        len: usize,
        start_offset: usize,
        exec_opts: u32,
        match_: *mut dg_regexp_match,
    ) -> c_int;
    pub fn dg_regfind_all(
        re: *const dg_pcre2_code,
        subject: *const c_char,
        len: usize,
        exec_opts: u32,
        cb: dg_regexp_iter_fn,
        user_ctx: *mut c_void,
    ) -> c_int;
    pub fn dg_regreplace(
        re: *const dg_pcre2_code,
        subject: *const c_char,
        len: usize,
        replacement: *const c_char,
        global: c_int,
        exec_opts: u32,
        out_len: *mut usize,
    ) -> *mut c_char;
    pub fn dg_regescape(
        literal: *const c_char,
        len: usize,
        out_len: *mut usize,
    ) -> *mut c_char;
    pub fn dg_regstrfree(str_: *mut c_char);

    // --- regexp_w.h (native wchar_t Unicode) ---
    pub fn dg_regcompile_w(
        pattern: *const WChar,
        options: u32,
        err: *mut dg_regexp_error_w,
    ) -> *mut dg_regexp_w;
    pub fn dg_regcompile_len_w(
        pattern: *const WChar,
        pattern_len: usize,
        options: u32,
        err: *mut dg_regexp_error_w,
    ) -> *mut dg_regexp_w;
    pub fn dg_regfree_w(re: *mut dg_regexp_w);
    pub fn dg_regcapture_count_w(re: *const dg_regexp_w) -> c_int;
    pub fn dg_regnamed_group_w(re: *const dg_regexp_w, name: *const WChar) -> c_int;
    pub fn dg_regset_match_limit_w(re: *mut dg_regexp_w, max_steps: c_ulong);
    pub fn dg_regset_dfa_cache_limit_w(re: *mut dg_regexp_w, max_states: c_ulong);
    pub fn dg_regis_dfa_eligible_w(re: *const dg_regexp_w) -> c_int;
    pub fn dg_regmatch_dfa_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        start_offset: usize,
        exec_opts: u32,
        out_start: *mut usize,
        out_end: *mut usize,
    ) -> c_int;
    pub fn dg_regsearch_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        start_offset: usize,
        exec_opts: u32,
        match_: *mut dg_regexp_match_w,
    ) -> c_int;
    pub fn dg_regsearch_cstr_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        match_: *mut dg_regexp_match_w,
    ) -> c_int;
    pub fn dg_regmatch_start_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        exec_opts: u32,
        match_: *mut dg_regexp_match_w,
    ) -> c_int;
    pub fn dg_regfind_all_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        exec_opts: u32,
        cb: dg_regexp_iter_fn_w,
        user_ctx: *mut c_void,
    ) -> c_int;
    pub fn dg_reggroup_slice_w(
        match_: *const dg_regexp_match_w,
        group: c_int,
        subject: *const WChar,
        out_ptr: *mut *const WChar,
        out_len: *mut usize,
    ) -> c_int;
    pub fn dg_reggroup_copy_w(
        match_: *const dg_regexp_match_w,
        group: c_int,
        subject: *const WChar,
        dst: *mut WChar,
        dst_size: usize,
    ) -> c_int;
    pub fn dg_regreplace_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        replacement: *const WChar,
        global: c_int,
        exec_opts: u32,
        out_len: *mut usize,
    ) -> *mut WChar;
    pub fn dg_regreplace_cb_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        cb: dg_regexp_replace_fn_w,
        user_ctx: *mut c_void,
        global: c_int,
        exec_opts: u32,
        out_len: *mut usize,
    ) -> *mut WChar;
    pub fn dg_regsplit_w(
        re: *const dg_regexp_w,
        subject: *const WChar,
        len: usize,
        max_splits: usize,
        exec_opts: u32,
        out_count: *mut usize,
    ) -> *mut *mut WChar;
    pub fn dg_regsplit_free_w(parts: *mut *mut WChar, count: usize);
    pub fn dg_regescape_w(
        literal: *const WChar,
        len: usize,
        out_len: *mut usize,
    ) -> *mut WChar;
    pub fn dg_regstrfree_w(str_: *mut WChar);
    pub fn dg_regerror_msg_w(errorcode: c_int, buffer: *mut WChar, bufflen: usize) -> c_int;

    // --- e6b.h ---
    pub fn e6b_isa_temp(alt_m: c_double) -> c_double;
    pub fn e6b_tas_from_mach_oat(oat_c: c_double, mach: c_double) -> c_double;
    pub fn e6b_ias_from_mach(alt_m: c_double, mach: c_double) -> c_double;
    pub fn e6b_gcdist(
        lat1: c_double,
        lon1: c_double,
        lat2: c_double,
        lon2: c_double,
        bearing: *mut c_double,
    ) -> c_double;
    pub fn e6b_gcbearing(
        lat1: c_double,
        lon1: c_double,
        lat2: c_double,
        lon2: c_double,
    ) -> c_double;
    pub fn e6b_calc_magvar_ymd(
        lat_deg: c_double,
        lon_deg: c_double,
        alt_m: c_double,
        year: c_int,
        month: c_int,
        day: c_int,
        model: c_int,
        out: *mut e6b_magvar_result,
    ) -> c_int;

    // --- dgdatetime.h ---
    pub fn dg_dt_now() -> c_double;
    pub fn dg_dt_tick_count64() -> u64;
    pub fn dg_dt_tick_us64() -> u64;

    // --- dgpath.h ---
    pub fn dg_path_exists(path: *const c_char) -> c_int;
    pub fn dg_path_file_exists(path: *const c_char) -> c_int;
    pub fn dg_path_dir_exists(path: *const c_char) -> c_int;

    // --- dgsort.h ---
    pub fn dg_qsort(
        base: *mut c_void,
        nmemb: usize,
        size: usize,
        cmp: dg_sort_cmp_fn,
        user_ctx: *mut c_void,
    );
    pub fn dg_mergesort(
        base: *mut c_void,
        nmemb: usize,
        size: usize,
        cmp: dg_sort_cmp_fn,
        user_ctx: *mut c_void,
    ) -> c_int;
    pub fn dg_shellsort(
        base: *mut c_void,
        nmemb: usize,
        size: usize,
        cmp: dg_sort_cmp_fn,
        user_ctx: *mut c_void,
    );
    pub fn dg_is_sorted(
        base: *const c_void,
        nmemb: usize,
        size: usize,
        cmp: dg_sort_cmp_fn,
        user_ctx: *mut c_void,
    ) -> c_int;
    pub fn dg_bsearch_index(
        key: *const c_void,
        base: *const c_void,
        nmemb: usize,
        size: usize,
        cmp: dg_sort_cmp_fn,
        user_ctx: *mut c_void,
    ) -> c_long;

    // --- dgfft.h (dg_complex arithmetic) ---
    pub fn dg_complex_make(re: f64, im: f64) -> dg_complex;
    pub fn dg_complex_from_polar(mag: f64, phase_rad: f64) -> dg_complex;
    pub fn dg_complex_add(a: dg_complex, b: dg_complex) -> dg_complex;
    pub fn dg_complex_sub(a: dg_complex, b: dg_complex) -> dg_complex;
    pub fn dg_complex_mul(a: dg_complex, b: dg_complex) -> dg_complex;
    pub fn dg_complex_div(a: dg_complex, b: dg_complex) -> dg_complex;
    pub fn dg_complex_div_safe(a: dg_complex, b: dg_complex, out: *mut dg_complex) -> c_int;
    pub fn dg_complex_scale(a: dg_complex, s: f64) -> dg_complex;
    pub fn dg_complex_neg(a: dg_complex) -> dg_complex;
    pub fn dg_complex_conj(a: dg_complex) -> dg_complex;
    pub fn dg_complex_abs(a: dg_complex) -> f64;
    pub fn dg_complex_norm(a: dg_complex) -> f64;
    pub fn dg_complex_arg(a: dg_complex) -> f64;
    pub fn dg_complex_sqrt(a: dg_complex) -> dg_complex;
    pub fn dg_complex_exp(a: dg_complex) -> dg_complex;
    pub fn dg_complex_eq(a: dg_complex, b: dg_complex, eps: f64) -> c_int;

    // --- dgmatrix.h ---
    pub fn dg_matrix_pool_shutdown();
    pub fn dg_mat2d_init(rows: usize, cols: usize, storage: c_int) -> *mut dg_mat2d;
    pub fn dg_mat2d_init_pooled(rows: usize, cols: usize, storage: c_int) -> *mut dg_mat2d;
    pub fn dg_mat2d_use_pool(m: *mut dg_mat2d, use_pool: c_int) -> c_int;
    pub fn dg_mat2d_is_pooled(m: *const dg_mat2d) -> c_int;
    pub fn dg_mat2d_kill(m: *mut dg_mat2d);
    pub fn dg_mat2d_from_array(rows: usize, cols: usize, values: *const f64, storage: c_int, pooled: c_int) -> *mut dg_mat2d;
    pub fn dg_mat2d_identity(n: usize, storage: c_int, pooled: c_int) -> *mut dg_mat2d;
    pub fn dg_mat2d_scalar(n: usize, value: f64, storage: c_int, pooled: c_int) -> *mut dg_mat2d;
    pub fn dg_mat2d_diagonal(diag_vals: *const f64, n: usize, storage: c_int, pooled: c_int) -> *mut dg_mat2d;
    pub fn dg_mat2d_rows(m: *const dg_mat2d) -> usize;
    pub fn dg_mat2d_cols(m: *const dg_mat2d) -> usize;
    pub fn dg_mat2d_nnz(m: *const dg_mat2d) -> usize;
    pub fn dg_mat2d_get(m: *const dg_mat2d, row: usize, col: usize) -> f64;
    pub fn dg_mat2d_set(m: *mut dg_mat2d, row: usize, col: usize, val: f64) -> c_int;
    pub fn dg_mat2d_to_sparse(m: *const dg_mat2d, eps: f64) -> *mut dg_mat2d;
    pub fn dg_mat2d_to_dense(m: *const dg_mat2d) -> *mut dg_mat2d;
    pub fn dg_mat2d_bsearch_row(m: *const dg_mat2d, row: usize, target: f64, eps: f64, out_col: *mut usize) -> c_int;
    pub fn dg_mat2d_classify(m: *const dg_mat2d, eps: f64) -> c_uint;
    pub fn dg_mat2d_mul(a: *const dg_mat2d, b: *const dg_mat2d) -> *mut dg_mat2d;
    pub fn dg_mat2d_transpose(m: *const dg_mat2d) -> *mut dg_mat2d;
    pub fn dg_mat2d_det(m: *const dg_mat2d, eps: f64, out_det: *mut f64) -> c_int;
    pub fn dg_mat2d_inverse(m: *const dg_mat2d, eps: f64) -> *mut dg_mat2d;
    pub fn dg_mat2d_solve(a: *const dg_mat2d, b: *const f64, x_out: *mut f64, eps: f64) -> c_int;
    pub fn dg_mat2d_to_staircase(m: *const dg_mat2d, eps: f64) -> *mut dg_mat2d;
    pub fn dg_mat2d_rank(m: *const dg_mat2d, eps: f64) -> usize;
    pub fn dg_mat2d_equals(a: *const dg_mat2d, b: *const dg_mat2d, eps: f64) -> c_int;

    pub fn dg_mat3d_init(depth: usize, rows: usize, cols: usize, storage: c_int) -> *mut dg_mat3d;
    pub fn dg_mat3d_init_pooled(depth: usize, rows: usize, cols: usize, storage: c_int) -> *mut dg_mat3d;
    pub fn dg_mat3d_kill(m: *mut dg_mat3d);
    pub fn dg_mat3d_identity(depth: usize, n: usize, storage: c_int, pooled: c_int) -> *mut dg_mat3d;
    pub fn dg_mat3d_get(m: *const dg_mat3d, z: usize, row: usize, col: usize) -> f64;
    pub fn dg_mat3d_set(m: *mut dg_mat3d, z: usize, row: usize, col: usize, val: f64) -> c_int;
    pub fn dg_mat3d_batch_mul(a: *const dg_mat3d, b: *const dg_mat3d) -> *mut dg_mat3d;
    pub fn dg_mat3d_inverse_slices(m: *const dg_mat3d, eps: f64) -> *mut dg_mat3d;
    pub fn dg_mat3d_permute(m: *const dg_mat3d, a0: c_int, a1: c_int, a2: c_int) -> *mut dg_mat3d;
    pub fn dg_mat3d_classify(m: *const dg_mat3d, eps: f64) -> c_uint;
    pub fn dg_mat3d_equals(a: *const dg_mat3d, b: *const dg_mat3d, eps: f64) -> c_int;
}

#[repr(C)]
#[derive(Clone, Copy, Default, Debug)]
pub struct dg_complex {
    pub re: f64,
    pub im: f64,
}

#[repr(C)]
pub struct dg_mat2d { _private: [u8; 0] }
#[repr(C)]
pub struct dg_mat3d { _private: [u8; 0] }

pub const DG_MAT_DENSE: c_int  = 0;
pub const DG_MAT_SPARSE: c_int = 1;
pub const DG_MAT_DEFAULT_EPS: f64 = 1.0e-12;
pub const DG_MAT_KIND_NULL: c_uint          = 0x0001;
pub const DG_MAT_KIND_DIAGONAL: c_uint      = 0x0002;
pub const DG_MAT_KIND_SCALAR: c_uint        = 0x0004;
pub const DG_MAT_KIND_IDENTITY: c_uint      = 0x0008;
pub const DG_MAT_KIND_UPPER_TRI: c_uint     = 0x0010;
pub const DG_MAT_KIND_LOWER_TRI: c_uint     = 0x0020;
pub const DG_MAT_KIND_STAIRCASE: c_uint     = 0x0040;
pub const DG_MAT_KIND_SYMMETRIC: c_uint     = 0x0080;
pub const DG_MAT_KIND_ANTISYMMETRIC: c_uint = 0x0100;
pub const DG_MAT_KIND_INVERTIBLE: c_uint    = 0x0200;
pub const DG_MAT_KIND_SPARSE: c_uint        = 0x0400;
pub const DG_MAT_KIND_DENSE: c_uint         = 0x0800;
pub const DG_MAT_KIND_SQUARE: c_uint        = 0x1000;
