unit libdglib;

{$IFDEF FPC}
  {$MODE DELPHI}
{$ENDIF}

{$ALIGN 8}

interface

const
  LIB_NAME = 'libdglib.dll';
  ARENA_DEFAULT_BLOCK_SIZE = NativeUint(65536);
  AVL_TRAVERSE_ASC = 0;
  AVL_TRAVERSE_DESC = 1;
  AVL_TRAVERSE_PRE = 2;
  AVL_TRAVERSE_POST = 3;
  BITSET_NPOS = (NativeUint)-1;
  BITSET_INLINE_WORDS = 4;
  CCONV_STRICT = $00;
  CCONV_REPLACE = $01;
  CCONV_SKIP_BOM = $02;
  CCONV_WRITE_BOM = $04;
  CCONV_OK = 0;
  CCONV_ERR_INVALID = -1;
  CCONV_ERR_NOMEM = -2;
  CCONV_ERR_BUFFER_SMALL = -3;
  CCONV_ERR_INVALID_SEQ = -4;
  CCONV_ERR_TRUNCATED = -5;
  CCONV_ERR_SURROGATE = -6;
  CCONV_ERR_UNMAPPABLE = -7;
  CCONV_REPLACEMENT_CP = $FFFD;
  CCONV_BOM_CP = $FEFF;
  CCONV_MAX_CP = $10FFFF;
  DG_CCONV_NT = NativeUint(-1);
  CSS_OPT_DEFAULT = $00;
  CSS_OPT_STRIP_COMMENTS = $01;
  CSS_OK = 0;
  CSS_ERR_NOMEM = -1;
  CSS_ERR_IO = -2;
  CSS_ERR_SYNTAX = -3;
  CSS_ERR_UNCLOSED = -4;
  CSS_ERR_INVALID = -5;
  DG_DT_HOURS_PER_DAY = 24.0;
  DG_DT_MINS_PER_DAY = 1440.0;
  DG_DT_SECS_PER_DAY = 86400.0;
  DG_DT_MS_PER_DAY = 86400000.0;
  DG_DT_UNIX_EPOCH_DAYS = 25569.0;
  DG_DT_JD_AT_EPOCH = 2415018.5;
  DG_DT_MJD_OFFSET = 2400000.5;
  DG_DT_SYNODIC_MONTH = 29.530588853;
  DG_DT_OK = 0;
  DG_DT_ERR_INVALID = -1;
  DG_MOON_NEW = 0;
  DG_MOON_WAXING_CRESCENT = 1;
  DG_MOON_FIRST_QUARTER = 2;
  DG_MOON_WAXING_GIBBOUS = 3;
  DG_MOON_FULL = 4;
  DG_MOON_WANING_GIBBOUS = 5;
  DG_MOON_LAST_QUARTER = 6;
  DG_MOON_WANING_CRESCENT = 7;
  DG_FFT_FORWARD = -1;
  DG_FFT_INVERSE = 1;
  DG_FFT_OK = 0;
  DG_FFT_ERR_INVALID = -1;
  DG_FFT_ERR_NOMEM = -2;
  DG_FFT_WIN_RECT = 0;
  DG_FFT_WIN_HANN = 1;
  DG_FFT_WIN_HAMMING = 2;
  DG_FFT_WIN_BLACKMAN = 3;
  DG_FM_ENDIAN_HOST = 0;
  DG_FM_ENDIAN_LE = 1;
  DG_FM_ENDIAN_BE = 2;
  DG_NO_ARGUMENT = 0;
  DG_REQUIRED_ARGUMENT = 1;
  DG_OPTIONAL_ARGUMENT = 2;
  no_argument = DG_NO_ARGUMENT;
  required_argument = DG_REQUIRED_ARGUMENT;
  optional_argument = DG_OPTIONAL_ARGUMENT;
  option = dgoption;
  option_w = dgoption_w;
  getopt = dg_getopt;
  getopt_long = dg_getopt_long;
  getopt_long_only = dg_getopt_long_only;
  getopt_w = dg_getopt_w;
  getopt_long_w = dg_getopt_long_w;
  getopt_long_only_w = dg_getopt_long_only_w;
  DG_PATH_SEP = '\';
  DG_PATH_SEP_W = L'\';
  DG_PATH_MAX_W = 32767;
  strend = dg_strend;
  strnlen = dg_strnlen;
  strchrnul = dg_strchrnul;
  stpcpy = dg_stpcpy;
  stpncpy = dg_stpncpy;
  strlcpy = dg_strlcpy;
  strlcat = dg_strlcat;
  strdup = dg_strdup;
  strndup = dg_strndup;
  memdup = dg_memdup;
  strtok = dg_strtok;
  strtok_r = dg_strtok_r;
  strsep = dg_strsep;
  strcasecmp = dg_strcasecmp;
  strncasecmp = dg_strncasecmp;
  stricmp = dg_strcasecmp;
  strnicmp = dg_strncasecmp;
  strcasestr = dg_strcasestr;
  strrstr = dg_strrstr;
  strstartswith = dg_strstartswith;
  strendswith = dg_strendswith;
  memmem = dg_memmem;
  memrchr = dg_memrchr;
  strlwr = dg_strlwr;
  strupr = dg_strupr;
  strrev = dg_strrev;
  strtrim = dg_strtrim;
  strend_w = dg_strend_w;
  wcsnlen = dg_strnlen_w;
  wcslen = dg_wcslen;
  wcscmp = dg_wcscmp;
  wcsncmp = dg_wcsncmp;
  wcschr = dg_wcschr;
  wcsrchr = dg_wcsrchr;
  wcsstr = dg_wcsstr;
  wcschrnul = dg_strchrnul_w;
  wcpcpy = dg_stpcpy_w;
  wcpncpy = dg_stpncpy_w;
  wcslcpy = dg_strlcpy_w;
  wcslcat = dg_strlcat_w;
  wcsdup = dg_strdup_w;
  wcsndup = dg_strndup_w;
  wcstok_r = dg_strtok_r_w;
  wcssep = dg_strsep_w;
  wcscasecmp = dg_strcasecmp_w;
  wcsncasecmp = dg_strncasecmp_w;
  wcsicmp = dg_strcasecmp_w;
  wcsnicmp = dg_strncasecmp_w;
  wcscasestr = dg_strcasestr_w;
  wcsrstr = dg_strrstr_w;
  wcsstartswith = dg_strstartswith_w;
  wcsendswith = dg_strendswith_w;
  wcslwr = dg_strlwr_w;
  wcsupr = dg_strupr_w;
  wcsrev = dg_strrev_w;
  wcstrim = dg_strtrim_w;
  DG_OK = 0;
  DG_ERR_INVALID = -1;
  DG_ERR_NOMEM = -2;
  DG_ERR_UNREACHABLE = -3;
  DG_TSP_CLOSED = 0;
  DG_TSP_OPEN_FIXED_END = 1;
  DG_TSP_OPEN_ANY_END = 2;
  DG_TSP_EXACT_MAX_STOPS = 15;
  DOM_TRAVERSE_PRE = 0;
  DOM_TRAVERSE_POST = 1;
  HEAP_INVALID_INDEX = (NativeUint)-1;
  HTAB_EMPTY = 0;
  HTAB_OCCUPIED = 1;
  HTAB_DELETED = 2;
  HTML_OPT_DEFAULT = $00;
  HTML_OPT_STRIP_COMMENTS = $01;
  HTML_OPT_STRIP_WHITESPACE = $02;
  HTML_OPT_PRESERVE_CASE = $04;
  HTML_OPT_RESOLVE_URLS = $08;
  HTML_OK = 0;
  HTML_ERR_INVALID = -1;
  HTML_ERR_NOMEM = -2;
  HTML_ERR_IO = -3;
  HTML_ERR_ABORTED = -4;
  HTML_ERR_SYNTAX = -5;
  HTTPD_OPT_INCLUDE_SUBTREE = $00;
  HTTPD_OPT_INCLUDE_FLATTEN = $01;
  HTTPD_OPT_NO_INCLUDES = $02;
  HTTPD_OPT_STRIP_COMMENTS = $04;
  HTTPD_OK = 0;
  HTTPD_ERR_NOMEM = -1;
  HTTPD_ERR_IO = -2;
  HTTPD_ERR_SYNTAX = -3;
  HTTPD_ERR_UNCLOSED = -4;
  HTTPD_ERR_SECTION_MISMATCH = -5;
  HTTPD_ERR_CIRCULAR_INCLUDE = -6;
  HTTPD_ERR_INCLUDE_MISSING = -7;
  HTTPD_ERR_ABORTED = -8;
  HTTPD_ERR_INVALID = -9;
  INI_OK = 0;
  INI_ERR_NOMEM = -1;
  INI_ERR_IO = -2;
  INI_ERR_SYNTAX = -3;
  INI_ERR_NOTFOUND = -4;
  INI_ERR_DECODE = -5;
  INI_ERR_BUFSIZE = -6;
  INI_ERR_INVALID = -7;
  JSON_ENC_AUTO = 0;
  JSON_ENC_UTF8 = 1;
  JSON_ENC_ANSI = 2;
  JSON_OK = 0;
  JSON_ERR_NOMEM = -1;
  JSON_ERR_IO = -2;
  JSON_ERR_SYNTAX = -3;
  JSON_ERR_ESCAPE = -4;
  JSON_ERR_ENCODING = -5;
  JSON_ERR_NUMBER = -6;
  JSON_ERR_ABORTED = -7;
  JSON_ERR_INVALID = -8;
  LRU_OK = 0;
  LRU_ERR = -1;
  LRU_NOTFOUND = -2;
  NETRC_OPT_DEFAULT = $00;
  NETRC_OPT_STRIP_COMMENTS = $01;
  NETRC_OK = 0;
  NETRC_ERR_NOMEM = -1;
  NETRC_ERR_IO = -2;
  NETRC_ERR_SYNTAX = -3;
  NETRC_ERR_UNCLOSED = -4;
  NETRC_ERR_INVALID = -5;
  PARRAY_OK = 0;
  PARRAY_ERR = -1;
  PARRAY_EDUP = -2;
  PARRAY_ESORTED = -3;
  RB_RED = 0;
  RB_BLACK = 1;
  RB_TRAVERSE_ASC = 0;
  RB_TRAVERSE_DESC = 1;
  RB_TRAVERSE_PRE = 2;
  RB_TRAVERSE_POST = 3;
  DG_PCRE2_ZERO_TERMINATED = (dg_pcre2_size)-1;
  DG_PCRE2_UNSET = (dg_pcre2_size)-1;
  DG_REGEXP_NT = DG_PCRE2_ZERO_TERMINATED;
  DG_REGEXP_MAX_CAPTURES = 64;
  DG_PCRE2_ANCHORED = $80000000;
  DG_PCRE2_NO_UTF_CHECK = $40000000;
  DG_PCRE2_ENDANCHORED = $20000000;
  DG_PCRE2_ALLOW_EMPTY_CLASS = $00000001;
  DG_PCRE2_CASELESS = $00000008;
  DG_PCRE2_DOLLAR_ENDONLY = $00000010;
  DG_PCRE2_DOTALL = $00000020;
  DG_PCRE2_DUPNAMES = $00000040;
  DG_PCRE2_EXTENDED = $00000080;
  DG_PCRE2_MULTILINE = $00000400;
  DG_PCRE2_NO_AUTO_CAPTURE = $00001000;
  DG_PCRE2_UNGREEDY = $00040000;
  DG_PCRE2_UTF = $00080000;
  DG_PCRE2_NOTBOL = $00000001;
  DG_PCRE2_NOTEOL = $00000002;
  DG_PCRE2_NOTEMPTY = $00000004;
  DG_PCRE2_NOTEMPTY_ATSTART = $00000008;
  DG_PCRE2_COPY_MATCHED_SUBJECT = $00004000;
  DG_PCRE2_SUBSTITUTE_GLOBAL = $00000100;
  DG_PCRE2_SUBSTITUTE_EXTENDED = $00000200;
  DG_PCRE2_SUBSTITUTE_UNSET_EMPTY = $00000400;
  DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET = $00000800;
  DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH = $00001000;
  DG_PCRE2_SUBSTITUTE_LITERAL = $00008000;
  DG_PCRE2_SUBSTITUTE_MATCHED = $00010000;
  DG_PCRE2_SUBSTITUTE_REPLACEMENT_ONLY = $00020000;
  DG_PCRE2_INFO_ALLOPTIONS = 0;
  DG_PCRE2_INFO_ARGOPTIONS = 1;
  DG_PCRE2_INFO_CAPTURECOUNT = 4;
  DG_PCRE2_INFO_MAXLOOKBEHIND = 11;
  DG_PCRE2_INFO_MINLENGTH = 12;
  DG_PCRE2_INFO_NAMECOUNT = 13;
  DG_PCRE2_INFO_NAMEENTRYSIZE = 14;
  DG_PCRE2_INFO_NAMETABLE = 15;
  DG_PCRE2_INFO_SIZE = 18;
  DG_PCRE2_CONFIG_BSR = 0;
  DG_PCRE2_CONFIG_JIT = 1;
  DG_PCRE2_CONFIG_NEWLINE = 4;
  DG_PCRE2_CONFIG_PARENSLIMIT = 6;
  DG_PCRE2_CONFIG_MATCHLIMIT = 7;
  DG_PCRE2_CONFIG_DEPTHLIMIT = 8;
  DG_PCRE2_CONFIG_UNICODE = 9;
  DG_PCRE2_CONFIG_VERSION = 11;
  DG_UTF_STRICT = $0000;
  DG_UTF_REPLACE_INVALID = $0001;
  DG_UTF_SWAP_ENDIAN = $0002;
  DG_PCRE2_NEWLINE_CR = 1;
  DG_PCRE2_NEWLINE_LF = 2;
  DG_PCRE2_NEWLINE_CRLF = 3;
  DG_PCRE2_NEWLINE_ANY = 4;
  DG_PCRE2_NEWLINE_ANYCRLF = 5;
  DG_PCRE2_ERROR_NONE = 100;
  DG_PCRE2_ERROR_END_BACKSLASH = 101;
  DG_PCRE2_ERROR_QUANTIFIER_OUT_OF_ORDER = 104;
  DG_PCRE2_ERROR_QUANTIFIER_TOO_BIG = 105;
  DG_PCRE2_ERROR_MISSING_SQUARE_BRACKET = 106;
  DG_PCRE2_ERROR_CLASS_RANGE_ORDER = 108;
  DG_PCRE2_ERROR_QUANTIFIER_INVALID = 109;
  DG_PCRE2_ERROR_UNRECOGNIZED_AFTER_Q = 111;
  DG_PCRE2_ERROR_MISSING_CLOSING_PAREN = 114;
  DG_PCRE2_ERROR_NON_EXISTENT_SUBPATTERN = 115;
  DG_PCRE2_ERROR_MISSING_COMMENT_CLOSING = 118;
  DG_PCRE2_ERROR_PARENTHESES_NEST_TOO_DEEP = 119;
  DG_PCRE2_ERROR_HEAP_FAILED = 121;
  DG_PCRE2_ERROR_UNMATCHED_CLOSING_PAREN = 122;
  DG_PCRE2_ERROR_LOOKBEHIND_NOT_FIXED = 125;
  DG_PCRE2_ERROR_UNKNOWN_POSIX_CLASS = 130;
  DG_PCRE2_ERROR_HEX_CODE_TOO_BIG = 134;
  DG_PCRE2_ERROR_INVALID_ESCAPE = 137;
  DG_PCRE2_ERROR_SUBPATTERN_NAME_EXPECTED = 142;
  DG_PCRE2_ERROR_DUPLICATE_SUBPATTERN_NAME = 143;
  DG_PCRE2_ERROR_SUBPATTERN_NAME_TOO_LONG = 148;
  DG_PCRE2_ERROR_TOO_MANY_CAPTURES = 149;
  DG_PCRE2_ERROR_MISSING_HEX_BRACE = 167;
  DG_PCRE2_ERROR_COMPILE_NULL = 185;
  DG_PCRE2_ERROR_NOMATCH = -1;
  DG_PCRE2_ERROR_UTF8_ERR = -3;
  DG_PCRE2_ERROR_UTF16_ERR = -22;
  DG_PCRE2_ERROR_BADUTFOFFSET = -24;
  DG_PCRE2_ERROR_BADDATA = -29;
  DG_PCRE2_ERROR_BADOFFSET = -33;
  DG_PCRE2_ERROR_BADOPTION = -34;
  DG_PCRE2_ERROR_BADREPLACEMENT = -35;
  DG_PCRE2_ERROR_DEPTHLIMIT = -53;
  DG_PCRE2_ERROR_MATCHLIMIT = -47;
  DG_PCRE2_ERROR_NOMEMORY = -48;
  DG_PCRE2_ERROR_NOSUBSTRING = -49;
  DG_PCRE2_ERROR_NOUNIQUESUBSTRING = -50;
  DG_PCRE2_ERROR_NULL = -51;
  DG_PCRE2_ERROR_UNAVAILABLE = -54;
  DG_PCRE2_ERROR_UNSET = -55;
  DG_PCRE2_ERROR_BADSUBSPATTERN = -60;
  PCRE2_CODE_UNIT_WIDTH = 8;
  PCRE2_UCHAR8 = dg_pcre2_uchar;
  PCRE2_SPTR8 = dg_pcre2_sptr;
  PCRE2_UCHAR16 = dg_pcre2_uchar16;
  PCRE2_SPTR16 = dg_pcre2_sptr16;
  PCRE2_UCHAR32 = dg_pcre2_uchar32;
  PCRE2_SPTR32 = dg_pcre2_sptr32;
  PCRE2_SIZE = dg_pcre2_size;
  PCRE2_ZERO_TERMINATED = DG_PCRE2_ZERO_TERMINATED;
  PCRE2_UNSET = DG_PCRE2_UNSET;
  pcre2_code_8 = dg_pcre2_code;
  pcre2_match_data_8 = dg_pcre2_match_data;
  pcre2_code_16 = dg_pcre2_code_16;
  pcre2_match_data_16 = dg_pcre2_match_data_16;
  pcre2_general_context = dg_pcre2_general_context;
  pcre2_compile_context = dg_pcre2_compile_context;
  pcre2_match_context = dg_pcre2_match_context;
  PCRE2_UCHAR = dg_pcre2_uchar16;
  PCRE2_SPTR = dg_pcre2_sptr16;
  pcre2_code = dg_pcre2_code_16;
  pcre2_match_data = dg_pcre2_match_data_16;
  PCRE2_ANCHORED = DG_PCRE2_ANCHORED;
  PCRE2_NO_UTF_CHECK = DG_PCRE2_NO_UTF_CHECK;
  PCRE2_ENDANCHORED = DG_PCRE2_ENDANCHORED;
  PCRE2_ALLOW_EMPTY_CLASS = DG_PCRE2_ALLOW_EMPTY_CLASS;
  PCRE2_CASELESS = DG_PCRE2_CASELESS;
  PCRE2_DOLLAR_ENDONLY = DG_PCRE2_DOLLAR_ENDONLY;
  PCRE2_DOTALL = DG_PCRE2_DOTALL;
  PCRE2_DUPNAMES = DG_PCRE2_DUPNAMES;
  PCRE2_EXTENDED = DG_PCRE2_EXTENDED;
  PCRE2_MULTILINE = DG_PCRE2_MULTILINE;
  PCRE2_NO_AUTO_CAPTURE = DG_PCRE2_NO_AUTO_CAPTURE;
  PCRE2_UNGREEDY = DG_PCRE2_UNGREEDY;
  PCRE2_UTF = DG_PCRE2_UTF;
  PCRE2_NOTBOL = DG_PCRE2_NOTBOL;
  PCRE2_NOTEOL = DG_PCRE2_NOTEOL;
  PCRE2_NOTEMPTY = DG_PCRE2_NOTEMPTY;
  PCRE2_NOTEMPTY_ATSTART = DG_PCRE2_NOTEMPTY_ATSTART;
  PCRE2_COPY_MATCHED_SUBJECT = DG_PCRE2_COPY_MATCHED_SUBJECT;
  PCRE2_SUBSTITUTE_GLOBAL = DG_PCRE2_SUBSTITUTE_GLOBAL;
  PCRE2_SUBSTITUTE_EXTENDED = DG_PCRE2_SUBSTITUTE_EXTENDED;
  PCRE2_SUBSTITUTE_UNSET_EMPTY = DG_PCRE2_SUBSTITUTE_UNSET_EMPTY;
  PCRE2_SUBSTITUTE_UNKNOWN_UNSET = DG_PCRE2_SUBSTITUTE_UNKNOWN_UNSET;
  PCRE2_SUBSTITUTE_OVERFLOW_LENGTH = DG_PCRE2_SUBSTITUTE_OVERFLOW_LENGTH;
  PCRE2_SUBSTITUTE_LITERAL = DG_PCRE2_SUBSTITUTE_LITERAL;
  PCRE2_SUBSTITUTE_MATCHED = DG_PCRE2_SUBSTITUTE_MATCHED;
  PCRE2_SUBSTITUTE_REPLACEMENT_ONLY = DG_PCRE2_SUBSTITUTE_REPLACEMENT_ONLY;
  PCRE2_INFO_ALLOPTIONS = DG_PCRE2_INFO_ALLOPTIONS;
  PCRE2_INFO_ARGOPTIONS = DG_PCRE2_INFO_ARGOPTIONS;
  PCRE2_INFO_CAPTURECOUNT = DG_PCRE2_INFO_CAPTURECOUNT;
  PCRE2_INFO_MAXLOOKBEHIND = DG_PCRE2_INFO_MAXLOOKBEHIND;
  PCRE2_INFO_MINLENGTH = DG_PCRE2_INFO_MINLENGTH;
  PCRE2_INFO_NAMECOUNT = DG_PCRE2_INFO_NAMECOUNT;
  PCRE2_INFO_NAMEENTRYSIZE = DG_PCRE2_INFO_NAMEENTRYSIZE;
  PCRE2_INFO_NAMETABLE = DG_PCRE2_INFO_NAMETABLE;
  PCRE2_INFO_SIZE = DG_PCRE2_INFO_SIZE;
  PCRE2_CONFIG_BSR = DG_PCRE2_CONFIG_BSR;
  PCRE2_CONFIG_JIT = DG_PCRE2_CONFIG_JIT;
  PCRE2_CONFIG_NEWLINE = DG_PCRE2_CONFIG_NEWLINE;
  PCRE2_CONFIG_PARENSLIMIT = DG_PCRE2_CONFIG_PARENSLIMIT;
  PCRE2_CONFIG_MATCHLIMIT = DG_PCRE2_CONFIG_MATCHLIMIT;
  PCRE2_CONFIG_DEPTHLIMIT = DG_PCRE2_CONFIG_DEPTHLIMIT;
  PCRE2_CONFIG_UNICODE = DG_PCRE2_CONFIG_UNICODE;
  PCRE2_CONFIG_VERSION = DG_PCRE2_CONFIG_VERSION;
  PCRE2_NEWLINE_CR = DG_PCRE2_NEWLINE_CR;
  PCRE2_NEWLINE_LF = DG_PCRE2_NEWLINE_LF;
  PCRE2_NEWLINE_CRLF = DG_PCRE2_NEWLINE_CRLF;
  PCRE2_NEWLINE_ANY = DG_PCRE2_NEWLINE_ANY;
  PCRE2_NEWLINE_ANYCRLF = DG_PCRE2_NEWLINE_ANYCRLF;
  PCRE2_ERROR_NOMATCH = DG_PCRE2_ERROR_NOMATCH;
  PCRE2_ERROR_UTF8_ERR = DG_PCRE2_ERROR_UTF8_ERR;
  PCRE2_ERROR_UTF16_ERR = DG_PCRE2_ERROR_UTF16_ERR;
  PCRE2_ERROR_BADUTFOFFSET = DG_PCRE2_ERROR_BADUTFOFFSET;
  PCRE2_ERROR_BADDATA = DG_PCRE2_ERROR_BADDATA;
  PCRE2_ERROR_BADOFFSET = DG_PCRE2_ERROR_BADOFFSET;
  PCRE2_ERROR_BADOPTION = DG_PCRE2_ERROR_BADOPTION;
  PCRE2_ERROR_BADREPLACEMENT = DG_PCRE2_ERROR_BADREPLACEMENT;
  PCRE2_ERROR_DEPTHLIMIT = DG_PCRE2_ERROR_DEPTHLIMIT;
  PCRE2_ERROR_MATCHLIMIT = DG_PCRE2_ERROR_MATCHLIMIT;
  PCRE2_ERROR_NOMEMORY = DG_PCRE2_ERROR_NOMEMORY;
  PCRE2_ERROR_NOSUBSTRING = DG_PCRE2_ERROR_NOSUBSTRING;
  PCRE2_ERROR_NOUNIQUESUBSTRING = DG_PCRE2_ERROR_NOUNIQUESUBSTRING;
  PCRE2_ERROR_NULL = DG_PCRE2_ERROR_NULL;
  PCRE2_ERROR_UNAVAILABLE = DG_PCRE2_ERROR_UNAVAILABLE;
  PCRE2_ERROR_UNSET = DG_PCRE2_ERROR_UNSET;
  PCRE2_ERROR_BADSUBSPATTERN = DG_PCRE2_ERROR_BADSUBSPATTERN;
  pcre2_compile_8 = dg_pcre2_compile;
  pcre2_code_copy_8 = dg_pcre2_code_copy;
  pcre2_code_free_8 = dg_pcre2_code_free;
  pcre2_pattern_info_8 = dg_pcre2_pattern_info;
  pcre2_match_data_create_8 = dg_pcre2_match_data_create;
  pcre2_match_data_create_from_pattern_8 = dg_pcre2_match_data_create_from_pattern;
  pcre2_match_data_free_8 = dg_pcre2_match_data_free;
  pcre2_get_ovector_pointer_8 = dg_pcre2_get_ovector_pointer;
  pcre2_get_ovector_count_8 = dg_pcre2_get_ovector_count;
  pcre2_get_startchar_8 = dg_pcre2_get_startchar;
  pcre2_match_8 = dg_pcre2_match;
  pcre2_substring_number_from_name_8 = dg_pcre2_substring_number_from_name;
  pcre2_substring_length_bynumber_8 = dg_pcre2_substring_length_bynumber;
  pcre2_substring_length_byname_8 = dg_pcre2_substring_length_byname;
  pcre2_substring_copy_bynumber_8 = dg_pcre2_substring_copy_bynumber;
  pcre2_substring_copy_byname_8 = dg_pcre2_substring_copy_byname;
  pcre2_substring_get_bynumber_8 = dg_pcre2_substring_get_bynumber;
  pcre2_substring_get_byname_8 = dg_pcre2_substring_get_byname;
  pcre2_substring_free_8 = dg_pcre2_substring_free;
  pcre2_substitute_8 = dg_pcre2_substitute;
  pcre2_get_error_message_8 = dg_pcre2_get_error_message;
  pcre2_compile_16 = dg_pcre2_compile_16;
  pcre2_code_copy_16 = dg_pcre2_code_copy_16;
  pcre2_code_free_16 = dg_pcre2_code_free_16;
  pcre2_pattern_info_16 = dg_pcre2_pattern_info_16;
  pcre2_match_data_create_16 = dg_pcre2_match_data_create_16;
  pcre2_match_data_create_from_pattern_16 = dg_pcre2_match_data_create_from_pattern_16;
  pcre2_match_data_free_16 = dg_pcre2_match_data_free_16;
  pcre2_get_ovector_pointer_16 = dg_pcre2_get_ovector_pointer_16;
  pcre2_get_ovector_count_16 = dg_pcre2_get_ovector_count_16;
  pcre2_get_startchar_16 = dg_pcre2_get_startchar_16;
  pcre2_match_16 = dg_pcre2_match_16;
  pcre2_substring_number_from_name_16 = dg_pcre2_substring_number_from_name_16;
  pcre2_substring_length_bynumber_16 = dg_pcre2_substring_length_bynumber_16;
  pcre2_substring_length_byname_16 = dg_pcre2_substring_length_byname_16;
  pcre2_substring_copy_bynumber_16 = dg_pcre2_substring_copy_bynumber_16;
  pcre2_substring_copy_byname_16 = dg_pcre2_substring_copy_byname_16;
  pcre2_substring_get_bynumber_16 = dg_pcre2_substring_get_bynumber_16;
  pcre2_substring_get_byname_16 = dg_pcre2_substring_get_byname_16;
  pcre2_substring_free_16 = dg_pcre2_substring_free_16;
  pcre2_substitute_16 = dg_pcre2_substitute_16;
  pcre2_get_error_message_16 = dg_pcre2_get_error_message_16;
  pcre2_general_context_create = dg_pcre2_general_context_create;
  pcre2_general_context_copy = dg_pcre2_general_context_copy;
  pcre2_general_context_free = dg_pcre2_general_context_free;
  pcre2_compile_context_create = dg_pcre2_compile_context_create;
  pcre2_compile_context_copy = dg_pcre2_compile_context_copy;
  pcre2_compile_context_free = dg_pcre2_compile_context_free;
  pcre2_set_newline = dg_pcre2_set_newline;
  pcre2_set_parens_nest_limit = dg_pcre2_set_parens_nest_limit;
  pcre2_match_context_create = dg_pcre2_match_context_create;
  pcre2_match_context_copy = dg_pcre2_match_context_copy;
  pcre2_match_context_free = dg_pcre2_match_context_free;
  pcre2_set_match_limit = dg_pcre2_set_match_limit;
  pcre2_set_depth_limit = dg_pcre2_set_depth_limit;
  pcre2_compile = dg_pcre2_compile_16;
  pcre2_code_copy = dg_pcre2_code_copy_16;
  pcre2_code_free = dg_pcre2_code_free_16;
  pcre2_pattern_info = dg_pcre2_pattern_info_16;
  pcre2_match_data_create = dg_pcre2_match_data_create_16;
  pcre2_match_data_create_from_pattern = dg_pcre2_match_data_create_from_pattern_16;
  pcre2_match_data_free = dg_pcre2_match_data_free_16;
  pcre2_get_ovector_pointer = dg_pcre2_get_ovector_pointer_16;
  pcre2_get_ovector_count = dg_pcre2_get_ovector_count_16;
  pcre2_get_startchar = dg_pcre2_get_startchar_16;
  pcre2_match = dg_pcre2_match_16;
  pcre2_substring_number_from_name = dg_pcre2_substring_number_from_name_16;
  pcre2_substring_length_bynumber = dg_pcre2_substring_length_bynumber_16;
  pcre2_substring_length_byname = dg_pcre2_substring_length_byname_16;
  pcre2_substring_copy_bynumber = dg_pcre2_substring_copy_bynumber_16;
  pcre2_substring_copy_byname = dg_pcre2_substring_copy_byname_16;
  pcre2_substring_get_bynumber = dg_pcre2_substring_get_bynumber_16;
  pcre2_substring_get_byname = dg_pcre2_substring_get_byname_16;
  pcre2_substring_free = dg_pcre2_substring_free_16;
  pcre2_substitute = dg_pcre2_substitute_16;
  pcre2_get_error_message = dg_pcre2_get_error_message_16;
  pcre2_config = dg_pcre2_config;
  SBUF_POOL_BUF_SIZE = 256;
  SQUID_OPT_INCLUDE_SUBTREE = $00;
  SQUID_OPT_INCLUDE_FLATTEN = $01;
  SQUID_OPT_NO_INCLUDES = $02;
  SQUID_OPT_STRIP_COMMENTS = $04;
  SQUID_OK = 0;
  SQUID_ERR_NOMEM = -1;
  SQUID_ERR_IO = -2;
  SQUID_ERR_SYNTAX = -3;
  SQUID_ERR_UNCLOSED = -4;
  SQUID_ERR_COND_MISMATCH = -5;
  SQUID_ERR_CIRCULAR_INCLUDE = -6;
  SQUID_ERR_INCLUDE_MISSING = -7;
  SQUID_ERR_ABORTED = -8;
  SQUID_ERR_INVALID = -9;
  TRIE_TRAVERSE_ASC = 0;
  TRIE_TRAVERSE_DESC = 1;
  XML_ENC_AUTO = 0;
  XML_ENC_UTF8 = 1;
  XML_ENC_ANSI = 2;
  XML_OPT_DEFAULT = $00;
  XML_OPT_KEEP_COMMENTS = $01;
  XML_OPT_KEEP_PI = $02;
  XML_OPT_KEEP_WHITESPACE = $04;
  XML_OK = 0;
  XML_ERR_NOMEM = -1;
  XML_ERR_IO = -2;
  XML_ERR_SYNTAX = -3;
  XML_ERR_ENTITY = -4;
  XML_ERR_ENCODING = -5;
  XML_ERR_TAG_MISMATCH = -6;
  XML_ERR_UNCLOSED = -7;
  XML_ERR_ABORTED = -8;
  XML_ERR_INVALID = -9;

{ Unconverted C preprocessor macros:
  #define ARENA_DEFAULT_ALIGN (sizeof(arena_align_u))
  #define ARENA_BLOCK_HDR_SIZE      ((sizeof(arena_block) + (ARENA_DEFAULT_ALIGN - 1)) & ~(ARENA_DEFAULT_ALIGN - 1))
  #define ARENA_BLOCK_DATA(b) ((unsigned char *)(b) + ARENA_BLOCK_HDR_SIZE)
  #define AVL_USERSPACE(n) ((n) != NULL ? (void *)((avl_node *)(n) + 1) : NULL)
  #define AVL_HEADER(n)    ((n) != NULL ? ((avl_node *)(n) - 1) : NULL)
  #  define optarg              (dg_getopt_global_state()->dg_optarg)                                                    
  #  define optind              (dg_getopt_global_state()->dg_optind)                                            
  #  define opterr              (dg_getopt_global_state()->dg_opterr)                                                
  #  define optopt              (dg_getopt_global_state()->dg_optopt)                                                       
  #  define getopt_init()       dg_getopt_init(NULL)                                                                
  #  define optarg_w            (dg_getopt_global_state_w()->dg_optarg)                                                
  #  define optind_w            (dg_getopt_global_state_w()->dg_optind)                                        
  #  define opterr_w            (dg_getopt_global_state_w()->dg_opterr)                                            
  #  define optopt_w            (dg_getopt_global_state_w()->dg_optopt)                                                   
  #  define getopt_init_w()     dg_getopt_init_w(NULL)                                                            
  #define DG_V_USERSPACE(n) ((n) != NULL ? (void *)((dg_vertex *)(n) + 1) : NULL)
  #define DG_V_HEADER(p)    ((p) != NULL ? ((dg_vertex *)(p) - 1) : NULL)
  #define DG_E_USERSPACE(n) ((n) != NULL ? (void *)((dg_edge *)(n) + 1) : NULL)
  #define DG_E_HEADER(p)    ((p) != NULL ? ((dg_edge *)(p) - 1) : NULL)
  #define DLST_USERSPACE(n) ((n) != NULL ? (void *)((dlist_node *)(n) + 1) : NULL)
  #define DLST_HEADER(n)    ((n) != NULL ? ((dlist_node *)(n) - 1) : NULL)
  #define DOM_USERSPACE(n) ((n) != NULL ? (void *)((dom_node *)(n) + 1) : NULL)
  #define DOM_HEADER(n)    ((n) != NULL ? ((dom_node *)(n) - 1) : NULL)
  #define HEAP_USERSPACE(n) ((n) != NULL ? (void *)((heap_node *)(n) + 1) : NULL)
  #define HEAP_HEADER(n)    ((n) != NULL ? ((heap_node *)(n) - 1) : NULL)
  #define MMAP_KEY_USERSPACE(n) ((n) != NULL ? (void *)((mmap_key_node *)(n) + 1) : NULL)
  #define MMAP_KEY_HEADER(p)    ((p) != NULL ? ((mmap_key_node *)(p) - 1) : NULL)
  #define MMAP_VAL_USERSPACE(n) ((n) != NULL ? (void *)((mmap_val_node *)(n) + 1) : NULL)
  #define MMAP_VAL_HEADER(p)    ((p) != NULL ? ((mmap_val_node *)(p) - 1) : NULL)
  #define MPOOL_ALIGN_SIZE        (sizeof(mpool_align_u))
  #define MPOOL_ALIGN_UP(n)       (((n) + (MPOOL_ALIGN_SIZE - 1)) & ~(MPOOL_ALIGN_SIZE - 1))
  #define MPOOL_CHUNK_HEADER_SIZE (MPOOL_ALIGN_UP(sizeof(mpool_chunk)))
  #define MPOOL_CHUNK_DATA(c)     ((c) != NULL ? ((unsigned char *)(c) + MPOOL_CHUNK_HEADER_SIZE) : NULL)
  #define QUEUE_USERSPACE(ptr) ((ptr != NULL) ? ((void *)((queue_node *)(ptr) + 1)) : NULL)
  #define QUEUE_HEADER(n) ((n != NULL) ? ((queue_node *)(n) - 1) : NULL)
  #define RB_USERSPACE(n) ((n) != NULL ? (void *)((rb_node *)(n) + 1) : NULL)
  #define RB_HEADER(n)    ((n) != NULL ? ((rb_node *)(n) - 1) : NULL)
  #define RBUF_BUFFER(r)      ((r) != NULL ? (unsigned char *)(void *)((const char *)(r) + sizeof(rbuf)) : NULL)
  #define LIST_USERSPACE(n) ((n) != NULL ? (void *)((list_node *)(n) + 1) : NULL)
  #define LIST_HEADER(n)    ((n) != NULL ? ((list_node *)(n) - 1) : NULL)
  #define STACK_USERSPACE(ptr) ((ptr != NULL) ? ((void *)((stack_node *)(ptr) + 1)) : NULL)
  #define STACK_HEADER(n) ((n != NULL) ? ((stack_node *)(n) - 1) : NULL)
  #define TRIE_USERSPACE(n) ((n) != NULL ? (void *)((trie_node *)(n) + 1) : NULL)
  #define TRIE_HEADER(p)    ((p) != NULL ? ((trie_node *)(p) - 1) : NULL)
}

type
  { Forward pointer declarations }
  Parena_block = ^arena_block;
  Parena = ^arena;
  Parena_stats = ^arena_stats;
  Pavl_node = ^avl_node;
  PFILE_ = ^FILE_;
  Pavltree = ^avltree;
  PCardinal = ^Cardinal;
  Pbitset = ^bitset;
  Pcconv_encoding = ^cconv_encoding;
  PNativeUInt = ^NativeUInt;
  PByte = ^Byte;
  Psbuf = ^sbuf;
  Pdg_cconv_u16 = ^dg_cconv_u16;
  Pdg_cconv_u32 = ^dg_cconv_u32;
  Pcss_error = ^css_error;
  Pdom_tree = ^dom_tree;
  Pcss_node = ^css_node;
  Pdg_datetime = ^dg_datetime;
  PInteger = ^Integer;
  Pdg_dt_parts = ^dg_dt_parts;
  Ptm = ^tm;
  Pdg_moon_info = ^dg_moon_info;
  Pdg_fft_plan = ^dg_fft_plan;
  Pdg_complex = ^dg_complex;
  PDouble = ^Double;
  Pdg_filemap = ^dg_filemap;
  Pdg_u8 = ^dg_u8;
  Pdg_u16 = ^dg_u16;
  Pdg_u32 = ^dg_u32;
  Pdg_u64 = ^dg_u64;
  PSingle = ^Single;
  PPAnsiChar = ^PAnsiChar;
  PPWideChar = ^PWideChar;
  Pdg_getopt_data = ^dg_getopt_data;
  Pdg_getopt_data_w = ^dg_getopt_data_w;
  Pdgoption = ^dgoption;
  Pdgoption_w = ^dgoption_w;
  Pdg_mapfile = ^dg_mapfile;
  Pdg_vertex = ^dg_vertex;
  Pdg_edge = ^dg_edge;
  PPointer = ^Pointer;
  Pdigraph = ^digraph;
  Pdg_path = ^dg_path;
  Pdg_tsp_result = ^dg_tsp_result;
  Pdlist_node = ^dlist_node;
  Pdlist = ^dlist;
  Pdom_node = ^dom_node;
  Pdom_iter = ^dom_iter;
  Pheap_node = ^heap_node;
  PPheap_node = ^Pheap_node;
  Pheap = ^heap;
  Phtab_bucket = ^htab_bucket;
  Phtab = ^htab;
  Phtml_node = ^html_node;
  Phtml_resource = ^html_resource;
  Pmpool = ^mpool;
  Phtml_sax_callbacks = ^html_sax_callbacks;
  Phtml_error = ^html_error;
  Phtml_doc = ^html_doc;
  Phtml_uri = ^html_uri;
  Phtml_crawl_set = ^html_crawl_set;
  Phttpd_node = ^httpd_node;
  PPsbuf = ^Psbuf;
  Phttpd_file = ^httpd_file;
  Phttpd_error = ^httpd_error;
  PPhttpd_file = ^Phttpd_file;
  Phttpd_sax_callbacks = ^httpd_sax_callbacks;
  Phttpd_conf = ^httpd_conf;
  Pini_error = ^ini_error;
  Pini_node = ^ini_node;
  Pjson_sax_callbacks = ^json_sax_callbacks;
  Pjson_error = ^json_error;
  Pjson_node = ^json_node;
  Plru = ^lru;
  Plru_entry = ^lru_entry;
  Plru_stats = ^lru_stats;
  Pmmap_key_node = ^mmap_key_node;
  Pmmap_val_node = ^mmap_val_node;
  Pmultimap = ^multimap;
  Pmpool_slot = ^mpool_slot;
  Pmpool_chunk = ^mpool_chunk;
  Pnetrc_error = ^netrc_error;
  Pnetrc_node = ^netrc_node;
  Pparray = ^parray;
  Pqueue_node_t = ^queue_node_t;
  Pqueue_node = ^queue_node;
  Pqueue = ^queue;
  Prb_node = ^rb_node;
  Prbtree = ^rbtree;
  Prbuf = ^rbuf;
  Pdg_pcre2_uchar16 = ^dg_pcre2_uchar16;
  Pdg_pcre2_uchar32 = ^dg_pcre2_uchar32;
  Pdg_regexp_match = ^dg_regexp_match;
  Pdg_pcre2_general_context = ^dg_pcre2_general_context;
  Pdg_pcre2_compile_context = ^dg_pcre2_compile_context;
  Pdg_pcre2_match_context = ^dg_pcre2_match_context;
  Pdg_pcre2_size = ^dg_pcre2_size;
  Pdg_pcre2_code = ^dg_pcre2_code;
  Pdg_pcre2_match_data = ^dg_pcre2_match_data;
  Pdg_pcre2_uchar = ^dg_pcre2_uchar;
  PPdg_pcre2_uchar = ^Pdg_pcre2_uchar;
  Pdg_regexp_error = ^dg_regexp_error;
  Pdg_pcre2_uint32 = ^dg_pcre2_uint32;
  Pdg_pcre2_code_16 = ^dg_pcre2_code_16;
  Pdg_pcre2_match_data_16 = ^dg_pcre2_match_data_16;
  PPdg_pcre2_uchar16 = ^Pdg_pcre2_uchar16;
  Plist_node = ^list_node;
  Plist = ^list;
  Psquid_node = ^squid_node;
  Psquid_file = ^squid_file;
  Psquid_error = ^squid_error;
  PPsquid_file = ^Psquid_file;
  Psquid_sax_callbacks = ^squid_sax_callbacks;
  Psquid_conf = ^squid_conf;
  Pstack_node_t = ^stack_node_t;
  Pstack_node = ^stack_node;
  Pstack = ^stack;
  Ptrie_node = ^trie_node;
  Ptrie = ^trie;
  Pxml_sax_callbacks = ^xml_sax_callbacks;
  Pxml_error = ^xml_error;
  Pxml_node = ^xml_node;

  Tarena_align_u_fn_val = procedure(); cdecl;

  arena_align_u = record
    case Integer of
      0: (ptr_val: Pointer);
      1: (long_val: LongInt);
      2: (double_val: Double);
      3: (fn_val: Tarena_align_u_fn_val);
  end;

  arena_block = record
    next: Parena_block;
    capacity: NativeUInt;
    used: NativeUInt;
  end;

  arena_mark = record
    block: Parena_block;
    used: NativeUInt;
  end;

  arena_stats = record
    block_count: NativeUInt;
    default_block_size: NativeUInt;
    total_allocated: NativeUInt;
    total_capacity: NativeUInt;
    peak_allocated: NativeUInt;
    alloc_count: NativeUInt;
  end;

  arena = record
    head: Parena_block;
    tail: Parena_block;
    curr: Parena_block;
    default_block_size: NativeUInt;
    total_allocated: NativeUInt;
    total_capacity: NativeUInt;
    peak_allocated: NativeUInt;
    alloc_count: NativeUInt;
    auto_grow: Integer;
  end;

  avl_node = record
    parent: Pavl_node;
    left: Pavl_node;
    right: Pavl_node;
    height: Integer;
  end;

  avl_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  avl_visit_fn = function(data: Pointer; user_ctx: Pointer): Integer; cdecl;

  FILE_ = record end;

  avl_print_fn = procedure(fp: PFILE_; data: Pointer); cdecl;

  avl_free = procedure(ptr: Pointer); cdecl;

  avltree = record
    root: Pavl_node;
    size: NativeUInt;
    cmp: avl_cmp;
  end;

  bitset = record
    words: PCardinal;
    num_bits: NativeUInt;
    num_words: NativeUInt;
    cap_words: NativeUInt;
    inline_words: array[0..(BITSET_INLINE_WORDS) - 1] of Cardinal;
  end;

  bitset_visit_fn = function(bit: NativeUInt; user_ctx: Pointer): Integer; cdecl;

  dg_cconv_u16 = Word;

  dg_cconv_u32 = Cardinal;

  cconv_encoding = (
    CCONV_UNKNOWN = 0,
    CCONV_ASCII,
    CCONV_UTF8,
    CCONV_UTF16,
    CCONV_UTF16LE,
    CCONV_UTF16BE,
    CCONV_UCS2,
    CCONV_UCS2LE,
    CCONV_UCS2BE,
    CCONV_UTF32,
    CCONV_UTF32LE,
    CCONV_UTF32BE,
    CCONV_ISO_8859_1,
    CCONV_ISO_8859_2,
    CCONV_ISO_8859_3,
    CCONV_ISO_8859_4,
    CCONV_ISO_8859_5,
    CCONV_ISO_8859_6,
    CCONV_ISO_8859_7,
    CCONV_ISO_8859_8,
    CCONV_ISO_8859_9,
    CCONV_ISO_8859_11,
    CCONV_ISO_8859_13,
    CCONV_ISO_8859_15,
    CCONV_CP1250,
    CCONV_CP1251,
    CCONV_CP1252,
    CCONV_CP1253,
    CCONV_CP1254,
    CCONV_CP1255,
    CCONV_CP1256,
    CCONV_CP1257,
    CCONV_CP1258,
    CCONV_CP874,
    CCONV_CP437,
    CCONV_CP850,
    CCONV_CP852,
    CCONV_CP866,
    CCONV_KOI8_R,
    CCONV_KOI8_U,
    CCONV_MACROMAN
  );

  dg_cconv_encoding = cconv_encoding;

  sbuf = record
    data: PAnsiChar;
    len: NativeUInt;
    capacity: NativeUInt;
    is_pooled: Byte;
  end;

  css_type = (
    CSS_STYLESHEET = 0,
    CSS_RULE,
    CSS_DECLARATION,
    CSS_AT_RULE,
    CSS_COMMENT
  );

  css_node = record
    type_: css_type;
    name: Psbuf;
    value: Psbuf;
    inline_comment: Psbuf;
    important: Integer;
    is_block: Integer;
  end;

  css_error = record
    code: Integer;
    line: NativeUInt;
    col: NativeUInt;
    msg: array[0..127] of AnsiChar;
  end;

  dom_tree = record
    root: Pdom_node;
    size: NativeUInt;
  end;

  dg_datetime = Double;

  dg_dt_i64 = Int64;

  dg_dt_u64 = UInt64;

  dg_dt_parts = record
    year: Integer;
    month: Integer;
    day: Integer;
    hour: Integer;
    minute: Integer;
    second: Integer;
    millisecond: Integer;
  end;

  dg_moon_info = record
    phase: Double;
    illumination: Double;
    age_days: Double;
    phase_angle: Double;
    phase_id: Integer;
  end;

  tm = record end;

  time_t = record end;

  dg_complex = record
    re: Double;
    im: Double;
  end;

  dg_fft_plan = record end;

  dg_u8 = Byte;

  dg_u16 = Word;

  dg_u32 = Cardinal;

  dg_u64 = UInt64;

  dg_s64 = Int64;

  dg_filemap = record
    data: PByte;
    size: NativeUInt;
    pos: NativeUInt;
    endian: Integer;
    is_mapped: Integer;
    raw_map: Pointer;
    os_handle1: Pointer;
    os_handle2: Pointer;
  end;

  dgoption = record
    name: PAnsiChar;
    has_arg: Integer;
    flag: PInteger;
    val: Integer;
    desc: PAnsiChar;
  end;

  dgoption_w = record
    name: PWideChar;
    has_arg: Integer;
    flag: PInteger;
    val: Integer;
    desc: PWideChar;
  end;

  dg_getopt_data = record
    dg_optarg: PAnsiChar;
    dg_optind: Integer;
    dg_opterr: Integer;
    dg_optopt: Integer;
    initialized: Integer;
    nextchar: PAnsiChar;
    first_nonopt: Integer;
    last_nonopt: Integer;
  end;

  dg_getopt_data_w = record
    dg_optarg: PWideChar;
    dg_optind: Integer;
    dg_opterr: Integer;
    dg_optopt: Integer;
    initialized: Integer;
    nextchar: PWideChar;
    first_nonopt: Integer;
    last_nonopt: Integer;
  end;

  dg_mapfile = record end;

  dg_path_folder = (
    DG_FOLDER_HOME = 0,
    DG_FOLDER_DOWNLOADS,
    DG_FOLDER_DOCUMENTS,
    DG_FOLDER_PICTURES,
    DG_FOLDER_DESKTOP,
    DG_FOLDER_MUSIC,
    DG_FOLDER_VIDEOS,
    DG_FOLDER_CONFIG,
    DG_FOLDER_CACHE,
    DG_FOLDER_DATA,
    DG_FOLDER_TEMP
  );

  dg_edge = record
    from: Pdg_vertex;
    to_: Pdg_vertex;
    prev_out: Pdg_edge;
    next_out: Pdg_edge;
    prev_in: Pdg_edge;
    next_in: Pdg_edge;
    weight: Double;
  end;

  dg_vertex = record
    prev: Pdg_vertex;
    next: Pdg_vertex;
    out_head: Pdg_edge;
    out_tail: Pdg_edge;
    in_head: Pdg_edge;
    in_tail: Pdg_edge;
    out_degree: NativeUInt;
    in_degree: NativeUInt;
    index: NativeUInt;
  end;

  dg_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  dg_free = procedure(ptr: Pointer); cdecl;

  dg_print_fn = procedure(fp: PFILE_; data: Pointer); cdecl;

  digraph = record
    v_head: Pdg_vertex;
    v_tail: Pdg_vertex;
    v_count: NativeUInt;
    e_count: NativeUInt;
    cmp: dg_cmp;
  end;

  dg_path = record
    vertices: PPointer;
    vertex_count: NativeUInt;
    edges: PPointer;
    edge_count: NativeUInt;
    total_cost: Double;
  end;

  dg_tsp_result = record
    status: Integer;
    exact: Integer;
    total_cost: Double;
    ordered_stops: PPointer;
    stop_count: NativeUInt;
    route_vertices: PPointer;
    route_vertex_count: NativeUInt;
    route_edges: PPointer;
    route_edge_count: NativeUInt;
  end;

  dlist_node = record
    prev: Pdlist_node;
    next: Pdlist_node;
  end;

  dlist = record
    head: Pdlist_node;
    tail: Pdlist_node;
    size: NativeUInt;
  end;

  dlist_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  dlist_free = procedure(ptr: Pointer); cdecl;

  dom_node = record
    parent: Pdom_node;
    first_child: Pdom_node;
    last_child: Pdom_node;
    prev_sibling: Pdom_node;
    next_sibling: Pdom_node;
    pool_idx: Byte;
  end;

  dom_iter = record
    curr: Pdom_node;
    next: Pdom_node;
    stop: Pdom_node;
    reverse: Integer;
  end;

  dom_pred_fn = function(node: Pointer; ctx: Pointer): Integer; cdecl;

  dom_visit_fn = function(node: Pointer; ctx: Pointer): Integer; cdecl;

  dom_print_fn = procedure(fp: PFILE_; node: Pointer); cdecl;

  dom_free = procedure(ptr: Pointer); cdecl;

  heap_node = record
    index: NativeUInt;
    { skipped nested anonymous struct/union }
  end;

  heap_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  heap_print_fn = procedure(fp: PFILE_; data: Pointer); cdecl;

  heap = record
    items: PPheap_node;
    capacity: NativeUInt;
    size: NativeUInt;
    cmp: heap_cmp;
  end;

  Theap_clear_freenode = procedure(p1: Pointer); cdecl;

  Theap_kill_freenode = procedure(p1: Pointer); cdecl;

  sNativeUint = NativeInt;

  htab_hash_fn = function(key: Pointer): NativeUInt; cdecl;

  htab_cmp_fn = function(a: Pointer; b: Pointer): Integer; cdecl;

  htab_free_fn = procedure(ptr: Pointer); cdecl;

  htab_bucket = record
    hash: NativeUInt;
    key: Pointer;
    value: Pointer;
    state: Byte;
  end;

  htab = record
    buckets: Phtab_bucket;
    capacity: NativeUInt;
    size: NativeUInt;
    tombstones: NativeUInt;
    hash_fn: htab_hash_fn;
    cmp_fn: htab_cmp_fn;
  end;

  html_node_type = (
    HTML_DOCUMENT = 0,
    HTML_DOCTYPE,
    HTML_ELEMENT,
    HTML_ATTRIBUTE,
    HTML_TEXT,
    HTML_COMMENT,
    HTML_CDATA
  );

  html_res_type = (
    HTML_RES_LINK = 0,
    HTML_RES_IMAGE,
    HTML_RES_STYLESHEET,
    HTML_RES_SCRIPT,
    HTML_RES_FRAME,
    HTML_RES_MEDIA,
    HTML_RES_COUNT
  );

  html_node = record
    type_: html_node_type;
    name: Psbuf;
    value: Psbuf;
    line: NativeUInt;
    is_void: Integer;
  end;

  html_resource = record
    type_: html_res_type;
    node: Phtml_node;
    tag: Psbuf;
    attr: Psbuf;
    url: Psbuf;
    resolved_url: Psbuf;
    line: NativeUInt;
    next_all: Phtml_resource;
    next_type: Phtml_resource;
  end;

  html_error = record
    code: Integer;
    line: NativeUInt;
    col: NativeUInt;
    msg: array[0..159] of AnsiChar;
  end;

  mpool = record
    chunks: Pmpool_chunk;
    tail_chunk: Pmpool_chunk;
    alloc_chunk: Pmpool_chunk;
    free_list: Pmpool_slot;
    block_size: NativeUInt;
    stride: NativeUInt;
    blocks_per_chunk: NativeUInt;
    active_count: NativeUInt;
    total_capacity: NativeUInt;
  end;

  html_doc = record
    tree: Pdom_tree;
    res_pool: Pmpool;
    id_index: Phtab;
    base_url: Psbuf;
    all_head: Phtml_resource;
    all_tail: Phtml_resource;
    links_head: Phtml_resource;
    links_tail: Phtml_resource;
    images_head: Phtml_resource;
    images_tail: Phtml_resource;
    styles_head: Phtml_resource;
    styles_tail: Phtml_resource;
    scripts_head: Phtml_resource;
    scripts_tail: Phtml_resource;
    link_count: NativeUInt;
    image_count: NativeUInt;
    style_count: NativeUInt;
    script_count: NativeUInt;
  end;

  Thtml_sax_callbacks_on_doctype = function(ctx: Pointer; doctype: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_elem_start = function(ctx: Pointer; tag: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_attr = function(ctx: Pointer; tag: PAnsiChar; name: PAnsiChar; value: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_elem_open_end = function(ctx: Pointer; tag: PAnsiChar; is_void: Integer; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_elem_end = function(ctx: Pointer; tag: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_text = function(ctx: Pointer; text: PAnsiChar; len: NativeUInt; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_comment = function(ctx: Pointer; comment: PAnsiChar; len: NativeUInt; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_cdata = function(ctx: Pointer; data: PAnsiChar; len: NativeUInt; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_script = function(ctx: Pointer; src: PAnsiChar; type_: PAnsiChar; code: PAnsiChar; code_len: NativeUInt; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_style = function(ctx: Pointer; code: PAnsiChar; code_len: NativeUInt; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_link = function(ctx: Pointer; tag: PAnsiChar; attr: PAnsiChar; url: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_image = function(ctx: Pointer; tag: PAnsiChar; attr: PAnsiChar; url: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_stylesheet = function(ctx: Pointer; href: PAnsiChar; media: PAnsiChar; line: NativeUInt): Integer; cdecl;

  Thtml_sax_callbacks_on_error = procedure(ctx: Pointer; code: Integer; line: NativeUInt; col: NativeUInt; msg: PAnsiChar); cdecl;

  html_sax_callbacks = record
    on_doctype: Thtml_sax_callbacks_on_doctype;
    on_elem_start: Thtml_sax_callbacks_on_elem_start;
    on_attr: Thtml_sax_callbacks_on_attr;
    on_elem_open_end: Thtml_sax_callbacks_on_elem_open_end;
    on_elem_end: Thtml_sax_callbacks_on_elem_end;
    on_text: Thtml_sax_callbacks_on_text;
    on_comment: Thtml_sax_callbacks_on_comment;
    on_cdata: Thtml_sax_callbacks_on_cdata;
    on_script: Thtml_sax_callbacks_on_script;
    on_style: Thtml_sax_callbacks_on_style;
    on_link: Thtml_sax_callbacks_on_link;
    on_image: Thtml_sax_callbacks_on_image;
    on_stylesheet: Thtml_sax_callbacks_on_stylesheet;
    on_error: Thtml_sax_callbacks_on_error;
  end;

  html_res_visit_fn = function(user_ctx: Pointer; type_: html_res_type; tag: PAnsiChar; attr: PAnsiChar; url: PAnsiChar; line: NativeUInt): Integer; cdecl;

  html_uri = record
    scheme: Psbuf;
    userinfo: Psbuf;
    host: Psbuf;
    port: Psbuf;
    path: Psbuf;
    query: Psbuf;
    fragment: Psbuf;
    port_num: Integer;
    has_authority: Integer;
    is_relative: Integer;
  end;

  html_crawl_set = record
    allowed_types: Pbitset;
    visited_bits: Pbitset;
    url_to_id: Phtab;
    next_id: NativeUInt;
  end;

  httpd_node_type = (
    HTTPD_ROOT = 0,
    HTTPD_DIRECTIVE,
    HTTPD_SECTION,
    HTTPD_INCLUDE,
    HTTPD_INCLUDED_FILE,
    HTTPD_COMMENT,
    HTTPD_BLANK
  );

  httpd_node = record
    type_: httpd_node_type;
    name: Psbuf;
    args: PPsbuf;
    argc: NativeUInt;
    raw_text: Psbuf;
    file_id: NativeUInt;
    line_no: NativeUInt;
    next_same: Phttpd_node;
  end;

  httpd_file = record
    file_id: NativeUInt;
    path: Psbuf;
    include_depth: NativeUInt;
    dirty: Integer;
    file_root: Phttpd_node;
  end;

  httpd_error = record
    code: Integer;
    line: NativeUInt;
    file_: array[0..259] of AnsiChar;
    msg: array[0..159] of AnsiChar;
  end;

  Thttpd_sax_callbacks_on_file_enter = function(ctx: Pointer; file_: Phttpd_file): Integer; cdecl;

  Thttpd_sax_callbacks_on_file_exit = function(ctx: Pointer; file_: Phttpd_file): Integer; cdecl;

  Thttpd_sax_callbacks_on_directive = function(ctx: Pointer; file_: Phttpd_file; line_no: NativeUInt; name: PAnsiChar; args: PPsbuf; argc: NativeUInt): Integer; cdecl;

  Thttpd_sax_callbacks_on_section_start = function(ctx: Pointer; file_: Phttpd_file; line_no: NativeUInt; name: PAnsiChar; args: PPsbuf; argc: NativeUInt): Integer; cdecl;

  Thttpd_sax_callbacks_on_section_end = function(ctx: Pointer; file_: Phttpd_file; line_no: NativeUInt; name: PAnsiChar): Integer; cdecl;

  Thttpd_sax_callbacks_on_include = function(ctx: Pointer; file_: Phttpd_file; line_no: NativeUInt; pattern: PAnsiChar; is_optional: Integer): Integer; cdecl;

  Thttpd_sax_callbacks_on_comment = function(ctx: Pointer; file_: Phttpd_file; line_no: NativeUInt; text: PAnsiChar): Integer; cdecl;

  Thttpd_sax_callbacks_on_blank = function(ctx: Pointer; file_: Phttpd_file; line_no: NativeUInt): Integer; cdecl;

  Thttpd_sax_callbacks_on_error = procedure(ctx: Pointer; err: Phttpd_error); cdecl;

  httpd_sax_callbacks = record
    on_file_enter: Thttpd_sax_callbacks_on_file_enter;
    on_file_exit: Thttpd_sax_callbacks_on_file_exit;
    on_directive: Thttpd_sax_callbacks_on_directive;
    on_section_start: Thttpd_sax_callbacks_on_section_start;
    on_section_end: Thttpd_sax_callbacks_on_section_end;
    on_include: Thttpd_sax_callbacks_on_include;
    on_comment: Thttpd_sax_callbacks_on_comment;
    on_blank: Thttpd_sax_callbacks_on_blank;
    on_error: Thttpd_sax_callbacks_on_error;
  end;

  httpd_conf = record
    tree: Pdom_tree;
    index: Phtab;
    files: PPhttpd_file;
    file_count: NativeUInt;
    file_cap: NativeUInt;
    server_root: Psbuf;
    options: Integer;
  end;

  ini_node_type = (
    INI_ROOT = 0,
    INI_SECTION,
    INI_ENTRY,
    INI_COMMENT,
    INI_BLANK
  );

  ini_node = record
    type_: ini_node_type;
    name: Psbuf;
    value: Psbuf;
    inline_comment: Psbuf;
    comment_char: AnsiChar;
  end;

  ini_error = record
    code: Integer;
    line: NativeUInt;
    msg: array[0..127] of AnsiChar;
  end;

  json_type = (
    JSON_OBJECT = 0,
    JSON_ARRAY,
    JSON_STRING,
    JSON_NUMBER,
    JSON_BOOL,
    JSON_NULL
  );

  json_node = record
    type_: json_type;
    key: Psbuf;
    is_int: Integer;
    int_val: LongInt;
    num_val: Double;
    bool_val: Integer;
    str_val: Psbuf;
  end;

  Tjson_sax_callbacks_on_object_start = function(ctx: Pointer): Integer; cdecl;

  Tjson_sax_callbacks_on_object_end = function(ctx: Pointer): Integer; cdecl;

  Tjson_sax_callbacks_on_array_start = function(ctx: Pointer): Integer; cdecl;

  Tjson_sax_callbacks_on_array_end = function(ctx: Pointer): Integer; cdecl;

  Tjson_sax_callbacks_on_key = function(ctx: Pointer; key: PAnsiChar; len: NativeUInt): Integer; cdecl;

  Tjson_sax_callbacks_on_string = function(ctx: Pointer; val: PAnsiChar; len: NativeUInt): Integer; cdecl;

  Tjson_sax_callbacks_on_number = function(ctx: Pointer; raw: PAnsiChar; len: NativeUInt; num_val: Double; int_val: LongInt; is_int: Integer): Integer; cdecl;

  Tjson_sax_callbacks_on_bool = function(ctx: Pointer; val: Integer): Integer; cdecl;

  Tjson_sax_callbacks_on_null = function(ctx: Pointer): Integer; cdecl;

  Tjson_sax_callbacks_on_error = procedure(ctx: Pointer; err_code: Integer; line: NativeUInt; col: NativeUInt; msg: PAnsiChar); cdecl;

  json_sax_callbacks = record
    on_object_start: Tjson_sax_callbacks_on_object_start;
    on_object_end: Tjson_sax_callbacks_on_object_end;
    on_array_start: Tjson_sax_callbacks_on_array_start;
    on_array_end: Tjson_sax_callbacks_on_array_end;
    on_key: Tjson_sax_callbacks_on_key;
    on_string: Tjson_sax_callbacks_on_string;
    on_number: Tjson_sax_callbacks_on_number;
    on_bool: Tjson_sax_callbacks_on_bool;
    on_null: Tjson_sax_callbacks_on_null;
    on_error: Tjson_sax_callbacks_on_error;
  end;

  json_error = record
    code: Integer;
    line: NativeUInt;
    col: NativeUInt;
    msg: array[0..127] of AnsiChar;
  end;

  lru_hash_fn = htab_hash_fn;

  lru_cmp_fn = htab_cmp_fn;

  lru_free_fn = htab_free_fn;

  lru_evict_fn = procedure(key: Pointer; value: Pointer; user_ctx: Pointer); cdecl;

  lru_visit_fn = function(key: Pointer; value: Pointer; entry_hits: NativeUInt; user_ctx: Pointer): Integer; cdecl;

  lru_entry = record
    key: Pointer;
    value: Pointer;
    hits: NativeUInt;
  end;

  lru_stats = record
    capacity: NativeUInt;
    size: NativeUInt;
    hits: NativeUInt;
    misses: NativeUInt;
    evictions: NativeUInt;
    insertions: NativeUInt;
    updates: NativeUInt;
    pool_active: NativeUInt;
    pool_capacity: NativeUInt;
  end;

  lru = record
    map: Phtab;
    order: Pdlist;
    pool: Pmpool;
    max_entries: NativeUInt;
    free_key: lru_free_fn;
    free_val: lru_free_fn;
    on_evict: lru_evict_fn;
    evict_ctx: Pointer;
    hits: NativeUInt;
    misses: NativeUInt;
    evictions: NativeUInt;
    insertions: NativeUInt;
    updates: NativeUInt;
  end;

  mmap_val_node = record
    owner: Pmmap_key_node;
    prev: Pmmap_val_node;
    next: Pmmap_val_node;
  end;

  mmap_key_node = record
    left: Pmmap_key_node;
    right: Pmmap_key_node;
    parent: Pmmap_key_node;
    head: Pmmap_val_node;
    tail: Pmmap_val_node;
    val_count: NativeUInt;
    height: Integer;
  end;

  mmap_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  mmap_cmp_fn = function(a: Pointer; b: Pointer): Integer; cdecl;

  mmap_free_fn = procedure(ptr: Pointer); cdecl;

  mmap_print_fn = procedure(fp: PFILE_; ptr: Pointer); cdecl;

  multimap = record
    root: Pmmap_key_node;
    key_count: NativeUInt;
    val_count: NativeUInt;
    cmp: mmap_cmp;
    freekey: mmap_free_fn;
    freeval: mmap_free_fn;
  end;

  Tmpool_align_u_fn_val = procedure(); cdecl;

  mpool_align_u = record
    case Integer of
      0: (ptr_val: Pointer);
      1: (long_val: LongInt);
      2: (double_val: Double);
      3: (fn_val: Tmpool_align_u_fn_val);
  end;

  mpool_slot = record
    next: Pmpool_slot;
  end;

  mpool_chunk = record
    next: Pmpool_chunk;
    capacity: NativeUInt;
    used: NativeUInt;
  end;

  netrc_type = (
    NETRC_ROOT = 0,
    NETRC_MACHINE,
    NETRC_LOGIN,
    NETRC_PASSWORD,
    NETRC_ACCOUNT,
    NETRC_MACDEF,
    NETRC_COMMENT,
    NETRC_BLANK
  );

  netrc_node = record
    type_: netrc_type;
    name: Psbuf;
    value: Psbuf;
    inline_comment: Psbuf;
    is_default: Integer;
  end;

  netrc_error = record
    code: Integer;
    line: NativeUInt;
    col: NativeUInt;
    msg: array[0..127] of AnsiChar;
  end;

  parray_dupes = (
    PARRAY_DUP_ACCEPT = 0,
    PARRAY_DUP_IGNORE = 1,
    PARRAY_DUP_ERROR = 2
  );

  parray_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  parray_free_fn = procedure(item: Pointer); cdecl;

  parray_visit_fn = function(index: NativeUInt; item: Pointer; user_ctx: Pointer): Integer; cdecl;

  parray = record
    items: PPointer;
    count: NativeUInt;
    capacity: NativeUInt;
    cmp: parray_cmp;
    dupes: parray_dupes;
    sorted: Integer;
    auto_shrink: Integer;
    pool_mode: Integer;
    hdr_pooled: Integer;
    buf_pooled: Integer;
  end;

  queue_node_t = record
    next: Pqueue_node_t;
  end;

  queue_node = queue_node_t;

  queue_t = record
    count: NativeUInt;
    top: Pqueue_node;
    tail: Pqueue_node;
  end;

  queue = queue_t;

  queue_free = procedure(ptr: Pointer); cdecl;

  rb_node = record
    parent: Prb_node;
    left: Prb_node;
    right: Prb_node;
    color: Byte;
  end;

  rb_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  rb_visit_fn = function(data: Pointer; user_ctx: Pointer): Integer; cdecl;

  rb_print_fn = procedure(fp: PFILE_; data: Pointer); cdecl;

  rb_free = procedure(ptr: Pointer); cdecl;

  rbtree = record
    root: Prb_node;
    size: NativeUInt;
    cmp: rb_cmp;
  end;

  rbuf = record
    capacity: NativeUInt;
    elem_size: NativeUInt;
    head: NativeUInt;
    tail: NativeUInt;
    count: NativeUInt;
  end;

  dg_pcre2_uint32 = Cardinal;

  dg_pcre2_uchar = Byte;

  dg_pcre2_sptr = PByte;

  dg_pcre2_uchar16 = Word;

  dg_pcre2_sptr16 = Pdg_pcre2_uchar16;

  dg_pcre2_uchar32 = dg_pcre2_uint32;

  dg_pcre2_sptr32 = Pdg_pcre2_uchar32;

  dg_pcre2_size = NativeUInt;

  dg_pcre2_code = record end;

  dg_pcre2_match_data = record end;

  dg_pcre2_code_16 = record end;

  dg_pcre2_match_data_16 = record end;

  dg_pcre2_general_context = record end;

  dg_pcre2_compile_context = record end;

  dg_pcre2_match_context = record end;

  dg_regexp_error = record
    code: Integer;
    offset: NativeUInt;
    msg: array[0..127] of AnsiChar;
  end;

  dg_regexp_match = record
    count: Integer;
    start: array[0..(DG_REGEXP_MAX_CAPTURES) - 1] of NativeUInt;
    end_: array[0..(DG_REGEXP_MAX_CAPTURES) - 1] of NativeUInt;
  end;

  dg_regexp_iter_fn = function(match: Pdg_regexp_match; subject: PAnsiChar; user_ctx: Pointer): Integer; cdecl;

  dg_regexp_replace_fn = function(match: Pdg_regexp_match; subject: PAnsiChar; out_repl_len: PNativeUInt; user_ctx: Pointer): PAnsiChar; cdecl;

  Tdg_pcre2_general_context_create_private_malloc = function(p1: dg_pcre2_size; p2: Pointer): Pointer; cdecl;

  Tdg_pcre2_general_context_create_private_free = procedure(p1: Pointer; p2: Pointer); cdecl;

  list_node = record
    next: Plist_node;
  end;

  list = record
    head: Plist_node;
    tail: Plist_node;
    size: NativeUInt;
  end;

  list_cmp = function(a: Pointer; b: Pointer): Integer; cdecl;

  list_free = procedure(ptr: Pointer); cdecl;

  squid_node_type = (
    SQUID_ROOT = 0,
    SQUID_DIRECTIVE,
    SQUID_IF,
    SQUID_ELSE,
    SQUID_INCLUDE,
    SQUID_INCLUDED_FILE,
    SQUID_COMMENT,
    SQUID_BLANK
  );

  squid_node = record
    type_: squid_node_type;
    name: Psbuf;
    args: PPsbuf;
    argc: NativeUInt;
    raw_text: Psbuf;
    inline_comment: Psbuf;
    file_id: NativeUInt;
    line_no: NativeUInt;
    next_same: Psquid_node;
  end;

  squid_file = record
    file_id: NativeUInt;
    path: Psbuf;
    include_depth: NativeUInt;
    dirty: Integer;
    file_root: Psquid_node;
  end;

  squid_error = record
    code: Integer;
    line: NativeUInt;
    file_: array[0..259] of AnsiChar;
    msg: array[0..159] of AnsiChar;
  end;

  Tsquid_sax_callbacks_on_file_enter = function(ctx: Pointer; file_: Psquid_file): Integer; cdecl;

  Tsquid_sax_callbacks_on_file_exit = function(ctx: Pointer; file_: Psquid_file): Integer; cdecl;

  Tsquid_sax_callbacks_on_directive = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt; name: PAnsiChar; args: PPsbuf; argc: NativeUInt; inline_comment: PAnsiChar): Integer; cdecl;

  Tsquid_sax_callbacks_on_if_start = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt; args: PPsbuf; argc: NativeUInt; inline_comment: PAnsiChar): Integer; cdecl;

  Tsquid_sax_callbacks_on_else = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt; inline_comment: PAnsiChar): Integer; cdecl;

  Tsquid_sax_callbacks_on_if_end = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt; inline_comment: PAnsiChar): Integer; cdecl;

  Tsquid_sax_callbacks_on_include = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt; patterns: PPsbuf; pattern_count: NativeUInt; inline_comment: PAnsiChar): Integer; cdecl;

  Tsquid_sax_callbacks_on_comment = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt; text: PAnsiChar): Integer; cdecl;

  Tsquid_sax_callbacks_on_blank = function(ctx: Pointer; file_: Psquid_file; line_no: NativeUInt): Integer; cdecl;

  Tsquid_sax_callbacks_on_error = procedure(ctx: Pointer; err: Psquid_error); cdecl;

  squid_sax_callbacks = record
    on_file_enter: Tsquid_sax_callbacks_on_file_enter;
    on_file_exit: Tsquid_sax_callbacks_on_file_exit;
    on_directive: Tsquid_sax_callbacks_on_directive;
    on_if_start: Tsquid_sax_callbacks_on_if_start;
    on_else: Tsquid_sax_callbacks_on_else;
    on_if_end: Tsquid_sax_callbacks_on_if_end;
    on_include: Tsquid_sax_callbacks_on_include;
    on_comment: Tsquid_sax_callbacks_on_comment;
    on_blank: Tsquid_sax_callbacks_on_blank;
    on_error: Tsquid_sax_callbacks_on_error;
  end;

  squid_conf = record
    tree: Pdom_tree;
    index: Phtab;
    files: PPsquid_file;
    file_count: NativeUInt;
    file_cap: NativeUInt;
    options: Integer;
  end;

  stack_node_t = record
    next: Pstack_node_t;
  end;

  stack_node = stack_node_t;

  stack_t = record
    count: NativeUInt;
    top: Pstack_node;
    tail: Pstack_node;
  end;

  stack = stack_t;

  stack_free = procedure(ptr: Pointer); cdecl;

  trie_node = record
    parent: Ptrie_node;
    first_child: Ptrie_node;
    next_sibling: Ptrie_node;
    prev_sibling: Ptrie_node;
    key_byte: Byte;
    is_end: Byte;
    internal_node: Byte;
    { skipped nested anonymous struct/union }
  end;

  trie_free = procedure(ptr: Pointer); cdecl;

  trie_visit_fn = function(data: Pointer; user_ctx: Pointer): Integer; cdecl;

  trie_print_fn = procedure(fp: PFILE_; data: Pointer); cdecl;

  trie = record
    root: Ptrie_node;
    size: NativeUInt;
  end;

  xml_type = (
    XML_ELEMENT = 0,
    XML_ATTRIBUTE,
    XML_TEXT,
    XML_CDATA,
    XML_COMMENT,
    XML_PI
  );

  xml_node = record
    type_: xml_type;
    name: Psbuf;
    value: Psbuf;
  end;

  Txml_sax_callbacks_on_elem_start = function(ctx: Pointer; name: PAnsiChar; name_len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_attr = function(ctx: Pointer; name: PAnsiChar; name_len: NativeUInt; val: PAnsiChar; val_len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_elem_open_end = function(ctx: Pointer; name: PAnsiChar; name_len: NativeUInt; is_self_closing: Integer): Integer; cdecl;

  Txml_sax_callbacks_on_elem_end = function(ctx: Pointer; name: PAnsiChar; name_len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_text = function(ctx: Pointer; text: PAnsiChar; len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_cdata = function(ctx: Pointer; data: PAnsiChar; len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_comment = function(ctx: Pointer; text: PAnsiChar; len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_pi = function(ctx: Pointer; target: PAnsiChar; target_len: NativeUInt; data: PAnsiChar; data_len: NativeUInt): Integer; cdecl;

  Txml_sax_callbacks_on_error = procedure(ctx: Pointer; err_code: Integer; line: NativeUInt; col: NativeUInt; msg: PAnsiChar); cdecl;

  xml_sax_callbacks = record
    on_elem_start: Txml_sax_callbacks_on_elem_start;
    on_attr: Txml_sax_callbacks_on_attr;
    on_elem_open_end: Txml_sax_callbacks_on_elem_open_end;
    on_elem_end: Txml_sax_callbacks_on_elem_end;
    on_text: Txml_sax_callbacks_on_text;
    on_cdata: Txml_sax_callbacks_on_cdata;
    on_comment: Txml_sax_callbacks_on_comment;
    on_pi: Txml_sax_callbacks_on_pi;
    on_error: Txml_sax_callbacks_on_error;
  end;

  xml_error = record
    code: Integer;
    line: NativeUInt;
    col: NativeUInt;
    msg: array[0..127] of AnsiChar;
  end;

{ External C DLL / shared library functions }
function arena_init(block_size: NativeUInt): Parena; cdecl; external LIB_NAME;
function arena_init_ex(block_size: NativeUInt; auto_grow: Integer): Parena; cdecl; external LIB_NAME;
procedure arena_clear(a: Parena); cdecl; external LIB_NAME;
procedure arena_trim(a: Parena); cdecl; external LIB_NAME;
procedure arena_kill(a: Parena); cdecl; external LIB_NAME;
function arena_alloc(a: Parena; size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function arena_calloc(a: Parena; nmemb: NativeUInt; size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function arena_alloc_aligned(a: Parena; size: NativeUInt; alignment: NativeUInt): Pointer; cdecl; external LIB_NAME;
function arena_realloc(a: Parena; ptr: Pointer; old_size: NativeUInt; new_size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function arena_realloc_zero(a: Parena; ptr: Pointer; old_size: NativeUInt; new_size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function arena_strdup(a: Parena; str: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function arena_strndup(a: Parena; str: PAnsiChar; max_len: NativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function arena_memdup(a: Parena; src: Pointer; size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function arena_save(a: Parena): arena_mark; cdecl; external LIB_NAME;
procedure arena_restore(a: Parena; mark: arena_mark); cdecl; external LIB_NAME;
function arena_owns(a: Parena; ptr: Pointer): Integer; cdecl; external LIB_NAME;
function arena_allocated(a: Parena): NativeUInt; cdecl; external LIB_NAME;
function arena_capacity(a: Parena): NativeUInt; cdecl; external LIB_NAME;
function arena_remaining(a: Parena): NativeUInt; cdecl; external LIB_NAME;
function arena_block_count(a: Parena): NativeUInt; cdecl; external LIB_NAME;
procedure arena_get_stats(a: Parena; out_stats: Parena_stats); cdecl; external LIB_NAME;
function avl_init(cmp: avl_cmp): Pavltree; cdecl; external LIB_NAME;
procedure avl_clear(t: Pavltree; fn: avl_free); cdecl; external LIB_NAME;
procedure avl_kill(t: Pavltree; fn: avl_free); cdecl; external LIB_NAME;
function avl_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure avl_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function avl_insert(t: Pavltree; data: Pointer): Pointer; cdecl; external LIB_NAME;
function avl_search(t: Pavltree; key: Pointer): Pointer; cdecl; external LIB_NAME;
function avl_delete(t: Pavltree; key: Pointer): Pointer; cdecl; external LIB_NAME;
function avl_remove(t: Pavltree; data: Pointer): Pointer; cdecl; external LIB_NAME;
function avl_size(t: Pavltree): NativeUInt; cdecl; external LIB_NAME;
function avl_getfirst(t: Pavltree): Pointer; cdecl; external LIB_NAME;
function avl_getlast(t: Pavltree): Pointer; cdecl; external LIB_NAME;
function avl_getnext(prev: Pointer): Pointer; cdecl; external LIB_NAME;
function avl_getprev(curr: Pointer): Pointer; cdecl; external LIB_NAME;
function avl_traverse(t: Pavltree; order: Integer; visit: avl_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
procedure avl_dump(t: Pavltree; fp: PFILE_; print_fn: avl_print_fn); cdecl; external LIB_NAME;
function avl_dumptofile(t: Pavltree; filename: PAnsiChar; wfilename: PWideChar; print_fn: avl_print_fn): Integer; cdecl; external LIB_NAME;
function bitset_init(num_bits: NativeUInt): Pbitset; cdecl; external LIB_NAME;
function bitset_clone(bs: Pbitset): Pbitset; cdecl; external LIB_NAME;
function bitset_resize(bs: Pbitset; new_num_bits: NativeUInt): Integer; cdecl; external LIB_NAME;
procedure bitset_clear(bs: Pbitset); cdecl; external LIB_NAME;
procedure bitset_set_all(bs: Pbitset); cdecl; external LIB_NAME;
procedure bitset_kill(bs: Pbitset); cdecl; external LIB_NAME;
function bitset_set(bs: Pbitset; bit: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_set_grow(bs: Pbitset; bit: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_clear_bit(bs: Pbitset; bit: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_toggle(bs: Pbitset; bit: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_test(bs: Pbitset; bit: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_set_range(bs: Pbitset; start: NativeUInt; end_: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_clear_range(bs: Pbitset; start: NativeUInt; end_: NativeUInt): Integer; cdecl; external LIB_NAME;
function bitset_size(bs: Pbitset): NativeUInt; cdecl; external LIB_NAME;
function bitset_count(bs: Pbitset): NativeUInt; cdecl; external LIB_NAME;
function bitset_any(bs: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_none(bs: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_all(bs: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_equals(a: Pbitset; b: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_is_subset(sub: Pbitset; super: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_find_first(bs: Pbitset): NativeUInt; cdecl; external LIB_NAME;
function bitset_find_next(bs: Pbitset; pos: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function bitset_find_first_zero(bs: Pbitset): NativeUInt; cdecl; external LIB_NAME;
function bitset_for_each(bs: Pbitset; visit: bitset_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function bitset_copy(dst: Pbitset; src: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_and(dst: Pbitset; src: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_or(dst: Pbitset; src: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_xor(dst: Pbitset; src: Pbitset): Integer; cdecl; external LIB_NAME;
function bitset_diff(dst: Pbitset; src: Pbitset): Integer; cdecl; external LIB_NAME;
procedure bitset_not(bs: Pbitset); cdecl; external LIB_NAME;
function bitset_to_str(bs: Pbitset; buf: PAnsiChar; buf_size: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function bitset_from_str(str: PAnsiChar): Pbitset; cdecl; external LIB_NAME;
function dg_cconv_parse_name(name: PAnsiChar): cconv_encoding; cdecl; external LIB_NAME;
function dg_cconv_encoding_name(enc: cconv_encoding): PAnsiChar; cdecl; external LIB_NAME;
function dg_cconv_nul_width(enc: cconv_encoding): NativeUInt; cdecl; external LIB_NAME;
function dg_cconv_detect_bom(buf: Pointer; byte_len: NativeUInt; out_enc: Pcconv_encoding; out_bom_bytes: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_cconv_write_bom(enc: cconv_encoding; dst: Pointer; dst_cap: NativeUInt; out_written: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_cconv_decode_cp(enc: cconv_encoding; src: PByte; len: NativeUInt; out_cp: PCardinal; out_consumed: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_cconv_encode_cp(enc: cconv_encoding; cp: Cardinal; dst: PByte; cap: NativeUInt; out_written: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_cconv_validate(enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; out_cp_count: PNativeUInt; out_err_offset: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_cconv_convert(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; dst_enc: cconv_encoding; dst: Pointer; dst_cap: NativeUInt; out_bytes: PNativeUInt; flags: Integer): Integer; cdecl; external LIB_NAME;
function dg_cconv_to_sbuf(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; dst_enc: cconv_encoding; out_: Psbuf; flags: Integer): Integer; cdecl; external LIB_NAME;
function dg_cconv_alloc_utf8(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_cconv_alloc_utf16(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; out_units: PNativeUInt; flags: Integer): Pdg_cconv_u16; cdecl; external LIB_NAME;
function dg_cconv_alloc_utf32(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; out_units: PNativeUInt; flags: Integer): Pdg_cconv_u32; cdecl; external LIB_NAME;
function dg_cconv_alloc_cstr(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; dst_enc: cconv_encoding; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_cconv_alloc_wchar(src_enc: cconv_encoding; src: Pointer; src_bytes: NativeUInt; out_wchars: PNativeUInt; flags: Integer): PWideChar; cdecl; external LIB_NAME;
function dg_cconv_from_wchar_utf8(wstr: PWideChar; wlen: NativeUInt; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
procedure dg_cconv_free(ptr: Pointer); cdecl; external LIB_NAME;
function dg_utf8_toutf16(utf8: PAnsiChar; utf8_len: NativeUInt; out_units: PNativeUInt; flags: Integer): Pdg_cconv_u16; cdecl; external LIB_NAME;
function dg_utf16_toutf8(utf16: Pdg_cconv_u16; utf16_units: NativeUInt; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_utf8_toutf32(utf8: PAnsiChar; utf8_len: NativeUInt; out_units: PNativeUInt; flags: Integer): Pdg_cconv_u32; cdecl; external LIB_NAME;
function dg_utf32_toutf8(utf32: Pdg_cconv_u32; utf32_units: NativeUInt; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_utf8_toansi(utf8: PAnsiChar; utf8_len: NativeUInt; ansi_enc: cconv_encoding; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_ansi_toutf8(ansi: PAnsiChar; ansi_len: NativeUInt; ansi_enc: cconv_encoding; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_utf16_toansi(utf16: Pdg_cconv_u16; utf16_units: NativeUInt; ansi_enc: cconv_encoding; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_ansi_toutf16(ansi: PAnsiChar; ansi_len: NativeUInt; ansi_enc: cconv_encoding; out_units: PNativeUInt; flags: Integer): Pdg_cconv_u16; cdecl; external LIB_NAME;
function dg_utf8_towchar(utf8: PAnsiChar; utf8_len: NativeUInt; out_wchars: PNativeUInt; flags: Integer): PWideChar; cdecl; external LIB_NAME;
function dg_wchar_toutf8(wstr: PWideChar; wlen: NativeUInt; out_len: PNativeUInt; flags: Integer): PAnsiChar; cdecl; external LIB_NAME;
function css_parse_str(src: PAnsiChar; len: NativeUInt; options: Integer; err: Pcss_error): Pdom_tree; cdecl; external LIB_NAME;
function css_parse_stream(fp: PFILE_; options: Integer; err: Pcss_error): Pdom_tree; cdecl; external LIB_NAME;
function css_parse_file(filename: PAnsiChar; wfilename: PWideChar; options: Integer; err: Pcss_error): Pdom_tree; cdecl; external LIB_NAME;
function css_new_stylesheet(): Pcss_node; cdecl; external LIB_NAME;
function css_new_rule(selector: PAnsiChar): Pcss_node; cdecl; external LIB_NAME;
function css_new_declaration(prop: PAnsiChar; value: PAnsiChar; important: Integer): Pcss_node; cdecl; external LIB_NAME;
function css_new_at_rule(name: PAnsiChar; prelude: PAnsiChar; is_block: Integer): Pcss_node; cdecl; external LIB_NAME;
function css_new_comment(text: PAnsiChar): Pcss_node; cdecl; external LIB_NAME;
procedure css_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure css_kill(doc: Pdom_tree); cdecl; external LIB_NAME;
function css_root(doc: Pdom_tree): Pcss_node; cdecl; external LIB_NAME;
function css_selector_list_match(selector_list: PAnsiChar; single_selector: PAnsiChar): Integer; cdecl; external LIB_NAME;
function css_find_rule(scope: Pcss_node; selector: PAnsiChar): Pcss_node; cdecl; external LIB_NAME;
function css_find_at_rule(scope: Pcss_node; name: PAnsiChar; prelude_substr: PAnsiChar): Pcss_node; cdecl; external LIB_NAME;
function css_get_decl(rule_or_at: Pcss_node; prop: PAnsiChar): Pcss_node; cdecl; external LIB_NAME;
function css_get_prop(rule_or_at: Pcss_node; prop: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function css_set_prop(doc: Pdom_tree; rule_or_at: Pcss_node; prop: PAnsiChar; value: PAnsiChar; important: Integer): Pcss_node; cdecl; external LIB_NAME;
function css_remove_prop(doc: Pdom_tree; rule_or_at: Pcss_node; prop: PAnsiChar): Integer; cdecl; external LIB_NAME;
function css_to_sbuf(doc: Pdom_tree; out_: Psbuf; pretty: Integer): Integer; cdecl; external LIB_NAME;
function css_save_stream(doc: Pdom_tree; fp: PFILE_; pretty: Integer): Integer; cdecl; external LIB_NAME;
function css_save_file(doc: Pdom_tree; filename: PAnsiChar; wfilename: PWideChar; pretty: Integer): Integer; cdecl; external LIB_NAME;
procedure css_dump_tree(doc: Pdom_tree; fp: PFILE_); cdecl; external LIB_NAME;
function dg_dt_is_leap_year(year: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_is_leap_year_julian(year: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_days_in_month(year: Integer; month: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_days_in_year(year: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_is_valid_date(year: Integer; month: Integer; day: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_is_valid_time(hour: Integer; minute: Integer; second: Integer; ms: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_is_valid_datetime(year: Integer; month: Integer; day: Integer; hour: Integer; minute: Integer; second: Integer; ms: Integer): Integer; cdecl; external LIB_NAME;
function dg_dt_encode_date(year: Integer; month: Integer; day: Integer; out_: Pdg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_encode_time(hour: Integer; minute: Integer; second: Integer; ms: Integer; out_: Pdg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_encode_datetime(year: Integer; month: Integer; day: Integer; hour: Integer; minute: Integer; second: Integer; ms: Integer; out_: Pdg_datetime): Integer; cdecl; external LIB_NAME;
procedure dg_dt_decode_date(dt: dg_datetime; year: PInteger; month: PInteger; day: PInteger); cdecl; external LIB_NAME;
procedure dg_dt_decode_time(dt: dg_datetime; hour: PInteger; minute: PInteger; second: PInteger; ms: PInteger); cdecl; external LIB_NAME;
procedure dg_dt_decode(dt: dg_datetime; out_: Pdg_dt_parts); cdecl; external LIB_NAME;
function dg_dt_now_utc(): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_now_local(): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_today(): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_from_unix(unix_sec: Double): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_to_unix(dt: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_from_unix_ms(unix_ms: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_to_unix_ms(dt: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_from_tm(tm_val: Ptm; ms: Integer; out_: Pdg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_to_tm(dt: dg_datetime; out_tm: Ptm): Integer; cdecl; external LIB_NAME;
function dg_dt_from_time_t(t: time_t): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_to_time_t(dt: dg_datetime): time_t; cdecl; external LIB_NAME;
function dg_dt_tick_count64(): dg_dt_u64; cdecl; external LIB_NAME;
function dg_dt_tick_us64(): dg_dt_u64; cdecl; external LIB_NAME;
function dg_dt_to_julian_day(dt: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_from_julian_day(jd: Double): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_to_mjd(dt: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_from_mjd(mjd: Double): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_encode_julian_cal(year: Integer; month: Integer; day: Integer; out_: Pdg_datetime): Integer; cdecl; external LIB_NAME;
procedure dg_dt_decode_julian_cal(dt: dg_datetime; year: PInteger; month: PInteger; day: PInteger); cdecl; external LIB_NAME;
function dg_dt_day_of_week(dt: dg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_iso_day_of_week(dt: dg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_day_of_year(dt: dg_datetime): Integer; cdecl; external LIB_NAME;
procedure dg_dt_iso_week(dt: dg_datetime; out_iso_year: PInteger; out_iso_week: PInteger; out_iso_dow: PInteger); cdecl; external LIB_NAME;
function dg_dt_date_of(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_time_of(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_start_of_day(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_end_of_day(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_start_of_month(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_end_of_month(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_start_of_year(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_end_of_year(dt: dg_datetime): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_compare(a: dg_datetime; b: dg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_compare_date(a: dg_datetime; b: dg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_same_day(a: dg_datetime; b: dg_datetime): Integer; cdecl; external LIB_NAME;
function dg_dt_inc_year(dt: dg_datetime; years: Integer): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_month(dt: dg_datetime; months: Integer): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_week(dt: dg_datetime; weeks: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_day(dt: dg_datetime; days: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_hour(dt: dg_datetime; hours: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_minute(dt: dg_datetime; minutes: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_second(dt: dg_datetime; seconds: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_inc_ms(dt: dg_datetime; ms: dg_dt_i64): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_years_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_months_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_weeks_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_days_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_hours_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_minutes_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_seconds_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_ms_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_year_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_month_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_week_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_day_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_hour_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_minute_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_second_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_ms_span(a: dg_datetime; b: dg_datetime): Double; cdecl; external LIB_NAME;
function dg_dt_days_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_days_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_ms_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_ms_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_years_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_years_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_months_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_months_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_days_to_now(target: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_days_since_now(past: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_years_to_now(target: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_years_since_now(past: dg_datetime): dg_dt_i64; cdecl; external LIB_NAME;
function dg_dt_easter(year: Integer): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_easter_orthodox(year: Integer): dg_datetime; cdecl; external LIB_NAME;
function dg_dt_moon_phase(dt: dg_datetime; out_: Pdg_moon_info): Integer; cdecl; external LIB_NAME;
function dg_dt_moon_phase_name(phase_id: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_dt_format_iso(dt: dg_datetime; buf: PAnsiChar; cap: NativeUInt; include_ms: Integer): NativeUInt; cdecl; external LIB_NAME;
function dg_dt_parse_iso(str: PAnsiChar; out_: Pdg_datetime): Integer; cdecl; external LIB_NAME;
function dg_fft_is_pow2(n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_fft_next_pow2(n: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_fft_plan_create(n: NativeUInt): Pdg_fft_plan; cdecl; external LIB_NAME;
procedure dg_fft_plan_destroy(plan: Pdg_fft_plan); cdecl; external LIB_NAME;
function dg_fft_plan_size(plan: Pdg_fft_plan): NativeUInt; cdecl; external LIB_NAME;
function dg_fft_exec(plan: Pdg_fft_plan; in_: Pdg_complex; out_: Pdg_complex; dir: Integer): Integer; cdecl; external LIB_NAME;
function dg_fft(data: Pdg_complex; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_ifft(data: Pdg_complex; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_fft_real(in_: PDouble; out_: Pdg_complex; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_ifft_real(in_: Pdg_complex; out_: PDouble; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_fft_magnitude(spec: Pdg_complex; out_mag: PDouble; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_fft_power(spec: Pdg_complex; out_pow: PDouble; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_fft_apply_window(samples: PDouble; n: NativeUInt; window_type: Integer): Integer; cdecl; external LIB_NAME;
function dg_fft_convolve(a: PDouble; na: NativeUInt; b: PDouble; nb: NativeUInt; out_: PDouble; out_len: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_mopen(path: PAnsiChar): Pdg_filemap; cdecl; external LIB_NAME;
function dg_mopen_w(path: PWideChar): Pdg_filemap; cdecl; external LIB_NAME;
function dg_mopen_mem(buf: Pointer; len: NativeUInt): Pdg_filemap; cdecl; external LIB_NAME;
procedure dg_mclose(fm: Pdg_filemap); cdecl; external LIB_NAME;
function dg_mseek(fm: Pdg_filemap; offset: dg_s64; whence: Integer): Integer; cdecl; external LIB_NAME;
function dg_mskip(fm: Pdg_filemap; bytes: NativeUInt): Integer; cdecl; external LIB_NAME;
procedure dg_mrewind(fm: Pdg_filemap); cdecl; external LIB_NAME;
function dg_mtell(fm: Pdg_filemap): NativeUInt; cdecl; external LIB_NAME;
function dg_msize(fm: Pdg_filemap): NativeUInt; cdecl; external LIB_NAME;
function dg_mremaining(fm: Pdg_filemap): NativeUInt; cdecl; external LIB_NAME;
function dg_meof(fm: Pdg_filemap): Integer; cdecl; external LIB_NAME;
function dg_mdata(fm: Pdg_filemap): PByte; cdecl; external LIB_NAME;
function dg_mptr(fm: Pdg_filemap): PByte; cdecl; external LIB_NAME;
procedure dg_mset_endian(fm: Pdg_filemap; endian: Integer); cdecl; external LIB_NAME;
function dg_mget_endian(fm: Pdg_filemap): Integer; cdecl; external LIB_NAME;
function dg_mread(fm: Pdg_filemap; dst: Pointer; len: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_mread_exact(fm: Pdg_filemap; dst: Pointer; len: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_mview(fm: Pdg_filemap; len: NativeUInt): Pointer; cdecl; external LIB_NAME;
function dg_mpeek1(fm: Pdg_filemap; out_: Pdg_u8): Integer; cdecl; external LIB_NAME;
function dg_mget1(fm: Pdg_filemap; out_: Pdg_u8): Integer; cdecl; external LIB_NAME;
function dg_mget2(fm: Pdg_filemap; out_: Pdg_u16): Integer; cdecl; external LIB_NAME;
function dg_mget4(fm: Pdg_filemap; out_: Pdg_u32): Integer; cdecl; external LIB_NAME;
function dg_mget8(fm: Pdg_filemap; out_: Pdg_u64): Integer; cdecl; external LIB_NAME;
function dg_mgetfloat(fm: Pdg_filemap; out_: PSingle): Integer; cdecl; external LIB_NAME;
function dg_mgetdouble(fm: Pdg_filemap; out_: PDouble): Integer; cdecl; external LIB_NAME;
function dg_mgetcstr(fm: Pdg_filemap; out_len: PNativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function dg_getdelim(lineptr: PPAnsiChar; n: PNativeUInt; delim: Integer; stream: PFILE_): NativeInt; cdecl; external LIB_NAME;
function dg_getline(lineptr: PPAnsiChar; n: PNativeUInt; stream: PFILE_): NativeInt; cdecl; external LIB_NAME;
function dg_getdelim_to_sbuf(out_: Psbuf; delim: Integer; stream: PFILE_): NativeInt; cdecl; external LIB_NAME;
function dg_getline_to_sbuf(out_: Psbuf; stream: PFILE_): NativeInt; cdecl; external LIB_NAME;
function dg_getdelim_w(lineptr: PPWideChar; n: PNativeUInt; delim: WideChar; stream: PFILE_): NativeInt; cdecl; external LIB_NAME;
function dg_getline_w(lineptr: PPWideChar; n: PNativeUInt; stream: PFILE_): NativeInt; cdecl; external LIB_NAME;
procedure dg_getline_free(ptr: Pointer); cdecl; external LIB_NAME;
function dg_getopt_global_state(): Pdg_getopt_data; cdecl; external LIB_NAME;
function dg_getopt_global_state_w(): Pdg_getopt_data_w; cdecl; external LIB_NAME;
procedure dg_getopt_init(d: Pdg_getopt_data); cdecl; external LIB_NAME;
procedure dg_getopt_init_w(d: Pdg_getopt_data_w); cdecl; external LIB_NAME;
function dg_getopt(argc: Integer; argv: PPAnsiChar; optstring: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_getopt_long(argc: Integer; argv: PPAnsiChar; optstring: PAnsiChar; longopts: Pdgoption; longindex: PInteger): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_only(argc: Integer; argv: PPAnsiChar; optstring: PAnsiChar; longopts: Pdgoption; longindex: PInteger): Integer; cdecl; external LIB_NAME;
function dg_getopt_r(argc: Integer; argv: PPAnsiChar; optstring: PAnsiChar; d: Pdg_getopt_data): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_r(argc: Integer; argv: PPAnsiChar; optstring: PAnsiChar; longopts: Pdgoption; longindex: PInteger; d: Pdg_getopt_data): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_only_r(argc: Integer; argv: PPAnsiChar; optstring: PAnsiChar; longopts: Pdgoption; longindex: PInteger; d: Pdg_getopt_data): Integer; cdecl; external LIB_NAME;
function dg_getopt_w(argc: Integer; argv: PPWideChar; optstring: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_w(argc: Integer; argv: PPWideChar; optstring: PWideChar; longopts: Pdgoption_w; longindex: PInteger): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_only_w(argc: Integer; argv: PPWideChar; optstring: PWideChar; longopts: Pdgoption_w; longindex: PInteger): Integer; cdecl; external LIB_NAME;
function dg_getopt_r_w(argc: Integer; argv: PPWideChar; optstring: PWideChar; d: Pdg_getopt_data_w): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_r_w(argc: Integer; argv: PPWideChar; optstring: PWideChar; longopts: Pdgoption_w; longindex: PInteger; d: Pdg_getopt_data_w): Integer; cdecl; external LIB_NAME;
function dg_getopt_long_only_r_w(argc: Integer; argv: PPWideChar; optstring: PWideChar; longopts: Pdgoption_w; longindex: PInteger; d: Pdg_getopt_data_w): Integer; cdecl; external LIB_NAME;
procedure dg_getopt_print_help(stream: PFILE_; prog_name: PAnsiChar; usage_suffix: PAnsiChar; longopts: Pdgoption); cdecl; external LIB_NAME;
procedure dg_getopt_print_help_w(stream: PFILE_; prog_name: PWideChar; usage_suffix: PWideChar; longopts: Pdgoption_w); cdecl; external LIB_NAME;
function dg_getopt_format_help_w(buf: PWideChar; cap: NativeUInt; prog_name: PWideChar; usage_suffix: PWideChar; longopts: Pdgoption_w): NativeUInt; cdecl; external LIB_NAME;
function dg_mapfile_open(path: PAnsiChar): Pdg_mapfile; cdecl; external LIB_NAME;
function dg_mapfile_open_w(path: PWideChar): Pdg_mapfile; cdecl; external LIB_NAME;
function dg_mapfile_from_mem(buf: Pointer; len: NativeUInt): Pdg_mapfile; cdecl; external LIB_NAME;
procedure dg_mapfile_close(mf: Pdg_mapfile); cdecl; external LIB_NAME;
procedure dg_mapfile_rewind(mf: Pdg_mapfile); cdecl; external LIB_NAME;
function dg_mapfile_size(mf: Pdg_mapfile): NativeUInt; cdecl; external LIB_NAME;
function dg_mapfile_tell(mf: Pdg_mapfile): NativeUInt; cdecl; external LIB_NAME;
function dg_mapfile_eof(mf: Pdg_mapfile): Integer; cdecl; external LIB_NAME;
function dg_mapfile_next_slice(mf: Pdg_mapfile; out_len: PNativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function dg_mapline(lineptr: PPAnsiChar; n: PNativeUInt; mf: Pdg_mapfile): NativeInt; cdecl; external LIB_NAME;
function dg_mapline_to_sbuf(out_: Psbuf; mf: Pdg_mapfile): NativeInt; cdecl; external LIB_NAME;
function dg_mapline_w(lineptr: PPWideChar; n: PNativeUInt; mf: Pdg_mapfile): NativeInt; cdecl; external LIB_NAME;
procedure dg_mapline_free(ptr: Pointer); cdecl; external LIB_NAME;
function dg_path_combine(p1: PAnsiChar; p2: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_dir(path: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_filename(path: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_stem(path: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_ext(path: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_change_ext(path: PAnsiChar; new_ext: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_has_trailing_sep(path: PAnsiChar; sep: AnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_add_trailing_sep(path: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_remove_trailing_sep(path: PAnsiChar; sep: AnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_is_absolute(path: PAnsiChar; sep: AnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_is_unc(path: PAnsiChar; sep: AnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_combine_w(p1: PWideChar; p2: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_dir_w(path: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_filename_w(path: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_stem_w(path: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_ext_w(path: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_change_ext_w(path: PWideChar; new_ext: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_has_trailing_sep_w(path: PWideChar; sep: WideChar): Integer; cdecl; external LIB_NAME;
function dg_path_add_trailing_sep_w(path: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_remove_trailing_sep_w(path: PWideChar; sep: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_is_absolute_w(path: PWideChar; sep: WideChar): Integer; cdecl; external LIB_NAME;
function dg_path_is_unc_w(path: PWideChar; sep: WideChar): Integer; cdecl; external LIB_NAME;
function dg_path_to_extended_w(path: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_from_extended_w(path: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_path_exists(path: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_exists_w(path: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_path_file_exists(path: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_file_exists_w(path: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_path_dir_exists(path: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_dir_exists_w(path: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_path_mkdir(path: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_mkdir_w(path: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_path_mkdir_p(path: PAnsiChar; sep: AnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_mkdir_p_w(path: PWideChar; sep: WideChar): Integer; cdecl; external LIB_NAME;
function dg_path_rmdir(path: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_path_rmdir_w(path: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_path_get_user_dir(folder: dg_path_folder): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_user_dir_w(folder: dg_path_folder): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_current_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_current_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_home_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_home_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_downloads_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_downloads_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_documents_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_documents_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_pictures_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_pictures_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_desktop_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_desktop_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_music_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_music_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_videos_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_videos_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_config_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_config_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_cache_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_cache_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_data_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_data_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_path_get_temp_dir(): PAnsiChar; cdecl; external LIB_NAME;
function dg_path_get_temp_dir_w(): PWideChar; cdecl; external LIB_NAME;
function dg_strend(s: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strend_w(s: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strnlen(s: PAnsiChar; maxlen: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_strnlen_w(s: PWideChar; maxlen: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_wcslen(s: PWideChar): NativeUInt; cdecl; external LIB_NAME;
function dg_wcscmp(a: PWideChar; b: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_wcsncmp(a: PWideChar; b: PWideChar; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_wcschr(s: PWideChar; ch: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_wcsrchr(s: PWideChar; ch: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_wcsstr(haystack: PWideChar; needle: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strchrnul(s: PAnsiChar; ch: Integer): PAnsiChar; cdecl; external LIB_NAME;
function dg_strchrnul_w(s: PWideChar; ch: WideChar): PWideChar; cdecl; external LIB_NAME;
function dg_stpcpy(dst: PAnsiChar; src: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_stpcpy_w(dst: PWideChar; src: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_stpncpy(dst: PAnsiChar; src: PAnsiChar; n: NativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function dg_stpncpy_w(dst: PWideChar; src: PWideChar; n: NativeUInt): PWideChar; cdecl; external LIB_NAME;
function dg_strlcpy(dst: PAnsiChar; src: PAnsiChar; dst_size: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_strlcpy_w(dst: PWideChar; src: PWideChar; dst_units: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_strlcat(dst: PAnsiChar; src: PAnsiChar; dst_size: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_strlcat_w(dst: PWideChar; src: PWideChar; dst_units: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function dg_strdup(s: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strdup_w(s: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strndup(s: PAnsiChar; n: NativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function dg_strndup_w(s: PWideChar; n: NativeUInt): PWideChar; cdecl; external LIB_NAME;
function dg_memdup(src: Pointer; n: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure dg_strfree(ptr: Pointer); cdecl; external LIB_NAME;
function dg_strtok_r(str: PAnsiChar; delim: PAnsiChar; saveptr: PPAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strtok_r_w(str: PWideChar; delim: PWideChar; saveptr: PPWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strtok(str: PAnsiChar; delim: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strtok_w(str: PWideChar; delim: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strsep(stringp: PPAnsiChar; delim: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strsep_w(stringp: PPWideChar; delim: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strcasecmp(a: PAnsiChar; b: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_strcasecmp_w(a: PWideChar; b: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_strncasecmp(a: PAnsiChar; b: PAnsiChar; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_strncasecmp_w(a: PWideChar; b: PWideChar; n: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_strcasestr(haystack: PAnsiChar; needle: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strcasestr_w(haystack: PWideChar; needle: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strrstr(haystack: PAnsiChar; needle: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strrstr_w(haystack: PWideChar; needle: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strstartswith(s: PAnsiChar; prefix: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_strstartswith_w(s: PWideChar; prefix: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_strendswith(s: PAnsiChar; suffix: PAnsiChar): Integer; cdecl; external LIB_NAME;
function dg_strendswith_w(s: PWideChar; suffix: PWideChar): Integer; cdecl; external LIB_NAME;
function dg_memmem(haystack: Pointer; haystack_len: NativeUInt; needle: Pointer; needle_len: NativeUInt): Pointer; cdecl; external LIB_NAME;
function dg_memrchr(buf: Pointer; c: Integer; n: NativeUInt): Pointer; cdecl; external LIB_NAME;
function dg_strlwr(s: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strlwr_w(s: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strupr(s: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strupr_w(s: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strrev(s: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strrev_w(s: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_strtrim(s: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function dg_strtrim_w(s: PWideChar): PWideChar; cdecl; external LIB_NAME;
function dg_init(cmp: dg_cmp): Pdigraph; cdecl; external LIB_NAME;
procedure dg_clear(g: Pdigraph; free_v: dg_free; free_e: dg_free); cdecl; external LIB_NAME;
procedure dg_kill(g: Pdigraph; free_v: dg_free; free_e: dg_free); cdecl; external LIB_NAME;
function dg_newvertex(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure dg_freevertex(ptr: Pointer); cdecl; external LIB_NAME;
function dg_newedge(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure dg_freeedge(ptr: Pointer); cdecl; external LIB_NAME;
function dg_add_vertex(g: Pdigraph; vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_search(g: Pdigraph; key: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_remove_vertex(g: Pdigraph; vdata: Pointer; free_e: dg_free): Pointer; cdecl; external LIB_NAME;
function dg_vertex_count(g: Pdigraph): NativeUInt; cdecl; external LIB_NAME;
function dg_add_edge(g: Pdigraph; from_v: Pointer; to_v: Pointer; weight: Double; edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_find_edge(g: Pdigraph; from_v: Pointer; to_v: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_find_min_edge(g: Pdigraph; from_v: Pointer; to_v: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_remove_edge(g: Pdigraph; edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_edge_count(g: Pdigraph): NativeUInt; cdecl; external LIB_NAME;
function dg_edge_weight(edata: Pointer): Double; cdecl; external LIB_NAME;
procedure dg_set_edge_weight(edata: Pointer; weight: Double); cdecl; external LIB_NAME;
function dg_edge_from(edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_edge_to(edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_getfirst(g: Pdigraph): Pointer; cdecl; external LIB_NAME;
function dg_getlast(g: Pdigraph): Pointer; cdecl; external LIB_NAME;
function dg_getnext(vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_getprev(vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_first_out(vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_last_out(vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_next_out(edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_prev_out(edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_out_degree(vdata: Pointer): NativeUInt; cdecl; external LIB_NAME;
function dg_first_in(vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_last_in(vdata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_next_in(edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_prev_in(edata: Pointer): Pointer; cdecl; external LIB_NAME;
function dg_in_degree(vdata: Pointer): NativeUInt; cdecl; external LIB_NAME;
function dg_shortest_path(g: Pdigraph; start_v: Pointer; goal_v: Pointer; out_path: Pdg_path): Integer; cdecl; external LIB_NAME;
procedure dg_path_free(path: Pdg_path); cdecl; external LIB_NAME;
function dg_tsp_solve(g: Pdigraph; waypoints: PPointer; count: NativeUInt; mode: Integer; out_result: Pdg_tsp_result): Integer; cdecl; external LIB_NAME;
procedure dg_tsp_free(res: Pdg_tsp_result); cdecl; external LIB_NAME;
procedure dg_dump(g: Pdigraph; fp: PFILE_; print_v: dg_print_fn; print_e: dg_print_fn); cdecl; external LIB_NAME;
function dg_dumptofile(g: Pdigraph; filename: PAnsiChar; wfilename: PWideChar; print_v: dg_print_fn; print_e: dg_print_fn): Integer; cdecl; external LIB_NAME;
function dlist_init(): Pdlist; cdecl; external LIB_NAME;
procedure dlist_clear(l: Pdlist; fn: dlist_free); cdecl; external LIB_NAME;
procedure dlist_kill(l: Pdlist; fn: dlist_free); cdecl; external LIB_NAME;
function dlist_push_front(l: Pdlist; data: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_push_back(l: Pdlist; data: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_pop_front(l: Pdlist): Pointer; cdecl; external LIB_NAME;
function dlist_pop_back(l: Pdlist): Pointer; cdecl; external LIB_NAME;
function dlist_insert_before(l: Pdlist; d: Pointer; a: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_insert_after(l: Pdlist; data: Pointer; b: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_delete_next(l: Pdlist; td: Pointer; a: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_remove(l: Pdlist; data: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure dlist_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function dlist_first(l: Pdlist): Pointer; cdecl; external LIB_NAME;
function dlist_last(l: Pdlist): Pointer; cdecl; external LIB_NAME;
function dlist_next(prev: Pointer): Pointer; cdecl; external LIB_NAME;
function dlist_prev(curr: Pointer): Pointer; cdecl; external LIB_NAME;
procedure dlist_sort(l: Pdlist; cmp: dlist_cmp); cdecl; external LIB_NAME;
function dom_init(): Pdom_tree; cdecl; external LIB_NAME;
procedure dom_clear(t: Pdom_tree; freenode: dom_free); cdecl; external LIB_NAME;
procedure dom_kill(t: Pdom_tree; freenode: dom_free); cdecl; external LIB_NAME;
procedure dom_pool_shutdown(); cdecl; external LIB_NAME;
function dom_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure dom_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function dom_set_root(t: Pdom_tree; data: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_append_child(t: Pdom_tree; parent: Pointer; child: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_prepend_child(t: Pdom_tree; parent: Pointer; child: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_insert_before(t: Pdom_tree; sibling: Pointer; new_node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_insert_after(t: Pdom_tree; sibling: Pointer; new_node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_wrap_node(t: Pdom_tree; target: Pointer; new_parent: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_detach(t: Pdom_tree; node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_delete(t: Pdom_tree; node: Pointer; freenode: dom_free): Integer; cdecl; external LIB_NAME;
function dom_delete_children(t: Pdom_tree; parent: Pointer; freenode: dom_free): Integer; cdecl; external LIB_NAME;
function dom_root(t: Pdom_tree): Pointer; cdecl; external LIB_NAME;
function dom_parent(node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_first_child(node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_last_child(node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_next_sibling(node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_prev_sibling(node: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_size(t: Pdom_tree): NativeUInt; cdecl; external LIB_NAME;
function dom_child_count(parent: Pointer): NativeUInt; cdecl; external LIB_NAME;
function dom_depth(node: Pointer): NativeUInt; cdecl; external LIB_NAME;
function dom_is_ancestor(ancestor: Pointer; node: Pointer): Integer; cdecl; external LIB_NAME;
procedure dom_iter_children(it: Pdom_iter; parent: Pointer); cdecl; external LIB_NAME;
procedure dom_iter_children_rev(it: Pdom_iter; parent: Pointer); cdecl; external LIB_NAME;
procedure dom_iter_siblings(it: Pdom_iter; node: Pointer; include_self: Integer); cdecl; external LIB_NAME;
function dom_iter_next(it: Pdom_iter): Pointer; cdecl; external LIB_NAME;
function dom_find(subtree_root: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_find_child(parent: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_find_sibling(node: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_find_ancestor(node: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIB_NAME;
function dom_find_all(subtree_root: Pointer; pred: dom_pred_fn; ctx: Pointer; on_match: dom_visit_fn; visit_ctx: Pointer): NativeUInt; cdecl; external LIB_NAME;
function dom_traverse(subtree_root: Pointer; order: Integer; visit: dom_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
procedure dom_dump(t: Pdom_tree; fp: PFILE_; print_fn: dom_print_fn); cdecl; external LIB_NAME;
procedure dom_dump_subtree(subtree_root: Pointer; fp: PFILE_; print_fn: dom_print_fn); cdecl; external LIB_NAME;
function dom_dumptofile(t: Pdom_tree; filename: PAnsiChar; wfilename: PWideChar; print_fn: dom_print_fn): Integer; cdecl; external LIB_NAME;
function heap_init(initial_capacity: NativeUInt; cmp: heap_cmp): Pheap; cdecl; external LIB_NAME;
procedure heap_clear(h: Pheap; freenode: Theap_clear_freenode); cdecl; external LIB_NAME;
procedure heap_kill(h: Pheap; freenode: Theap_kill_freenode); cdecl; external LIB_NAME;
function heap_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure heap_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function heap_push(h: Pheap; data: Pointer): Pointer; cdecl; external LIB_NAME;
function heap_pop(h: Pheap): Pointer; cdecl; external LIB_NAME;
function heap_peek(h: Pheap): Pointer; cdecl; external LIB_NAME;
function heap_update(h: Pheap; data: Pointer): Pointer; cdecl; external LIB_NAME;
function heap_remove(h: Pheap; data: Pointer): Pointer; cdecl; external LIB_NAME;
function heap_size(h: Pheap): NativeUInt; cdecl; external LIB_NAME;
function heap_capacity(h: Pheap): NativeUInt; cdecl; external LIB_NAME;
function heap_is_empty(h: Pheap): Integer; cdecl; external LIB_NAME;
function heap_at(h: Pheap; index: NativeUInt): Pointer; cdecl; external LIB_NAME;
function heap_first(h: Pheap): Pointer; cdecl; external LIB_NAME;
function heap_next(h: Pheap; prev: Pointer): Pointer; cdecl; external LIB_NAME;
procedure heap_dump(h: Pheap; fp: PFILE_; print_fn: heap_print_fn); cdecl; external LIB_NAME;
function heap_dumptofile(h: Pheap; filename: PAnsiChar; wfilename: PWideChar; print_fn: heap_print_fn): Integer; cdecl; external LIB_NAME;
function hash_pjw64(key: Pointer): NativeUInt; cdecl; external LIB_NAME;
function htab_init(initial_capacity: NativeUInt; hash_fn: htab_hash_fn; cmp_fn: htab_cmp_fn): Phtab; cdecl; external LIB_NAME;
procedure htab_clear(t: Phtab; free_key: htab_free_fn; free_val: htab_free_fn); cdecl; external LIB_NAME;
procedure htab_kill(t: Phtab; free_key: htab_free_fn; free_val: htab_free_fn); cdecl; external LIB_NAME;
function htab_insert(t: Phtab; key: Pointer; value: Pointer; old_value: PPointer): Integer; cdecl; external LIB_NAME;
function htab_search(t: Phtab; key: Pointer): Pointer; cdecl; external LIB_NAME;
function htab_contains(t: Phtab; key: Pointer): Integer; cdecl; external LIB_NAME;
function htab_delete(t: Phtab; key: Pointer; out_key: PPointer): Pointer; cdecl; external LIB_NAME;
function htab_first(t: Phtab): NativeInt; cdecl; external LIB_NAME;
function htab_next(t: Phtab; prev_idx: NativeInt): NativeInt; cdecl; external LIB_NAME;
function htab_bucket_key(t: Phtab; idx: NativeInt): Pointer; cdecl; external LIB_NAME;
function htab_bucket_val(t: Phtab; idx: NativeInt): Pointer; cdecl; external LIB_NAME;
function htab_size(t: Phtab): NativeUInt; cdecl; external LIB_NAME;
function htab_capacity(t: Phtab): NativeUInt; cdecl; external LIB_NAME;
function html_sax_parse_str(src: PAnsiChar; len: NativeUInt; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: Integer): Integer; cdecl; external LIB_NAME;
function html_sax_parse_stream(fp: PFILE_; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: Integer): Integer; cdecl; external LIB_NAME;
function html_sax_parse_file(filename: PAnsiChar; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: Integer): Integer; cdecl; external LIB_NAME;
function html_sax_extract_links(src: PAnsiChar; len: NativeUInt; on_res: html_res_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function html_sax_extract_images(src: PAnsiChar; len: NativeUInt; on_res: html_res_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function html_sax_extract_stylesheets(src: PAnsiChar; len: NativeUInt; on_res: html_res_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function html_parse_str(src: PAnsiChar; len: NativeUInt; base_url: PAnsiChar; options: Integer; err: Phtml_error): Phtml_doc; cdecl; external LIB_NAME;
function html_parse_stream(fp: PFILE_; base_url: PAnsiChar; options: Integer; err: Phtml_error): Phtml_doc; cdecl; external LIB_NAME;
function html_parse_file(filename: PAnsiChar; base_url: PAnsiChar; options: Integer; err: Phtml_error): Phtml_doc; cdecl; external LIB_NAME;
procedure html_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure html_kill(doc: Phtml_doc); cdecl; external LIB_NAME;
function html_doc_links(doc: Phtml_doc): Phtml_resource; cdecl; external LIB_NAME;
function html_doc_images(doc: Phtml_doc): Phtml_resource; cdecl; external LIB_NAME;
function html_doc_stylesheets(doc: Phtml_doc): Phtml_resource; cdecl; external LIB_NAME;
function html_doc_scripts(doc: Phtml_doc): Phtml_resource; cdecl; external LIB_NAME;
function html_doc_all_resources(doc: Phtml_doc): Phtml_resource; cdecl; external LIB_NAME;
function html_doc_refresh_resources(doc: Phtml_doc; base_url: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_new_element(tag: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_new_attr(name: PAnsiChar; value: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_new_text(text: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_new_comment(comment: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_root(doc: Phtml_doc): Phtml_node; cdecl; external LIB_NAME;
function html_get_element_by_id(doc: Phtml_doc; id: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_first_attr(elem: Phtml_node): Phtml_node; cdecl; external LIB_NAME;
function html_next_attr(attr: Phtml_node): Phtml_node; cdecl; external LIB_NAME;
function html_get_attr(elem: Phtml_node; name: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_get_attr_cstr(elem: Phtml_node; name: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function html_set_attr(doc: Phtml_doc; elem: Phtml_node; name: PAnsiChar; value: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_remove_attr(doc: Phtml_doc; elem: Phtml_node; name: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_first_child_elem(parent: Phtml_node): Phtml_node; cdecl; external LIB_NAME;
function html_next_sibling_elem(elem: Phtml_node): Phtml_node; cdecl; external LIB_NAME;
function html_find_elem(subtree_root: Phtml_node; tag_name: PAnsiChar): Phtml_node; cdecl; external LIB_NAME;
function html_inner_text(elem: Phtml_node; out_: Psbuf): Integer; cdecl; external LIB_NAME;
function html_script_get_code(script_elem: Phtml_node): PAnsiChar; cdecl; external LIB_NAME;
function html_script_set_code(doc: Phtml_doc; script_elem: Phtml_node; js_code: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_doc_get_all_js(doc: Phtml_doc; out_: Psbuf; separator: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_style_get_code(style_elem: Phtml_node): PAnsiChar; cdecl; external LIB_NAME;
function html_style_set_code(doc: Phtml_doc; style_elem: Phtml_node; css_code: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_to_sbuf(doc: Phtml_doc; out_: Psbuf; pretty: Integer): Integer; cdecl; external LIB_NAME;
function html_save_file(doc: Phtml_doc; filename: PAnsiChar; pretty: Integer): Integer; cdecl; external LIB_NAME;
procedure html_dump_tree(doc: Phtml_doc; fp: PFILE_); cdecl; external LIB_NAME;
function html_uri_init(): Phtml_uri; cdecl; external LIB_NAME;
procedure html_uri_clear(uri: Phtml_uri); cdecl; external LIB_NAME;
procedure html_uri_kill(uri: Phtml_uri); cdecl; external LIB_NAME;
function html_uri_parse(uri: Phtml_uri; str: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_uri_compose(uri: Phtml_uri; out_: Psbuf; include_fragment: Integer): Integer; cdecl; external LIB_NAME;
function html_uri_resolve(base: Phtml_uri; rel: Phtml_uri; out_: Phtml_uri): Integer; cdecl; external LIB_NAME;
function html_uri_resolve_str(base_url: PAnsiChar; rel_url: PAnsiChar; out_url: Psbuf): Integer; cdecl; external LIB_NAME;
function html_uri_normalize(uri: Phtml_uri): Integer; cdecl; external LIB_NAME;
function html_uri_encode(str: PAnsiChar; len: NativeUInt; out_: Psbuf; encode_slash: Integer): Integer; cdecl; external LIB_NAME;
function html_uri_decode(str: PAnsiChar; len: NativeUInt; out_: Psbuf): Integer; cdecl; external LIB_NAME;
function html_uri_get_query_param(uri: Phtml_uri; key: PAnsiChar; out_val: Psbuf): Integer; cdecl; external LIB_NAME;
function html_uri_set_query_param(uri: Phtml_uri; key: PAnsiChar; val: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_uri_remove_query_param(uri: Phtml_uri; key: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_uri_is_fetchable(uri: Phtml_uri): Integer; cdecl; external LIB_NAME;
function html_uri_is_same_host(a: Phtml_uri; b: Phtml_uri): Integer; cdecl; external LIB_NAME;
function html_uri_is_same_domain(candidate: Phtml_uri; domain: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_uri_is_in_scope(root_scope: Phtml_uri; target: Phtml_uri): Integer; cdecl; external LIB_NAME;
function html_uri_to_local_path(uri: Phtml_uri; root_dir: PAnsiChar; default_index: PAnsiChar; out_path: Psbuf): Integer; cdecl; external LIB_NAME;
function html_uri_make_relative(from_file: PAnsiChar; to_file: PAnsiChar; out_rel: Psbuf): Integer; cdecl; external LIB_NAME;
function html_crawl_set_init(): Phtml_crawl_set; cdecl; external LIB_NAME;
procedure html_crawl_set_kill(cs: Phtml_crawl_set); cdecl; external LIB_NAME;
function html_crawl_set_allow_type(cs: Phtml_crawl_set; type_: html_res_type; enabled: Integer): Integer; cdecl; external LIB_NAME;
function html_crawl_set_is_type_allowed(cs: Phtml_crawl_set; type_: html_res_type): Integer; cdecl; external LIB_NAME;
function html_crawl_set_mark_visited(cs: Phtml_crawl_set; url: PAnsiChar): Integer; cdecl; external LIB_NAME;
function html_crawl_set_has_visited(cs: Phtml_crawl_set; url: PAnsiChar): Integer; cdecl; external LIB_NAME;
function httpd_sax_parse_str(src: PAnsiChar; len: NativeUInt; base_dir: PAnsiChar; cb: Phttpd_sax_callbacks; user_ctx: Pointer; options: Integer; err: Phttpd_error): Integer; cdecl; external LIB_NAME;
function httpd_sax_parse_file(filename: PAnsiChar; wfilename: PWideChar; cb: Phttpd_sax_callbacks; user_ctx: Pointer; options: Integer; err: Phttpd_error): Integer; cdecl; external LIB_NAME;
function httpd_parse_str(src: PAnsiChar; len: NativeUInt; base_dir: PAnsiChar; options: Integer; err: Phttpd_error): Phttpd_conf; cdecl; external LIB_NAME;
function httpd_parse_file(filename: PAnsiChar; wfilename: PWideChar; options: Integer; err: Phttpd_error): Phttpd_conf; cdecl; external LIB_NAME;
procedure httpd_kill(conf: Phttpd_conf); cdecl; external LIB_NAME;
function httpd_root(conf: Phttpd_conf): Phttpd_node; cdecl; external LIB_NAME;
function httpd_find_first(conf: Phttpd_conf; name: PAnsiChar): Phttpd_node; cdecl; external LIB_NAME;
function httpd_next_match(node: Phttpd_node): Phttpd_node; cdecl; external LIB_NAME;
function httpd_node_file(conf: Phttpd_conf; node: Phttpd_node): Phttpd_file; cdecl; external LIB_NAME;
function httpd_get_arg(node: Phttpd_node; idx: NativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function httpd_new_directive(name: PAnsiChar; argv: PPAnsiChar; argc: NativeUInt): Phttpd_node; cdecl; external LIB_NAME;
function httpd_new_section(name: PAnsiChar; argv: PPAnsiChar; argc: NativeUInt): Phttpd_node; cdecl; external LIB_NAME;
function httpd_new_comment(text: PAnsiChar): Phttpd_node; cdecl; external LIB_NAME;
function httpd_new_blank(): Phttpd_node; cdecl; external LIB_NAME;
procedure httpd_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function httpd_append_node(conf: Phttpd_conf; parent: Phttpd_node; child: Phttpd_node): Integer; cdecl; external LIB_NAME;
function httpd_set_directive_args(conf: Phttpd_conf; node: Phttpd_node; argv: PPAnsiChar; argc: NativeUInt): Integer; cdecl; external LIB_NAME;
function httpd_remove_node(conf: Phttpd_conf; node: Phttpd_node): Integer; cdecl; external LIB_NAME;
function httpd_to_sbuf(conf: Phttpd_conf; subtree: Phttpd_node; out_: Psbuf; expand_includes: Integer): Integer; cdecl; external LIB_NAME;
function httpd_save_file(conf: Phttpd_conf; filename: PAnsiChar; wfilename: PWideChar; expand_includes: Integer): Integer; cdecl; external LIB_NAME;
function httpd_save_dirty(conf: Phttpd_conf): Integer; cdecl; external LIB_NAME;
procedure httpd_dump_tree(conf: Phttpd_conf; fp: PFILE_); cdecl; external LIB_NAME;
function ini_create(): Pdom_tree; cdecl; external LIB_NAME;
function ini_parse_str(src: PAnsiChar; len: NativeUInt; err: Pini_error): Pdom_tree; cdecl; external LIB_NAME;
function ini_parse_stream(fp: PFILE_; err: Pini_error): Pdom_tree; cdecl; external LIB_NAME;
function ini_parse_file(filename: PAnsiChar; wfilename: PWideChar; err: Pini_error): Pdom_tree; cdecl; external LIB_NAME;
function ini_to_sbuf(doc: Pdom_tree; out_: Psbuf; crlf: Integer): Integer; cdecl; external LIB_NAME;
function ini_save_stream(doc: Pdom_tree; fp: PFILE_; crlf: Integer): Integer; cdecl; external LIB_NAME;
function ini_save_file(doc: Pdom_tree; filename: PAnsiChar; wfilename: PWideChar; crlf: Integer): Integer; cdecl; external LIB_NAME;
procedure ini_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure ini_kill(doc: Pdom_tree); cdecl; external LIB_NAME;
procedure ini_dump_tree(doc: Pdom_tree; fp: PFILE_); cdecl; external LIB_NAME;
function ini_find_section(doc: Pdom_tree; section: PAnsiChar): Pini_node; cdecl; external LIB_NAME;
function ini_ensure_section(doc: Pdom_tree; section: PAnsiChar): Pini_node; cdecl; external LIB_NAME;
function ini_find_entry(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar): Pini_node; cdecl; external LIB_NAME;
function ini_delete_key(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar): Integer; cdecl; external LIB_NAME;
function ini_delete_section(doc: Pdom_tree; section: PAnsiChar): Integer; cdecl; external LIB_NAME;
function ini_add_comment(doc: Pdom_tree; section: PAnsiChar; comment: PAnsiChar; comment_char: AnsiChar): Pini_node; cdecl; external LIB_NAME;
function ini_insert_comment_before(doc: Pdom_tree; target: Pini_node; comment: PAnsiChar; comment_char: AnsiChar): Pini_node; cdecl; external LIB_NAME;
function ini_set_inline_comment(node: Pini_node; comment: PAnsiChar; comment_char: AnsiChar): Integer; cdecl; external LIB_NAME;
function ini_get_str(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function ini_get_int(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: LongInt): LongInt; cdecl; external LIB_NAME;
function ini_get_double(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: Double): Double; cdecl; external LIB_NAME;
function ini_get_bool(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: Integer): Integer; cdecl; external LIB_NAME;
function ini_set_str(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: PAnsiChar): Pini_node; cdecl; external LIB_NAME;
function ini_set_int(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: LongInt): Pini_node; cdecl; external LIB_NAME;
function ini_set_double(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: Double): Pini_node; cdecl; external LIB_NAME;
function ini_set_bool(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: Integer): Pini_node; cdecl; external LIB_NAME;
function ini_set_hex(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; data: Pointer; len: NativeUInt; uppercase: Integer): Pini_node; cdecl; external LIB_NAME;
function ini_get_hex(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_buf: Pointer; max_len: NativeUInt; out_len: PNativeUInt): Integer; cdecl; external LIB_NAME;
function ini_get_hex_sbuf(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_bin: Psbuf): Integer; cdecl; external LIB_NAME;
function ini_set_base64(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; data: Pointer; len: NativeUInt): Pini_node; cdecl; external LIB_NAME;
function ini_get_base64(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_buf: Pointer; max_len: NativeUInt; out_len: PNativeUInt): Integer; cdecl; external LIB_NAME;
function ini_get_base64_sbuf(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_bin: Psbuf): Integer; cdecl; external LIB_NAME;
function ini_encode_hex(data: Pointer; len: NativeUInt; uppercase: Integer; out_: Psbuf): Integer; cdecl; external LIB_NAME;
function ini_decode_hex(hex_str: PAnsiChar; hex_len: NativeUInt; out_bin: Psbuf): Integer; cdecl; external LIB_NAME;
function ini_encode_base64(data: Pointer; len: NativeUInt; out_: Psbuf): Integer; cdecl; external LIB_NAME;
function ini_decode_base64(b64_str: PAnsiChar; b64_len: NativeUInt; out_bin: Psbuf): Integer; cdecl; external LIB_NAME;
function json_sax_parse_str(src: PAnsiChar; len: NativeUInt; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: Integer): Integer; cdecl; external LIB_NAME;
function json_sax_parse_stream(fp: PFILE_; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: Integer): Integer; cdecl; external LIB_NAME;
function json_sax_parse_file(filename: PAnsiChar; wfilename: PWideChar; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: Integer): Integer; cdecl; external LIB_NAME;
function json_parse_str(src: PAnsiChar; len: NativeUInt; encoding: Integer; err: Pjson_error): Pdom_tree; cdecl; external LIB_NAME;
function json_parse_stream(fp: PFILE_; encoding: Integer; err: Pjson_error): Pdom_tree; cdecl; external LIB_NAME;
function json_parse_file(filename: PAnsiChar; wfilename: PWideChar; encoding: Integer; err: Pjson_error): Pdom_tree; cdecl; external LIB_NAME;
procedure json_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure json_kill(doc: Pdom_tree); cdecl; external LIB_NAME;
function json_root(doc: Pdom_tree): Pjson_node; cdecl; external LIB_NAME;
function json_object_get(obj: Pjson_node; key: PAnsiChar): Pjson_node; cdecl; external LIB_NAME;
function json_array_get(arr: Pjson_node; index: NativeUInt): Pjson_node; cdecl; external LIB_NAME;
function json_get_cstr(node: Pjson_node; fallback: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function json_get_num(node: Pjson_node; fallback: Double): Double; cdecl; external LIB_NAME;
function json_get_int(node: Pjson_node; fallback: LongInt): LongInt; cdecl; external LIB_NAME;
function json_get_bool(node: Pjson_node; fallback: Integer): Integer; cdecl; external LIB_NAME;
function json_to_sbuf(doc: Pdom_tree; out_: Psbuf; pretty: Integer): Integer; cdecl; external LIB_NAME;
function json_dump(doc: Pdom_tree; fp: PFILE_; pretty: Integer): Integer; cdecl; external LIB_NAME;
procedure json_dump_tree(doc: Pdom_tree; fp: PFILE_); cdecl; external LIB_NAME;
function json_dump_tofile(doc: Pdom_tree; astr: PAnsiChar; wstr: PWideChar; pretty: Integer): Integer; cdecl; external LIB_NAME;
function lru_init(max_entries: NativeUInt; hash_fn: lru_hash_fn; cmp_fn: lru_cmp_fn; free_key: lru_free_fn; free_val: lru_free_fn): Plru; cdecl; external LIB_NAME;
function lru_init_ex(max_entries: NativeUInt; slab_blocks: NativeUInt; hash_fn: lru_hash_fn; cmp_fn: lru_cmp_fn; free_key: lru_free_fn; free_val: lru_free_fn): Plru; cdecl; external LIB_NAME;
procedure lru_set_evict_cb(cache: Plru; on_evict: lru_evict_fn; user_ctx: Pointer); cdecl; external LIB_NAME;
procedure lru_clear(cache: Plru); cdecl; external LIB_NAME;
procedure lru_kill(cache: Plru); cdecl; external LIB_NAME;
function lru_resize(cache: Plru; new_max_entries: NativeUInt): Integer; cdecl; external LIB_NAME;
function lru_put(cache: Plru; key: Pointer; value: Pointer; old_value: PPointer): Integer; cdecl; external LIB_NAME;
function lru_get(cache: Plru; key: Pointer): Pointer; cdecl; external LIB_NAME;
function lru_get_found(cache: Plru; key: Pointer; out_value: PPointer): Integer; cdecl; external LIB_NAME;
function lru_peek(cache: Plru; key: Pointer): Pointer; cdecl; external LIB_NAME;
function lru_contains(cache: Plru; key: Pointer): Integer; cdecl; external LIB_NAME;
function lru_touch(cache: Plru; key: Pointer): Integer; cdecl; external LIB_NAME;
function lru_delete(cache: Plru; key: Pointer): Integer; cdecl; external LIB_NAME;
function lru_extract(cache: Plru; key: Pointer; out_key: PPointer): Pointer; cdecl; external LIB_NAME;
function lru_evict_oldest(cache: Plru): Integer; cdecl; external LIB_NAME;
function lru_evict_n(cache: Plru; count: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function lru_mru_key(cache: Plru): Pointer; cdecl; external LIB_NAME;
function lru_mru_val(cache: Plru): Pointer; cdecl; external LIB_NAME;
function lru_lru_key(cache: Plru): Pointer; cdecl; external LIB_NAME;
function lru_lru_val(cache: Plru): Pointer; cdecl; external LIB_NAME;
function lru_first_mru(cache: Plru): Plru_entry; cdecl; external LIB_NAME;
function lru_last_lru(cache: Plru): Plru_entry; cdecl; external LIB_NAME;
function lru_next_older(curr: Plru_entry): Plru_entry; cdecl; external LIB_NAME;
function lru_prev_newer(curr: Plru_entry): Plru_entry; cdecl; external LIB_NAME;
function lru_foreach_mru(cache: Plru; visit: lru_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function lru_foreach_lru(cache: Plru; visit: lru_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function lru_size(cache: Plru): NativeUInt; cdecl; external LIB_NAME;
function lru_capacity(cache: Plru): NativeUInt; cdecl; external LIB_NAME;
function lru_is_empty(cache: Plru): Integer; cdecl; external LIB_NAME;
function lru_is_full(cache: Plru): Integer; cdecl; external LIB_NAME;
function lru_hit_rate(cache: Plru): Double; cdecl; external LIB_NAME;
procedure lru_get_stats(cache: Plru; out_stats: Plru_stats); cdecl; external LIB_NAME;
procedure lru_reset_stats(cache: Plru); cdecl; external LIB_NAME;
function mmap_init(cmp: mmap_cmp_fn; freekey: mmap_free_fn; freeval: mmap_free_fn): Pmultimap; cdecl; external LIB_NAME;
procedure mmap_clear(mm: Pmultimap); cdecl; external LIB_NAME;
procedure mmap_kill(mm: Pmultimap); cdecl; external LIB_NAME;
function mmap_newkey(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure mmap_freekey(key: Pointer); cdecl; external LIB_NAME;
function mmap_newval(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure mmap_freeval(val: Pointer); cdecl; external LIB_NAME;
function mmap_insert(mm: Pmultimap; key: Pointer; val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_prepend(mm: Pmultimap; key: Pointer; val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_insert_copy(mm: Pmultimap; key: Pointer; key_size: NativeUInt; val: Pointer; val_size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function mmap_insert_before_val(mm: Pmultimap; sibling_val: Pointer; new_val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_insert_after_val(mm: Pmultimap; sibling_val: Pointer; new_val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_find(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_find_first(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_find_last(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_lower_bound(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_upper_bound(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_detach_val(mm: Pmultimap; val: Pointer; key_removed: PInteger): Pointer; cdecl; external LIB_NAME;
function mmap_erase_val(mm: Pmultimap; val: Pointer): Integer; cdecl; external LIB_NAME;
function mmap_erase_key(mm: Pmultimap; key: Pointer): Integer; cdecl; external LIB_NAME;
function mmap_getfirst(mm: Pmultimap): Pointer; cdecl; external LIB_NAME;
function mmap_getlast(mm: Pmultimap): Pointer; cdecl; external LIB_NAME;
function mmap_getnext(key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_getprev(key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_getfirstchild(key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_getlastchild(key: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_getnextchild(val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_getprevchild(val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_parent_key(val: Pointer): Pointer; cdecl; external LIB_NAME;
function mmap_key_count(mm: Pmultimap): NativeUInt; cdecl; external LIB_NAME;
function mmap_count(mm: Pmultimap): NativeUInt; cdecl; external LIB_NAME;
function mmap_child_count(key: Pointer): NativeUInt; cdecl; external LIB_NAME;
function mmap_is_empty(mm: Pmultimap): Integer; cdecl; external LIB_NAME;
function mmap_height(mm: Pmultimap): Integer; cdecl; external LIB_NAME;
procedure mmap_dump(mm: Pmultimap; fp: PFILE_; print_key: mmap_print_fn; print_val: mmap_print_fn); cdecl; external LIB_NAME;
function mpool_init(block_size: NativeUInt; blocks_per_chunk: NativeUInt): Pmpool; cdecl; external LIB_NAME;
procedure mpool_clear(p: Pmpool); cdecl; external LIB_NAME;
procedure mpool_kill(p: Pmpool); cdecl; external LIB_NAME;
function mpool_malloc(p: Pmpool; size: NativeUInt): Pointer; cdecl; external LIB_NAME;
function mpool_calloc(p: Pmpool; nmemb: NativeUInt; size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure mpool_free(p: Pmpool; ptr: Pointer); cdecl; external LIB_NAME;
function mpool_block_size(p: Pmpool): NativeUInt; cdecl; external LIB_NAME;
function mpool_active_count(p: Pmpool): NativeUInt; cdecl; external LIB_NAME;
function mpool_capacity(p: Pmpool): NativeUInt; cdecl; external LIB_NAME;
function mpool_owns(p: Pmpool; ptr: Pointer): Integer; cdecl; external LIB_NAME;
function netrc_parse_str(src: PAnsiChar; len: NativeUInt; options: Integer; err: Pnetrc_error): Pdom_tree; cdecl; external LIB_NAME;
function netrc_parse_stream(fp: PFILE_; options: Integer; err: Pnetrc_error): Pdom_tree; cdecl; external LIB_NAME;
function netrc_parse_file(filename: PAnsiChar; wfilename: PWideChar; options: Integer; err: Pnetrc_error): Pdom_tree; cdecl; external LIB_NAME;
function netrc_new_root(): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_new_machine(hostname: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_new_default(): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_new_field(type_: netrc_type; value: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_new_macdef(name: PAnsiChar; body: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_new_comment(text: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_new_blank(): Pnetrc_node; cdecl; external LIB_NAME;
procedure netrc_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure netrc_kill(doc: Pdom_tree); cdecl; external LIB_NAME;
function netrc_root(doc: Pdom_tree): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_find_machine(doc: Pdom_tree; hostname: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_find_default(doc: Pdom_tree): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_lookup(doc: Pdom_tree; hostname: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_get_login(machine: Pnetrc_node): PAnsiChar; cdecl; external LIB_NAME;
function netrc_get_password(machine: Pnetrc_node): PAnsiChar; cdecl; external LIB_NAME;
function netrc_get_account(machine: Pnetrc_node): PAnsiChar; cdecl; external LIB_NAME;
function netrc_get_macdef(machine: Pnetrc_node; macro_name: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function netrc_get_credentials(doc: Pdom_tree; hostname: PAnsiChar; out_login: PPAnsiChar; out_password: PPAnsiChar; out_account: PPAnsiChar): Integer; cdecl; external LIB_NAME;
function netrc_set_field(doc: Pdom_tree; machine: Pnetrc_node; type_: netrc_type; value: PAnsiChar): Integer; cdecl; external LIB_NAME;
function netrc_set_machine(doc: Pdom_tree; hostname: PAnsiChar; login: PAnsiChar; password: PAnsiChar; account: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_set_default(doc: Pdom_tree; login: PAnsiChar; password: PAnsiChar; account: PAnsiChar): Pnetrc_node; cdecl; external LIB_NAME;
function netrc_remove_machine(doc: Pdom_tree; hostname: PAnsiChar): Integer; cdecl; external LIB_NAME;
function netrc_to_sbuf(doc: Pdom_tree; out_: Psbuf): Integer; cdecl; external LIB_NAME;
function netrc_save_stream(doc: Pdom_tree; fp: PFILE_): Integer; cdecl; external LIB_NAME;
function netrc_save_file(doc: Pdom_tree; filename: PAnsiChar; wfilename: PWideChar): Integer; cdecl; external LIB_NAME;
procedure netrc_dump_tree(doc: Pdom_tree; fp: PFILE_; mask_secrets: Integer); cdecl; external LIB_NAME;
function parray_init(cmp: parray_cmp; dupes: parray_dupes): Pparray; cdecl; external LIB_NAME;
function parray_init_pooled(cmp: parray_cmp; dupes: parray_dupes): Pparray; cdecl; external LIB_NAME;
function parray_use_pool(arr: Pparray; use_pool: Integer): Integer; cdecl; external LIB_NAME;
function parray_is_pooled(arr: Pparray): Integer; cdecl; external LIB_NAME;
procedure parray_pool_shutdown(); cdecl; external LIB_NAME;
procedure parray_clear(arr: Pparray; free_fn: parray_free_fn); cdecl; external LIB_NAME;
procedure parray_kill(arr: Pparray; free_fn: parray_free_fn); cdecl; external LIB_NAME;
function parray_set_sorted(arr: Pparray; sorted: Integer): Integer; cdecl; external LIB_NAME;
function parray_is_sorted(arr: Pparray): Integer; cdecl; external LIB_NAME;
function parray_set_dupes(arr: Pparray; dupes: parray_dupes): Integer; cdecl; external LIB_NAME;
function parray_get_dupes(arr: Pparray): parray_dupes; cdecl; external LIB_NAME;
function parray_set_cmp(arr: Pparray; cmp: parray_cmp): Integer; cdecl; external LIB_NAME;
procedure parray_set_auto_shrink(arr: Pparray; enable: Integer); cdecl; external LIB_NAME;
function parray_reserve(arr: Pparray; min_capacity: NativeUInt): Integer; cdecl; external LIB_NAME;
function parray_shrink_to_fit(arr: Pparray): Integer; cdecl; external LIB_NAME;
function parray_count(arr: Pparray): NativeUInt; cdecl; external LIB_NAME;
function parray_capacity(arr: Pparray): NativeUInt; cdecl; external LIB_NAME;
function parray_is_empty(arr: Pparray): Integer; cdecl; external LIB_NAME;
function parray_get(arr: Pparray; index: NativeUInt): Pointer; cdecl; external LIB_NAME;
function parray_first(arr: Pparray): Pointer; cdecl; external LIB_NAME;
function parray_last(arr: Pparray): Pointer; cdecl; external LIB_NAME;
function parray_data(arr: Pparray): PPointer; cdecl; external LIB_NAME;
function parray_add(arr: Pparray; item: Pointer; out_index: PNativeUInt): Integer; cdecl; external LIB_NAME;
function parray_insert(arr: Pparray; index: NativeUInt; item: Pointer): Integer; cdecl; external LIB_NAME;
function parray_set(arr: Pparray; index: NativeUInt; item: Pointer; out_old: PPointer): Integer; cdecl; external LIB_NAME;
function parray_delete(arr: Pparray; index: NativeUInt): Pointer; cdecl; external LIB_NAME;
function parray_remove(arr: Pparray; key: Pointer): Pointer; cdecl; external LIB_NAME;
function parray_pop(arr: Pparray): Pointer; cdecl; external LIB_NAME;
function parray_swap(arr: Pparray; idx1: NativeUInt; idx2: NativeUInt): Integer; cdecl; external LIB_NAME;
function parray_reverse(arr: Pparray): Integer; cdecl; external LIB_NAME;
procedure parray_seed(seed: Cardinal); cdecl; external LIB_NAME;
function parray_shuffle(arr: Pparray): Integer; cdecl; external LIB_NAME;
function parray_bsearch(arr: Pparray; key: Pointer; out_index: PNativeUInt): Integer; cdecl; external LIB_NAME;
function parray_find(arr: Pparray; key: Pointer; out_index: PNativeUInt): Integer; cdecl; external LIB_NAME;
function parray_sort(arr: Pparray): Integer; cdecl; external LIB_NAME;
function parray_sort_by(arr: Pparray; cmp: parray_cmp): Integer; cdecl; external LIB_NAME;
function parray_foreach(arr: Pparray; visit: parray_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function queue_init(): Pqueue; cdecl; external LIB_NAME;
procedure queue_kill(q: Pqueue; fn: queue_free); cdecl; external LIB_NAME;
function queue_newnode(size: Integer): Pointer; cdecl; external LIB_NAME;
procedure queue_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure queue_clear(q: Pqueue; fn: queue_free); cdecl; external LIB_NAME;
procedure queue_push(q: Pqueue; ptr: Pointer); cdecl; external LIB_NAME;
function queue_pop(q: Pqueue): Pointer; cdecl; external LIB_NAME;
function queue_popfirst(q: Pqueue): Pointer; cdecl; external LIB_NAME;
function queue_popnext(q: Pqueue): Pointer; cdecl; external LIB_NAME;
function queue_first(q: Pqueue): Pointer; cdecl; external LIB_NAME;
function queue_next(prev: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_init(cmp: rb_cmp): Prbtree; cdecl; external LIB_NAME;
procedure rb_clear(t: Prbtree; fn: rb_free); cdecl; external LIB_NAME;
procedure rb_kill(t: Prbtree; fn: rb_free); cdecl; external LIB_NAME;
function rb_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure rb_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function rb_insert(t: Prbtree; data: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_search(t: Prbtree; key: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_delete(t: Prbtree; key: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_remove(t: Prbtree; data: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_size(t: Prbtree): NativeUInt; cdecl; external LIB_NAME;
function rb_getfirst(t: Prbtree): Pointer; cdecl; external LIB_NAME;
function rb_getlast(t: Prbtree): Pointer; cdecl; external LIB_NAME;
function rb_getnext(prev: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_getprev(curr: Pointer): Pointer; cdecl; external LIB_NAME;
function rb_traverse(t: Prbtree; order: Integer; visit: rb_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
procedure rb_dump(t: Prbtree; fp: PFILE_; print_fn: rb_print_fn); cdecl; external LIB_NAME;
function rb_dumptofile(t: Prbtree; filename: PAnsiChar; wfilename: PWideChar; print_fn: rb_print_fn): Integer; cdecl; external LIB_NAME;
function rbuf_init(capacity: NativeUInt; elem_size: NativeUInt): Prbuf; cdecl; external LIB_NAME;
procedure rbuf_clear(r: Prbuf); cdecl; external LIB_NAME;
procedure rbuf_kill(r: Prbuf); cdecl; external LIB_NAME;
function rbuf_push(r: Prbuf; elem: Pointer): Integer; cdecl; external LIB_NAME;
function rbuf_push_overwrite(r: Prbuf; elem: Pointer): Integer; cdecl; external LIB_NAME;
function rbuf_pop(r: Prbuf; out_elem: Pointer): Integer; cdecl; external LIB_NAME;
function rbuf_peek(r: Prbuf): Pointer; cdecl; external LIB_NAME;
function rbuf_at(r: Prbuf; index: NativeUInt): Pointer; cdecl; external LIB_NAME;
function rbuf_size(r: Prbuf): NativeUInt; cdecl; external LIB_NAME;
function rbuf_capacity(r: Prbuf): NativeUInt; cdecl; external LIB_NAME;
function rbuf_is_empty(r: Prbuf): Integer; cdecl; external LIB_NAME;
function rbuf_is_full(r: Prbuf): Integer; cdecl; external LIB_NAME;
function dg_pcre2_general_context_create(private_malloc: Tdg_pcre2_general_context_create_private_malloc; private_free: Tdg_pcre2_general_context_create_private_free; memory_data: Pointer): Pdg_pcre2_general_context; cdecl; external LIB_NAME;
function dg_pcre2_general_context_copy(gcontext: Pdg_pcre2_general_context): Pdg_pcre2_general_context; cdecl; external LIB_NAME;
procedure dg_pcre2_general_context_free(gcontext: Pdg_pcre2_general_context); cdecl; external LIB_NAME;
function dg_pcre2_compile_context_create(gcontext: Pdg_pcre2_general_context): Pdg_pcre2_compile_context; cdecl; external LIB_NAME;
function dg_pcre2_compile_context_copy(ccontext: Pdg_pcre2_compile_context): Pdg_pcre2_compile_context; cdecl; external LIB_NAME;
procedure dg_pcre2_compile_context_free(ccontext: Pdg_pcre2_compile_context); cdecl; external LIB_NAME;
function dg_pcre2_set_newline(ccontext: Pdg_pcre2_compile_context; value: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_pcre2_set_parens_nest_limit(ccontext: Pdg_pcre2_compile_context; value: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_pcre2_match_context_create(gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_context; cdecl; external LIB_NAME;
function dg_pcre2_match_context_copy(mcontext: Pdg_pcre2_match_context): Pdg_pcre2_match_context; cdecl; external LIB_NAME;
procedure dg_pcre2_match_context_free(mcontext: Pdg_pcre2_match_context); cdecl; external LIB_NAME;
function dg_pcre2_set_match_limit(mcontext: Pdg_pcre2_match_context; value: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_pcre2_set_depth_limit(mcontext: Pdg_pcre2_match_context; value: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_pcre2_compile(pattern: dg_pcre2_sptr; length: dg_pcre2_size; options: dg_pcre2_uint32; errorcode: PInteger; erroroffset: Pdg_pcre2_size; ccontext: Pdg_pcre2_compile_context): Pdg_pcre2_code; cdecl; external LIB_NAME;
function dg_pcre2_code_copy(code: Pdg_pcre2_code): Pdg_pcre2_code; cdecl; external LIB_NAME;
procedure dg_pcre2_code_free(code: Pdg_pcre2_code); cdecl; external LIB_NAME;
function dg_pcre2_pattern_info(code: Pdg_pcre2_code; what: dg_pcre2_uint32; where: Pointer): Integer; cdecl; external LIB_NAME;
function dg_pcre2_match_data_create(ovecsize: dg_pcre2_uint32; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data; cdecl; external LIB_NAME;
function dg_pcre2_match_data_create_from_pattern(code: Pdg_pcre2_code; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data; cdecl; external LIB_NAME;
procedure dg_pcre2_match_data_free(match_data: Pdg_pcre2_match_data); cdecl; external LIB_NAME;
function dg_pcre2_get_ovector_pointer(match_data: Pdg_pcre2_match_data): Pdg_pcre2_size; cdecl; external LIB_NAME;
function dg_pcre2_get_ovector_count(match_data: Pdg_pcre2_match_data): dg_pcre2_uint32; cdecl; external LIB_NAME;
function dg_pcre2_get_startchar(match_data: Pdg_pcre2_match_data): dg_pcre2_size; cdecl; external LIB_NAME;
function dg_pcre2_match(code: Pdg_pcre2_code; subject: dg_pcre2_sptr; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data; mcontext: Pdg_pcre2_match_context): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_number_from_name(code: Pdg_pcre2_code; name: dg_pcre2_sptr): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_length_bynumber(match_data: Pdg_pcre2_match_data; number: dg_pcre2_uint32; length: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_length_byname(match_data: Pdg_pcre2_match_data; name: dg_pcre2_sptr; length: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_copy_bynumber(match_data: Pdg_pcre2_match_data; number: dg_pcre2_uint32; buffer: Pdg_pcre2_uchar; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_copy_byname(match_data: Pdg_pcre2_match_data; name: dg_pcre2_sptr; buffer: Pdg_pcre2_uchar; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_get_bynumber(match_data: Pdg_pcre2_match_data; number: dg_pcre2_uint32; bufferptr: PPdg_pcre2_uchar; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_get_byname(match_data: Pdg_pcre2_match_data; name: dg_pcre2_sptr; bufferptr: PPdg_pcre2_uchar; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
procedure dg_pcre2_substring_free(buffer: Pdg_pcre2_uchar); cdecl; external LIB_NAME;
function dg_pcre2_substitute(code: Pdg_pcre2_code; subject: dg_pcre2_sptr; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data; mcontext: Pdg_pcre2_match_context; replacement: dg_pcre2_sptr; rlength: dg_pcre2_size; outputbuffer: Pdg_pcre2_uchar; outlengthptr: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_get_error_message(errorcode: Integer; buffer: Pdg_pcre2_uchar; bufflen: dg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_config(what: dg_pcre2_uint32; where: Pointer): Integer; cdecl; external LIB_NAME;
function dg_regcompile(pattern: PAnsiChar; options: dg_pcre2_uint32; err: Pdg_regexp_error): Pdg_pcre2_code; cdecl; external LIB_NAME;
procedure dg_regfree(re: Pdg_pcre2_code); cdecl; external LIB_NAME;
function dg_regcapture_count(re: Pdg_pcre2_code): Integer; cdecl; external LIB_NAME;
function dg_regnamed_group(re: Pdg_pcre2_code; name: PAnsiChar): Integer; cdecl; external LIB_NAME;
procedure dg_regset_match_limit(re: Pdg_pcre2_code; max_steps: Cardinal); cdecl; external LIB_NAME;
function dg_regsearch(re: Pdg_pcre2_code; subject: PAnsiChar; len: NativeUInt; start_offset: NativeUInt; exec_opts: dg_pcre2_uint32; match: Pdg_regexp_match): Integer; cdecl; external LIB_NAME;
function dg_regsearch_cstr(re: Pdg_pcre2_code; subject: PAnsiChar; match: Pdg_regexp_match): Integer; cdecl; external LIB_NAME;
function dg_regmatch_start(re: Pdg_pcre2_code; subject: PAnsiChar; len: NativeUInt; exec_opts: dg_pcre2_uint32; match: Pdg_regexp_match): Integer; cdecl; external LIB_NAME;
function dg_regfind_all(re: Pdg_pcre2_code; subject: PAnsiChar; len: NativeUInt; exec_opts: dg_pcre2_uint32; cb: dg_regexp_iter_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function dg_reggroup_slice(match: Pdg_regexp_match; group: Integer; subject: PAnsiChar; out_ptr: PPAnsiChar; out_len: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_reggroup_copy(match: Pdg_regexp_match; group: Integer; subject: PAnsiChar; dst: PAnsiChar; dst_size: NativeUInt): Integer; cdecl; external LIB_NAME;
function dg_regreplace(re: Pdg_pcre2_code; subject: PAnsiChar; len: NativeUInt; replacement: PAnsiChar; global: Integer; exec_opts: dg_pcre2_uint32; out_len: PNativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function dg_regreplace_cb(re: Pdg_pcre2_code; subject: PAnsiChar; len: NativeUInt; cb: dg_regexp_replace_fn; user_ctx: Pointer; global: Integer; exec_opts: dg_pcre2_uint32; out_len: PNativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function dg_regsplit(re: Pdg_pcre2_code; subject: PAnsiChar; len: NativeUInt; max_splits: NativeUInt; exec_opts: dg_pcre2_uint32; out_count: PNativeUInt): PPAnsiChar; cdecl; external LIB_NAME;
procedure dg_regsplit_free(parts: PPAnsiChar; count: NativeUInt); cdecl; external LIB_NAME;
function dg_regescape(literal: PAnsiChar; len: NativeUInt; out_len: PNativeUInt): PAnsiChar; cdecl; external LIB_NAME;
procedure dg_regstrfree(str: PAnsiChar); cdecl; external LIB_NAME;
function dg_utf8_validate(src: PByte; len: NativeUInt; err_offset: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_utf16_validate(src: Pdg_pcre2_uchar16; len: NativeUInt; err_offset: PNativeUInt): Integer; cdecl; external LIB_NAME;
function dg_utf8_decode_one(src: PByte; len: NativeUInt; out_cp: Pdg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf8_encode_one(cp: dg_pcre2_uint32; dst: PByte): Integer; cdecl; external LIB_NAME;
function dg_utf16_decode_one(src: Pdg_pcre2_uchar16; len: NativeUInt; out_cp: Pdg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf16_encode_one(cp: dg_pcre2_uint32; dst: Pdg_pcre2_uchar16): Integer; cdecl; external LIB_NAME;
function dg_utf8_to_utf16(src: PByte; src_len: NativeUInt; dst: Pdg_pcre2_uchar16; dst_len: PNativeUInt; flags: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf16_to_utf8(src: Pdg_pcre2_uchar16; src_len: NativeUInt; dst: PByte; dst_len: PNativeUInt; flags: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf8_to_utf32(src: PByte; src_len: NativeUInt; dst: Pdg_pcre2_uchar32; dst_len: PNativeUInt; flags: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf32_to_utf8(src: Pdg_pcre2_uchar32; src_len: NativeUInt; dst: PByte; dst_len: PNativeUInt; flags: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf16_to_utf32(src: Pdg_pcre2_uchar16; src_len: NativeUInt; dst: Pdg_pcre2_uchar32; dst_len: PNativeUInt; flags: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf32_to_utf16(src: Pdg_pcre2_uchar32; src_len: NativeUInt; dst: Pdg_pcre2_uchar16; dst_len: PNativeUInt; flags: dg_pcre2_uint32): Integer; cdecl; external LIB_NAME;
function dg_utf8_to_utf16_alloc(src: PByte; src_len: NativeUInt; out_len: PNativeUInt; flags: dg_pcre2_uint32): Pdg_pcre2_uchar16; cdecl; external LIB_NAME;
function dg_utf16_to_utf8_alloc(src: Pdg_pcre2_uchar16; src_len: NativeUInt; out_len: PNativeUInt; flags: dg_pcre2_uint32): PByte; cdecl; external LIB_NAME;
function dg_utf8_to_wstr_alloc(src: PAnsiChar; src_len: NativeUInt; out_len: PNativeUInt; flags: dg_pcre2_uint32): PWideChar; cdecl; external LIB_NAME;
function dg_wstr_to_utf8_alloc(src: PWideChar; src_len: NativeUInt; out_len: PNativeUInt; flags: dg_pcre2_uint32): PAnsiChar; cdecl; external LIB_NAME;
procedure dg_utf16_swap_endian(buf: Pdg_pcre2_uchar16; len: NativeUInt); cdecl; external LIB_NAME;
procedure dg_utf_free(ptr: Pointer); cdecl; external LIB_NAME;
function dg_pcre2_compile_16(pattern: dg_pcre2_sptr16; length: dg_pcre2_size; options: dg_pcre2_uint32; errorcode: PInteger; erroroffset: Pdg_pcre2_size; ccontext: Pdg_pcre2_compile_context): Pdg_pcre2_code_16; cdecl; external LIB_NAME;
function dg_pcre2_code_copy_16(code: Pdg_pcre2_code_16): Pdg_pcre2_code_16; cdecl; external LIB_NAME;
procedure dg_pcre2_code_free_16(code: Pdg_pcre2_code_16); cdecl; external LIB_NAME;
function dg_pcre2_pattern_info_16(code: Pdg_pcre2_code_16; what: dg_pcre2_uint32; where: Pointer): Integer; cdecl; external LIB_NAME;
function dg_pcre2_match_data_create_16(ovecsize: dg_pcre2_uint32; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data_16; cdecl; external LIB_NAME;
function dg_pcre2_match_data_create_from_pattern_16(code: Pdg_pcre2_code_16; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data_16; cdecl; external LIB_NAME;
procedure dg_pcre2_match_data_free_16(match_data: Pdg_pcre2_match_data_16); cdecl; external LIB_NAME;
function dg_pcre2_get_ovector_pointer_16(match_data: Pdg_pcre2_match_data_16): Pdg_pcre2_size; cdecl; external LIB_NAME;
function dg_pcre2_get_ovector_count_16(match_data: Pdg_pcre2_match_data_16): dg_pcre2_uint32; cdecl; external LIB_NAME;
function dg_pcre2_get_startchar_16(match_data: Pdg_pcre2_match_data_16): dg_pcre2_size; cdecl; external LIB_NAME;
function dg_pcre2_match_16(code: Pdg_pcre2_code_16; subject: dg_pcre2_sptr16; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data_16; mcontext: Pdg_pcre2_match_context): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_number_from_name_16(code: Pdg_pcre2_code_16; name: dg_pcre2_sptr16): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_length_bynumber_16(match_data: Pdg_pcre2_match_data_16; number: dg_pcre2_uint32; length: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_length_byname_16(match_data: Pdg_pcre2_match_data_16; name: dg_pcre2_sptr16; length: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_copy_bynumber_16(match_data: Pdg_pcre2_match_data_16; number: dg_pcre2_uint32; buffer: Pdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_copy_byname_16(match_data: Pdg_pcre2_match_data_16; name: dg_pcre2_sptr16; buffer: Pdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_get_bynumber_16(match_data: Pdg_pcre2_match_data_16; number: dg_pcre2_uint32; bufferptr: PPdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_substring_get_byname_16(match_data: Pdg_pcre2_match_data_16; name: dg_pcre2_sptr16; bufferptr: PPdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
procedure dg_pcre2_substring_free_16(buffer: Pdg_pcre2_uchar16); cdecl; external LIB_NAME;
function dg_pcre2_substitute_16(code: Pdg_pcre2_code_16; subject: dg_pcre2_sptr16; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data_16; mcontext: Pdg_pcre2_match_context; replacement: dg_pcre2_sptr16; rlength: dg_pcre2_size; outputbuffer: Pdg_pcre2_uchar16; outlengthptr: Pdg_pcre2_size): Integer; cdecl; external LIB_NAME;
function dg_pcre2_get_error_message_16(errorcode: Integer; buffer: Pdg_pcre2_uchar16; bufflen: dg_pcre2_size): Integer; cdecl; external LIB_NAME;
function sbuf_init(initial_capacity: NativeUInt): Psbuf; cdecl; external LIB_NAME;
function sbuf_from_cstr(str: PAnsiChar): Psbuf; cdecl; external LIB_NAME;
function sbuf_from_mem(data: Pointer; len: NativeUInt): Psbuf; cdecl; external LIB_NAME;
function sbuf_clone(sb: Psbuf): Psbuf; cdecl; external LIB_NAME;
function sbuf_substr(sb: Psbuf; pos: NativeUInt; len: NativeUInt): Psbuf; cdecl; external LIB_NAME;
procedure sbuf_clear(sb: Psbuf); cdecl; external LIB_NAME;
procedure sbuf_kill(sb: Psbuf); cdecl; external LIB_NAME;
procedure sbuf_pool_shutdown(); cdecl; external LIB_NAME;
function sbuf_reserve(sb: Psbuf; additional: NativeUInt): Integer; cdecl; external LIB_NAME;
function sbuf_shrink_to_fit(sb: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_append_char(sb: Psbuf; c: AnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_append_cstr(sb: Psbuf; str: PAnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_append_mem(sb: Psbuf; data: Pointer; len: NativeUInt): Integer; cdecl; external LIB_NAME;
function sbuf_append_sbuf(sb: Psbuf; other: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_append_int(sb: Psbuf; val: LongInt): Integer; cdecl; external LIB_NAME;
function sbuf_append_uint(sb: Psbuf; val: Cardinal): Integer; cdecl; external LIB_NAME;
function sbuf_append_fmt(sb: Psbuf; fmt: PAnsiChar; ): Integer; cdecl; varargs; external LIB_NAME;
function sbuf_insert(sb: Psbuf; pos: NativeUInt; str: PAnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_erase(sb: Psbuf; pos: NativeUInt; count: NativeUInt): Integer; cdecl; external LIB_NAME;
procedure sbuf_truncate(sb: Psbuf; new_len: NativeUInt); cdecl; external LIB_NAME;
procedure sbuf_trim(sb: Psbuf); cdecl; external LIB_NAME;
procedure sbuf_to_lower(sb: Psbuf); cdecl; external LIB_NAME;
procedure sbuf_to_upper(sb: Psbuf); cdecl; external LIB_NAME;
function sbuf_replace(sb: Psbuf; old_sub: PAnsiChar; new_sub: PAnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_cstr(sb: Psbuf): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_data(sb: Psbuf): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_len(sb: Psbuf): NativeUInt; cdecl; external LIB_NAME;
function sbuf_capacity(sb: Psbuf): NativeUInt; cdecl; external LIB_NAME;
function sbuf_is_empty(sb: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_is_pooled(sb: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_cmp(a: Psbuf; b: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_cmp_cstr(sb: Psbuf; str: PAnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_starts_with(sb: Psbuf; prefix: PAnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_ends_with(sb: Psbuf; suffix: PAnsiChar): Integer; cdecl; external LIB_NAME;
function sbuf_strstr(sb: Psbuf; needle: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_strchr(sb: Psbuf; ch: Integer): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_strrchr(sb: Psbuf; ch: Integer): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_strpbrk(sb: Psbuf; accept: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_strspn(sb: Psbuf; accept: PAnsiChar): NativeUInt; cdecl; external LIB_NAME;
function sbuf_strcspn(sb: Psbuf; reject: PAnsiChar): NativeUInt; cdecl; external LIB_NAME;
function sbuf_find(sb: Psbuf; needle: PAnsiChar; start_pos: NativeUInt): NativeInt; cdecl; external LIB_NAME;
function sbuf_rfind(sb: Psbuf; needle: PAnsiChar): NativeInt; cdecl; external LIB_NAME;
function sbuf_find_char(sb: Psbuf; ch: AnsiChar; start_pos: NativeUInt): NativeInt; cdecl; external LIB_NAME;
function sbuf_rfind_char(sb: Psbuf; ch: AnsiChar): NativeInt; cdecl; external LIB_NAME;
function sbuf_strtok(sb: Psbuf; delims: PAnsiChar; cursor: PNativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function sbuf_next_token(sb: Psbuf; delims: PAnsiChar; cursor: PNativeUInt; out_tok: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_next_field(sb: Psbuf; delim: AnsiChar; cursor: PNativeUInt; out_field: Psbuf): Integer; cdecl; external LIB_NAME;
function sbuf_split_kv(sb: Psbuf; sep: AnsiChar; out_key: Psbuf; out_val: Psbuf): Integer; cdecl; external LIB_NAME;
function list_init(): Plist; cdecl; external LIB_NAME;
procedure list_clear(l: Plist; fn: list_free); cdecl; external LIB_NAME;
procedure list_kill(l: Plist; fn: list_free); cdecl; external LIB_NAME;
function list_push_front(l: Plist; data: Pointer): Pointer; cdecl; external LIB_NAME;
function list_push_back(l: Plist; data: Pointer): Pointer; cdecl; external LIB_NAME;
function list_pop_back(l: Plist): Pointer; cdecl; external LIB_NAME;
function list_pop_front(l: Plist): Pointer; cdecl; external LIB_NAME;
function list_insert_before(l: Plist; d: Pointer; a: Pointer): Pointer; cdecl; external LIB_NAME;
function list_insert_after(l: Plist; data: Pointer; b: Pointer): Pointer; cdecl; external LIB_NAME;
function list_delete_next(l: Plist; td: Pointer; a: Pointer): Pointer; cdecl; external LIB_NAME;
function list_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure list_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function list_first(l: Plist): Pointer; cdecl; external LIB_NAME;
function list_next(prev: Pointer): Pointer; cdecl; external LIB_NAME;
procedure list_sort(l: Plist; cmp: list_cmp); cdecl; external LIB_NAME;
function squid_sax_parse_str(src: PAnsiChar; len: NativeUInt; base_dir: PAnsiChar; cb: Psquid_sax_callbacks; user_ctx: Pointer; options: Integer; err: Psquid_error): Integer; cdecl; external LIB_NAME;
function squid_sax_parse_file(filename: PAnsiChar; wfilename: PWideChar; cb: Psquid_sax_callbacks; user_ctx: Pointer; options: Integer; err: Psquid_error): Integer; cdecl; external LIB_NAME;
function squid_parse_str(src: PAnsiChar; len: NativeUInt; base_dir: PAnsiChar; options: Integer; err: Psquid_error): Psquid_conf; cdecl; external LIB_NAME;
function squid_parse_file(filename: PAnsiChar; wfilename: PWideChar; options: Integer; err: Psquid_error): Psquid_conf; cdecl; external LIB_NAME;
procedure squid_kill(conf: Psquid_conf); cdecl; external LIB_NAME;
function squid_root(conf: Psquid_conf): Psquid_node; cdecl; external LIB_NAME;
function squid_find_first(conf: Psquid_conf; name: PAnsiChar): Psquid_node; cdecl; external LIB_NAME;
function squid_next_match(node: Psquid_node): Psquid_node; cdecl; external LIB_NAME;
function squid_find_acl(conf: Psquid_conf; acl_name: PAnsiChar): Psquid_node; cdecl; external LIB_NAME;
function squid_next_acl(acl_node: Psquid_node): Psquid_node; cdecl; external LIB_NAME;
function squid_node_file(conf: Psquid_conf; node: Psquid_node): Psquid_file; cdecl; external LIB_NAME;
function squid_get_arg(node: Psquid_node; idx: NativeUInt): PAnsiChar; cdecl; external LIB_NAME;
function squid_new_directive(name: PAnsiChar; argv: PPAnsiChar; argc: NativeUInt): Psquid_node; cdecl; external LIB_NAME;
function squid_new_if(argv: PPAnsiChar; argc: NativeUInt): Psquid_node; cdecl; external LIB_NAME;
function squid_new_comment(text: PAnsiChar): Psquid_node; cdecl; external LIB_NAME;
function squid_new_blank(): Psquid_node; cdecl; external LIB_NAME;
procedure squid_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function squid_append_node(conf: Psquid_conf; parent: Psquid_node; child: Psquid_node): Integer; cdecl; external LIB_NAME;
function squid_set_directive_args(conf: Psquid_conf; node: Psquid_node; argv: PPAnsiChar; argc: NativeUInt): Integer; cdecl; external LIB_NAME;
function squid_set_inline_comment(conf: Psquid_conf; node: Psquid_node; comment: PAnsiChar): Integer; cdecl; external LIB_NAME;
function squid_remove_node(conf: Psquid_conf; node: Psquid_node): Integer; cdecl; external LIB_NAME;
function squid_to_sbuf(conf: Psquid_conf; subtree: Psquid_node; out_: Psbuf; expand_includes: Integer): Integer; cdecl; external LIB_NAME;
function squid_save_file(conf: Psquid_conf; filename: PAnsiChar; wfilename: PWideChar; expand_includes: Integer): Integer; cdecl; external LIB_NAME;
function squid_save_dirty(conf: Psquid_conf): Integer; cdecl; external LIB_NAME;
procedure squid_dump_tree(conf: Psquid_conf; fp: PFILE_); cdecl; external LIB_NAME;
function stack_init(): Pstack; cdecl; external LIB_NAME;
function stack_newnode(size: Integer): Pointer; cdecl; external LIB_NAME;
procedure stack_clear(q: Pstack; free_node: stack_free); cdecl; external LIB_NAME;
procedure stack_kill(q: Pstack; free_node: stack_free); cdecl; external LIB_NAME;
procedure stack_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure stack_push(q: Pstack; ptr: Pointer); cdecl; external LIB_NAME;
function stack_pop(q: Pstack): Pointer; cdecl; external LIB_NAME;
function stack_popfirst(q: Pstack): Pointer; cdecl; external LIB_NAME;
function stack_popnext(q: Pstack): Pointer; cdecl; external LIB_NAME;
function stack_first(q: Pstack): Pointer; cdecl; external LIB_NAME;
function stack_next(prev: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_init(): Ptrie; cdecl; external LIB_NAME;
procedure trie_clear(t: Ptrie; fn: trie_free); cdecl; external LIB_NAME;
procedure trie_kill(t: Ptrie; fn: trie_free); cdecl; external LIB_NAME;
function trie_newnode(size: NativeUInt): Pointer; cdecl; external LIB_NAME;
procedure trie_freenode(ptr: Pointer); cdecl; external LIB_NAME;
function trie_insert(t: Ptrie; key: PAnsiChar; data: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_insert_mem(t: Ptrie; key: Pointer; len: NativeUInt; data: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_upsert(t: Ptrie; key: PAnsiChar; data: Pointer; old_data: PPointer): Pointer; cdecl; external LIB_NAME;
function trie_upsert_mem(t: Ptrie; key: Pointer; len: NativeUInt; data: Pointer; old_data: PPointer): Pointer; cdecl; external LIB_NAME;
function trie_search(t: Ptrie; key: PAnsiChar): Pointer; cdecl; external LIB_NAME;
function trie_search_mem(t: Ptrie; key: Pointer; len: NativeUInt): Pointer; cdecl; external LIB_NAME;
function trie_contains(t: Ptrie; key: PAnsiChar): Integer; cdecl; external LIB_NAME;
function trie_contains_mem(t: Ptrie; key: Pointer; len: NativeUInt): Integer; cdecl; external LIB_NAME;
function trie_delete(t: Ptrie; key: PAnsiChar): Pointer; cdecl; external LIB_NAME;
function trie_delete_mem(t: Ptrie; key: Pointer; len: NativeUInt): Pointer; cdecl; external LIB_NAME;
function trie_remove(t: Ptrie; data: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_has_prefix(t: Ptrie; prefix: PAnsiChar): Integer; cdecl; external LIB_NAME;
function trie_has_prefix_mem(t: Ptrie; prefix: Pointer; len: NativeUInt): Integer; cdecl; external LIB_NAME;
function trie_longest_prefix(t: Ptrie; query: PAnsiChar; match_len: PNativeUInt): Pointer; cdecl; external LIB_NAME;
function trie_longest_prefix_mem(t: Ptrie; query: Pointer; len: NativeUInt; match_len: PNativeUInt): Pointer; cdecl; external LIB_NAME;
function trie_count_prefix(t: Ptrie; prefix: PAnsiChar): NativeUInt; cdecl; external LIB_NAME;
function trie_count_prefix_mem(t: Ptrie; prefix: Pointer; len: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function trie_delete_prefix(t: Ptrie; prefix: PAnsiChar; fn: trie_free): NativeUInt; cdecl; external LIB_NAME;
function trie_delete_prefix_mem(t: Ptrie; prefix: Pointer; len: NativeUInt; fn: trie_free): NativeUInt; cdecl; external LIB_NAME;
function trie_key_len(data: Pointer): NativeUInt; cdecl; external LIB_NAME;
function trie_get_key(data: Pointer; buf: PAnsiChar; buf_size: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function trie_get_key_mem(data: Pointer; buf: Pointer; buf_size: NativeUInt): NativeUInt; cdecl; external LIB_NAME;
function trie_getfirst(t: Ptrie): Pointer; cdecl; external LIB_NAME;
function trie_getlast(t: Ptrie): Pointer; cdecl; external LIB_NAME;
function trie_getnext(prev: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_getprev(curr: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_prefix_first(t: Ptrie; prefix: PAnsiChar): Pointer; cdecl; external LIB_NAME;
function trie_prefix_first_mem(t: Ptrie; prefix: Pointer; len: NativeUInt): Pointer; cdecl; external LIB_NAME;
function trie_prefix_next(t: Ptrie; prefix: PAnsiChar; prev: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_prefix_next_mem(t: Ptrie; prefix: Pointer; len: NativeUInt; prev: Pointer): Pointer; cdecl; external LIB_NAME;
function trie_traverse(t: Ptrie; order: Integer; visit: trie_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function trie_prefix_foreach(t: Ptrie; prefix: PAnsiChar; visit: trie_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function trie_prefix_foreach_mem(t: Ptrie; prefix: Pointer; len: NativeUInt; visit: trie_visit_fn; user_ctx: Pointer): Integer; cdecl; external LIB_NAME;
function trie_size(t: Ptrie): NativeUInt; cdecl; external LIB_NAME;
function trie_is_empty(t: Ptrie): Integer; cdecl; external LIB_NAME;
function trie_max_depth(t: Ptrie): NativeUInt; cdecl; external LIB_NAME;
procedure trie_dump(t: Ptrie; fp: PFILE_; print_fn: trie_print_fn); cdecl; external LIB_NAME;
function libdglib_getversion(buff: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function libdglib_getname(buff: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function xml_sax_parse_str(src: PAnsiChar; len: NativeUInt; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: Integer; options: Integer): Integer; cdecl; external LIB_NAME;
function xml_sax_parse_stream(fp: PFILE_; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: Integer; options: Integer): Integer; cdecl; external LIB_NAME;
function xml_sax_parse_file(filename: PAnsiChar; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: Integer; options: Integer): Integer; cdecl; external LIB_NAME;
function xml_parse_str(src: PAnsiChar; len: NativeUInt; encoding: Integer; options: Integer; err: Pxml_error): Pdom_tree; cdecl; external LIB_NAME;
function xml_parse_stream(fp: PFILE_; encoding: Integer; options: Integer; err: Pxml_error): Pdom_tree; cdecl; external LIB_NAME;
function xml_parse_file(filename: PAnsiChar; encoding: Integer; options: Integer; err: Pxml_error): Pdom_tree; cdecl; external LIB_NAME;
function xml_new_element(name: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_new_attr(name: PAnsiChar; value: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_new_text(text: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_new_cdata(data: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_new_comment(text: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_new_pi(target: PAnsiChar; data: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
procedure xml_freenode(ptr: Pointer); cdecl; external LIB_NAME;
procedure xml_kill(doc: Pdom_tree); cdecl; external LIB_NAME;
function xml_root(doc: Pdom_tree): Pxml_node; cdecl; external LIB_NAME;
function xml_first_attr(elem: Pxml_node): Pxml_node; cdecl; external LIB_NAME;
function xml_next_attr(attr: Pxml_node): Pxml_node; cdecl; external LIB_NAME;
function xml_get_attr(elem: Pxml_node; name: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_get_attr_cstr(elem: Pxml_node; name: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function xml_set_attr(doc: Pdom_tree; elem: Pxml_node; name: PAnsiChar; value: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_remove_attr(doc: Pdom_tree; elem: Pxml_node; name: PAnsiChar): Integer; cdecl; external LIB_NAME;
function xml_first_child_elem(parent: Pxml_node): Pxml_node; cdecl; external LIB_NAME;
function xml_next_sibling_elem(elem: Pxml_node): Pxml_node; cdecl; external LIB_NAME;
function xml_find_elem(parent: Pxml_node; tag_name: PAnsiChar): Pxml_node; cdecl; external LIB_NAME;
function xml_elem_text(elem: Pxml_node; out_: Psbuf): Integer; cdecl; external LIB_NAME;
function xml_elem_text_cstr(elem: Pxml_node; fallback: PAnsiChar): PAnsiChar; cdecl; external LIB_NAME;
function xml_to_sbuf(doc: Pdom_tree; out_: Psbuf; pretty: Integer): Integer; cdecl; external LIB_NAME;
function xml_dump(doc: Pdom_tree; fp: PFILE_; pretty: Integer): Integer; cdecl; external LIB_NAME;
procedure xml_dump_tree(doc: Pdom_tree; fp: PFILE_); cdecl; external LIB_NAME;
function xml_dump_tofile(doc: Pdom_tree; filename: PAnsiChar; wfilename: PWideChar; pretty: Integer): Integer; cdecl; external LIB_NAME;

implementation

end.
