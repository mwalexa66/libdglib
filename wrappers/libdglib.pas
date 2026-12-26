{===============================================================================
  libdglib.pas - Delphi & Free Pascal Import Wrapper for libdglib

  - Compatible with Embarcadero Delphi (Win32 / Win64) and Free Pascal (FPC).
  - Uses strict C ABI record alignment (ALIGN 8 / PACKRECORDS C) and
    32-bit C enums (MINENUMSIZE 4).
  - Uses POINTERMATH OFF with PAnsiChar byte arithmetic for all
    intrusive *_USERSPACE / *_HEADER inline helper functions.
  - Routines accepting C FILE * streams are intentionally omitted.
===============================================================================}
unit libdglib;

{$IFDEF FPC}
  {$MODE DELPHI}
  {$PACKRECORDS C}
{$ELSE}
  {$ALIGN 8}
{$ENDIF}
{$MINENUMSIZE 4}
{$POINTERMATH OFF}

interface

uses
{$IFDEF FPC}
  Classes, SysUtils;
{$ELSE}
  {$IF CompilerVersion >= 23.0}
  System.Classes, System.SysUtils;
  {$ELSE}
  Classes, SysUtils;
  {$IFEND}
{$ENDIF}

const
{$IFDEF MSWINDOWS}
  LIBDGLIB_DLL = 'libdglib.dll';
  DG_PATH_SEP = '\';
  DG_PATH_ALT_SEP = '/';
  DG_PATH_SEP_W = WideChar('\');
  DG_PATH_ALT_SEP_W = WideChar('/');
{$ELSE}
  {$IFDEF DARWIN}
  LIBDGLIB_DLL = 'libdglib.dylib';
  {$ELSE}
  LIBDGLIB_DLL = 'libdglib.so';
  {$ENDIF}
  DG_PATH_SEP = '/';
  DG_PATH_ALT_SEP = '\';
  DG_PATH_SEP_W = UCS4Char(Ord('/'));
  DG_PATH_ALT_SEP_W = UCS4Char(Ord('\'));
{$ENDIF}
  DG_MEM_FMT_BUFSIZE = 32;

  { ============================================================================
    Library Constants
    ============================================================================ }
  { --- arena.h --- }
  ARENA_DEFAULT_BLOCK_SIZE = 65536;
  { --- sbuf.h / sbuf_w.h --- }
  SBUF_POOL_BUF_SIZE = 256;
  SBUF_W_POOL_BUF_SIZE = 256;
  { --- parray.h --- }
  PARRAY_OK = 0;
  PARRAY_ERR = -1;
  PARRAY_EDUP = -2;
  PARRAY_ESORTED = -3;
  { --- bitset.h --- }
  BITSET_NPOS = High(NativeUInt);
  BITSET_INLINE_WORDS = 4;
  { --- bloom.h --- }
  BLOOM_OK = 0;
  BLOOM_ERR_INVALID = -1;
  BLOOM_ERR_NOMEM = -2;
  { --- dsu.h --- }
  DSU_NPOS = High(NativeUInt);
  { --- heap.h --- }
  HEAP_INVALID_INDEX = High(NativeUInt);
  { --- avl.h --- }
  AVL_TRAVERSE_ASC = 0;
  AVL_TRAVERSE_DESC = 1;
  AVL_TRAVERSE_PRE = 2;
  AVL_TRAVERSE_POST = 3;
  { --- avlset.h --- }
  AVLSET_OK = 0;
  AVLSET_EXISTS = 1;
  AVLSET_ERR_INVALID = -1;
  AVLSET_ERR_NOMEM = -2;
  { --- rbtree.h --- }
  RB_RED = 0;
  RB_BLACK = 1;
  RB_TRAVERSE_ASC = 0;
  RB_TRAVERSE_DESC = 1;
  RB_TRAVERSE_PRE = 2;
  RB_TRAVERSE_POST = 3;
  { --- btree.h --- }
  BTREE_DEFAULT_DEGREE = 16;
  BTREE_OK = 0;
  BTREE_UPDATED = 1;
  BTREE_EXISTS = 2;
  BTREE_ERR_INVALID = -1;
  BTREE_ERR_NOMEM = -2;
  { --- skiplist.h --- }
  SKIPLIST_MAX_LEVEL = 32;
  SKIPLIST_OK = 0;
  SKIPLIST_UPDATED = 1;
  SKIPLIST_EXISTS = 2;
  SKIPLIST_ERR_INVALID = -1;
  SKIPLIST_ERR_NOMEM = -2;
  { --- kdtree.h --- }
  KDTREE_OK = 0;
  KDTREE_ERR_INVALID = -1;
  KDTREE_ERR_NOMEM = -2;
  KDTREE_EARTH_RADIUS_KM = 6371.0088;
  KDTREE_KM_PER_NM = 1.852;
  { --- htab.h --- }
  HTAB_EMPTY = 0;
  HTAB_OCCUPIED = 1;
  HTAB_DELETED = 2;
  { --- lru.h --- }
  LRU_OK = 0;
  LRU_ERR = -1;
  LRU_NOTFOUND = -2;
  { --- trie.h --- }
  TRIE_TRAVERSE_ASC = 0;
  TRIE_TRAVERSE_DESC = 1;
  { --- dom.h --- }
  DOM_TRAVERSE_PRE = 0;
  DOM_TRAVERSE_POST = 1;
  { --- digraph.h --- }
  DG_OK = 0;
  DG_ERR_INVALID = -1;
  DG_ERR_NOMEM = -2;
  DG_ERR_UNREACHABLE = -3;
  DG_TSP_CLOSED = 0;
  DG_TSP_OPEN_FIXED_END = 1;
  DG_TSP_OPEN_ANY_END = 2;
  DG_TSP_EXACT_MAX_STOPS = 15;
  { --- cconv.h --- }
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
  DG_CCONV_NT = High(NativeUInt);
  { --- dgfilemap.h --- }
  DG_FM_ENDIAN_HOST = 0;
  DG_FM_ENDIAN_LE = 1;
  DG_FM_ENDIAN_BE = 2;
  { --- dgdatetime.h --- }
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
  { --- dgpath.h --- }
  DG_PATH_MAX_W = 32767;
  DG_PATH_ERR = High(NativeUInt);
  { --- dgmem.h --- }
  DG_MEM_OK = 0;
  DG_MEM_ERR_INVALID = -1;
  DG_MEM_ERR_NOMEM = -2;
  DG_MEM_ERR_UNSUPPORTED = -3;
  { --- dggetopt.h --- }
  DG_NO_ARGUMENT = 0;
  DG_REQUIRED_ARGUMENT = 1;
  DG_OPTIONAL_ARGUMENT = 2;
  { --- dgfft.h --- }
  DG_FFT_FORWARD = (-1);
  DG_FFT_INVERSE = ( 1);
  DG_FFT_OK = 0;
  DG_FFT_ERR_INVALID = -1;
  DG_FFT_ERR_NOMEM = -2;
  DG_FFT_WIN_RECT = 0;
  DG_FFT_WIN_HANN = 1;
  DG_FFT_WIN_HAMMING = 2;
  DG_FFT_WIN_BLACKMAN = 3;
  { --- dgmatrix.h --- }
  DG_MAT_OK = 0;
  DG_MAT_ERR = -1;
  DG_MAT_ERR_DIM = -2;
  DG_MAT_ERR_SINGULAR = -3;
  DG_MAT_ERR_NOMEM = -4;
  DG_MAT_DEFAULT_EPS = 1.0e-12;
  DG_MAT_KIND_NONE          = $0000;
  DG_MAT_KIND_NULL          = $0001;
  DG_MAT_KIND_DIAGONAL      = $0002;
  DG_MAT_KIND_SCALAR        = $0004;
  DG_MAT_KIND_IDENTITY      = $0008;
  DG_MAT_KIND_UPPER_TRI     = $0010;
  DG_MAT_KIND_LOWER_TRI     = $0020;
  DG_MAT_KIND_STAIRCASE     = $0040;
  DG_MAT_KIND_SYMMETRIC     = $0080;
  DG_MAT_KIND_ANTISYMMETRIC = $0100;
  DG_MAT_KIND_INVERTIBLE    = $0200;
  DG_MAT_KIND_SPARSE        = $0400;
  DG_MAT_KIND_DENSE         = $0800;
  DG_MAT_KIND_SQUARE        = $1000;
  { --- dghash.h --- }
  DG_MD5_DIGEST_LEN = 16;
  DG_MD5_HEX_LEN = 33;
  DG_SHA1_DIGEST_LEN = 20;
  DG_SHA1_HEX_LEN = 41;
  DG_SHA256_DIGEST_LEN = 32;
  DG_SHA256_HEX_LEN = 65;
  DG_GUID_STR_LEN = 37;
  DG_GUID_BRACED_LEN = 39;
  DG_GUID_FMT_LOWER = 0;
  DG_GUID_FMT_UPPER = 1;
  DG_GUID_FMT_BRACES = 2;
  { --- dgpasswd.h --- }
  DG_PASSWD_SALT_NONE = $00;
  DG_PASSWD_SALT_ALL = $01;
  DG_PASSWD_SALT_UPPER = $02;
  DG_PASSWD_SALT_DIGIT = $04;
  DG_PASSWD_SALT_SYMBOL = $08;
  { --- dgthread.h --- }
  DG_WAIT_INFINITE = $FFFFFFFF;
  DG_WAIT_OK = 0;
  DG_WAIT_TIMEOUT = 1;
  DG_WAIT_ERR = -1;
  DG_THREAD_ONESHOT = 0;
  DG_THREAD_TIMER = 1;
  DG_THREAD_START_IMMEDIATE = 0;
  DG_THREAD_CREATE_SUSPENDED = 1;
  DG_TH_STATE_CREATED = 0;
  DG_TH_STATE_SUSPENDED = 1;
  DG_TH_STATE_RUNNING = 2;
  DG_TH_STATE_STOPPING = 3;
  DG_TH_STATE_EXITED = 4;
  { --- dglog.h --- }
  DG_LOG_OK = 0;
  DG_LOG_ERR_INVALID = -1;
  DG_LOG_ERR_IO = -2;
  DG_LOG_ERR_DISABLED = -3;
  DG_LOG_ERR_NOMEM = -4;
  DG_LOG_DEFAULT_BUFSIZE = 32768;
  { --- dgnet.h --- }
  DG_NET_OK = 0;
  DG_NET_ERR_INVALID = -1;
  DG_NET_ERR_NOMEM = -2;
  DG_NET_ERR_SOCKET = -3;
  DG_NET_ERR_RESOLVE = -4;
  DG_NET_ERR_BIND = -5;
  DG_NET_ERR_LISTEN = -6;
  DG_NET_ERR_CONNECT = -7;
  DG_NET_ERR_IO = -8;
  DG_NET_ERR_TIMEOUT = -9;
  DG_NET_ERR_CLOSED = -10;
  DG_NET_ERR_THREAD = -11;
  DG_NET_AF_ANY = 0;
  DG_NET_AF_IPV4 = 4;
  DG_NET_AF_IPV6 = 6;
  DG_NET_ADDR_STRLEN = 64;
  DG_NET_DEFAULT_BACKLOG = 64;
  DG_NET_DEFAULT_WORKERS = 4;
  DG_NET_UDP_DEFAULT_MAX = 4096;
  DG_NET_UDP_DEFAULT_QMAX = 256;
  { --- dgscan.h --- }
  DG_SCAN_OK = 0;
  DG_SCAN_ERR_INVALID = -1;
  DG_SCAN_ERR_NOMEM = -2;
  DG_SCAN_ERR_THREAD = -3;
  DG_SCAN_ERR_NET = -4;
  DG_SCAN_ERR_BUSY = -5;
  DG_SCAN_MAX_PORTS = 128;
  DG_SCAN_DEFAULT_THREADS = 32;
  DG_SCAN_DEFAULT_TIMEOUT = 300;
  DG_SCAN_FLAG_ONLY_ALIVE = $0001;
  DG_SCAN_FLAG_RESOLVE_DNS = $0002;
  DG_SCAN_FLAG_RST_IS_ALIVE = $0004;
  { --- dgsort.h --- }
  DG_SORT_NOT_FOUND = High(NativeUInt);
  { --- dgdirlist.h --- }
  DG_DIRLIST_CONTINUE     = 0;
  DG_DIRLIST_STOP         = 1;
  DG_DIRLIST_SKIP_DIR     = 2;
  DG_DIRLIST_RECURSIVE    = $0001;
  DG_DIRLIST_SHOW_HIDDEN  = $0002;
  DG_DIRLIST_ICASE        = $0004;
  DG_DIRLIST_FOLLOW_LINKS = $0008;
  DG_DIRLIST_MATCH_DIRS   = $0010;
  DG_DIRLIST_DIRS_FIRST   = $0020;
  DG_DIRLIST_SORT_NAME    = $0040;
  DG_DIRLIST_SORT_SIZE    = $0080;
  DG_DIRLIST_SORT_MTIME   = $0100;
  DG_DIRLIST_SORT_DESC    = $0200;
  { --- e6b.h --- }
  E6B_PI = 3.1415926535897932384626433832795;
  E6B_HALF_PI = 1.5707963267948966192313216916398;
  E6B_TWO_PI = 6.2831853071795864769252867665590;
  E6B_RADIANS = 0.017453292519943295769236907684886;
  E6B_DEGREES = 57.295779513082320876798154814105;
  E6B_MS_PER_SECOND = 1000.0;
  E6B_MS_PER_MINUTE = 60000.0;
  E6B_MS_PER_HOUR = 3600000.0;
  E6B_MS_PER_DAY = 86400000.0;
  E6B_INVALID_TEMP = (-1.7976931348623157e+308);
  E6B_INVALID_ANGLE = (-1.7976931348623157e+308);
  E6B_INVALID_ALT = (-1.7976931348623157e+308);
  E6B_KELVIN_OFFSET = 273.15;
  E6B_RANKINE_OFFSET = 459.67;
  E6B_RANKINE_FREEZE = 491.67;
  E6B_M_PER_NM = 1852.0;
  E6B_MM_PER_NM = 1852000.0;
  E6B_M_PER_SM = 1609.344;
  E6B_M_PER_KM = 1000.0;
  E6B_M_PER_YD = 0.9144;
  E6B_M_PER_FT = 0.3048;
  E6B_M_PER_IN = 0.0254;
  E6B_FT_PER_SM = 5280.0;
  E6B_YD_PER_SM = 1760.0;
  E6B_IN_PER_SM = 63360.0;
  E6B_FT_PER_YD = 3.0;
  E6B_IN_PER_YD = 36.0;
  E6B_IN_PER_FT = 12.0;
  E6B_FT_PER_FL = 100.0;
  E6B_M_PER_FL = 30.48;
  E6B_EARTH_CIRCUMFERENCE = 40007000.0;
  E6B_DEGTOMETRES = (10001750.0 / 90.0);
  E6B_EARTH_RADIUS = (0.5 * E6B_EARTH_CIRCUMFERENCE / E6B_PI);
  E6B_SQM_PER_SQMI = 2589988.110336;
  E6B_SQM_PER_ACRE = 4046.8564224;
  E6B_SQM_PER_SQFT = 0.09290304;
  E6B_SQM_PER_SQIN = 0.00064516;
  E6B_SQM_PER_SQKM = 1000000.0;
  E6B_SQM_PER_HA = 10000.0;
  E6B_SQCM_PER_SQM = 10000.0;
  E6B_SQMM_PER_SQM = 1000000.0;
  E6B_ACRE_PER_SQMI = 640.0;
  E6B_SQFT_PER_SQMI = 27878400.0;
  E6B_SQIN_PER_SQMI = 4014489600.0;
  E6B_SQFT_PER_ACRE = 43560.0;
  E6B_SQIN_PER_ACRE = 6272640.0;
  E6B_SQIN_PER_SQFT = 144.0;
  E6B_FUEL_DENSITY_AVGAS = 6.0;
  E6B_FUEL_DENSITY_JETA1 = 6.7;
  E6B_FUEL_DENSITY_JETB = 6.5;
  E6B_KG_PER_LB = 0.45359237;
  E6B_KG_PER_MT = 1000.0;
  E6B_PA_PER_HPA = 100.0;
  E6B_PA_PER_ATM = 101325.0;
  E6B_PA_PER_MMHG = 133.322387415;
  E6B_PA_PER_INHG = 3386.388640341;
  E6B_PA_PER_PSI = 6894.7572931683613367;
  E6B_MMHG_PER_INHG = 25.4;
  E6B_ML_PER_L = 1000.0;
  E6B_L_PER_USGAL = 3.785411784;
  E6B_L_PER_IMPGAL = 4.54609;
  E6B_L_PER_USQT = 0.946352946;
  E6B_L_PER_IMPQT = 1.1365225;
  E6B_QT_PER_GAL = 4.0;
  E6B_MPS_PER_KTS = (1852.0 / 3600.0);
  E6B_MPS_PER_MPH = (1609.344 / 3600.0);
  E6B_MPS_PER_KMH = (1000.0 / 3600.0);
  E6B_MPS_PER_FPM = (0.3048 / 60.0);
  E6B_METAR_MAX_CLOUDS = 8;
  E6B_METAR_MAX_CHANGES = 16;
  E6B_PERF_MAX_STEPS = 16;
  E6B_DEFAULT_COST_INDEX = 80.0;
  E6B_COST_INDEX_DEFAULT = (-1.0);
  { --- regexp.h --- }
  DG_PCRE2_ZERO_TERMINATED = High(NativeUInt);
  DG_PCRE2_UNSET = High(NativeUInt);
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
  DG_PCRE2_DFA_SHORTEST = $00000040;
  DG_PCRE2_COPY_MATCHED_SUBJECT = $00004000;
  DG_PCRE2_NO_DFA = $00008000;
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
  DG_PCRE2_INFO_DFA_ELIGIBLE = 20;
  DG_PCRE2_INFO_DFA_STATES = 21;
  DG_PCRE2_CONFIG_BSR = 0;
  DG_PCRE2_CONFIG_JIT = 1;
  DG_PCRE2_CONFIG_NEWLINE = 4;
  DG_PCRE2_CONFIG_PARENSLIMIT = 6;
  DG_PCRE2_CONFIG_MATCHLIMIT = 7;
  DG_PCRE2_CONFIG_DEPTHLIMIT = 8;
  DG_PCRE2_CONFIG_UNICODE = 9;
  DG_PCRE2_CONFIG_VERSION = 11;
  DG_PCRE2_CONFIG_DFA = 12;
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
  DG_PCRE2_ERROR_NOMATCH = (-1);
  DG_PCRE2_ERROR_UTF8_ERR = (-3);
  DG_PCRE2_ERROR_UTF16_ERR = (-22);
  DG_PCRE2_ERROR_BADUTFOFFSET = (-24);
  DG_PCRE2_ERROR_BADDATA = (-29);
  DG_PCRE2_ERROR_BADOFFSET = (-33);
  DG_PCRE2_ERROR_BADOPTION = (-34);
  DG_PCRE2_ERROR_BADREPLACEMENT = (-35);
  DG_PCRE2_ERROR_DEPTHLIMIT = (-53);
  DG_PCRE2_ERROR_MATCHLIMIT = (-47);
  DG_PCRE2_ERROR_NOMEMORY = (-48);
  DG_PCRE2_ERROR_NOSUBSTRING = (-49);
  DG_PCRE2_ERROR_NOUNIQUESUBSTRING = (-50);
  DG_PCRE2_ERROR_NULL = (-51);
  DG_PCRE2_ERROR_UNAVAILABLE = (-54);
  DG_PCRE2_ERROR_UNSET = (-55);
  DG_PCRE2_ERROR_BADSUBSPATTERN = (-60);
  PCRE2_CODE_UNIT_WIDTH = 8;
  PCRE2_ZERO_TERMINATED = DG_PCRE2_ZERO_TERMINATED;
  PCRE2_UNSET = DG_PCRE2_UNSET;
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
  PCRE2_DFA_SHORTEST = DG_PCRE2_DFA_SHORTEST;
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
  { --- regexp_w.h --- }
  DG_REGEXP_W_NT = DG_PCRE2_ZERO_TERMINATED;
  { --- json.h --- }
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
  { --- ini.h --- }
  INI_OK = 0;
  INI_ERR_NOMEM = -1;
  INI_ERR_IO = -2;
  INI_ERR_SYNTAX = -3;
  INI_ERR_NOTFOUND = -4;
  INI_ERR_DECODE = -5;
  INI_ERR_BUFSIZE = -6;
  INI_ERR_INVALID = -7;
  { --- xml.h --- }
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
  { --- html.h --- }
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
  { --- css.h --- }
  CSS_OPT_DEFAULT = $00;
  CSS_OPT_STRIP_COMMENTS = $01;
  CSS_OK = 0;
  CSS_ERR_NOMEM = -1;
  CSS_ERR_IO = -2;
  CSS_ERR_SYNTAX = -3;
  CSS_ERR_UNCLOSED = -4;
  CSS_ERR_INVALID = -5;
  { --- csv.h --- }
  CSV_OK = 0;
  CSV_ERR_NOMEM = -1;
  CSV_ERR_IO = -2;
  CSV_ERR_SYNTAX = -3;
  CSV_ERR_ABORTED = -4;
  CSV_ERR_INVALID = -5;
  { --- netrc.h --- }
  NETRC_OPT_DEFAULT = $00;
  NETRC_OPT_STRIP_COMMENTS = $01;
  NETRC_OK = 0;
  NETRC_ERR_NOMEM = -1;
  NETRC_ERR_IO = -2;
  NETRC_ERR_SYNTAX = -3;
  NETRC_ERR_UNCLOSED = -4;
  NETRC_ERR_INVALID = -5;
  { --- httpconf.h --- }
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
  { --- smbconf.h --- }
  SMB_OPT_INCLUDE_SUBTREE = $00;
  SMB_OPT_INCLUDE_FLATTEN = $01;
  SMB_OPT_NO_INCLUDES = $02;
  SMB_OPT_STRIP_COMMENTS = $04;
  SMB_OPT_STRICT_INCLUDES = $08;
  SMB_OK = 0;
  SMB_ERR_NOMEM = -1;
  SMB_ERR_IO = -2;
  SMB_ERR_SYNTAX = -3;
  SMB_ERR_NOTFOUND = -4;
  SMB_ERR_CIRCULAR_INCLUDE = -5;
  SMB_ERR_INCLUDE_MISSING = -6;
  SMB_ERR_ABORTED = -7;
  SMB_ERR_INVALID = -8;
  { --- sqconf.h --- }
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

type
  { ============================================================================
    Portable C ABI Primitive Types (Delphi & Free Pascal)
    ============================================================================ }
  cchar      = AnsiChar;
  cschar     = ShortInt;
  cuchar     = Byte;
  cshort     = SmallInt;
  cushort    = Word;
  cint       = LongInt;
  cuint      = LongWord;
{$IFDEF MSWINDOWS}
  clong      = LongInt;      { LLP64: 32-bit on Win32 & Win64 }
  culong     = LongWord;
{$ELSE}
  clong      = NativeInt;    { LP64: 64-bit on Linux/macOS 64-bit }
  culong     = NativeUInt;
{$ENDIF}
  clonglong  = Int64;
  culonglong = UInt64;
  cfloat     = Single;
  cdouble    = Double;
  size_t     = NativeUInt;
  ssize_t    = NativeInt;
{$IFDEF MSWINDOWS}
  cwchar     = WideChar;     { UTF-16 on Windows }
  pcwchar    = PWideChar;
{$ELSE}
  cwchar     = UCS4Char;     { UTF-32 on POSIX }
  pcwchar    = PUCS4Char;
{$ENDIF}
{$IFDEF CPU64}
  ctime_t    = Int64;
{$ELSE}
  ctime_t    = LongInt;
{$ENDIF}

  pcchar     = PAnsiChar;
  ppcchar    = ^PAnsiChar;
  pcuchar    = PByte;
  ppcuchar   = ^PByte;
  pcint      = ^cint;
  pcuint     = ^cuint;
  pclong     = ^clong;
  pculong    = ^culong;
  pcshort    = ^cshort;
  pcushort   = ^cushort;
  pcfloat    = ^cfloat;
  pcdouble   = ^cdouble;
  psize_t    = ^size_t;
  pssize_t   = ^ssize_t;
  ppcwchar   = ^pcwchar;
  pctime_t   = ^ctime_t;
  PPointer   = ^Pointer;

  { Standard C <time.h> struct tm }
  Pdg_tm = ^dg_tm;
  dg_tm = record
    tm_sec: cint;
    tm_min: cint;
    tm_hour: cint;
    tm_mday: cint;
    tm_mon: cint;
    tm_year: cint;
    tm_wday: cint;
    tm_yday: cint;
    tm_isdst: cint;
  {$IFDEF LINUX}
    tm_gmtoff: clong;
    tm_zone: PAnsiChar;
  {$ENDIF}
  end;

  { Strict C89 fundamental alignment union (arena_align_u / mpool_align_u / heap_node / trie_node) }
  TDgVoidProc = procedure; cdecl;
  dg_align_u = record
    case Integer of
      0: (ptr_val: Pointer);
      1: (long_val: clong);
      2: (double_val: cdouble);
      3: (fn_val: TDgVoidProc);
  end;
  arena_align_u = dg_align_u;
  mpool_align_u = dg_align_u;

  { Fixed-width library scalar aliases }
  dg_u8            = Byte;
  dg_u16           = Word;
  dg_u32           = LongWord;
  dg_u64           = UInt64;
  dg_s64           = Int64;
  dg_datetime      = Double;
  dg_dt_i64        = Int64;
  dg_dt_u64        = UInt64;
  dg_dl_u64        = UInt64;
  dg_dl_i64        = Int64;
  e6b_i64          = Int64;
  e6b_u64          = UInt64;
  dg_hash_u32      = LongWord;
  dg_hash_u64      = UInt64;
  dg_cconv_u16     = Word;
  dg_cconv_u32     = LongWord;
  dg_mem_u64       = UInt64;
  dg_pcre2_uint32  = LongWord;
  dg_pcre2_uchar   = Byte;
  dg_pcre2_sptr    = PByte;
  dg_pcre2_uchar16 = Word;
  dg_pcre2_sptr16  = ^dg_pcre2_uchar16;
  dg_pcre2_uchar32 = LongWord;
  dg_pcre2_sptr32  = ^dg_pcre2_uchar32;
  dg_pcre2_size    = size_t;

  { Custom allocator callbacks for dg_pcre2_general_context_create }
  dg_pcre2_malloc_fn = function(size: dg_pcre2_size; memory_data: Pointer): Pointer; cdecl;
  dg_pcre2_free_fn   = procedure(ptr: Pointer; memory_data: Pointer); cdecl;

  { Pointer aliases for scalar & enum types }
  Pdg_cconv_u16 = ^dg_cconv_u16;
  Pdg_cconv_u32 = ^dg_cconv_u32;
  Pdg_datetime = ^dg_datetime;
  Pdg_pcre2_size = ^dg_pcre2_size;
  Pdg_pcre2_uchar = ^dg_pcre2_uchar;
  PPdg_pcre2_uchar = ^Pdg_pcre2_uchar;
  Pdg_pcre2_uchar16 = ^dg_pcre2_uchar16;
  PPdg_pcre2_uchar16 = ^Pdg_pcre2_uchar16;
  Pdg_pcre2_uchar32 = ^dg_pcre2_uchar32;
  Pdg_pcre2_uint32 = ^dg_pcre2_uint32;
  Pdg_scan_ipv4 = ^dg_scan_ipv4;
  Pdg_u16 = ^dg_u16;
  Pdg_u32 = ^dg_u32;
  Pdg_u64 = ^dg_u64;
  Pdg_u8 = ^dg_u8;
  Pe6b_i64 = ^e6b_i64;

  { ============================================================================
    Enumerations (32-bit C ABI via MINENUMSIZE 4)
    ============================================================================ }
  { parray.h }
  parray_dupes = (
    PARRAY_DUP_ACCEPT = 0,
    PARRAY_DUP_IGNORE = 1,
    PARRAY_DUP_ERROR = 2
  );

  { cconv.h }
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
  Pcconv_encoding = ^cconv_encoding;

  { dgpath.h }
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

  { dglog.h }
  dg_log_level = (
    DG_LOG_INFO_ENUM = 0, { C enum DG_LOG_INFO; renamed to avoid Pascal case-insensitive clash with DG_LOG_INFO() }
    DG_LOG_VERBOSE_ENUM = 1, { C enum DG_LOG_VERBOSE; renamed to avoid Pascal case-insensitive clash with DG_LOG_VERBOSE() }
    DG_LOG_DEBUG_ENUM = 2, { C enum DG_LOG_DEBUG; renamed to avoid Pascal case-insensitive clash with DG_LOG_DEBUG() }
    DG_LOG_WARNING_ENUM = 3, { C enum DG_LOG_WARNING; renamed to avoid Pascal case-insensitive clash with DG_LOG_WARNING() }
    DG_LOG_ERROR_ENUM = 4 { C enum DG_LOG_ERROR; renamed to avoid Pascal case-insensitive clash with DG_LOG_ERROR() }
  );

  { e6b.h }
  e6b_metar_report_type = (
    E6B_REPORT_UNKNOWN = 0,
    E6B_REPORT_METAR = 1,
    E6B_REPORT_SPECI = 2,
    E6B_REPORT_TAF = 3
  );

  { e6b.h }
  e6b_cloud_cover = (
    E6B_CLOUD_NONE = 0,
    E6B_CLOUD_SKC = 1,
    E6B_CLOUD_FEW = 2,
    E6B_CLOUD_SCT = 3,
    E6B_CLOUD_BKN = 4,
    E6B_CLOUD_OVC = 5,
    E6B_CLOUD_VV = 6
  );

  { e6b.h }
  e6b_wmm_model = (
    E6B_WMM_AUTO = 0,
    E6B_WMM_2005 = 1,
    E6B_WMM_2020 = 2,
    E6B_WMM_2025 = 3
  );

  { json.h }
  json_type = (
    JSON_OBJECT = 0,
    JSON_ARRAY,
    JSON_STRING,
    JSON_NUMBER,
    JSON_BOOL,
    JSON_NULL
  );

  { ini.h }
  ini_node_type = (
    INI_ROOT = 0,
    INI_SECTION,
    INI_ENTRY,
    INI_COMMENT,
    INI_BLANK
  );

  { xml.h }
  xml_type = (
    XML_ELEMENT = 0,
    XML_ATTRIBUTE,
    XML_TEXT,
    XML_CDATA,
    XML_COMMENT,
    XML_PI
  );

  { html.h }
  html_node_type = (
    HTML_DOCUMENT = 0,
    HTML_DOCTYPE,
    HTML_ELEMENT,
    HTML_ATTRIBUTE,
    HTML_TEXT,
    HTML_COMMENT,
    HTML_CDATA
  );

  { html.h }
  html_res_type = (
    HTML_RES_LINK = 0,
    HTML_RES_IMAGE,
    HTML_RES_STYLESHEET,
    HTML_RES_SCRIPT,
    HTML_RES_FRAME,
    HTML_RES_MEDIA,
    HTML_RES_COUNT
  );

  { css.h }
  css_type = (
    CSS_STYLESHEET = 0,
    CSS_RULE,
    CSS_DECLARATION,
    CSS_AT_RULE,
    CSS_COMMENT
  );

  { netrc.h }
  netrc_type = (
    NETRC_NODE_ROOT = 0, { C enum NETRC_ROOT; renamed to avoid Pascal case-insensitive clash with NETRC_ROOT() }
    NETRC_MACHINE,
    NETRC_LOGIN,
    NETRC_PASSWORD,
    NETRC_ACCOUNT,
    NETRC_MACDEF,
    NETRC_COMMENT,
    NETRC_BLANK
  );

  { httpconf.h }
  httpd_node_type = (
    HTTPD_NODE_ROOT = 0, { C enum HTTPD_ROOT; renamed to avoid Pascal case-insensitive clash with HTTPD_ROOT() }
    HTTPD_DIRECTIVE,
    HTTPD_SECTION,
    HTTPD_INCLUDE,
    HTTPD_INCLUDED_FILE,
    HTTPD_COMMENT,
    HTTPD_BLANK
  );

  { smbconf.h }
  smb_node_type = (
    SMB_NODE_ROOT = 0, { C enum SMB_ROOT; renamed to avoid Pascal case-insensitive clash with SMB_ROOT() }
    SMB_SECTION,
    SMB_PARAM,
    SMB_INCLUDE,
    SMB_INCLUDED_FILE,
    SMB_COMMENT,
    SMB_BLANK
  );

  { sqconf.h }
  squid_node_type = (
    SQUID_NODE_ROOT = 0, { C enum SQUID_ROOT; renamed to avoid Pascal case-insensitive clash with SQUID_ROOT() }
    SQUID_DIRECTIVE,
    SQUID_IF,
    SQUID_ELSE,
    SQUID_INCLUDE,
    SQUID_INCLUDED_FILE,
    SQUID_COMMENT,
    SQUID_BLANK
  );

  { ============================================================================
    Forward Pointer Declarations for All Structs & Opaque Handles
    ============================================================================ }
  Pmpool_slot = ^mpool_slot;
  PPmpool_slot = ^Pmpool_slot;
  Pmpool_chunk = ^mpool_chunk;
  PPmpool_chunk = ^Pmpool_chunk;
  Pmpool = ^mpool;
  PPmpool = ^Pmpool;
  Parena_block = ^arena_block;
  PParena_block = ^Parena_block;
  Parena_mark = ^arena_mark;
  PParena_mark = ^Parena_mark;
  Parena_stats = ^arena_stats;
  PParena_stats = ^Parena_stats;
  Parena = ^arena;
  PParena = ^Parena;
  Psbuf = ^sbuf;
  PPsbuf = ^Psbuf;
  Psbuf_w = ^sbuf_w;
  PPsbuf_w = ^Psbuf_w;
  Pparray = ^parray;
  PPparray = ^Pparray;
  Pbitset = ^bitset;
  PPbitset = ^Pbitset;
  Pbloom_filter = ^bloom_filter;
  PPbloom_filter = ^Pbloom_filter;
  Pdsu = ^dsu;
  PPdsu = ^Pdsu;
  Plist_node = ^list_node;
  PPlist_node = ^Plist_node;
  Plist = ^list;
  PPlist = ^Plist;
  Pdlist_node = ^dlist_node;
  PPdlist_node = ^Pdlist_node;
  Pdlist = ^dlist;
  PPdlist = ^Pdlist;
  Prbuf = ^rbuf;
  PPrbuf = ^Prbuf;
  Pheap_node = ^heap_node;
  PPheap_node = ^Pheap_node;
  Pheap = ^heap;
  PPheap = ^Pheap;
  Pavl_node = ^avl_node;
  PPavl_node = ^Pavl_node;
  Pavltree = ^avltree;
  PPavltree = ^Pavltree;
  Pavlset = ^avlset;
  PPavlset = ^Pavlset;
  Pavlset_iter = ^avlset_iter;
  PPavlset_iter = ^Pavlset_iter;
  Prb_node = ^rb_node;
  PPrb_node = ^Prb_node;
  Prbtree = ^rbtree;
  PPrbtree = ^Prbtree;
  Pbtree_node = ^btree_node;
  PPbtree_node = ^Pbtree_node;
  Pbtree = ^btree;
  PPbtree = ^Pbtree;
  Psl_node = ^sl_node;
  PPsl_node = ^Psl_node;
  Pskiplist = ^skiplist;
  PPskiplist = ^Pskiplist;
  Pkd_result = ^kd_result;
  PPkd_result = ^Pkd_result;
  Pkd_node = ^kd_node;
  PPkd_node = ^Pkd_node;
  Pkdtree = ^kdtree;
  PPkdtree = ^Pkdtree;
  Phtab_bucket = ^htab_bucket;
  PPhtab_bucket = ^Phtab_bucket;
  Phtab = ^htab;
  PPhtab = ^Phtab;
  Pmmap_key_node = ^mmap_key_node;
  PPmmap_key_node = ^Pmmap_key_node;
  Pmmap_val_node = ^mmap_val_node;
  PPmmap_val_node = ^Pmmap_val_node;
  Pmultimap = ^multimap;
  PPmultimap = ^Pmultimap;
  Plru_entry = ^lru_entry;
  PPlru_entry = ^Plru_entry;
  Plru_stats = ^lru_stats;
  PPlru_stats = ^Plru_stats;
  Plru = ^lru;
  PPlru = ^Plru;
  Ptrie_node = ^trie_node;
  PPtrie_node = ^Ptrie_node;
  Ptrie = ^trie;
  PPtrie = ^Ptrie;
  Pdom_node = ^dom_node;
  PPdom_node = ^Pdom_node;
  Pdom_tree = ^dom_tree;
  PPdom_tree = ^Pdom_tree;
  Pdom_iter = ^dom_iter;
  PPdom_iter = ^Pdom_iter;
  Pdg_vertex = ^dg_vertex;
  PPdg_vertex = ^Pdg_vertex;
  Pdg_edge = ^dg_edge;
  PPdg_edge = ^Pdg_edge;
  Pdigraph = ^digraph;
  PPdigraph = ^Pdigraph;
  Pdg_path = ^dg_path;
  PPdg_path = ^Pdg_path;
  Pdg_tsp_result = ^dg_tsp_result;
  PPdg_tsp_result = ^Pdg_tsp_result;
  Pdg_filemap = ^dg_filemap;
  PPdg_filemap = ^Pdg_filemap;
  Pdg_dt_parts = ^dg_dt_parts;
  PPdg_dt_parts = ^Pdg_dt_parts;
  Pdg_moon_info = ^dg_moon_info;
  PPdg_moon_info = ^Pdg_moon_info;
  Pdg_mem_info = ^dg_mem_info;
  PPdg_mem_info = ^Pdg_mem_info;
  Pdgoption = ^dgoption;
  PPdgoption = ^Pdgoption;
  Pdgoption_w = ^dgoption_w;
  PPdgoption_w = ^Pdgoption_w;
  Pdg_getopt_data = ^dg_getopt_data;
  PPdg_getopt_data = ^Pdg_getopt_data;
  Pdg_getopt_data_w = ^dg_getopt_data_w;
  PPdg_getopt_data_w = ^Pdg_getopt_data_w;
  Pdg_complex = ^dg_complex;
  PPdg_complex = ^Pdg_complex;
  Pdg_mat2d = ^dg_mat2d;
  PPdg_mat2d = ^Pdg_mat2d;
  Pdg_mat3d = ^dg_mat3d;
  PPdg_mat3d = ^Pdg_mat3d;
  Pdg_md5_ctx = ^dg_md5_ctx;
  PPdg_md5_ctx = ^Pdg_md5_ctx;
  Pdg_sha1_ctx = ^dg_sha1_ctx;
  PPdg_sha1_ctx = ^Pdg_sha1_ctx;
  Pdg_sha256_ctx = ^dg_sha256_ctx;
  PPdg_sha256_ctx = ^Pdg_sha256_ctx;
  Pdg_guid = ^dg_guid;
  PPdg_guid = ^Pdg_guid;
  Pdg_thread_perf = ^dg_thread_perf;
  PPdg_thread_perf = ^Pdg_thread_perf;
  Pdg_thread_config = ^dg_thread_config;
  PPdg_thread_config = ^Pdg_thread_config;
  Pdg_net_addr = ^dg_net_addr;
  PPdg_net_addr = ^Pdg_net_addr;
  Pdg_tcp_server_config = ^dg_tcp_server_config;
  PPdg_tcp_server_config = ^Pdg_tcp_server_config;
  Pdg_tcp_stats = ^dg_tcp_stats;
  PPdg_tcp_stats = ^Pdg_tcp_stats;
  Pdg_udp_server_config = ^dg_udp_server_config;
  PPdg_udp_server_config = ^Pdg_udp_server_config;
  Pdg_udp_stats = ^dg_udp_stats;
  PPdg_udp_stats = ^Pdg_udp_stats;
  Pdg_scan_host_result = ^dg_scan_host_result;
  PPdg_scan_host_result = ^Pdg_scan_host_result;
  Pdg_scan_stats = ^dg_scan_stats;
  PPdg_scan_stats = ^Pdg_scan_stats;
  Pdg_scan_config = ^dg_scan_config;
  PPdg_scan_config = ^Pdg_scan_config;
  Pe6b_cloud_layer = ^e6b_cloud_layer;
  PPe6b_cloud_layer = ^Pe6b_cloud_layer;
  Pe6b_metar_change = ^e6b_metar_change;
  PPe6b_metar_change = ^Pe6b_metar_change;
  Pe6b_metar = ^e6b_metar;
  PPe6b_metar = ^Pe6b_metar;
  Pe6b_perf_key = ^e6b_perf_key;
  PPe6b_perf_key = ^Pe6b_perf_key;
  Pe6b_perf_point = ^e6b_perf_point;
  PPe6b_perf_point = ^Pe6b_perf_point;
  Pe6b_aircraft = ^e6b_aircraft;
  PPe6b_aircraft = ^Pe6b_aircraft;
  Pe6b_perf_step = ^e6b_perf_step;
  PPe6b_perf_step = ^Pe6b_perf_step;
  Pe6b_range_result = ^e6b_range_result;
  PPe6b_range_result = ^Pe6b_range_result;
  Pe6b_magvar_result = ^e6b_magvar_result;
  PPe6b_magvar_result = ^Pe6b_magvar_result;
  Pdg_regexp_error = ^dg_regexp_error;
  PPdg_regexp_error = ^Pdg_regexp_error;
  Pdg_regexp_match = ^dg_regexp_match;
  PPdg_regexp_match = ^Pdg_regexp_match;
  Pdg_regexp_error_w = ^dg_regexp_error_w;
  PPdg_regexp_error_w = ^Pdg_regexp_error_w;
  Pdg_regexp_match_w = ^dg_regexp_match_w;
  PPdg_regexp_match_w = ^Pdg_regexp_match_w;
  Pjson_node = ^json_node;
  PPjson_node = ^Pjson_node;
  Pjson_sax_callbacks = ^json_sax_callbacks;
  PPjson_sax_callbacks = ^Pjson_sax_callbacks;
  Pjson_error = ^json_error;
  PPjson_error = ^Pjson_error;
  Pini_node = ^ini_node;
  PPini_node = ^Pini_node;
  Pini_error = ^ini_error;
  PPini_error = ^Pini_error;
  Pxml_node = ^xml_node;
  PPxml_node = ^Pxml_node;
  Pxml_sax_callbacks = ^xml_sax_callbacks;
  PPxml_sax_callbacks = ^Pxml_sax_callbacks;
  Pxml_error = ^xml_error;
  PPxml_error = ^Pxml_error;
  Phtml_node = ^html_node;
  PPhtml_node = ^Phtml_node;
  Phtml_resource = ^html_resource;
  PPhtml_resource = ^Phtml_resource;
  Phtml_error = ^html_error;
  PPhtml_error = ^Phtml_error;
  Phtml_doc = ^html_doc;
  PPhtml_doc = ^Phtml_doc;
  Phtml_sax_callbacks = ^html_sax_callbacks;
  PPhtml_sax_callbacks = ^Phtml_sax_callbacks;
  Phtml_uri = ^html_uri;
  PPhtml_uri = ^Phtml_uri;
  Phtml_crawl_set = ^html_crawl_set;
  PPhtml_crawl_set = ^Phtml_crawl_set;
  Pcss_node = ^css_node;
  PPcss_node = ^Pcss_node;
  Pcss_error = ^css_error;
  PPcss_error = ^Pcss_error;
  Pcsv_options = ^csv_options;
  PPcsv_options = ^Pcsv_options;
  Pcsv_error = ^csv_error;
  PPcsv_error = ^Pcsv_error;
  Pcsv_sax_callbacks = ^csv_sax_callbacks;
  PPcsv_sax_callbacks = ^Pcsv_sax_callbacks;
  Pcsv_row = ^csv_row;
  PPcsv_row = ^Pcsv_row;
  Pcsv_doc = ^csv_doc;
  PPcsv_doc = ^Pcsv_doc;
  Pnetrc_node = ^netrc_node;
  PPnetrc_node = ^Pnetrc_node;
  Pnetrc_error = ^netrc_error;
  PPnetrc_error = ^Pnetrc_error;
  Phttpd_file = ^httpd_file;
  PPhttpd_file = ^Phttpd_file;
  Phttpd_node = ^httpd_node;
  PPhttpd_node = ^Phttpd_node;
  Phttpd_error = ^httpd_error;
  PPhttpd_error = ^Phttpd_error;
  Phttpd_sax_callbacks = ^httpd_sax_callbacks;
  PPhttpd_sax_callbacks = ^Phttpd_sax_callbacks;
  Phttpd_conf = ^httpd_conf;
  PPhttpd_conf = ^Phttpd_conf;
  Psmb_file = ^smb_file;
  PPsmb_file = ^Psmb_file;
  Psmb_node = ^smb_node;
  PPsmb_node = ^Psmb_node;
  Psmb_error = ^smb_error;
  PPsmb_error = ^Psmb_error;
  Psmb_sax_callbacks = ^smb_sax_callbacks;
  PPsmb_sax_callbacks = ^Psmb_sax_callbacks;
  Psmb_conf = ^smb_conf;
  PPsmb_conf = ^Psmb_conf;
  Psquid_file = ^squid_file;
  PPsquid_file = ^Psquid_file;
  Psquid_node = ^squid_node;
  PPsquid_node = ^Psquid_node;
  Psquid_error = ^squid_error;
  PPsquid_error = ^Psquid_error;
  Psquid_sax_callbacks = ^squid_sax_callbacks;
  PPsquid_sax_callbacks = ^Psquid_sax_callbacks;
  Psquid_conf = ^squid_conf;
  PPsquid_conf = ^Psquid_conf;
  Pstack_node = ^stack_node;
  PPstack_node = ^Pstack_node;
  Pstack = ^stack;
  PPstack = ^Pstack;
  Pqueue_node = ^queue_node;
  PPqueue_node = ^Pqueue_node;
  Pqueue = ^queue;
  PPqueue = ^Pqueue;
  Pdg_mapfile = ^dg_mapfile;
  PPdg_mapfile = ^Pdg_mapfile;
  Pdg_fft_plan = ^dg_fft_plan;
  PPdg_fft_plan = ^Pdg_fft_plan;
  Pdg_mutex = ^dg_mutex;
  PPdg_mutex = ^Pdg_mutex;
  Pdg_event = ^dg_event;
  PPdg_event = ^Pdg_event;
  Pdg_thread = ^dg_thread;
  PPdg_thread = ^Pdg_thread;
  Pdg_logger = ^dg_logger;
  PPdg_logger = ^Pdg_logger;
  Pdg_tcp_client = ^dg_tcp_client;
  PPdg_tcp_client = ^Pdg_tcp_client;
  Pdg_tcp_server = ^dg_tcp_server;
  PPdg_tcp_server = ^Pdg_tcp_server;
  Pdg_tcp_conn = ^dg_tcp_conn;
  PPdg_tcp_conn = ^Pdg_tcp_conn;
  Pdg_udp_client = ^dg_udp_client;
  PPdg_udp_client = ^Pdg_udp_client;
  Pdg_udp_server = ^dg_udp_server;
  PPdg_udp_server = ^Pdg_udp_server;
  Pdg_dirlist_entry = ^dg_dirlist_entry;
  Pdg_dirlist_entry_w = ^dg_dirlist_entry_w;
  Pdg_dirlist_options = ^dg_dirlist_options;
  Pdg_dirlist_options_w = ^dg_dirlist_options_w;
  Pdg_dirlist_stats = ^dg_dirlist_stats;
  Pdg_scanner = ^dg_scanner;
  PPdg_scanner = ^Pdg_scanner;
  Pdg_pcre2_code = ^dg_pcre2_code;
  PPdg_pcre2_code = ^Pdg_pcre2_code;
  Pdg_regexp_w = ^dg_regexp_w;
  PPdg_regexp_w = ^Pdg_regexp_w;
  Pdg_pcre2_match_data = ^dg_pcre2_match_data;
  PPdg_pcre2_match_data = ^Pdg_pcre2_match_data;
  Pdg_pcre2_code_16 = ^dg_pcre2_code_16;
  PPdg_pcre2_code_16 = ^Pdg_pcre2_code_16;
  Pdg_pcre2_match_data_16 = ^dg_pcre2_match_data_16;
  PPdg_pcre2_match_data_16 = ^Pdg_pcre2_match_data_16;
  Pdg_pcre2_general_context = ^dg_pcre2_general_context;
  PPdg_pcre2_general_context = ^Pdg_pcre2_general_context;
  Pdg_pcre2_compile_context = ^dg_pcre2_compile_context;
  PPdg_pcre2_compile_context = ^Pdg_pcre2_compile_context;
  Pdg_pcre2_match_context = ^dg_pcre2_match_context;
  PPdg_pcre2_match_context = ^Pdg_pcre2_match_context;

  { Opaque Handle Records }
  stack_node = record _opaque: Byte; end;
  stack = record _opaque: Byte; end;
  queue_node = record _opaque: Byte; end;
  queue = record _opaque: Byte; end;
  dg_mapfile = record _opaque: Byte; end;
  dg_fft_plan = record _opaque: Byte; end;
  dg_mutex = record _opaque: Byte; end;
  dg_event = record _opaque: Byte; end;
  dg_thread = record _opaque: Byte; end;
  dg_logger = record _opaque: Byte; end;
  dg_tcp_client = record _opaque: Byte; end;
  dg_tcp_server = record _opaque: Byte; end;
  dg_tcp_conn = record _opaque: Byte; end;
  dg_udp_client = record _opaque: Byte; end;
  dg_udp_server = record _opaque: Byte; end;
  dg_scanner = record _opaque: Byte; end;
  dg_pcre2_code = record _opaque: Byte; end;
  dg_regexp_w = record _opaque: Byte; end;
  dg_pcre2_match_data = record _opaque: Byte; end;
  dg_pcre2_code_16 = record _opaque: Byte; end;
  dg_pcre2_match_data_16 = record _opaque: Byte; end;
  dg_pcre2_general_context = record _opaque: Byte; end;
  dg_pcre2_compile_context = record _opaque: Byte; end;
  dg_pcre2_match_context = record _opaque: Byte; end;

  { ============================================================================
    Callback Function Pointer Types (cdecl)
    ============================================================================ }
  { --- parray.h --- }
  parray_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  parray_free_fn = procedure(item: Pointer; user_ctx: Pointer); cdecl;
  parray_visit_fn = function(index_: size_t; item: Pointer; user_ctx: Pointer): cint; cdecl;
  { --- bitset.h --- }
  bitset_visit_fn = function(bit: size_t; user_ctx: Pointer): cint; cdecl;
  { --- dsu.h --- }
  dsu_root_visit = function(root: size_t; set_size: size_t; user_ctx: Pointer): cint; cdecl;
  { --- slist.h --- }
  list_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  list_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- dlist.h --- }
  dlist_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  dlist_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- stack.h --- }
  stack_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- queue.h --- }
  queue_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- heap.h --- }
  heap_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  heap_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  heap_print_fn = procedure(fp: Pointer; data: Pointer; user_ctx: Pointer); cdecl;
  { --- avl.h --- }
  avl_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  avl_visit_fn = function(data: Pointer; user_ctx: Pointer): cint; cdecl;
  avl_print_fn = procedure(fp: Pointer; data: Pointer; user_ctx: Pointer); cdecl;
  avl_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- avlset.h --- }
  avlset_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  avlset_copy = function(elem: Pointer; user_ctx: Pointer): Pointer; cdecl;
  avlset_free = procedure(elem: Pointer; user_ctx: Pointer); cdecl;
  avlset_visit = function(elem: Pointer; user_ctx: Pointer): cint; cdecl;
  { --- rbtree.h --- }
  rb_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  rb_visit_fn = function(data: Pointer; user_ctx: Pointer): cint; cdecl;
  rb_print_fn = procedure(fp: Pointer; data: Pointer; user_ctx: Pointer); cdecl;
  rb_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- btree.h --- }
  btree_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  btree_free = procedure(key: Pointer; val: Pointer; user_ctx: Pointer); cdecl;
  btree_visit = function(key: Pointer; val: Pointer; user_ctx: Pointer): cint; cdecl;
  { --- skiplist.h --- }
  skiplist_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  skiplist_free = procedure(key: Pointer; val: Pointer; user_ctx: Pointer); cdecl;
  skiplist_visit = function(key: Pointer; val: Pointer; user_ctx: Pointer): cint; cdecl;
  { --- kdtree.h --- }
  kd_free = procedure(data: Pointer; user_ctx: Pointer); cdecl;
  kd_visit = function(data: Pointer; coords: pcdouble; dist: cdouble; user_ctx: Pointer): cint; cdecl;
  { --- htab.h --- }
  htab_hash_fn = function(key: Pointer; user_ctx: Pointer): size_t; cdecl;
  htab_cmp_fn = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  htab_free_fn = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- mmap.h --- }
  mmap_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  mmap_cmp_fn = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  mmap_free_fn = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  mmap_print_fn = procedure(fp: Pointer; ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- lru.h --- }
  lru_evict_fn = procedure(key: Pointer; value: Pointer; user_ctx: Pointer); cdecl;
  lru_visit_fn = function(key: Pointer; value: Pointer; entry_hits: size_t; user_ctx: Pointer): cint; cdecl;
  { --- trie.h --- }
  trie_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  trie_visit_fn = function(data: Pointer; user_ctx: Pointer): cint; cdecl;
  trie_print_fn = procedure(fp: Pointer; data: Pointer; user_ctx: Pointer); cdecl;
  { --- dom.h --- }
  dom_pred_fn = function(node: Pointer; ctx: Pointer): cint; cdecl;
  dom_visit_fn = function(node: Pointer; ctx: Pointer): cint; cdecl;
  dom_print_fn = procedure(fp: Pointer; node: Pointer; user_ctx: Pointer); cdecl;
  dom_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  { --- digraph.h --- }
  dg_cmp = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  dg_free = procedure(ptr: Pointer; user_ctx: Pointer); cdecl;
  dg_print_fn = procedure(fp: Pointer; data: Pointer; user_ctx: Pointer); cdecl;
  { --- dgthread.h --- }
  dg_thread_fn = function(th: Pdg_thread; user_ctx: Pointer): cint; cdecl;
  dg_thread_notify_fn = procedure(th: Pdg_thread; work_rc: cint; user_ctx: Pointer); cdecl;
  { --- dglog.h --- }
  dg_log_fn = procedure(msg: PAnsiChar; level: dg_log_level; user_ctx: Pointer); cdecl;
  { --- dgnet.h --- }
  dg_tcp_handler_fn = procedure(conn: Pdg_tcp_conn; user_ctx: Pointer); cdecl;
  dg_tcp_error_fn = procedure(srv: Pdg_tcp_server; err_code: cint; os_err: cint; user_ctx: Pointer); cdecl;
  dg_udp_handler_fn = procedure(srv: Pdg_udp_server; sender: Pdg_net_addr; data: Pointer; len: size_t; user_ctx: Pointer); cdecl;
  dg_udp_error_fn = procedure(srv: Pdg_udp_server; err_code: cint; os_err: cint; user_ctx: Pointer); cdecl;
  { --- dgscan.h --- }
  dg_scan_host_fn = procedure(result_: Pdg_scan_host_result; user_ctx: Pointer); cdecl;
  dg_scan_progress_fn = procedure(scanned: size_t; total: size_t; alive: size_t; user_ctx: Pointer); cdecl;
  dg_scan_complete_fn = procedure(stats: Pdg_scan_stats; cancelled: cint; user_ctx: Pointer); cdecl;
  { --- dgsort.h --- }
  dg_sort_cmp_fn = function(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl;
  { --- dgdirlist.h --- }
  dg_dirlist_on_directory_found = function(entry: Pdg_dirlist_entry; user_ctx: Pointer): cint; cdecl;
  dg_dirlist_on_file_found = function(entry: Pdg_dirlist_entry; user_ctx: Pointer): cint; cdecl;
  dg_dirlist_on_error = function(path: PAnsiChar; err_code: cint; user_ctx: Pointer): cint; cdecl;
  dg_dirlist_on_directory_found_w = function(entry: Pdg_dirlist_entry_w; user_ctx: Pointer): cint; cdecl;
  dg_dirlist_on_file_found_w = function(entry: Pdg_dirlist_entry_w; user_ctx: Pointer): cint; cdecl;
  dg_dirlist_on_error_w = function(path: pcwchar; err_code: cint; user_ctx: Pointer): cint; cdecl;
  { --- regexp.h --- }
  dg_regexp_iter_fn = function(match: Pdg_regexp_match; subject: PAnsiChar; user_ctx: Pointer): cint; cdecl;
  dg_regexp_replace_fn = function(match: Pdg_regexp_match; subject: PAnsiChar; out_repl_len: psize_t; user_ctx: Pointer): PAnsiChar; cdecl;
  { --- regexp_w.h --- }
  dg_regexp_iter_fn_w = function(match: Pdg_regexp_match_w; subject: pcwchar; user_ctx: Pointer): cint; cdecl;
  dg_regexp_replace_fn_w = function(match: Pdg_regexp_match_w; subject: pcwchar; out_repl_len: psize_t; user_ctx: Pointer): pcwchar; cdecl;
  { --- html.h --- }
  html_res_visit_fn = function(user_ctx: Pointer; type_: html_res_type; tag: PAnsiChar; attr: PAnsiChar; url: PAnsiChar; line: size_t): cint; cdecl;
  { --- csv.h --- }
  csv_row_visit = function(row_idx: size_t; row: Pcsv_row; user_ctx: Pointer): cint; cdecl;

  { Inline Struct Callback Function Pointer Types }
  json_sax_callbacks_on_object_start_fn = function(ctx: Pointer): cint; cdecl;
  json_sax_callbacks_on_object_end_fn = function(ctx: Pointer): cint; cdecl;
  json_sax_callbacks_on_array_start_fn = function(ctx: Pointer): cint; cdecl;
  json_sax_callbacks_on_array_end_fn = function(ctx: Pointer): cint; cdecl;
  json_sax_callbacks_on_key_fn = function(ctx: Pointer; key: PAnsiChar; len: size_t): cint; cdecl;
  json_sax_callbacks_on_string_fn = function(ctx: Pointer; val: PAnsiChar; len: size_t): cint; cdecl;
  json_sax_callbacks_on_number_fn = function(ctx: Pointer; raw: PAnsiChar; len: size_t; num_val: cdouble; int_val: clong; is_int: cint): cint; cdecl;
  json_sax_callbacks_on_bool_fn = function(ctx: Pointer; val: cint): cint; cdecl;
  json_sax_callbacks_on_null_fn = function(ctx: Pointer): cint; cdecl;
  json_sax_callbacks_on_error_fn = procedure(ctx: Pointer; err_code: cint; line: size_t; col: size_t; msg: PAnsiChar); cdecl;
  xml_sax_callbacks_on_elem_start_fn = function(ctx: Pointer; name_: PAnsiChar; name_len: size_t): cint; cdecl;
  xml_sax_callbacks_on_attr_fn = function(ctx: Pointer; name_: PAnsiChar; name_len: size_t; val: PAnsiChar; val_len: size_t): cint; cdecl;
  xml_sax_callbacks_on_elem_open_end_fn = function(ctx: Pointer; name_: PAnsiChar; name_len: size_t; is_self_closing: cint): cint; cdecl;
  xml_sax_callbacks_on_elem_end_fn = function(ctx: Pointer; name_: PAnsiChar; name_len: size_t): cint; cdecl;
  xml_sax_callbacks_on_text_fn = function(ctx: Pointer; text_: PAnsiChar; len: size_t): cint; cdecl;
  xml_sax_callbacks_on_cdata_fn = function(ctx: Pointer; data: PAnsiChar; len: size_t): cint; cdecl;
  xml_sax_callbacks_on_comment_fn = function(ctx: Pointer; text_: PAnsiChar; len: size_t): cint; cdecl;
  xml_sax_callbacks_on_pi_fn = function(ctx: Pointer; target: PAnsiChar; target_len: size_t; data: PAnsiChar; data_len: size_t): cint; cdecl;
  xml_sax_callbacks_on_error_fn = procedure(ctx: Pointer; err_code: cint; line: size_t; col: size_t; msg: PAnsiChar); cdecl;
  html_sax_callbacks_on_doctype_fn = function(ctx: Pointer; doctype: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_elem_start_fn = function(ctx: Pointer; tag: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_attr_fn = function(ctx: Pointer; tag: PAnsiChar; name_: PAnsiChar; value: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_elem_open_end_fn = function(ctx: Pointer; tag: PAnsiChar; is_void: cint; line: size_t): cint; cdecl;
  html_sax_callbacks_on_elem_end_fn = function(ctx: Pointer; tag: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_text_fn = function(ctx: Pointer; text_: PAnsiChar; len: size_t; line: size_t): cint; cdecl;
  html_sax_callbacks_on_comment_fn = function(ctx: Pointer; comment: PAnsiChar; len: size_t; line: size_t): cint; cdecl;
  html_sax_callbacks_on_cdata_fn = function(ctx: Pointer; data: PAnsiChar; len: size_t; line: size_t): cint; cdecl;
  html_sax_callbacks_on_script_fn = function(ctx: Pointer; src: PAnsiChar; type_: PAnsiChar; code: PAnsiChar; code_len: size_t; line: size_t): cint; cdecl;
  html_sax_callbacks_on_style_fn = function(ctx: Pointer; code: PAnsiChar; code_len: size_t; line: size_t): cint; cdecl;
  html_sax_callbacks_on_link_fn = function(ctx: Pointer; tag: PAnsiChar; attr: PAnsiChar; url: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_image_fn = function(ctx: Pointer; tag: PAnsiChar; attr: PAnsiChar; url: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_stylesheet_fn = function(ctx: Pointer; href: PAnsiChar; media: PAnsiChar; line: size_t): cint; cdecl;
  html_sax_callbacks_on_error_fn = procedure(ctx: Pointer; code: cint; line: size_t; col: size_t; msg: PAnsiChar); cdecl;
  csv_sax_callbacks_on_row_start_fn = function(ctx: Pointer; row_idx: size_t): cint; cdecl;
  csv_sax_callbacks_on_field_fn = function(ctx: Pointer; row_idx: size_t; col_idx: size_t; val: PAnsiChar; len: size_t; was_quoted: cint): cint; cdecl;
  csv_sax_callbacks_on_row_end_fn = function(ctx: Pointer; row_idx: size_t; col_count: size_t): cint; cdecl;
  csv_sax_callbacks_on_error_fn = procedure(ctx: Pointer; err_code: cint; line: size_t; col: size_t; msg: PAnsiChar); cdecl;
  httpd_sax_callbacks_on_file_enter_fn = function(ctx: Pointer; file_: Phttpd_file): cint; cdecl;
  httpd_sax_callbacks_on_file_exit_fn = function(ctx: Pointer; file_: Phttpd_file): cint; cdecl;
  httpd_sax_callbacks_on_directive_fn = function(ctx: Pointer; file_: Phttpd_file; line_no: size_t; name_: PAnsiChar; args: PPsbuf; argc: size_t): cint; cdecl;
  httpd_sax_callbacks_on_section_start_fn = function(ctx: Pointer; file_: Phttpd_file; line_no: size_t; name_: PAnsiChar; args: PPsbuf; argc: size_t): cint; cdecl;
  httpd_sax_callbacks_on_section_end_fn = function(ctx: Pointer; file_: Phttpd_file; line_no: size_t; name_: PAnsiChar): cint; cdecl;
  httpd_sax_callbacks_on_include_fn = function(ctx: Pointer; file_: Phttpd_file; line_no: size_t; pattern: PAnsiChar; is_optional: cint): cint; cdecl;
  httpd_sax_callbacks_on_comment_fn = function(ctx: Pointer; file_: Phttpd_file; line_no: size_t; text_: PAnsiChar): cint; cdecl;
  httpd_sax_callbacks_on_blank_fn = function(ctx: Pointer; file_: Phttpd_file; line_no: size_t): cint; cdecl;
  httpd_sax_callbacks_on_error_fn = procedure(ctx: Pointer; err: Phttpd_error); cdecl;
  smb_sax_callbacks_on_file_enter_fn = function(ctx: Pointer; file_: Psmb_file): cint; cdecl;
  smb_sax_callbacks_on_file_exit_fn = function(ctx: Pointer; file_: Psmb_file): cint; cdecl;
  smb_sax_callbacks_on_section_fn = function(ctx: Pointer; file_: Psmb_file; line_no: size_t; name_: PAnsiChar): cint; cdecl;
  smb_sax_callbacks_on_param_fn = function(ctx: Pointer; file_: Psmb_file; line_no: size_t; section: PAnsiChar; key: PAnsiChar; value: PAnsiChar): cint; cdecl;
  smb_sax_callbacks_on_include_fn = function(ctx: Pointer; file_: Psmb_file; line_no: size_t; section: PAnsiChar; path: PAnsiChar; has_macro: cint): cint; cdecl;
  smb_sax_callbacks_on_comment_fn = function(ctx: Pointer; file_: Psmb_file; line_no: size_t; text_: PAnsiChar; comment_char: cchar): cint; cdecl;
  smb_sax_callbacks_on_blank_fn = function(ctx: Pointer; file_: Psmb_file; line_no: size_t): cint; cdecl;
  smb_sax_callbacks_on_error_fn = procedure(ctx: Pointer; err: Psmb_error); cdecl;
  squid_sax_callbacks_on_file_enter_fn = function(ctx: Pointer; file_: Psquid_file): cint; cdecl;
  squid_sax_callbacks_on_file_exit_fn = function(ctx: Pointer; file_: Psquid_file): cint; cdecl;
  squid_sax_callbacks_on_directive_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t; name_: PAnsiChar; args: PPsbuf; argc: size_t; inline_comment: PAnsiChar): cint; cdecl;
  squid_sax_callbacks_on_if_start_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t; args: PPsbuf; argc: size_t; inline_comment: PAnsiChar): cint; cdecl;
  squid_sax_callbacks_on_else_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t; inline_comment: PAnsiChar): cint; cdecl;
  squid_sax_callbacks_on_if_end_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t; inline_comment: PAnsiChar): cint; cdecl;
  squid_sax_callbacks_on_include_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t; patterns: PPsbuf; pattern_count: size_t; inline_comment: PAnsiChar): cint; cdecl;
  squid_sax_callbacks_on_comment_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t; text_: PAnsiChar): cint; cdecl;
  squid_sax_callbacks_on_blank_fn = function(ctx: Pointer; file_: Psquid_file; line_no: size_t): cint; cdecl;
  squid_sax_callbacks_on_error_fn = procedure(ctx: Pointer; err: Psquid_error); cdecl;

  { Type Aliases to Enums & Callbacks }
  lru_hash_fn = htab_hash_fn;
  lru_cmp_fn = htab_cmp_fn;
  lru_free_fn = htab_free_fn;
  dg_cconv_encoding = cconv_encoding;
  dg_scan_ipv4 = culong;

  { ============================================================================
    Struct / Record Definitions (C ABI Alignment)
    ============================================================================ }
  { --- mpool.h --- }
  mpool_slot = record
    next: Pmpool_slot;
  end;

  mpool_chunk = record
    next: Pmpool_chunk;
    capacity: size_t;
    used: size_t;
  end;

  mpool = record
    chunks: Pmpool_chunk;
    tail_chunk: Pmpool_chunk;
    alloc_chunk: Pmpool_chunk;
    free_list: Pmpool_slot;
    block_size: size_t;
    stride: size_t;
    blocks_per_chunk: size_t;
    active_count: size_t;
    total_capacity: size_t;
    user_ctx: Pointer;
  end;

  { --- arena.h --- }
  arena_block = record
    next: Parena_block;
    capacity: size_t;
    used: size_t;
  end;

  arena_mark = record
    block: Parena_block;
    used: size_t;
  end;

  arena_stats = record
    block_count: size_t;
    default_block_size: size_t;
    total_allocated: size_t;
    total_capacity: size_t;
    peak_allocated: size_t;
    alloc_count: size_t;
  end;

  arena = record
    head: Parena_block;
    tail: Parena_block;
    curr: Parena_block;
    default_block_size: size_t;
    total_allocated: size_t;
    total_capacity: size_t;
    peak_allocated: size_t;
    alloc_count: size_t;
    auto_grow: cint;
    user_ctx: Pointer;
  end;

  { --- dgalloc.h --- }
  dg_malloc_fn = function(size: size_t): Pointer; cdecl;
  dg_calloc_fn = function(nmemb: size_t; size: size_t): Pointer; cdecl;
  dg_realloc_fn = function(ptr: Pointer; size: size_t): Pointer; cdecl;
  dg_free_fn = procedure(ptr: Pointer); cdecl;
  Pdg_allocator = ^dg_allocator;
  dg_allocator = record
    malloc_fn: dg_malloc_fn;
    calloc_fn: dg_calloc_fn;
    realloc_fn: dg_realloc_fn;
    free_fn: dg_free_fn;
  end;

  { --- sbuf.h --- }
  sbuf = record
    data: PAnsiChar;
    len: size_t;
    capacity: size_t;
    is_pooled: cuchar;
  end;

  { --- sbuf_w.h --- }
  sbuf_w = record
    data: pcwchar;
    len: size_t;
    capacity: size_t;
    is_pooled: cuchar;
  end;

  { --- parray.h --- }
  parray = record
    items: PPointer;
    count: size_t;
    capacity: size_t;
    cmp: parray_cmp;
    dupes: parray_dupes;
    sorted: cint;
    auto_shrink: cint;
    pool_mode: cint;
    hdr_pooled: cint;
    buf_pooled: cint;
    user_ctx: Pointer;
  end;

  { --- bitset.h --- }
  bitset = record
    words: pculong;
    num_bits: size_t;
    num_words: size_t;
    cap_words: size_t;
    inline_words: array[0..BITSET_INLINE_WORDS - 1] of culong;
    user_ctx: Pointer;
  end;

  { --- bloom.h --- }
  bloom_filter = record
    bits: Pbitset;
    num_bits: size_t;
    num_hashes: cuint;
    insertions: size_t;
    user_ctx: Pointer;
  end;

  { --- dsu.h --- }
  dsu = record
    parent: psize_t;
    sz: psize_t;
    count: size_t;
    capacity: size_t;
    components: size_t;
    user_ctx: Pointer;
  end;

  { --- slist.h --- }
  list_node = record
    next: Plist_node;
  end;

  list = record
    head: Plist_node;
    tail: Plist_node;
    size: size_t;
    user_ctx: Pointer;
  end;

  { --- dlist.h --- }
  dlist_node = record
    prev: Pdlist_node;
    next: Pdlist_node;
  end;

  dlist = record
    head: Pdlist_node;
    tail: Pdlist_node;
    size: size_t;
    user_ctx: Pointer;
  end;

  { --- rbuf.h --- }
  rbuf = record
    capacity: size_t;
    elem_size: size_t;
    head: size_t;
    tail: size_t;
    count: size_t;
    user_ctx: Pointer;
  end;

  { --- heap.h --- }
  heap_node = record
    index_: size_t;
    align_pad: dg_align_u;
  end;

  heap = record
    items: PPheap_node;
    capacity: size_t;
    size: size_t;
    cmp: heap_cmp;
    user_ctx: Pointer;
  end;

  { --- avl.h --- }
  avl_node = record
    parent: Pavl_node;
    left: Pavl_node;
    right: Pavl_node;
    height: cint;
  end;

  avltree = record
    root: Pavl_node;
    size: size_t;
    cmp: avl_cmp;
    user_ctx: Pointer;
  end;

  { --- avlset.h --- }
  avlset = record
    tree: Pavltree;
    cmp: avlset_cmp;
    copy_fn: avlset_copy;
    free_fn: avlset_free;
    user_ctx: Pointer;
  end;

  avlset_iter = record
    slot: Pointer;
  end;

  { --- rbtree.h --- }
  rb_node = record
    parent: Prb_node;
    left: Prb_node;
    right: Prb_node;
    color: cuchar;
  end;

  rbtree = record
    root: Prb_node;
    size: size_t;
    cmp: rb_cmp;
    user_ctx: Pointer;
  end;

  { --- btree.h --- }
  btree_node = record
    keys: PPointer;
    vals: PPointer;
    children: PPbtree_node;
    n: cint;
    leaf: cint;
  end;

  btree = record
    root: Pbtree_node;
    t: cint;
    size: size_t;
    cmp: btree_cmp;
    free_fn: btree_free;
    user_ctx: Pointer;
  end;

  { --- skiplist.h --- }
  sl_node = record
    key: Pointer;
    val: Pointer;
    prev: Psl_node;
    level: cint;
    forward_: array[0..0] of Psl_node;
  end;

  skiplist = record
    head: Psl_node;
    tail: Psl_node;
    size: size_t;
    level: cint;
    rng: culong;
    cmp: skiplist_cmp;
    free_fn: skiplist_free;
    user_ctx: Pointer;
  end;

  { --- kdtree.h --- }
  kd_result = record
    data: Pointer;
    coords: pcdouble;
    dist_sq: cdouble;
    dist: cdouble;
  end;

  kd_node = record
    data: Pointer;
    left: Pkd_node;
    right: Pkd_node;
    axis: cint;
    coords: array[0..0] of cdouble;
  end;

  kdtree = record
    root: Pkd_node;
    size: size_t;
    dims: cint;
    free_fn: kd_free;
    user_ctx: Pointer;
  end;

  { --- htab.h --- }
  htab_bucket = record
    hash: size_t;
    key: Pointer;
    value: Pointer;
    state: cuchar;
  end;

  htab = record
    buckets: Phtab_bucket;
    capacity: size_t;
    size: size_t;
    tombstones: size_t;
    hash_fn: htab_hash_fn;
    cmp_fn: htab_cmp_fn;
    pool_mode: cint;
    hdr_pooled: cint;
    buf_pooled: cint;
    user_ctx: Pointer;
  end;

  { --- mmap.h --- }
  mmap_key_node = record
    left: Pmmap_key_node;
    right: Pmmap_key_node;
    parent: Pmmap_key_node;
    head: Pmmap_val_node;
    tail: Pmmap_val_node;
    val_count: size_t;
    height: cint;
  end;

  mmap_val_node = record
    owner: Pmmap_key_node;
    prev: Pmmap_val_node;
    next: Pmmap_val_node;
  end;

  multimap = record
    root: Pmmap_key_node;
    key_count: size_t;
    val_count: size_t;
    cmp: mmap_cmp;
    freekey: mmap_free_fn;
    freeval: mmap_free_fn;
    user_ctx: Pointer;
  end;

  { --- lru.h --- }
  lru_entry = record
    key: Pointer;
    value: Pointer;
    hits: size_t;
  end;

  lru_stats = record
    capacity: size_t;
    size: size_t;
    hits: size_t;
    misses: size_t;
    evictions: size_t;
    insertions: size_t;
    updates: size_t;
    pool_active: size_t;
    pool_capacity: size_t;
  end;

  lru = record
    map: Phtab;
    order: Pdlist;
    pool: Pmpool;
    max_entries: size_t;
    free_key: lru_free_fn;
    free_val: lru_free_fn;
    on_evict: lru_evict_fn;
    evict_ctx: Pointer;
    user_ctx: Pointer;
    hits: size_t;
    misses: size_t;
    evictions: size_t;
    insertions: size_t;
    updates: size_t;
  end;

  { --- trie.h --- }
  trie_node = record
    parent: Ptrie_node;
    first_child: Ptrie_node;
    next_sibling: Ptrie_node;
    prev_sibling: Ptrie_node;
    key_byte: cuchar;
    is_end: cuchar;
    internal_node: cuchar;
    align_pad: dg_align_u;
  end;

  trie = record
    root: Ptrie_node;
    size: size_t;
    user_ctx: Pointer;
  end;

  { --- dom.h --- }
  dom_node = record
    parent: Pdom_node;
    first_child: Pdom_node;
    last_child: Pdom_node;
    prev_sibling: Pdom_node;
    next_sibling: Pdom_node;
    pool_idx: cuchar;
  end;

  dom_tree = record
    root: Pdom_node;
    size: size_t;
    user_ctx: Pointer;
  end;

  dom_iter = record
    curr: Pdom_node;
    next: Pdom_node;
    stop: Pdom_node;
    reverse: cint;
  end;

  { --- digraph.h --- }
  dg_vertex = record
    prev: Pdg_vertex;
    next: Pdg_vertex;
    out_head: Pdg_edge;
    out_tail: Pdg_edge;
    in_head: Pdg_edge;
    in_tail: Pdg_edge;
    out_degree: size_t;
    in_degree: size_t;
    index_: size_t;
  end;

  dg_edge = record
    from: Pdg_vertex;
    to_: Pdg_vertex;
    prev_out: Pdg_edge;
    next_out: Pdg_edge;
    prev_in: Pdg_edge;
    next_in: Pdg_edge;
    weight: cdouble;
  end;

  digraph = record
    v_head: Pdg_vertex;
    v_tail: Pdg_vertex;
    v_count: size_t;
    e_count: size_t;
    cmp: dg_cmp;
    user_ctx: Pointer;
  end;

  dg_path = record
    vertices: PPointer;
    vertex_count: size_t;
    edges: PPointer;
    edge_count: size_t;
    total_cost: cdouble;
  end;

  dg_tsp_result = record
    status: cint;
    exact: cint;
    total_cost: cdouble;
    ordered_stops: PPointer;
    stop_count: size_t;
    route_vertices: PPointer;
    route_vertex_count: size_t;
    route_edges: PPointer;
    route_edge_count: size_t;
  end;

  { --- dgfilemap.h --- }
  dg_filemap = record
    data: pcuchar;
    size: size_t;
    pos: size_t;
    endian: cint;
    is_mapped: cint;
    raw_map: Pointer;
    os_handle1: Pointer;
    os_handle2: Pointer;
  end;

  { --- dgdatetime.h --- }
  dg_dt_parts = record
    year: cint;
    month: cint;
    day: cint;
    hour: cint;
    minute: cint;
    second: cint;
    millisecond: cint;
  end;

  dg_moon_info = record
    phase: cdouble;
    illumination: cdouble;
    age_days: cdouble;
    phase_angle: cdouble;
    phase_id: cint;
  end;

  { --- dgmem.h --- }
  dg_mem_info = record
    total_phys: dg_mem_u64;
    avail_phys: dg_mem_u64;
    total_commit: dg_mem_u64;
    avail_commit: dg_mem_u64;
    page_size: size_t;
    load_pct: cuint;
  end;

  { --- dggetopt.h --- }
  dgoption = record
    name_: PAnsiChar;
    has_arg: cint;
    flag: pcint;
    val: cint;
    desc: PAnsiChar;
  end;

  dgoption_w = record
    name_: pcwchar;
    has_arg: cint;
    flag: pcint;
    val: cint;
    desc: pcwchar;
  end;

  dg_getopt_data = record
    dg_optarg: PAnsiChar;
    dg_optind: cint;
    dg_opterr: cint;
    dg_optopt: cint;
    initialized: cint;
    nextchar: PAnsiChar;
    first_nonopt: cint;
    last_nonopt: cint;
  end;

  dg_getopt_data_w = record
    dg_optarg: pcwchar;
    dg_optind: cint;
    dg_opterr: cint;
    dg_optopt: cint;
    initialized: cint;
    nextchar: pcwchar;
    first_nonopt: cint;
    last_nonopt: cint;
  end;

  { --- dgfft.h --- }
  dg_complex = record
    re: cdouble;
    im: cdouble;
  end;

  { --- dgmatrix.h --- }
  dg_mat_storage = (
    DG_MAT_DENSE = 0,
    DG_MAT_SPARSE = 1
  );

  dg_mat2d = record
    rows: size_t;
    cols: size_t;
    storage: dg_mat_storage;
    data: pcdouble;
    data_cap: size_t;
    sp_keys: psize_t;
    sp_vals: pcdouble;
    sp_nnz: size_t;
    sp_cap: size_t;
    pool_mode: cint;
    hdr_pooled: cint;
    buf_pooled: cint;
  end;

  dg_mat3d = record
    depth: size_t;
    rows: size_t;
    cols: size_t;
    storage: dg_mat_storage;
    data: pcdouble;
    data_cap: size_t;
    sp_keys: psize_t;
    sp_vals: pcdouble;
    sp_nnz: size_t;
    sp_cap: size_t;
    pool_mode: cint;
    hdr_pooled: cint;
    buf_pooled: cint;
  end;

  { --- dghash.h --- }
  dg_md5_ctx = record
    state: array[0..3] of dg_hash_u32;
    bit_count: dg_hash_u64;
    buf: array[0..63] of cuchar;
    buf_len: size_t;
  end;

  dg_sha1_ctx = record
    state: array[0..4] of dg_hash_u32;
    bit_count: dg_hash_u64;
    buf: array[0..63] of cuchar;
    buf_len: size_t;
  end;

  dg_sha256_ctx = record
    state: array[0..7] of dg_hash_u32;
    bit_count: dg_hash_u64;
    buf: array[0..63] of cuchar;
    buf_len: size_t;
  end;

  dg_guid = record
    bytes: array[0..15] of cuchar;
  end;

  { --- dgthread.h --- }
  dg_thread_perf = record
    iterations: culong;
    total_exec_us: dg_dt_u64;
    last_exec_us: dg_dt_u64;
    min_exec_us: dg_dt_u64;
    max_exec_us: dg_dt_u64;
    uptime_us: dg_dt_u64;
    avg_exec_us: cdouble;
  end;

  dg_thread_config = record
    work_fn: dg_thread_fn;
    notify_fn: dg_thread_notify_fn;
    user_ctx: Pointer;
    mode: cint;
    interval_ms: culong;
    create_flags: cint;
    stack_size: size_t;
  end;

  { --- dgnet.h --- }
  dg_net_addr = record
    ip: array[0..DG_NET_ADDR_STRLEN - 1] of cchar;
    port: cushort;
    family: cint;
  end;

  dg_tcp_server_config = record
    bind_addr: PAnsiChar;
    port: cushort;
    family: cint;
    backlog: cint;
    worker_threads: size_t;
    io_timeout_ms: culong;
    reuse_addr: cint;
    nodelay: cint;
    on_client: dg_tcp_handler_fn;
    on_error: dg_tcp_error_fn;
    user_ctx: Pointer;
  end;

  dg_tcp_stats = record
    total_accepted: dg_dt_u64;
    active_conns: dg_dt_u64;
    bytes_in: dg_dt_u64;
    bytes_out: dg_dt_u64;
  end;

  dg_udp_server_config = record
    bind_addr: PAnsiChar;
    port: cushort;
    family: cint;
    worker_threads: size_t;
    max_datagram_size: size_t;
    max_queue_depth: size_t;
    reuse_addr: cint;
    broadcast: cint;
    on_datagram: dg_udp_handler_fn;
    on_error: dg_udp_error_fn;
    user_ctx: Pointer;
  end;

  dg_udp_stats = record
    datagrams_in: dg_dt_u64;
    datagrams_out: dg_dt_u64;
    datagrams_dropped: dg_dt_u64;
    bytes_in: dg_dt_u64;
    bytes_out: dg_dt_u64;
  end;

  { --- dgscan.h --- }
  dg_scan_host_result = record
    ip_host_order: dg_scan_ipv4;
    ip: array[0..DG_NET_ADDR_STRLEN - 1] of cchar;
    hostname: array[0..255] of cchar;
    alive: cint;
    rtt_ms: cdouble;
    open_port_count: size_t;
    open_ports: array[0..DG_SCAN_MAX_PORTS - 1] of cushort;
  end;

  dg_scan_stats = record
    total_hosts: size_t;
    scanned_hosts: size_t;
    alive_hosts: size_t;
    dead_hosts: size_t;
    total_open_ports: size_t;
    elapsed_ms: cdouble;
  end;

  dg_scan_config = record
    start_ip: dg_scan_ipv4;
    end_ip: dg_scan_ipv4;
    ports: array[0..DG_SCAN_MAX_PORTS - 1] of cushort;
    port_count: size_t;
    worker_threads: size_t;
    timeout_ms: culong;
    flags: cuint;
    on_host: dg_scan_host_fn;
    on_progress: dg_scan_progress_fn;
    on_complete: dg_scan_complete_fn;
    user_ctx: Pointer;
  end;

  { --- dgdirlist.h --- }
  dg_dirlist_entry = record
    name: PAnsiChar;
    full_path: PAnsiChar;
    dir_path: PAnsiChar;
    depth: size_t;
    size: dg_dl_u64;
    mtime_sec: dg_dl_i64;
    ctime_sec: dg_dl_i64;
    atime_sec: dg_dl_i64;
    mode: cuint;
    attrs: cuint;
    is_dir: cint;
    is_file: cint;
    is_symlink: cint;
    is_hidden: cint;
    is_readonly: cint;
  end;

  dg_dirlist_entry_w = record
    name: pcwchar;
    full_path: pcwchar;
    dir_path: pcwchar;
    depth: size_t;
    size: dg_dl_u64;
    mtime_sec: dg_dl_i64;
    ctime_sec: dg_dl_i64;
    atime_sec: dg_dl_i64;
    mode: cuint;
    attrs: cuint;
    is_dir: cint;
    is_file: cint;
    is_symlink: cint;
    is_hidden: cint;
    is_readonly: cint;
  end;

  dg_dirlist_options = record
    flags: cuint;
    max_depth: size_t;
    pattern: PAnsiChar;
    on_dir: dg_dirlist_on_directory_found;
    on_file: dg_dirlist_on_file_found;
    on_error: dg_dirlist_on_error;
    user_ctx: Pointer;
  end;

  dg_dirlist_options_w = record
    flags: cuint;
    max_depth: size_t;
    pattern: pcwchar;
    on_dir: dg_dirlist_on_directory_found_w;
    on_file: dg_dirlist_on_file_found_w;
    on_error: dg_dirlist_on_error_w;
    user_ctx: Pointer;
  end;

  dg_dirlist_stats = record
    dirs_visited: size_t;
    dirs_matched: size_t;
    files_matched: size_t;
    total_bytes: dg_dl_u64;
    errors: size_t;
    aborted: cint;
  end;

  { --- e6b.h --- }
  e6b_cloud_layer = record
    cover: e6b_cloud_cover;
    height_ft: cdouble;
    is_cb: cint;
    is_tcu: cint;
  end;

  e6b_metar_change = record
    type_: array[0..11] of cchar;
    period: array[0..11] of cchar;
    has_wind: cint;
    wind_variable: cint;
    wind_dir_rad: cdouble;
    wind_speed_kts: cdouble;
    wind_gust_kts: cdouble;
    has_visibility: cint;
    visibility_m: cdouble;
    cavok: cint;
    has_ceiling: cint;
    ceiling_ft: cdouble;
    lowest_cloud_ft: cdouble;
    cloud_count: cint;
    clouds: array[0..E6B_METAR_MAX_CLOUDS - 1] of e6b_cloud_layer;
  end;

  e6b_metar = record
    report_type: e6b_metar_report_type;
    station: array[0..7] of cchar;
    issue_time: array[0..9] of cchar;
    valid_period: array[0..11] of cchar;
    is_auto: cint;
    is_amended: cint;
    is_corrected: cint;
    cavok: cint;
    has_wind: cint;
    wind_variable: cint;
    wind_dir_rad: cdouble;
    wind_speed_kts: cdouble;
    wind_gust_kts: cdouble;
    has_wind_var_sector: cint;
    wind_var_from_rad: cdouble;
    wind_var_to_rad: cdouble;
    has_visibility: cint;
    visibility_m: cdouble;
    has_ceiling: cint;
    ceiling_ft: cdouble;
    lowest_cloud_ft: cdouble;
    cloud_count: cint;
    clouds: array[0..E6B_METAR_MAX_CLOUDS - 1] of e6b_cloud_layer;
    has_temperature: cint;
    temperature_c: cdouble;
    has_dewpoint: cint;
    dewpoint_c: cdouble;
    has_altimeter: cint;
    altimeter_hpa: cdouble;
    change_count: cint;
    changes: array[0..E6B_METAR_MAX_CHANGES - 1] of e6b_metar_change;
  end;

  e6b_perf_key = record
    flight_level: cdouble;
    weight_limit_kg: cdouble;
  end;

  e6b_perf_point = record
    gross_weight_kg: cdouble;
    mach: cdouble;
    tas_kts: cdouble;
    fuel_flow_kgh: cdouble;
    gs_kts: cdouble;
    vs_fpm: cdouble;
    isa_dev_c: cdouble;
  end;

  e6b_aircraft = record
    icao_type: array[0..15] of cchar;
    empty_weight_kg: cdouble;
    max_tow_kg: cdouble;
    max_zfw_kg: cdouble;
    max_fuel_kg: cdouble;
    max_payload_kg: cdouble;
    payload_kg: cdouble;
    fuel_kg: cdouble;
    reserve_fuel_kg: cdouble;
    contingency_pct: cdouble;
    contingency_fuel_kg: cdouble;
    cruise_mach: cdouble;
    max_mach: cdouble;
    cost_index: cdouble;
    dep_elev_m: cdouble;
    dest_elev_m: cdouble;
    step_climb_fuel_kg: cdouble;
    step_climb_dist_m: cdouble;
    wind_component_kts: cdouble;
    isa_dev_c: cdouble;
  end;

  e6b_perf_step = record
    flight_level: cdouble;
    start_weight_kg: cdouble;
    end_weight_kg: cdouble;
    fuel_burned_kg: cdouble;
    avg_tas_kts: cdouble;
    avg_gs_kts: cdouble;
    avg_ff_kgh: cdouble;
    distance_m: cdouble;
    time_ms: cdouble;
  end;

  e6b_range_result = record
    total_range_m: cdouble;
    total_time_ms: cdouble;
    takeoff_weight_kg: cdouble;
    landing_weight_kg: cdouble;
    loaded_fuel_kg: cdouble;
    reserve_fuel_kg: cdouble;
    contingency_fuel_kg: cdouble;
    usable_fuel_kg: cdouble;
    effective_cost_index: cdouble;
    effective_mach: cdouble;
    climb_dist_m: cdouble;
    climb_fuel_kg: cdouble;
    climb_time_ms: cdouble;
    cruise_dist_m: cdouble;
    cruise_fuel_kg: cdouble;
    cruise_time_ms: cdouble;
    step_climb_count: cint;
    step_climb_dist_m: cdouble;
    step_climb_fuel_kg: cdouble;
    step_climb_time_ms: cdouble;
    descent_dist_m: cdouble;
    descent_fuel_kg: cdouble;
    descent_time_ms: cdouble;
    avg_tas_kts: cdouble;
    avg_gs_kts: cdouble;
    avg_ff_kgh: cdouble;
    step_count: cint;
    steps: array[0..E6B_PERF_MAX_STEPS - 1] of e6b_perf_step;
  end;

  e6b_magvar_result = record
    magvar_rad: cdouble;
    mag_dip_rad: cdouble;
    field: array[0..5] of cdouble;
    horizontal_nt: cdouble;
    total_nt: cdouble;
    decimal_year: cdouble;
    model_used: e6b_wmm_model;
  end;

  { --- regexp.h --- }
  dg_regexp_error = record
    code: cint;
    offset: size_t;
    msg: array[0..127] of cchar;
  end;

  dg_regexp_match = record
    count: cint;
    start: array[0..DG_REGEXP_MAX_CAPTURES - 1] of size_t;
    end_: array[0..DG_REGEXP_MAX_CAPTURES - 1] of size_t;
  end;

  { --- regexp_w.h --- }
  dg_regexp_error_w = record
    code: cint;
    offset: size_t;
    msg: array[0..127] of cwchar;
  end;

  dg_regexp_match_w = record
    count: cint;
    start: array[0..DG_REGEXP_MAX_CAPTURES - 1] of size_t;
    end_: array[0..DG_REGEXP_MAX_CAPTURES - 1] of size_t;
  end;

  { --- json.h --- }
  json_node = record
    type_: json_type;
    key: Psbuf;
    is_int: cint;
    int_val: clong;
    num_val: cdouble;
    bool_val: cint;
    str_val: Psbuf;
  end;

  json_sax_callbacks = record
    on_object_start: json_sax_callbacks_on_object_start_fn;
    on_object_end: json_sax_callbacks_on_object_end_fn;
    on_array_start: json_sax_callbacks_on_array_start_fn;
    on_array_end: json_sax_callbacks_on_array_end_fn;
    on_key: json_sax_callbacks_on_key_fn;
    on_string: json_sax_callbacks_on_string_fn;
    on_number: json_sax_callbacks_on_number_fn;
    on_bool: json_sax_callbacks_on_bool_fn;
    on_null: json_sax_callbacks_on_null_fn;
    on_error: json_sax_callbacks_on_error_fn;
  end;

  json_error = record
    code: cint;
    line: size_t;
    col: size_t;
    msg: array[0..127] of cchar;
  end;

  { --- ini.h --- }
  ini_node = record
    type_: ini_node_type;
    name_: Psbuf;
    value: Psbuf;
    inline_comment: Psbuf;
    comment_char: cchar;
  end;

  ini_error = record
    code: cint;
    line: size_t;
    msg: array[0..127] of cchar;
  end;

  { --- xml.h --- }
  xml_node = record
    type_: xml_type;
    name_: Psbuf;
    value: Psbuf;
  end;

  xml_sax_callbacks = record
    on_elem_start: xml_sax_callbacks_on_elem_start_fn;
    on_attr: xml_sax_callbacks_on_attr_fn;
    on_elem_open_end: xml_sax_callbacks_on_elem_open_end_fn;
    on_elem_end: xml_sax_callbacks_on_elem_end_fn;
    on_text: xml_sax_callbacks_on_text_fn;
    on_cdata: xml_sax_callbacks_on_cdata_fn;
    on_comment: xml_sax_callbacks_on_comment_fn;
    on_pi: xml_sax_callbacks_on_pi_fn;
    on_error: xml_sax_callbacks_on_error_fn;
  end;

  xml_error = record
    code: cint;
    line: size_t;
    col: size_t;
    msg: array[0..127] of cchar;
  end;

  { --- html.h --- }
  html_node = record
    type_: html_node_type;
    name_: Psbuf;
    value: Psbuf;
    line: size_t;
    is_void: cint;
  end;

  html_resource = record
    type_: html_res_type;
    node: Phtml_node;
    tag: Psbuf;
    attr: Psbuf;
    url: Psbuf;
    resolved_url: Psbuf;
    line: size_t;
    next_all: Phtml_resource;
    next_type: Phtml_resource;
  end;

  html_error = record
    code: cint;
    line: size_t;
    col: size_t;
    msg: array[0..159] of cchar;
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
    link_count: size_t;
    image_count: size_t;
    style_count: size_t;
    script_count: size_t;
    user_ctx: Pointer;
  end;

  html_sax_callbacks = record
    on_doctype: html_sax_callbacks_on_doctype_fn;
    on_elem_start: html_sax_callbacks_on_elem_start_fn;
    on_attr: html_sax_callbacks_on_attr_fn;
    on_elem_open_end: html_sax_callbacks_on_elem_open_end_fn;
    on_elem_end: html_sax_callbacks_on_elem_end_fn;
    on_text: html_sax_callbacks_on_text_fn;
    on_comment: html_sax_callbacks_on_comment_fn;
    on_cdata: html_sax_callbacks_on_cdata_fn;
    on_script: html_sax_callbacks_on_script_fn;
    on_style: html_sax_callbacks_on_style_fn;
    on_link: html_sax_callbacks_on_link_fn;
    on_image: html_sax_callbacks_on_image_fn;
    on_stylesheet: html_sax_callbacks_on_stylesheet_fn;
    on_error: html_sax_callbacks_on_error_fn;
  end;

  html_uri = record
    scheme: Psbuf;
    userinfo: Psbuf;
    host: Psbuf;
    port: Psbuf;
    path: Psbuf;
    query: Psbuf;
    fragment: Psbuf;
    port_num: cint;
    has_authority: cint;
    is_relative: cint;
  end;

  html_crawl_set = record
    allowed_types: Pbitset;
    visited_bits: Pbitset;
    url_to_id: Phtab;
    next_id: size_t;
    user_ctx: Pointer;
  end;

  { --- css.h --- }
  css_node = record
    type_: css_type;
    name_: Psbuf;
    value: Psbuf;
    inline_comment: Psbuf;
    important: cint;
    is_block: cint;
  end;

  css_error = record
    code: cint;
    line: size_t;
    col: size_t;
    msg: array[0..127] of cchar;
  end;

  { --- csv.h --- }
  csv_options = record
    delimiter: cchar;
    quote: cchar;
    comment: cchar;
    has_header: cint;
    trim_unquoted: cint;
    skip_empty_lines: cint;
    strict_quotes: cint;
    skip_bom: cint;
  end;

  csv_error = record
    code: cint;
    line: size_t;
    col: size_t;
    message_: array[0..127] of cchar;
  end;

  csv_sax_callbacks = record
    on_row_start: csv_sax_callbacks_on_row_start_fn;
    on_field: csv_sax_callbacks_on_field_fn;
    on_row_end: csv_sax_callbacks_on_row_end_fn;
    on_error: csv_sax_callbacks_on_error_fn;
  end;

  csv_row = record
    fields: ppcchar;
    count: size_t;
    cap: size_t;
  end;

  csv_doc = record
    headers: csv_row;
    rows: Pcsv_row;
    row_count: size_t;
    row_cap: size_t;
    opts: csv_options;
    last_err: csv_error;
    user_ctx: Pointer;
  end;

  { --- netrc.h --- }
  netrc_node = record
    type_: netrc_type;
    name_: Psbuf;
    value: Psbuf;
    inline_comment: Psbuf;
    is_default: cint;
  end;

  netrc_error = record
    code: cint;
    line: size_t;
    col: size_t;
    msg: array[0..127] of cchar;
  end;

  { --- httpconf.h --- }
  httpd_file = record
    file_id: size_t;
    path: Psbuf;
    include_depth: size_t;
    dirty: cint;
    file_root: Phttpd_node;
  end;

  httpd_node = record
    type_: httpd_node_type;
    name_: Psbuf;
    args: PPsbuf;
    argc: size_t;
    raw_text: Psbuf;
    file_id: size_t;
    line_no: size_t;
    next_same: Phttpd_node;
  end;

  httpd_error = record
    code: cint;
    line: size_t;
    file_: array[0..259] of cchar;
    msg: array[0..159] of cchar;
  end;

  httpd_sax_callbacks = record
    on_file_enter: httpd_sax_callbacks_on_file_enter_fn;
    on_file_exit: httpd_sax_callbacks_on_file_exit_fn;
    on_directive: httpd_sax_callbacks_on_directive_fn;
    on_section_start: httpd_sax_callbacks_on_section_start_fn;
    on_section_end: httpd_sax_callbacks_on_section_end_fn;
    on_include: httpd_sax_callbacks_on_include_fn;
    on_comment: httpd_sax_callbacks_on_comment_fn;
    on_blank: httpd_sax_callbacks_on_blank_fn;
    on_error: httpd_sax_callbacks_on_error_fn;
  end;

  httpd_conf = record
    tree: Pdom_tree;
    index_: Phtab;
    files: PPhttpd_file;
    file_count: size_t;
    file_cap: size_t;
    server_root: Psbuf;
    options: cint;
    user_ctx: Pointer;
  end;

  { --- smbconf.h --- }
  smb_file = record
    file_id: size_t;
    path: Psbuf;
    include_depth: size_t;
    dirty: cint;
    file_root: Psmb_node;
  end;

  smb_node = record
    type_: smb_node_type;
    name_: Psbuf;
    value: Psbuf;
    comment_char: cchar;
    has_macro: cint;
    file_id: size_t;
    line_no: size_t;
  end;

  smb_error = record
    code: cint;
    line: size_t;
    file_: array[0..259] of cchar;
    msg: array[0..159] of cchar;
  end;

  smb_sax_callbacks = record
    on_file_enter: smb_sax_callbacks_on_file_enter_fn;
    on_file_exit: smb_sax_callbacks_on_file_exit_fn;
    on_section: smb_sax_callbacks_on_section_fn;
    on_param: smb_sax_callbacks_on_param_fn;
    on_include: smb_sax_callbacks_on_include_fn;
    on_comment: smb_sax_callbacks_on_comment_fn;
    on_blank: smb_sax_callbacks_on_blank_fn;
    on_error: smb_sax_callbacks_on_error_fn;
  end;

  smb_conf = record
    tree: Pdom_tree;
    sec_index: Phtab;
    files: PPsmb_file;
    file_count: size_t;
    file_cap: size_t;
    options: cint;
    user_ctx: Pointer;
  end;

  { --- sqconf.h --- }
  squid_file = record
    file_id: size_t;
    path: Psbuf;
    include_depth: size_t;
    dirty: cint;
    file_root: Psquid_node;
  end;

  squid_node = record
    type_: squid_node_type;
    name_: Psbuf;
    args: PPsbuf;
    argc: size_t;
    raw_text: Psbuf;
    inline_comment: Psbuf;
    file_id: size_t;
    line_no: size_t;
    next_same: Psquid_node;
  end;

  squid_error = record
    code: cint;
    line: size_t;
    file_: array[0..259] of cchar;
    msg: array[0..159] of cchar;
  end;

  squid_sax_callbacks = record
    on_file_enter: squid_sax_callbacks_on_file_enter_fn;
    on_file_exit: squid_sax_callbacks_on_file_exit_fn;
    on_directive: squid_sax_callbacks_on_directive_fn;
    on_if_start: squid_sax_callbacks_on_if_start_fn;
    on_else: squid_sax_callbacks_on_else_fn;
    on_if_end: squid_sax_callbacks_on_if_end_fn;
    on_include: squid_sax_callbacks_on_include_fn;
    on_comment: squid_sax_callbacks_on_comment_fn;
    on_blank: squid_sax_callbacks_on_blank_fn;
    on_error: squid_sax_callbacks_on_error_fn;
  end;

  squid_conf = record
    tree: Pdom_tree;
    index_: Phtab;
    files: PPsquid_file;
    file_count: size_t;
    file_cap: size_t;
    options: cint;
    user_ctx: Pointer;
  end;

{ ==============================================================================
  Intrusive Node Header / User-Space Inline Helpers (POINTERMATH OFF)
  Uses PAnsiChar (always 1-byte stride across Delphi 7..12 and FPC).
============================================================================== }
function AVL_USERSPACE(n: Pavl_node): Pointer; inline;
function AVL_HEADER(n: Pointer): Pavl_node; inline;
function DG_V_USERSPACE(n: Pdg_vertex): Pointer; inline;
function DG_V_HEADER(n: Pointer): Pdg_vertex; inline;
function DG_E_USERSPACE(n: Pdg_edge): Pointer; inline;
function DG_E_HEADER(n: Pointer): Pdg_edge; inline;
function DLST_USERSPACE(n: Pdlist_node): Pointer; inline;
function DLST_HEADER(n: Pointer): Pdlist_node; inline;
function DOM_USERSPACE(n: Pdom_node): Pointer; inline;
function DOM_HEADER(n: Pointer): Pdom_node; inline;
function HEAP_USERSPACE(n: Pheap_node): Pointer; inline;
function HEAP_HEADER(n: Pointer): Pheap_node; inline;
function MMAP_KEY_USERSPACE(n: Pmmap_key_node): Pointer; inline;
function MMAP_KEY_HEADER(n: Pointer): Pmmap_key_node; inline;
function MMAP_VAL_USERSPACE(n: Pmmap_val_node): Pointer; inline;
function MMAP_VAL_HEADER(n: Pointer): Pmmap_val_node; inline;
function QUEUE_USERSPACE(n: Pqueue_node): Pointer; inline;
function QUEUE_HEADER(n: Pointer): Pqueue_node; inline;
function RB_USERSPACE(n: Prb_node): Pointer; inline;
function RB_HEADER(n: Pointer): Prb_node; inline;
function LIST_USERSPACE(n: Plist_node): Pointer; inline;
function LIST_HEADER(n: Pointer): Plist_node; inline;
function STACK_USERSPACE(n: Pstack_node): Pointer; inline;
function STACK_HEADER(n: Pointer): Pstack_node; inline;
function TRIE_USERSPACE(n: Ptrie_node): Pointer; inline;
function TRIE_HEADER(n: Pointer): Ptrie_node; inline;
function ARENA_BLOCK_DATA(b: Parena_block): pcuchar; inline;
function MPOOL_CHUNK_DATA(c: Pmpool_chunk): pcuchar; inline;

{ ==============================================================================
  Exported Library Routines (cdecl; FILE * routines intentionally omitted)
============================================================================== }

{ --- version.h --- }
function libdglib_getversion(buff: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'libdglib_getversion';
function libdglib_getname(buff: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'libdglib_getname';
function libdglib_getdescription(buff: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'libdglib_getdescription';
procedure dglib_shutdown; cdecl; external LIBDGLIB_DLL name 'dglib_shutdown';

{ --- dgalloc.h --- }
procedure dg_alloc_init; cdecl; external LIBDGLIB_DLL name 'dg_alloc_init';
procedure dg_alloc_set(alloc: Pdg_allocator); cdecl; external LIBDGLIB_DLL name 'dg_alloc_set';
procedure dg_alloc_set_hooks(malloc_fn: dg_malloc_fn; calloc_fn: dg_calloc_fn; realloc_fn: dg_realloc_fn; free_fn: dg_free_fn); cdecl; external LIBDGLIB_DLL name 'dg_alloc_set_hooks';
procedure dg_alloc_get(out_alloc: Pdg_allocator); cdecl; external LIBDGLIB_DLL name 'dg_alloc_get';
procedure dg_alloc_reset; cdecl; external LIBDGLIB_DLL name 'dg_alloc_reset';
function dg_alloc_is_custom: cint; cdecl; external LIBDGLIB_DLL name 'dg_alloc_is_custom';

{ Route all libdglib allocations through Delphi / Free Pascal GetMem/AllocMem/ReallocMem/FreeMem
  (exposes DLL/.so heap allocations directly to the Pascal memory manager and Valgrind). }
procedure dg_alloc_use_pascal_mm;

{ --- mpool.h --- }
function mpool_init(block_size: size_t; blocks_per_chunk: size_t): Pmpool; cdecl; external LIBDGLIB_DLL name 'mpool_init';
procedure mpool_clear(p: Pmpool); cdecl; external LIBDGLIB_DLL name 'mpool_clear';
procedure mpool_kill(p: Pmpool); cdecl; external LIBDGLIB_DLL name 'mpool_kill';
function mpool_malloc(p: Pmpool; size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'mpool_malloc';
function mpool_calloc(p: Pmpool; nmemb: size_t; size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'mpool_calloc';
procedure mpool_free(p: Pmpool; ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'mpool_free';
function mpool_block_size(p: Pmpool): size_t; cdecl; external LIBDGLIB_DLL name 'mpool_block_size';
function mpool_active_count(p: Pmpool): size_t; cdecl; external LIBDGLIB_DLL name 'mpool_active_count';
function mpool_capacity(p: Pmpool): size_t; cdecl; external LIBDGLIB_DLL name 'mpool_capacity';
function mpool_owns(p: Pmpool; ptr: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'mpool_owns';

{ --- arena.h --- }
function arena_init(block_size: size_t): Parena; cdecl; external LIBDGLIB_DLL name 'arena_init';
function arena_init_ex(block_size: size_t; auto_grow: cint): Parena; cdecl; external LIBDGLIB_DLL name 'arena_init_ex';
procedure arena_clear(a: Parena); cdecl; external LIBDGLIB_DLL name 'arena_clear';
procedure arena_trim(a: Parena); cdecl; external LIBDGLIB_DLL name 'arena_trim';
procedure arena_kill(a: Parena); cdecl; external LIBDGLIB_DLL name 'arena_kill';
function arena_alloc(a: Parena; size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'arena_alloc';
function arena_calloc(a: Parena; nmemb: size_t; size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'arena_calloc';
function arena_alloc_aligned(a: Parena; size: size_t; alignment: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'arena_alloc_aligned';
function arena_realloc(a: Parena; ptr: Pointer; old_size: size_t; new_size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'arena_realloc';
function arena_realloc_zero(a: Parena; ptr: Pointer; old_size: size_t; new_size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'arena_realloc_zero';
function arena_strdup(a: Parena; str: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'arena_strdup';
function arena_strndup(a: Parena; str: PAnsiChar; max_len: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'arena_strndup';
function arena_memdup(a: Parena; src: Pointer; size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'arena_memdup';
function arena_save(a: Parena): arena_mark; cdecl; external LIBDGLIB_DLL name 'arena_save';
procedure arena_restore(a: Parena; mark: arena_mark); cdecl; external LIBDGLIB_DLL name 'arena_restore';
function arena_owns(a: Parena; ptr: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'arena_owns';
function arena_allocated(a: Parena): size_t; cdecl; external LIBDGLIB_DLL name 'arena_allocated';
function arena_capacity(a: Parena): size_t; cdecl; external LIBDGLIB_DLL name 'arena_capacity';
function arena_remaining(a: Parena): size_t; cdecl; external LIBDGLIB_DLL name 'arena_remaining';
function arena_block_count(a: Parena): size_t; cdecl; external LIBDGLIB_DLL name 'arena_block_count';
procedure arena_get_stats(a: Parena; out_stats: Parena_stats); cdecl; external LIBDGLIB_DLL name 'arena_get_stats';

{ --- sbuf.h --- }
function sbuf_init(initial_capacity: size_t): Psbuf; cdecl; external LIBDGLIB_DLL name 'sbuf_init';
function sbuf_from_cstr(str: PAnsiChar): Psbuf; cdecl; external LIBDGLIB_DLL name 'sbuf_from_cstr';
function sbuf_from_mem(data: Pointer; len: size_t): Psbuf; cdecl; external LIBDGLIB_DLL name 'sbuf_from_mem';
function sbuf_clone(sb: Psbuf): Psbuf; cdecl; external LIBDGLIB_DLL name 'sbuf_clone';
function sbuf_substr(sb: Psbuf; pos: size_t; len: size_t): Psbuf; cdecl; external LIBDGLIB_DLL name 'sbuf_substr';
procedure sbuf_clear(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_clear';
procedure sbuf_kill(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_kill';
procedure sbuf_pool_shutdown; cdecl; external LIBDGLIB_DLL name 'sbuf_pool_shutdown';
function sbuf_reserve(sb: Psbuf; additional: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_reserve';
function sbuf_shrink_to_fit(sb: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_shrink_to_fit';
function sbuf_append_char(sb: Psbuf; c: cchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_char';
function sbuf_append_cstr(sb: Psbuf; str: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_cstr';
function sbuf_append_mem(sb: Psbuf; data: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_mem';
function sbuf_append_sbuf(sb: Psbuf; other: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_sbuf';
function sbuf_append_int(sb: Psbuf; val: clong): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_int';
function sbuf_append_uint(sb: Psbuf; val: culong): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_uint';
function sbuf_append_fmt(sb: Psbuf; fmt: PAnsiChar): cint; cdecl; varargs; external LIBDGLIB_DLL name 'sbuf_append_fmt';
function sbuf_insert(sb: Psbuf; pos: size_t; str: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_insert';
function sbuf_erase(sb: Psbuf; pos: size_t; count: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_erase';
procedure sbuf_truncate(sb: Psbuf; new_len: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_truncate';
procedure sbuf_trim(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_trim';
procedure sbuf_left_trim(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_left_trim';
procedure sbuf_right_trim(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_right_trim';
procedure sbuf_left(sb: Psbuf; count: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_left';
procedure sbuf_right(sb: Psbuf; count: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_right';
procedure sbuf_mid(sb: Psbuf; start: size_t; count: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_mid';
function sbuf_left_justify(sb: Psbuf; spaces: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_left_justify';
function sbuf_center(sb: Psbuf; spaces: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_center';
function sbuf_right_justify(sb: Psbuf; spaces: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_right_justify';
procedure sbuf_to_lower(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_to_lower';
procedure sbuf_to_upper(sb: Psbuf); cdecl; external LIBDGLIB_DLL name 'sbuf_to_upper';
function sbuf_replace(sb: Psbuf; old_sub: PAnsiChar; new_sub: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_replace';
function sbuf_cstr(sb: Psbuf): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_cstr';
function sbuf_data(sb: Psbuf): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_data';
function sbuf_len(sb: Psbuf): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_len';
function sbuf_capacity(sb: Psbuf): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_capacity';
function sbuf_is_empty(sb: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_is_empty';
function sbuf_is_pooled(sb: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_is_pooled';
function sbuf_cmp(a: Psbuf; b: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_cmp';
function sbuf_cmp_cstr(sb: Psbuf; str: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_cmp_cstr';
function sbuf_starts_with(sb: Psbuf; prefix: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_starts_with';
function sbuf_ends_with(sb: Psbuf; suffix: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_ends_with';
function sbuf_strstr(sb: Psbuf; needle: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_strstr';
function sbuf_strchr(sb: Psbuf; ch: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_strchr';
function sbuf_strrchr(sb: Psbuf; ch: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_strrchr';
function sbuf_strpbrk(sb: Psbuf; accept: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_strpbrk';
function sbuf_strspn(sb: Psbuf; accept: PAnsiChar): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_strspn';
function sbuf_strcspn(sb: Psbuf; reject: PAnsiChar): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_strcspn';
function sbuf_find(sb: Psbuf; needle: PAnsiChar; start_pos: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_find';
function sbuf_rfind(sb: Psbuf; needle: PAnsiChar): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_rfind';
function sbuf_find_char(sb: Psbuf; ch: cchar; start_pos: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_find_char';
function sbuf_rfind_char(sb: Psbuf; ch: cchar): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_rfind_char';
function sbuf_strtok(sb: Psbuf; delims: PAnsiChar; cursor: psize_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'sbuf_strtok';
function sbuf_next_token(sb: Psbuf; delims: PAnsiChar; cursor: psize_t; out_tok: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_next_token';
function sbuf_next_field(sb: Psbuf; delim: cchar; cursor: psize_t; out_field: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_next_field';
function sbuf_split_kv(sb: Psbuf; sep: cchar; out_key: Psbuf; out_val: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_split_kv';

{ --- sbuf_w.h --- }
function sbuf_init_w(initial_capacity: size_t): Psbuf_w; cdecl; external LIBDGLIB_DLL name 'sbuf_init_w';
function sbuf_from_cstr_w(str: pcwchar): Psbuf_w; cdecl; external LIBDGLIB_DLL name 'sbuf_from_cstr_w';
function sbuf_from_mem_w(data: pcwchar; len: size_t): Psbuf_w; cdecl; external LIBDGLIB_DLL name 'sbuf_from_mem_w';
function sbuf_from_utf8_w(utf8: PAnsiChar): Psbuf_w; cdecl; external LIBDGLIB_DLL name 'sbuf_from_utf8_w';
function sbuf_to_utf8_w(sb: Psbuf_w): Psbuf; cdecl; external LIBDGLIB_DLL name 'sbuf_to_utf8_w';
function sbuf_clone_w(sb: Psbuf_w): Psbuf_w; cdecl; external LIBDGLIB_DLL name 'sbuf_clone_w';
function sbuf_substr_w(sb: Psbuf_w; pos: size_t; len: size_t): Psbuf_w; cdecl; external LIBDGLIB_DLL name 'sbuf_substr_w';
procedure sbuf_clear_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_clear_w';
procedure sbuf_kill_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_kill_w';
procedure sbuf_pool_shutdown_w; cdecl; external LIBDGLIB_DLL name 'sbuf_pool_shutdown_w';
function sbuf_reserve_w(sb: Psbuf_w; additional: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_reserve_w';
function sbuf_shrink_to_fit_w(sb: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_shrink_to_fit_w';
function sbuf_append_char_w(sb: Psbuf_w; c: cwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_char_w';
function sbuf_append_cstr_w(sb: Psbuf_w; str: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_cstr_w';
function sbuf_append_mem_w(sb: Psbuf_w; data: pcwchar; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_mem_w';
function sbuf_append_sbuf_w(sb: Psbuf_w; other: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_sbuf_w';
function sbuf_append_int_w(sb: Psbuf_w; val: clong): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_int_w';
function sbuf_append_uint_w(sb: Psbuf_w; val: culong): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_append_uint_w';
function sbuf_append_fmt_w(sb: Psbuf_w; fmt: pcwchar): cint; cdecl; varargs; external LIBDGLIB_DLL name 'sbuf_append_fmt_w';
function sbuf_insert_w(sb: Psbuf_w; pos: size_t; str: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_insert_w';
function sbuf_erase_w(sb: Psbuf_w; pos: size_t; count: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_erase_w';
procedure sbuf_truncate_w(sb: Psbuf_w; new_len: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_truncate_w';
procedure sbuf_trim_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_trim_w';
procedure sbuf_left_trim_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_left_trim_w';
procedure sbuf_right_trim_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_right_trim_w';
procedure sbuf_left_w(sb: Psbuf_w; count: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_left_w';
procedure sbuf_right_w(sb: Psbuf_w; count: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_right_w';
procedure sbuf_mid_w(sb: Psbuf_w; start: size_t; count: size_t); cdecl; external LIBDGLIB_DLL name 'sbuf_mid_w';
function sbuf_left_justify_w(sb: Psbuf_w; spaces: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_left_justify_w';
function sbuf_center_w(sb: Psbuf_w; spaces: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_center_w';
function sbuf_right_justify_w(sb: Psbuf_w; spaces: size_t): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_right_justify_w';
procedure sbuf_to_lower_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_to_lower_w';
procedure sbuf_to_upper_w(sb: Psbuf_w); cdecl; external LIBDGLIB_DLL name 'sbuf_to_upper_w';
function sbuf_replace_w(sb: Psbuf_w; old_sub: pcwchar; new_sub: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_replace_w';
function sbuf_cstr_w(sb: Psbuf_w): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_cstr_w';
function sbuf_data_w(sb: Psbuf_w): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_data_w';
function sbuf_len_w(sb: Psbuf_w): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_len_w';
function sbuf_capacity_w(sb: Psbuf_w): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_capacity_w';
function sbuf_is_empty_w(sb: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_is_empty_w';
function sbuf_is_pooled_w(sb: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_is_pooled_w';
function sbuf_cmp_w(a: Psbuf_w; b: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_cmp_w';
function sbuf_cmp_cstr_w(sb: Psbuf_w; str: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_cmp_cstr_w';
function sbuf_starts_with_w(sb: Psbuf_w; prefix: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_starts_with_w';
function sbuf_ends_with_w(sb: Psbuf_w; suffix: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_ends_with_w';
function sbuf_strstr_w(sb: Psbuf_w; needle: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_strstr_w';
function sbuf_strchr_w(sb: Psbuf_w; ch: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_strchr_w';
function sbuf_strrchr_w(sb: Psbuf_w; ch: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_strrchr_w';
function sbuf_strpbrk_w(sb: Psbuf_w; accept: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_strpbrk_w';
function sbuf_strspn_w(sb: Psbuf_w; accept: pcwchar): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_strspn_w';
function sbuf_strcspn_w(sb: Psbuf_w; reject: pcwchar): size_t; cdecl; external LIBDGLIB_DLL name 'sbuf_strcspn_w';
function sbuf_find_w(sb: Psbuf_w; needle: pcwchar; start_pos: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_find_w';
function sbuf_rfind_w(sb: Psbuf_w; needle: pcwchar): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_rfind_w';
function sbuf_find_char_w(sb: Psbuf_w; ch: cwchar; start_pos: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_find_char_w';
function sbuf_rfind_char_w(sb: Psbuf_w; ch: cwchar): ssize_t; cdecl; external LIBDGLIB_DLL name 'sbuf_rfind_char_w';
function sbuf_strtok_w(sb: Psbuf_w; delims: pcwchar; cursor: psize_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'sbuf_strtok_w';
function sbuf_next_token_w(sb: Psbuf_w; delims: pcwchar; cursor: psize_t; out_tok: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_next_token_w';
function sbuf_next_field_w(sb: Psbuf_w; delim: cwchar; cursor: psize_t; out_field: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_next_field_w';
function sbuf_split_kv_w(sb: Psbuf_w; sep: cwchar; out_key: Psbuf_w; out_val: Psbuf_w): cint; cdecl; external LIBDGLIB_DLL name 'sbuf_split_kv_w';

{ --- parray.h --- }
function parray_init(cmp: parray_cmp; dupes: parray_dupes): Pparray; cdecl; external LIBDGLIB_DLL name 'parray_init';
function parray_init_pooled(cmp: parray_cmp; dupes: parray_dupes): Pparray; cdecl; external LIBDGLIB_DLL name 'parray_init_pooled';
function parray_use_pool(arr: Pparray; use_pool: cint): cint; cdecl; external LIBDGLIB_DLL name 'parray_use_pool';
function parray_is_pooled(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_is_pooled';
procedure parray_pool_shutdown; cdecl; external LIBDGLIB_DLL name 'parray_pool_shutdown';
procedure parray_clear(arr: Pparray; free_fn: parray_free_fn; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'parray_clear';
procedure parray_kill(arr: Pparray; free_fn: parray_free_fn; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'parray_kill';
function parray_set_sorted(arr: Pparray; sorted: cint): cint; cdecl; external LIBDGLIB_DLL name 'parray_set_sorted';
function parray_is_sorted(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_is_sorted';
function parray_set_dupes(arr: Pparray; dupes: parray_dupes): cint; cdecl; external LIBDGLIB_DLL name 'parray_set_dupes';
function parray_get_dupes(arr: Pparray): parray_dupes; cdecl; external LIBDGLIB_DLL name 'parray_get_dupes';
function parray_set_cmp(arr: Pparray; cmp: parray_cmp): cint; cdecl; external LIBDGLIB_DLL name 'parray_set_cmp';
procedure parray_set_auto_shrink(arr: Pparray; enable: cint); cdecl; external LIBDGLIB_DLL name 'parray_set_auto_shrink';
function parray_reserve(arr: Pparray; min_capacity: size_t): cint; cdecl; external LIBDGLIB_DLL name 'parray_reserve';
function parray_shrink_to_fit(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_shrink_to_fit';
function parray_count(arr: Pparray): size_t; cdecl; external LIBDGLIB_DLL name 'parray_count';
function parray_capacity(arr: Pparray): size_t; cdecl; external LIBDGLIB_DLL name 'parray_capacity';
function parray_is_empty(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_is_empty';
function parray_get(arr: Pparray; index_: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'parray_get';
function parray_first(arr: Pparray): Pointer; cdecl; external LIBDGLIB_DLL name 'parray_first';
function parray_last(arr: Pparray): Pointer; cdecl; external LIBDGLIB_DLL name 'parray_last';
function parray_data(arr: Pparray): PPointer; cdecl; external LIBDGLIB_DLL name 'parray_data';
function parray_add(arr: Pparray; item: Pointer; out_index: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'parray_add';
function parray_insert(arr: Pparray; index_: size_t; item: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'parray_insert';
function parray_set(arr: Pparray; index_: size_t; item: Pointer; out_old: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'parray_set';
function parray_delete(arr: Pparray; index_: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'parray_delete';
function parray_remove(arr: Pparray; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'parray_remove';
function parray_pop(arr: Pparray): Pointer; cdecl; external LIBDGLIB_DLL name 'parray_pop';
function parray_swap(arr: Pparray; idx1: size_t; idx2: size_t): cint; cdecl; external LIBDGLIB_DLL name 'parray_swap';
function parray_reverse(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_reverse';
procedure parray_seed(seed: culong); cdecl; external LIBDGLIB_DLL name 'parray_seed';
function parray_shuffle(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_shuffle';
function parray_bsearch(arr: Pparray; key: Pointer; out_index: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'parray_bsearch';
function parray_find(arr: Pparray; key: Pointer; out_index: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'parray_find';
function parray_sort(arr: Pparray): cint; cdecl; external LIBDGLIB_DLL name 'parray_sort';
function parray_sort_by(arr: Pparray; cmp: parray_cmp; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'parray_sort_by';
function parray_foreach(arr: Pparray; visit: parray_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'parray_foreach';

{ --- bitset.h --- }
function bitset_init(num_bits: size_t): Pbitset; cdecl; external LIBDGLIB_DLL name 'bitset_init';
function bitset_clone(bs: Pbitset): Pbitset; cdecl; external LIBDGLIB_DLL name 'bitset_clone';
function bitset_resize(bs: Pbitset; new_num_bits: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_resize';
procedure bitset_clear(bs: Pbitset); cdecl; external LIBDGLIB_DLL name 'bitset_clear';
procedure bitset_set_all(bs: Pbitset); cdecl; external LIBDGLIB_DLL name 'bitset_set_all';
procedure bitset_kill(bs: Pbitset); cdecl; external LIBDGLIB_DLL name 'bitset_kill';
function bitset_set(bs: Pbitset; bit: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_set';
function bitset_set_grow(bs: Pbitset; bit: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_set_grow';
function bitset_clear_bit(bs: Pbitset; bit: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_clear_bit';
function bitset_toggle(bs: Pbitset; bit: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_toggle';
function bitset_test(bs: Pbitset; bit: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_test';
function bitset_set_range(bs: Pbitset; start: size_t; end_: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_set_range';
function bitset_clear_range(bs: Pbitset; start: size_t; end_: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bitset_clear_range';
function bitset_size(bs: Pbitset): size_t; cdecl; external LIBDGLIB_DLL name 'bitset_size';
function bitset_count(bs: Pbitset): size_t; cdecl; external LIBDGLIB_DLL name 'bitset_count';
function bitset_any(bs: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_any';
function bitset_none(bs: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_none';
function bitset_all(bs: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_all';
function bitset_equals(a: Pbitset; b: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_equals';
function bitset_is_subset(sub: Pbitset; super: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_is_subset';
function bitset_find_first(bs: Pbitset): size_t; cdecl; external LIBDGLIB_DLL name 'bitset_find_first';
function bitset_find_next(bs: Pbitset; pos: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'bitset_find_next';
function bitset_find_first_zero(bs: Pbitset): size_t; cdecl; external LIBDGLIB_DLL name 'bitset_find_first_zero';
function bitset_for_each(bs: Pbitset; visit: bitset_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'bitset_for_each';
function bitset_copy(dst: Pbitset; src: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_copy';
function bitset_and(dst: Pbitset; src: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_and';
function bitset_or(dst: Pbitset; src: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_or';
function bitset_xor(dst: Pbitset; src: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_xor';
function bitset_diff(dst: Pbitset; src: Pbitset): cint; cdecl; external LIBDGLIB_DLL name 'bitset_diff';
procedure bitset_not(bs: Pbitset); cdecl; external LIBDGLIB_DLL name 'bitset_not';
function bitset_to_str(bs: Pbitset; buf: PAnsiChar; buf_size: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'bitset_to_str';
function bitset_from_str(str: PAnsiChar): Pbitset; cdecl; external LIBDGLIB_DLL name 'bitset_from_str';

{ --- bloom.h --- }
function bloom_init(expected_items: size_t; fp_rate: cdouble): Pbloom_filter; cdecl; external LIBDGLIB_DLL name 'bloom_init';
function bloom_init_raw(num_bits: size_t; num_hashes: cuint): Pbloom_filter; cdecl; external LIBDGLIB_DLL name 'bloom_init_raw';
function bloom_clone(bf: Pbloom_filter): Pbloom_filter; cdecl; external LIBDGLIB_DLL name 'bloom_clone';
procedure bloom_clear(bf: Pbloom_filter); cdecl; external LIBDGLIB_DLL name 'bloom_clear';
procedure bloom_kill(bf: Pbloom_filter); cdecl; external LIBDGLIB_DLL name 'bloom_kill';
function bloom_add(bf: Pbloom_filter; data: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bloom_add';
function bloom_add_cstr(bf: Pbloom_filter; str: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'bloom_add_cstr';
function bloom_check(bf: Pbloom_filter; data: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'bloom_check';
function bloom_check_cstr(bf: Pbloom_filter; str: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'bloom_check_cstr';
function bloom_union(dst: Pbloom_filter; src: Pbloom_filter): cint; cdecl; external LIBDGLIB_DLL name 'bloom_union';
function bloom_intersect(dst: Pbloom_filter; src: Pbloom_filter): cint; cdecl; external LIBDGLIB_DLL name 'bloom_intersect';
function bloom_bit_count(bf: Pbloom_filter): size_t; cdecl; external LIBDGLIB_DLL name 'bloom_bit_count';
function bloom_hash_count(bf: Pbloom_filter): cuint; cdecl; external LIBDGLIB_DLL name 'bloom_hash_count';
function bloom_popcount(bf: Pbloom_filter): size_t; cdecl; external LIBDGLIB_DLL name 'bloom_popcount';
function bloom_fill_ratio(bf: Pbloom_filter): cdouble; cdecl; external LIBDGLIB_DLL name 'bloom_fill_ratio';
function bloom_est_fp_rate(bf: Pbloom_filter): cdouble; cdecl; external LIBDGLIB_DLL name 'bloom_est_fp_rate';
function bloom_est_count(bf: Pbloom_filter): size_t; cdecl; external LIBDGLIB_DLL name 'bloom_est_count';

{ --- dsu.h --- }
function dsu_init(n: size_t): Pdsu; cdecl; external LIBDGLIB_DLL name 'dsu_init';
function dsu_clone(d: Pdsu): Pdsu; cdecl; external LIBDGLIB_DLL name 'dsu_clone';
procedure dsu_reset(d: Pdsu); cdecl; external LIBDGLIB_DLL name 'dsu_reset';
procedure dsu_kill(d: Pdsu); cdecl; external LIBDGLIB_DLL name 'dsu_kill';
function dsu_reserve(d: Pdsu; min_cap: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dsu_reserve';
function dsu_make_set(d: Pdsu): size_t; cdecl; external LIBDGLIB_DLL name 'dsu_make_set';
function dsu_find(d: Pdsu; x: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dsu_find';
function dsu_union(d: Pdsu; a: size_t; b: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dsu_union';
function dsu_connected(d: Pdsu; a: size_t; b: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dsu_connected';
function dsu_set_size(d: Pdsu; x: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dsu_set_size';
function dsu_count(d: Pdsu): size_t; cdecl; external LIBDGLIB_DLL name 'dsu_count';
function dsu_components(d: Pdsu): size_t; cdecl; external LIBDGLIB_DLL name 'dsu_components';
function dsu_foreach_root(d: Pdsu; visit: dsu_root_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dsu_foreach_root';

{ --- slist.h --- }
function list_init: Plist; cdecl; external LIBDGLIB_DLL name 'list_init';
procedure list_clear(l: Plist; fn: list_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'list_clear';
procedure list_kill(l: Plist; fn: list_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'list_kill';
function list_push_front(l: Plist; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'list_push_front';
function list_push_back(l: Plist; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'list_push_back';
function list_pop_back(l: Plist): Pointer; cdecl; external LIBDGLIB_DLL name 'list_pop_back';
function list_pop_front(l: Plist): Pointer; cdecl; external LIBDGLIB_DLL name 'list_pop_front';
function list_insert_before(l: Plist; d: Pointer; a: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'list_insert_before';
function list_insert_after(l: Plist; data: Pointer; b: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'list_insert_after';
function list_delete_next(l: Plist; td: Pointer; a: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'list_delete_next';
function list_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'list_newnode';
procedure list_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'list_freenode';
procedure list_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'list_freenode_cb';
function list_first(l: Plist): Pointer; cdecl; external LIBDGLIB_DLL name 'list_first';
function list_next(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'list_next';
procedure list_sort(l: Plist; cmp: list_cmp; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'list_sort';

{ --- dlist.h --- }
function dlist_init: Pdlist; cdecl; external LIBDGLIB_DLL name 'dlist_init';
procedure dlist_clear(l: Pdlist; fn: dlist_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dlist_clear';
procedure dlist_kill(l: Pdlist; fn: dlist_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dlist_kill';
function dlist_push_front(l: Pdlist; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_push_front';
function dlist_push_back(l: Pdlist; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_push_back';
function dlist_pop_front(l: Pdlist): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_pop_front';
function dlist_pop_back(l: Pdlist): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_pop_back';
function dlist_insert_before(l: Pdlist; d: Pointer; a: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_insert_before';
function dlist_insert_after(l: Pdlist; data: Pointer; b: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_insert_after';
function dlist_delete_next(l: Pdlist; td: Pointer; a: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_delete_next';
function dlist_remove(l: Pdlist; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_remove';
function dlist_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_newnode';
procedure dlist_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dlist_freenode';
procedure dlist_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dlist_freenode_cb';
function dlist_first(l: Pdlist): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_first';
function dlist_last(l: Pdlist): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_last';
function dlist_next(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_next';
function dlist_prev(curr: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dlist_prev';
procedure dlist_sort(l: Pdlist; cmp: dlist_cmp; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dlist_sort';

{ --- stack.h --- }
function stack_init: Pstack; cdecl; external LIBDGLIB_DLL name 'stack_init';
function stack_newnode(size: cint): Pointer; cdecl; external LIBDGLIB_DLL name 'stack_newnode';
procedure stack_clear(q: Pstack; free_node: stack_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'stack_clear';
procedure stack_kill(q: Pstack; free_node: stack_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'stack_kill';
procedure stack_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'stack_freenode';
procedure stack_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'stack_freenode_cb';
procedure stack_push(q: Pstack; ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'stack_push';
function stack_pop(q: Pstack): Pointer; cdecl; external LIBDGLIB_DLL name 'stack_pop';
function stack_popfirst(q: Pstack): Pointer; cdecl; external LIBDGLIB_DLL name 'stack_popfirst';
function stack_popnext(q: Pstack): Pointer; cdecl; external LIBDGLIB_DLL name 'stack_popnext';
function stack_first(q: Pstack): Pointer; cdecl; external LIBDGLIB_DLL name 'stack_first';
function stack_next(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'stack_next';

{ --- queue.h --- }
function queue_init: Pqueue; cdecl; external LIBDGLIB_DLL name 'queue_init';
procedure queue_kill(q: Pqueue; fn: queue_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'queue_kill';
function queue_newnode(size: cint): Pointer; cdecl; external LIBDGLIB_DLL name 'queue_newnode';
procedure queue_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'queue_freenode';
procedure queue_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'queue_freenode_cb';
procedure queue_clear(q: Pqueue; fn: queue_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'queue_clear';
procedure queue_push(q: Pqueue; ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'queue_push';
function queue_pop(q: Pqueue): Pointer; cdecl; external LIBDGLIB_DLL name 'queue_pop';
function queue_popfirst(q: Pqueue): Pointer; cdecl; external LIBDGLIB_DLL name 'queue_popfirst';
function queue_popnext(q: Pqueue): Pointer; cdecl; external LIBDGLIB_DLL name 'queue_popnext';
function queue_first(q: Pqueue): Pointer; cdecl; external LIBDGLIB_DLL name 'queue_first';
function queue_next(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'queue_next';

{ --- rbuf.h --- }
function rbuf_init(capacity: size_t; elem_size: size_t): Prbuf; cdecl; external LIBDGLIB_DLL name 'rbuf_init';
procedure rbuf_clear(r: Prbuf); cdecl; external LIBDGLIB_DLL name 'rbuf_clear';
procedure rbuf_kill(r: Prbuf); cdecl; external LIBDGLIB_DLL name 'rbuf_kill';
function rbuf_push(r: Prbuf; elem: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'rbuf_push';
function rbuf_push_overwrite(r: Prbuf; elem: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'rbuf_push_overwrite';
function rbuf_pop(r: Prbuf; out_elem: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'rbuf_pop';
function rbuf_peek(r: Prbuf): Pointer; cdecl; external LIBDGLIB_DLL name 'rbuf_peek';
function rbuf_at(r: Prbuf; index_: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'rbuf_at';
function rbuf_size(r: Prbuf): size_t; cdecl; external LIBDGLIB_DLL name 'rbuf_size';
function rbuf_capacity(r: Prbuf): size_t; cdecl; external LIBDGLIB_DLL name 'rbuf_capacity';
function rbuf_is_empty(r: Prbuf): cint; cdecl; external LIBDGLIB_DLL name 'rbuf_is_empty';
function rbuf_is_full(r: Prbuf): cint; cdecl; external LIBDGLIB_DLL name 'rbuf_is_full';

{ --- heap.h --- }
function heap_init(initial_capacity: size_t; cmp: heap_cmp): Pheap; cdecl; external LIBDGLIB_DLL name 'heap_init';
procedure heap_clear(h: Pheap; freenode: heap_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'heap_clear';
procedure heap_kill(h: Pheap; freenode: heap_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'heap_kill';
function heap_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_newnode';
procedure heap_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'heap_freenode';
procedure heap_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'heap_freenode_cb';
function heap_push(h: Pheap; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_push';
function heap_pop(h: Pheap): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_pop';
function heap_peek(h: Pheap): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_peek';
function heap_update(h: Pheap; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_update';
function heap_remove(h: Pheap; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_remove';
function heap_size(h: Pheap): size_t; cdecl; external LIBDGLIB_DLL name 'heap_size';
function heap_capacity(h: Pheap): size_t; cdecl; external LIBDGLIB_DLL name 'heap_capacity';
function heap_is_empty(h: Pheap): cint; cdecl; external LIBDGLIB_DLL name 'heap_is_empty';
function heap_at(h: Pheap; index_: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_at';
function heap_first(h: Pheap): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_first';
function heap_next(h: Pheap; prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'heap_next';
function heap_dumptofile(h: Pheap; filename: PAnsiChar; wfilename: pcwchar; print_fn: heap_print_fn; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'heap_dumptofile';

{ --- avl.h --- }
function avl_init(cmp: avl_cmp): Pavltree; cdecl; external LIBDGLIB_DLL name 'avl_init';
procedure avl_clear(t: Pavltree; fn: avl_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'avl_clear';
procedure avl_kill(t: Pavltree; fn: avl_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'avl_kill';
function avl_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_newnode';
procedure avl_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'avl_freenode';
procedure avl_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'avl_freenode_cb';
function avl_insert(t: Pavltree; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_insert';
function avl_search(t: Pavltree; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_search';
function avl_delete(t: Pavltree; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_delete';
function avl_remove(t: Pavltree; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_remove';
function avl_size(t: Pavltree): size_t; cdecl; external LIBDGLIB_DLL name 'avl_size';
function avl_getfirst(t: Pavltree): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_getfirst';
function avl_getlast(t: Pavltree): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_getlast';
function avl_getnext(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_getnext';
function avl_getprev(curr: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avl_getprev';
function avl_traverse(t: Pavltree; order: cint; visit: avl_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avl_traverse';
function avl_dumptofile(t: Pavltree; filename: PAnsiChar; wfilename: pcwchar; print_fn: avl_print_fn; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'avl_dumptofile';

{ --- avlset.h --- }
function avlset_init(cmp: avlset_cmp; copy_fn: avlset_copy; free_fn: avlset_free): Pavlset; cdecl; external LIBDGLIB_DLL name 'avlset_init';
procedure avlset_clear(s: Pavlset; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'avlset_clear';
procedure avlset_kill(s: Pavlset; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'avlset_kill';
function avlset_clone(s: Pavlset): Pavlset; cdecl; external LIBDGLIB_DLL name 'avlset_clone';
function avlset_add(s: Pavlset; elem: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avlset_add';
function avlset_add_copy(s: Pavlset; elem: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avlset_add_copy';
function avlset_contains(s: Pavlset; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avlset_contains';
function avlset_find(s: Pavlset; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_find';
function avlset_remove(s: Pavlset; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avlset_remove';
function avlset_extract(s: Pavlset; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_extract';
function avlset_size(s: Pavlset): size_t; cdecl; external LIBDGLIB_DLL name 'avlset_size';
function avlset_is_empty(s: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_is_empty';
function avlset_min(s: Pavlset): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_min';
function avlset_max(s: Pavlset): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_max';
function avlset_lower_bound(s: Pavlset; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_lower_bound';
function avlset_upper_bound(s: Pavlset; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_upper_bound';
function avlset_first(s: Pavlset; it: Pavlset_iter): cint; cdecl; external LIBDGLIB_DLL name 'avlset_first';
function avlset_last(s: Pavlset; it: Pavlset_iter): cint; cdecl; external LIBDGLIB_DLL name 'avlset_last';
function avlset_next(it: Pavlset_iter): cint; cdecl; external LIBDGLIB_DLL name 'avlset_next';
function avlset_prev(it: Pavlset_iter): cint; cdecl; external LIBDGLIB_DLL name 'avlset_prev';
function avlset_iter_get(it: Pavlset_iter): Pointer; cdecl; external LIBDGLIB_DLL name 'avlset_iter_get';
function avlset_foreach(s: Pavlset; descending: cint; visit: avlset_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avlset_foreach';
function avlset_range(s: Pavlset; lo: Pointer; hi: Pointer; visit: avlset_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'avlset_range';
function avlset_equals(a: Pavlset; b: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_equals';
function avlset_is_subset(a: Pavlset; b: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_is_subset';
function avlset_is_proper_subset(a: Pavlset; b: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_is_proper_subset';
function avlset_is_superset(a: Pavlset; b: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_is_superset';
function avlset_is_disjoint(a: Pavlset; b: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_is_disjoint';
function avlset_union(a: Pavlset; b: Pavlset): Pavlset; cdecl; external LIBDGLIB_DLL name 'avlset_union';
function avlset_intersection(a: Pavlset; b: Pavlset): Pavlset; cdecl; external LIBDGLIB_DLL name 'avlset_intersection';
function avlset_difference(a: Pavlset; b: Pavlset): Pavlset; cdecl; external LIBDGLIB_DLL name 'avlset_difference';
function avlset_sym_diff(a: Pavlset; b: Pavlset): Pavlset; cdecl; external LIBDGLIB_DLL name 'avlset_sym_diff';
function avlset_update_union(dst: Pavlset; src: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_update_union';
function avlset_update_intersection(dst: Pavlset; src: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_update_intersection';
function avlset_update_difference(dst: Pavlset; src: Pavlset): cint; cdecl; external LIBDGLIB_DLL name 'avlset_update_difference';

{ --- rbtree.h --- }
function rb_init(cmp: rb_cmp): Prbtree; cdecl; external LIBDGLIB_DLL name 'rb_init';
procedure rb_clear(t: Prbtree; fn: rb_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'rb_clear';
procedure rb_kill(t: Prbtree; fn: rb_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'rb_kill';
function rb_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_newnode';
procedure rb_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'rb_freenode';
procedure rb_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'rb_freenode_cb';
function rb_insert(t: Prbtree; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_insert';
function rb_search(t: Prbtree; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_search';
function rb_delete(t: Prbtree; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_delete';
function rb_remove(t: Prbtree; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_remove';
function rb_size(t: Prbtree): size_t; cdecl; external LIBDGLIB_DLL name 'rb_size';
function rb_getfirst(t: Prbtree): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_getfirst';
function rb_getlast(t: Prbtree): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_getlast';
function rb_getnext(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_getnext';
function rb_getprev(curr: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'rb_getprev';
function rb_traverse(t: Prbtree; order: cint; visit: rb_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'rb_traverse';
function rb_dumptofile(t: Prbtree; filename: PAnsiChar; wfilename: pcwchar; print_fn: rb_print_fn; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'rb_dumptofile';

{ --- btree.h --- }
function btree_init(min_degree: cint; cmp: btree_cmp; free_fn: btree_free): Pbtree; cdecl; external LIBDGLIB_DLL name 'btree_init';
procedure btree_clear(bt: Pbtree; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'btree_clear';
procedure btree_kill(bt: Pbtree; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'btree_kill';
function btree_insert(bt: Pbtree; key: Pointer; val: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_insert';
function btree_upsert(bt: Pbtree; key: Pointer; val: Pointer; old_val_out: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_upsert';
function btree_contains(bt: Pbtree; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_contains';
function btree_get(bt: Pbtree; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'btree_get';
function btree_lookup(bt: Pbtree; key: Pointer; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_lookup';
function btree_delete(bt: Pbtree; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_delete';
function btree_extract(bt: Pbtree; key: Pointer; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_extract';
function btree_min(bt: Pbtree; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_min';
function btree_max(bt: Pbtree; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_max';
function btree_size(bt: Pbtree): size_t; cdecl; external LIBDGLIB_DLL name 'btree_size';
function btree_height(bt: Pbtree): cint; cdecl; external LIBDGLIB_DLL name 'btree_height';
function btree_is_empty(bt: Pbtree): cint; cdecl; external LIBDGLIB_DLL name 'btree_is_empty';
function btree_foreach(bt: Pbtree; descending: cint; visit: btree_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_foreach';
function btree_range(bt: Pbtree; lo: Pointer; hi: Pointer; visit: btree_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'btree_range';

{ --- skiplist.h --- }
function skiplist_init(cmp: skiplist_cmp; free_fn: skiplist_free): Pskiplist; cdecl; external LIBDGLIB_DLL name 'skiplist_init';
procedure skiplist_seed(sl: Pskiplist; seed: culong); cdecl; external LIBDGLIB_DLL name 'skiplist_seed';
procedure skiplist_clear(sl: Pskiplist; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'skiplist_clear';
procedure skiplist_kill(sl: Pskiplist; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'skiplist_kill';
function skiplist_insert(sl: Pskiplist; key: Pointer; val: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_insert';
function skiplist_upsert(sl: Pskiplist; key: Pointer; val: Pointer; old_val_out: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_upsert';
function skiplist_contains(sl: Pskiplist; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_contains';
function skiplist_get(sl: Pskiplist; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'skiplist_get';
function skiplist_lookup(sl: Pskiplist; key: Pointer; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_lookup';
function skiplist_delete(sl: Pskiplist; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_delete';
function skiplist_extract(sl: Pskiplist; key: Pointer; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_extract';
function skiplist_pop_min(sl: Pskiplist; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_pop_min';
function skiplist_pop_max(sl: Pskiplist; out_key: PPointer; out_val: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_pop_max';
function skiplist_size(sl: Pskiplist): size_t; cdecl; external LIBDGLIB_DLL name 'skiplist_size';
function skiplist_is_empty(sl: Pskiplist): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_is_empty';
function skiplist_level(sl: Pskiplist): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_level';
function skiplist_first(sl: Pskiplist): Psl_node; cdecl; external LIBDGLIB_DLL name 'skiplist_first';
function skiplist_last(sl: Pskiplist): Psl_node; cdecl; external LIBDGLIB_DLL name 'skiplist_last';
function skiplist_next(node: Psl_node): Psl_node; cdecl; external LIBDGLIB_DLL name 'skiplist_next';
function skiplist_prev(node: Psl_node): Psl_node; cdecl; external LIBDGLIB_DLL name 'skiplist_prev';
function skiplist_node_key(node: Psl_node): Pointer; cdecl; external LIBDGLIB_DLL name 'skiplist_node_key';
function skiplist_node_val(node: Psl_node): Pointer; cdecl; external LIBDGLIB_DLL name 'skiplist_node_val';
function skiplist_lower_bound(sl: Pskiplist; key: Pointer): Psl_node; cdecl; external LIBDGLIB_DLL name 'skiplist_lower_bound';
function skiplist_upper_bound(sl: Pskiplist; key: Pointer): Psl_node; cdecl; external LIBDGLIB_DLL name 'skiplist_upper_bound';
function skiplist_foreach(sl: Pskiplist; descending: cint; visit: skiplist_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_foreach';
function skiplist_range(sl: Pskiplist; lo: Pointer; hi: Pointer; visit: skiplist_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'skiplist_range';

{ --- kdtree.h --- }
function kdtree_init(dims: cint; free_fn: kd_free): Pkdtree; cdecl; external LIBDGLIB_DLL name 'kdtree_init';
procedure kdtree_clear(kd: Pkdtree; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'kdtree_clear';
procedure kdtree_kill(kd: Pkdtree; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'kdtree_kill';
function kdtree_insert(kd: Pkdtree; coords: pcdouble; data: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_insert';
function kdtree_rebalance(kd: Pkdtree): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_rebalance';
function kdtree_size(kd: Pkdtree): size_t; cdecl; external LIBDGLIB_DLL name 'kdtree_size';
function kdtree_dims(kd: Pkdtree): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_dims';
function kdtree_is_empty(kd: Pkdtree): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_is_empty';
function kdtree_nearest(kd: Pkdtree; target: pcdouble; out_: Pkd_result): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_nearest';
function kdtree_knn(kd: Pkdtree; target: pcdouble; k: size_t; out_: Pkd_result): size_t; cdecl; external LIBDGLIB_DLL name 'kdtree_knn';
function kdtree_radius(kd: Pkdtree; center: pcdouble; radius: cdouble; visit: kd_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_radius';
function kdtree_range_box(kd: Pkdtree; min_bounds: pcdouble; max_bounds: pcdouble; visit: kd_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_range_box';
function kdtree_foreach(kd: Pkdtree; visit: kd_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'kdtree_foreach';
procedure kdtree_geo_to_ecef(lat_deg: cdouble; lon_deg: cdouble; out_xyz: pcdouble); cdecl; external LIBDGLIB_DLL name 'kdtree_geo_to_ecef';
function kdtree_haversine_km(lat1_deg: cdouble; lon1_deg: cdouble; lat2_deg: cdouble; lon2_deg: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'kdtree_haversine_km';
function kdtree_haversine_nm(lat1_deg: cdouble; lon1_deg: cdouble; lat2_deg: cdouble; lon2_deg: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'kdtree_haversine_nm';
function kdtree_km_to_chord(km: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'kdtree_km_to_chord';
function kdtree_chord_to_km(chord: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'kdtree_chord_to_km';

{ --- htab.h --- }
function hash_pjw64(key: Pointer; user_ctx: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'hash_pjw64';
function htab_init(initial_capacity: size_t; hash_fn: htab_hash_fn; cmp_fn: htab_cmp_fn): Phtab; cdecl; external LIBDGLIB_DLL name 'htab_init';
function htab_init_pooled(initial_capacity: size_t; hash_fn: htab_hash_fn; cmp_fn: htab_cmp_fn): Phtab; cdecl; external LIBDGLIB_DLL name 'htab_init_pooled';
function htab_use_pool(t: Phtab; use_pool: cint): cint; cdecl; external LIBDGLIB_DLL name 'htab_use_pool';
function htab_is_pooled(t: Phtab): cint; cdecl; external LIBDGLIB_DLL name 'htab_is_pooled';
procedure htab_pool_shutdown; cdecl; external LIBDGLIB_DLL name 'htab_pool_shutdown';
procedure htab_clear(t: Phtab; free_key: htab_free_fn; free_val: htab_free_fn; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'htab_clear';
procedure htab_kill(t: Phtab; free_key: htab_free_fn; free_val: htab_free_fn; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'htab_kill';
function htab_insert(t: Phtab; key: Pointer; value: Pointer; old_value: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'htab_insert';
function htab_search(t: Phtab; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'htab_search';
function htab_contains(t: Phtab; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'htab_contains';
function htab_delete(t: Phtab; key: Pointer; out_key: PPointer): Pointer; cdecl; external LIBDGLIB_DLL name 'htab_delete';
function htab_first(t: Phtab): ssize_t; cdecl; external LIBDGLIB_DLL name 'htab_first';
function htab_next(t: Phtab; prev_idx: ssize_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'htab_next';
function htab_bucket_key(t: Phtab; idx: ssize_t): Pointer; cdecl; external LIBDGLIB_DLL name 'htab_bucket_key';
function htab_bucket_val(t: Phtab; idx: ssize_t): Pointer; cdecl; external LIBDGLIB_DLL name 'htab_bucket_val';
function htab_size(t: Phtab): size_t; cdecl; external LIBDGLIB_DLL name 'htab_size';
function htab_capacity(t: Phtab): size_t; cdecl; external LIBDGLIB_DLL name 'htab_capacity';

{ --- mmap.h --- }
function mmap_init(cmp: mmap_cmp_fn; freekey: mmap_free_fn; freeval: mmap_free_fn): Pmultimap; cdecl; external LIBDGLIB_DLL name 'mmap_init';
procedure mmap_clear(mm: Pmultimap; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'mmap_clear';
procedure mmap_kill(mm: Pmultimap; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'mmap_kill';
function mmap_newkey(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_newkey';
procedure mmap_freekey(key: Pointer); cdecl; external LIBDGLIB_DLL name 'mmap_freekey';
procedure mmap_freekey_cb(key: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'mmap_freekey_cb';
function mmap_newval(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_newval';
procedure mmap_freeval(val: Pointer); cdecl; external LIBDGLIB_DLL name 'mmap_freeval';
procedure mmap_freeval_cb(val: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'mmap_freeval_cb';
function mmap_insert(mm: Pmultimap; key: Pointer; val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_insert';
function mmap_prepend(mm: Pmultimap; key: Pointer; val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_prepend';
function mmap_insert_copy(mm: Pmultimap; key: Pointer; key_size: size_t; val: Pointer; val_size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_insert_copy';
function mmap_insert_before_val(mm: Pmultimap; sibling_val: Pointer; new_val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_insert_before_val';
function mmap_insert_after_val(mm: Pmultimap; sibling_val: Pointer; new_val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_insert_after_val';
function mmap_find(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_find';
function mmap_find_first(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_find_first';
function mmap_find_last(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_find_last';
function mmap_lower_bound(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_lower_bound';
function mmap_upper_bound(mm: Pmultimap; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_upper_bound';
function mmap_detach_val(mm: Pmultimap; val: Pointer; key_removed: pcint): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_detach_val';
function mmap_erase_val(mm: Pmultimap; val: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'mmap_erase_val';
function mmap_erase_key(mm: Pmultimap; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'mmap_erase_key';
function mmap_getfirst(mm: Pmultimap): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getfirst';
function mmap_getlast(mm: Pmultimap): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getlast';
function mmap_getnext(key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getnext';
function mmap_getprev(key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getprev';
function mmap_getfirstchild(key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getfirstchild';
function mmap_getlastchild(key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getlastchild';
function mmap_getnextchild(val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getnextchild';
function mmap_getprevchild(val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_getprevchild';
function mmap_parent_key(val: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'mmap_parent_key';
function mmap_key_count(mm: Pmultimap): size_t; cdecl; external LIBDGLIB_DLL name 'mmap_key_count';
function mmap_count(mm: Pmultimap): size_t; cdecl; external LIBDGLIB_DLL name 'mmap_count';
function mmap_child_count(key: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'mmap_child_count';
function mmap_is_empty(mm: Pmultimap): cint; cdecl; external LIBDGLIB_DLL name 'mmap_is_empty';
function mmap_height(mm: Pmultimap): cint; cdecl; external LIBDGLIB_DLL name 'mmap_height';

{ --- lru.h --- }
function lru_init(max_entries: size_t; hash_fn: lru_hash_fn; cmp_fn: lru_cmp_fn; free_key: lru_free_fn; free_val: lru_free_fn): Plru; cdecl; external LIBDGLIB_DLL name 'lru_init';
function lru_init_ex(max_entries: size_t; slab_blocks: size_t; hash_fn: lru_hash_fn; cmp_fn: lru_cmp_fn; free_key: lru_free_fn; free_val: lru_free_fn): Plru; cdecl; external LIBDGLIB_DLL name 'lru_init_ex';
procedure lru_set_evict_cb(cache: Plru; on_evict: lru_evict_fn; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'lru_set_evict_cb';
procedure lru_clear(cache: Plru; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'lru_clear';
procedure lru_kill(cache: Plru; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'lru_kill';
function lru_resize(cache: Plru; new_max_entries: size_t): cint; cdecl; external LIBDGLIB_DLL name 'lru_resize';
function lru_put(cache: Plru; key: Pointer; value: Pointer; old_value: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_put';
function lru_get(cache: Plru; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_get';
function lru_get_found(cache: Plru; key: Pointer; out_value: PPointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_get_found';
function lru_peek(cache: Plru; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_peek';
function lru_contains(cache: Plru; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_contains';
function lru_touch(cache: Plru; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_touch';
function lru_delete(cache: Plru; key: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_delete';
function lru_extract(cache: Plru; key: Pointer; out_key: PPointer): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_extract';
function lru_evict_oldest(cache: Plru): cint; cdecl; external LIBDGLIB_DLL name 'lru_evict_oldest';
function lru_evict_n(cache: Plru; count: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'lru_evict_n';
function lru_mru_key(cache: Plru): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_mru_key';
function lru_mru_val(cache: Plru): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_mru_val';
function lru_lru_key(cache: Plru): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_lru_key';
function lru_lru_val(cache: Plru): Pointer; cdecl; external LIBDGLIB_DLL name 'lru_lru_val';
function lru_first_mru(cache: Plru): Plru_entry; cdecl; external LIBDGLIB_DLL name 'lru_first_mru';
function lru_last_lru(cache: Plru): Plru_entry; cdecl; external LIBDGLIB_DLL name 'lru_last_lru';
function lru_next_older(curr: Plru_entry): Plru_entry; cdecl; external LIBDGLIB_DLL name 'lru_next_older';
function lru_prev_newer(curr: Plru_entry): Plru_entry; cdecl; external LIBDGLIB_DLL name 'lru_prev_newer';
function lru_foreach_mru(cache: Plru; visit: lru_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_foreach_mru';
function lru_foreach_lru(cache: Plru; visit: lru_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'lru_foreach_lru';
function lru_size(cache: Plru): size_t; cdecl; external LIBDGLIB_DLL name 'lru_size';
function lru_capacity(cache: Plru): size_t; cdecl; external LIBDGLIB_DLL name 'lru_capacity';
function lru_is_empty(cache: Plru): cint; cdecl; external LIBDGLIB_DLL name 'lru_is_empty';
function lru_is_full(cache: Plru): cint; cdecl; external LIBDGLIB_DLL name 'lru_is_full';
function lru_hit_rate(cache: Plru): cdouble; cdecl; external LIBDGLIB_DLL name 'lru_hit_rate';
procedure lru_get_stats(cache: Plru; out_stats: Plru_stats); cdecl; external LIBDGLIB_DLL name 'lru_get_stats';
procedure lru_reset_stats(cache: Plru); cdecl; external LIBDGLIB_DLL name 'lru_reset_stats';

{ --- trie.h --- }
function trie_init: Ptrie; cdecl; external LIBDGLIB_DLL name 'trie_init';
procedure trie_clear(t: Ptrie; fn: trie_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'trie_clear';
procedure trie_kill(t: Ptrie; fn: trie_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'trie_kill';
function trie_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_newnode';
procedure trie_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'trie_freenode';
procedure trie_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'trie_freenode_cb';
function trie_insert(t: Ptrie; key: PAnsiChar; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_insert';
function trie_insert_mem(t: Ptrie; key: Pointer; len: size_t; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_insert_mem';
function trie_upsert(t: Ptrie; key: PAnsiChar; data: Pointer; old_data: PPointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_upsert';
function trie_upsert_mem(t: Ptrie; key: Pointer; len: size_t; data: Pointer; old_data: PPointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_upsert_mem';
function trie_search(t: Ptrie; key: PAnsiChar): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_search';
function trie_search_mem(t: Ptrie; key: Pointer; len: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_search_mem';
function trie_contains(t: Ptrie; key: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'trie_contains';
function trie_contains_mem(t: Ptrie; key: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'trie_contains_mem';
function trie_delete(t: Ptrie; key: PAnsiChar): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_delete';
function trie_delete_mem(t: Ptrie; key: Pointer; len: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_delete_mem';
function trie_remove(t: Ptrie; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_remove';
function trie_has_prefix(t: Ptrie; prefix: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'trie_has_prefix';
function trie_has_prefix_mem(t: Ptrie; prefix: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'trie_has_prefix_mem';
function trie_longest_prefix(t: Ptrie; query: PAnsiChar; match_len: psize_t): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_longest_prefix';
function trie_longest_prefix_mem(t: Ptrie; query: Pointer; len: size_t; match_len: psize_t): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_longest_prefix_mem';
function trie_count_prefix(t: Ptrie; prefix: PAnsiChar): size_t; cdecl; external LIBDGLIB_DLL name 'trie_count_prefix';
function trie_count_prefix_mem(t: Ptrie; prefix: Pointer; len: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'trie_count_prefix_mem';
function trie_delete_prefix(t: Ptrie; prefix: PAnsiChar; fn: trie_free; user_ctx: Pointer = nil): size_t; cdecl; external LIBDGLIB_DLL name 'trie_delete_prefix';
function trie_delete_prefix_mem(t: Ptrie; prefix: Pointer; len: size_t; fn: trie_free; user_ctx: Pointer = nil): size_t; cdecl; external LIBDGLIB_DLL name 'trie_delete_prefix_mem';
function trie_key_len(data: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'trie_key_len';
function trie_get_key(data: Pointer; buf: PAnsiChar; buf_size: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'trie_get_key';
function trie_get_key_mem(data: Pointer; buf: Pointer; buf_size: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'trie_get_key_mem';
function trie_getfirst(t: Ptrie): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_getfirst';
function trie_getlast(t: Ptrie): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_getlast';
function trie_getnext(prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_getnext';
function trie_getprev(curr: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_getprev';
function trie_prefix_first(t: Ptrie; prefix: PAnsiChar): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_prefix_first';
function trie_prefix_first_mem(t: Ptrie; prefix: Pointer; len: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_prefix_first_mem';
function trie_prefix_next(t: Ptrie; prefix: PAnsiChar; prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_prefix_next';
function trie_prefix_next_mem(t: Ptrie; prefix: Pointer; len: size_t; prev: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'trie_prefix_next_mem';
function trie_traverse(t: Ptrie; order: cint; visit: trie_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'trie_traverse';
function trie_prefix_foreach(t: Ptrie; prefix: PAnsiChar; visit: trie_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'trie_prefix_foreach';
function trie_prefix_foreach_mem(t: Ptrie; prefix: Pointer; len: size_t; visit: trie_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'trie_prefix_foreach_mem';
function trie_size(t: Ptrie): size_t; cdecl; external LIBDGLIB_DLL name 'trie_size';
function trie_is_empty(t: Ptrie): cint; cdecl; external LIBDGLIB_DLL name 'trie_is_empty';
function trie_max_depth(t: Ptrie): size_t; cdecl; external LIBDGLIB_DLL name 'trie_max_depth';

{ --- dom.h --- }
function dom_init: Pdom_tree; cdecl; external LIBDGLIB_DLL name 'dom_init';
procedure dom_clear(t: Pdom_tree; freenode: dom_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dom_clear';
procedure dom_kill(t: Pdom_tree; freenode: dom_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dom_kill';
procedure dom_pool_shutdown; cdecl; external LIBDGLIB_DLL name 'dom_pool_shutdown';
function dom_newnode(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_newnode';
procedure dom_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dom_freenode';
procedure dom_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dom_freenode_cb';
function dom_set_root(t: Pdom_tree; data: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_set_root';
function dom_append_child(t: Pdom_tree; parent: Pointer; child: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_append_child';
function dom_prepend_child(t: Pdom_tree; parent: Pointer; child: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_prepend_child';
function dom_insert_before(t: Pdom_tree; sibling: Pointer; new_node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_insert_before';
function dom_insert_after(t: Pdom_tree; sibling: Pointer; new_node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_insert_after';
function dom_wrap_node(t: Pdom_tree; target: Pointer; new_parent: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_wrap_node';
function dom_detach(t: Pdom_tree; node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_detach';
function dom_delete(t: Pdom_tree; node: Pointer; freenode: dom_free; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'dom_delete';
function dom_delete_children(t: Pdom_tree; parent: Pointer; freenode: dom_free; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'dom_delete_children';
function dom_root(t: Pdom_tree): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_root';
function dom_parent(node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_parent';
function dom_first_child(node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_first_child';
function dom_last_child(node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_last_child';
function dom_next_sibling(node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_next_sibling';
function dom_prev_sibling(node: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_prev_sibling';
function dom_size(t: Pdom_tree): size_t; cdecl; external LIBDGLIB_DLL name 'dom_size';
function dom_child_count(parent: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dom_child_count';
function dom_depth(node: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dom_depth';
function dom_is_ancestor(ancestor: Pointer; node: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dom_is_ancestor';
procedure dom_iter_children(it: Pdom_iter; parent: Pointer); cdecl; external LIBDGLIB_DLL name 'dom_iter_children';
procedure dom_iter_children_rev(it: Pdom_iter; parent: Pointer); cdecl; external LIBDGLIB_DLL name 'dom_iter_children_rev';
procedure dom_iter_siblings(it: Pdom_iter; node: Pointer; include_self: cint); cdecl; external LIBDGLIB_DLL name 'dom_iter_siblings';
function dom_iter_next(it: Pdom_iter): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_iter_next';
function dom_find(subtree_root: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_find';
function dom_find_child(parent: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_find_child';
function dom_find_sibling(node: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_find_sibling';
function dom_find_ancestor(node: Pointer; pred: dom_pred_fn; ctx: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dom_find_ancestor';
function dom_find_all(subtree_root: Pointer; pred: dom_pred_fn; ctx: Pointer; on_match: dom_visit_fn; visit_ctx: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dom_find_all';
function dom_traverse(subtree_root: Pointer; order: cint; visit: dom_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dom_traverse';
function dom_dumptofile(t: Pdom_tree; filename: PAnsiChar; wfilename: pcwchar; print_fn: dom_print_fn; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'dom_dumptofile';

{ --- digraph.h --- }
function dg_init(cmp: dg_cmp): Pdigraph; cdecl; external LIBDGLIB_DLL name 'dg_init';
procedure dg_clear(g: Pdigraph; free_v: dg_free; free_e: dg_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dg_clear';
procedure dg_kill(g: Pdigraph; free_v: dg_free; free_e: dg_free; user_ctx: Pointer = nil); cdecl; external LIBDGLIB_DLL name 'dg_kill';
function dg_newvertex(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_newvertex';
procedure dg_freevertex(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_freevertex';
procedure dg_freevertex_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_freevertex_cb';
function dg_newedge(size: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_newedge';
procedure dg_freeedge(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_freeedge';
procedure dg_freeedge_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_freeedge_cb';
function dg_add_vertex(g: Pdigraph; vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_add_vertex';
function dg_search(g: Pdigraph; key: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_search';
function dg_remove_vertex(g: Pdigraph; vdata: Pointer; free_e: dg_free; user_ctx: Pointer = nil): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_remove_vertex';
function dg_vertex_count(g: Pdigraph): size_t; cdecl; external LIBDGLIB_DLL name 'dg_vertex_count';
function dg_add_edge(g: Pdigraph; from_v: Pointer; to_v: Pointer; weight: cdouble; edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_add_edge';
function dg_find_edge(g: Pdigraph; from_v: Pointer; to_v: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_find_edge';
function dg_find_min_edge(g: Pdigraph; from_v: Pointer; to_v: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_find_min_edge';
function dg_remove_edge(g: Pdigraph; edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_remove_edge';
function dg_edge_count(g: Pdigraph): size_t; cdecl; external LIBDGLIB_DLL name 'dg_edge_count';
function dg_edge_weight(edata: Pointer): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_edge_weight';
procedure dg_set_edge_weight(edata: Pointer; weight: cdouble); cdecl; external LIBDGLIB_DLL name 'dg_set_edge_weight';
function dg_edge_from(edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_edge_from';
function dg_edge_to(edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_edge_to';
function dg_getfirst(g: Pdigraph): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_getfirst';
function dg_getlast(g: Pdigraph): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_getlast';
function dg_getnext(vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_getnext';
function dg_getprev(vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_getprev';
function dg_first_out(vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_first_out';
function dg_last_out(vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_last_out';
function dg_next_out(edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_next_out';
function dg_prev_out(edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_prev_out';
function dg_out_degree(vdata: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dg_out_degree';
function dg_first_in(vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_first_in';
function dg_last_in(vdata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_last_in';
function dg_next_in(edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_next_in';
function dg_prev_in(edata: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_prev_in';
function dg_in_degree(vdata: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dg_in_degree';
function dg_shortest_path(g: Pdigraph; start_v: Pointer; goal_v: Pointer; out_path: Pdg_path): cint; cdecl; external LIBDGLIB_DLL name 'dg_shortest_path';
procedure dg_path_free(path: Pdg_path); cdecl; external LIBDGLIB_DLL name 'dg_path_free';
function dg_tsp_solve(g: Pdigraph; waypoints: PPointer; count: size_t; mode: cint; out_result: Pdg_tsp_result): cint; cdecl; external LIBDGLIB_DLL name 'dg_tsp_solve';
procedure dg_tsp_free(res: Pdg_tsp_result); cdecl; external LIBDGLIB_DLL name 'dg_tsp_free';
function dg_dumptofile(g: Pdigraph; filename: PAnsiChar; wfilename: pcwchar; print_v: dg_print_fn; print_e: dg_print_fn; user_ctx: Pointer = nil): cint; cdecl; external LIBDGLIB_DLL name 'dg_dumptofile';

{ --- dgstr.h --- }
function dg_strend(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strend';
function dg_strend_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strend_w';
function dg_strnlen(s: PAnsiChar; maxlen: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_strnlen';
function dg_strnlen_w(s: pcwchar; maxlen: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_strnlen_w';
function dg_wcslen(s: pcwchar): size_t; cdecl; external LIBDGLIB_DLL name 'dg_wcslen';
function dg_wcscmp(a: pcwchar; b: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_wcscmp';
function dg_wcsncmp(a: pcwchar; b: pcwchar; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_wcsncmp';
function dg_wcschr(s: pcwchar; ch: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_wcschr';
function dg_wcsrchr(s: pcwchar; ch: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_wcsrchr';
function dg_wcsstr(haystack: pcwchar; needle: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_wcsstr';
function dg_strchrnul(s: PAnsiChar; ch: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strchrnul';
function dg_strchrnul_w(s: pcwchar; ch: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strchrnul_w';
function dg_stpcpy(dst: PAnsiChar; src: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_stpcpy';
function dg_stpcpy_w(dst: pcwchar; src: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_stpcpy_w';
function dg_stpncpy(dst: PAnsiChar; src: PAnsiChar; n: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_stpncpy';
function dg_stpncpy_w(dst: pcwchar; src: pcwchar; n: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_stpncpy_w';
function dg_strlcpy(dst: PAnsiChar; src: PAnsiChar; dst_size: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_strlcpy';
function dg_strlcpy_w(dst: pcwchar; src: pcwchar; dst_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_strlcpy_w';
function dg_strlcat(dst: PAnsiChar; src: PAnsiChar; dst_size: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_strlcat';
function dg_strlcat_w(dst: pcwchar; src: pcwchar; dst_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_strlcat_w';
function dg_strdup(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strdup';
function dg_strdup_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strdup_w';
function dg_strndup(s: PAnsiChar; n: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strndup';
function dg_strndup_w(s: pcwchar; n: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strndup_w';
function dg_memdup(src: Pointer; n: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_memdup';
procedure dg_strfree(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_strfree';
procedure dg_strfree_w(ptr: pcwchar); cdecl; external LIBDGLIB_DLL name 'dg_strfree_w';
function dg_strtok_r(str: PAnsiChar; delim: PAnsiChar; saveptr: ppcchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strtok_r';
function dg_strtok_r_w(str: pcwchar; delim: pcwchar; saveptr: ppcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strtok_r_w';
function dg_strtok(str: PAnsiChar; delim: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strtok';
function dg_strtok_w(str: pcwchar; delim: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strtok_w';
function dg_strsep(stringp: ppcchar; delim: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strsep';
function dg_strsep_w(stringp: ppcwchar; delim: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strsep_w';
function dg_strcasecmp(a: PAnsiChar; b: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_strcasecmp';
function dg_strcasecmp_w(a: pcwchar; b: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_strcasecmp_w';
function dg_strncasecmp(a: PAnsiChar; b: PAnsiChar; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_strncasecmp';
function dg_strncasecmp_w(a: pcwchar; b: pcwchar; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_strncasecmp_w';
function dg_strcasestr(haystack: PAnsiChar; needle: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strcasestr';
function dg_strcasestr_w(haystack: pcwchar; needle: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strcasestr_w';
function dg_strrstr(haystack: PAnsiChar; needle: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strrstr';
function dg_strrstr_w(haystack: pcwchar; needle: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strrstr_w';
function dg_strstartswith(s: PAnsiChar; prefix: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_strstartswith';
function dg_strstartswith_w(s: pcwchar; prefix: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_strstartswith_w';
function dg_strendswith(s: PAnsiChar; suffix: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_strendswith';
function dg_strendswith_w(s: pcwchar; suffix: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_strendswith_w';
function dg_memmem(haystack: Pointer; haystack_len: size_t; needle: Pointer; needle_len: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_memmem';
function dg_memrchr(buf: Pointer; c: cint; n: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_memrchr';
function dg_strlwr(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strlwr';
function dg_strlwr_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strlwr_w';
function dg_strupr(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strupr';
function dg_strupr_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strupr_w';
function dg_strrev(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strrev';
function dg_strrev_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strrev_w';
function dg_strtrim(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strtrim';
function dg_strtrim_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strtrim_w';
function dg_strtrimleft(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strtrimleft';
function dg_strtrimleft_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strtrimleft_w';
function dg_strtrimright(s: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strtrimright';
function dg_strtrimright_w(s: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strtrimright_w';
function dg_strleft_ip(s: PAnsiChar; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_ip';
function dg_strleft_ip_w(s: pcwchar; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_ip_w';
function dg_strright_ip(s: PAnsiChar; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strright_ip';
function dg_strright_ip_w(s: pcwchar; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strright_ip_w';
function dg_strmid_ip(s: PAnsiChar; start: size_t; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strmid_ip';
function dg_strmid_ip_w(s: pcwchar; start: size_t; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strmid_ip_w';
function dg_strinsert_ip(dst: PAnsiChar; dst_size: size_t; pos: size_t; ins: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strinsert_ip';
function dg_strinsert_ip_w(dst: pcwchar; dst_units: size_t; pos: size_t; ins: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strinsert_ip_w';
function dg_strerase_ip(s: PAnsiChar; pos: size_t; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strerase_ip';
function dg_strerase_ip_w(s: pcwchar; pos: size_t; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strerase_ip_w';
function dg_strleft(s: PAnsiChar; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strleft';
function dg_strleft_w(s: pcwchar; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_w';
function dg_strright(s: PAnsiChar; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strright';
function dg_strright_w(s: pcwchar; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strright_w';
function dg_strmid(s: PAnsiChar; start: size_t; count: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strmid';
function dg_strmid_w(s: pcwchar; start: size_t; count: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strmid_w';
function dg_strinsert(s: PAnsiChar; pos: size_t; ins: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strinsert';
function dg_strinsert_w(s: pcwchar; pos: size_t; ins: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strinsert_w';
function dg_strleft_justify_ip(dst: PAnsiChar; dst_size: size_t; spaces: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_justify_ip';
function dg_strleft_justify_ip_w(dst: pcwchar; dst_units: size_t; spaces: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_justify_ip_w';
function dg_strcenter_ip(dst: PAnsiChar; dst_size: size_t; spaces: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strcenter_ip';
function dg_strcenter_ip_w(dst: pcwchar; dst_units: size_t; spaces: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strcenter_ip_w';
function dg_strright_justify_ip(dst: PAnsiChar; dst_size: size_t; spaces: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strright_justify_ip';
function dg_strright_justify_ip_w(dst: pcwchar; dst_units: size_t; spaces: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strright_justify_ip_w';
function dg_strleft_justify(s: PAnsiChar; spaces: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_justify';
function dg_strleft_justify_w(s: pcwchar; spaces: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strleft_justify_w';
function dg_strcenter(s: PAnsiChar; spaces: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strcenter';
function dg_strcenter_w(s: pcwchar; spaces: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strcenter_w';
function dg_strright_justify(s: PAnsiChar; spaces: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_strright_justify';
function dg_strright_justify_w(s: pcwchar; spaces: size_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_strright_justify_w';

{ --- cconv.h --- }
function dg_cconv_parse_name(name_: PAnsiChar): cconv_encoding; cdecl; external LIBDGLIB_DLL name 'dg_cconv_parse_name';
function dg_cconv_encoding_name(enc: cconv_encoding): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_cconv_encoding_name';
function dg_cconv_nul_width(enc: cconv_encoding): size_t; cdecl; external LIBDGLIB_DLL name 'dg_cconv_nul_width';
function dg_cconv_detect_bom(buf: Pointer; byte_len: size_t; out_enc: Pcconv_encoding; out_bom_bytes: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_detect_bom';
function dg_cconv_write_bom(enc: cconv_encoding; dst: Pointer; dst_cap: size_t; out_written: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_write_bom';
function dg_cconv_decode_cp(enc: cconv_encoding; src: pcuchar; len: size_t; out_cp: pculong; out_consumed: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_decode_cp';
function dg_cconv_encode_cp(enc: cconv_encoding; cp: culong; dst: pcuchar; cap: size_t; out_written: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_encode_cp';
function dg_cconv_validate(enc: cconv_encoding; src: Pointer; src_bytes: size_t; out_cp_count: psize_t; out_err_offset: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_validate';
function dg_cconv_convert(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; dst_enc: cconv_encoding; dst: Pointer; dst_cap: size_t; out_bytes: psize_t; flags: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_convert';
function dg_cconv_to_sbuf(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; dst_enc: cconv_encoding; out_: Psbuf; flags: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_cconv_to_sbuf';
function dg_cconv_alloc_utf8(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_cconv_alloc_utf8';
function dg_cconv_alloc_utf16(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; out_units: psize_t; flags: cint): Pdg_cconv_u16; cdecl; external LIBDGLIB_DLL name 'dg_cconv_alloc_utf16';
function dg_cconv_alloc_utf32(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; out_units: psize_t; flags: cint): Pdg_cconv_u32; cdecl; external LIBDGLIB_DLL name 'dg_cconv_alloc_utf32';
function dg_cconv_alloc_cstr(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; dst_enc: cconv_encoding; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_cconv_alloc_cstr';
function dg_cconv_alloc_wchar(src_enc: cconv_encoding; src: Pointer; src_bytes: size_t; out_wchars: psize_t; flags: cint): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_cconv_alloc_wchar';
function dg_cconv_from_wchar_utf8(wstr: pcwchar; wlen: size_t; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_cconv_from_wchar_utf8';
procedure dg_cconv_free(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_cconv_free';
function dg_utf8_toutf16(utf8: PAnsiChar; utf8_len: size_t; out_units: psize_t; flags: cint): Pdg_cconv_u16; cdecl; external LIBDGLIB_DLL name 'dg_utf8_toutf16';
function dg_utf16_toutf8(utf16: Pdg_cconv_u16; utf16_units: size_t; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_utf16_toutf8';
function dg_utf8_toutf32(utf8: PAnsiChar; utf8_len: size_t; out_units: psize_t; flags: cint): Pdg_cconv_u32; cdecl; external LIBDGLIB_DLL name 'dg_utf8_toutf32';
function dg_utf32_toutf8(utf32: Pdg_cconv_u32; utf32_units: size_t; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_utf32_toutf8';
function dg_utf8_toansi(utf8: PAnsiChar; utf8_len: size_t; ansi_enc: cconv_encoding; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_utf8_toansi';
function dg_ansi_toutf8(ansi: PAnsiChar; ansi_len: size_t; ansi_enc: cconv_encoding; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_ansi_toutf8';
function dg_utf16_toansi(utf16: Pdg_cconv_u16; utf16_units: size_t; ansi_enc: cconv_encoding; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_utf16_toansi';
function dg_ansi_toutf16(ansi: PAnsiChar; ansi_len: size_t; ansi_enc: cconv_encoding; out_units: psize_t; flags: cint): Pdg_cconv_u16; cdecl; external LIBDGLIB_DLL name 'dg_ansi_toutf16';
function dg_utf8_towchar(utf8: PAnsiChar; utf8_len: size_t; out_wchars: psize_t; flags: cint): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_utf8_towchar';
function dg_wchar_toutf8(wstr: pcwchar; wlen: size_t; out_len: psize_t; flags: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_wchar_toutf8';

{ --- dgfilemap.h --- }
function dg_mopen(path: PAnsiChar): Pdg_filemap; cdecl; external LIBDGLIB_DLL name 'dg_mopen';
function dg_mopen_w(path: pcwchar): Pdg_filemap; cdecl; external LIBDGLIB_DLL name 'dg_mopen_w';
function dg_mopen_mem(buf: Pointer; len: size_t): Pdg_filemap; cdecl; external LIBDGLIB_DLL name 'dg_mopen_mem';
procedure dg_mclose(fm: Pdg_filemap); cdecl; external LIBDGLIB_DLL name 'dg_mclose';
function dg_mseek(fm: Pdg_filemap; offset: dg_s64; whence: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_mseek';
function dg_mskip(fm: Pdg_filemap; bytes: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_mskip';
procedure dg_mrewind(fm: Pdg_filemap); cdecl; external LIBDGLIB_DLL name 'dg_mrewind';
function dg_mtell(fm: Pdg_filemap): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mtell';
function dg_msize(fm: Pdg_filemap): size_t; cdecl; external LIBDGLIB_DLL name 'dg_msize';
function dg_mremaining(fm: Pdg_filemap): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mremaining';
function dg_meof(fm: Pdg_filemap): cint; cdecl; external LIBDGLIB_DLL name 'dg_meof';
function dg_mdata(fm: Pdg_filemap): pcuchar; cdecl; external LIBDGLIB_DLL name 'dg_mdata';
function dg_mptr(fm: Pdg_filemap): pcuchar; cdecl; external LIBDGLIB_DLL name 'dg_mptr';
procedure dg_mset_endian(fm: Pdg_filemap; endian: cint); cdecl; external LIBDGLIB_DLL name 'dg_mset_endian';
function dg_mget_endian(fm: Pdg_filemap): cint; cdecl; external LIBDGLIB_DLL name 'dg_mget_endian';
function dg_mread(fm: Pdg_filemap; dst: Pointer; len: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mread';
function dg_mread_exact(fm: Pdg_filemap; dst: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_mread_exact';
function dg_mview(fm: Pdg_filemap; len: size_t): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_mview';
function dg_mpeek1(fm: Pdg_filemap; out_: Pdg_u8): cint; cdecl; external LIBDGLIB_DLL name 'dg_mpeek1';
function dg_mget1(fm: Pdg_filemap; out_: Pdg_u8): cint; cdecl; external LIBDGLIB_DLL name 'dg_mget1';
function dg_mget2(fm: Pdg_filemap; out_: Pdg_u16): cint; cdecl; external LIBDGLIB_DLL name 'dg_mget2';
function dg_mget4(fm: Pdg_filemap; out_: Pdg_u32): cint; cdecl; external LIBDGLIB_DLL name 'dg_mget4';
function dg_mget8(fm: Pdg_filemap; out_: Pdg_u64): cint; cdecl; external LIBDGLIB_DLL name 'dg_mget8';
function dg_mgetfloat(fm: Pdg_filemap; out_: pcfloat): cint; cdecl; external LIBDGLIB_DLL name 'dg_mgetfloat';
function dg_mgetdouble(fm: Pdg_filemap; out_: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mgetdouble';
function dg_mgetcstr(fm: Pdg_filemap; out_len: psize_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_mgetcstr';

{ --- dgmapline.h --- }
function dg_mapfile_open(path: PAnsiChar): Pdg_mapfile; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_open';
function dg_mapfile_open_w(path: pcwchar): Pdg_mapfile; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_open_w';
function dg_mapfile_from_mem(buf: Pointer; len: size_t): Pdg_mapfile; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_from_mem';
procedure dg_mapfile_close(mf: Pdg_mapfile); cdecl; external LIBDGLIB_DLL name 'dg_mapfile_close';
procedure dg_mapfile_rewind(mf: Pdg_mapfile); cdecl; external LIBDGLIB_DLL name 'dg_mapfile_rewind';
function dg_mapfile_size(mf: Pdg_mapfile): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_size';
function dg_mapfile_tell(mf: Pdg_mapfile): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_tell';
function dg_mapfile_eof(mf: Pdg_mapfile): cint; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_eof';
function dg_mapfile_next_slice(mf: Pdg_mapfile; out_len: psize_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_mapfile_next_slice';
function dg_mapline(lineptr: ppcchar; n: psize_t; mf: Pdg_mapfile): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_mapline';
function dg_mapline_to_sbuf(out_: Psbuf; mf: Pdg_mapfile): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_mapline_to_sbuf';
function dg_mapline_w(lineptr: ppcwchar; n: psize_t; mf: Pdg_mapfile): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_mapline_w';
procedure dg_mapline_free(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_mapline_free';

{ --- dggetline.h --- }
procedure dg_getline_free(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_getline_free';

{ --- dgdatetime.h --- }
function dg_dt_is_leap_year(year: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_is_leap_year';
function dg_dt_is_leap_year_julian(year: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_is_leap_year_julian';
function dg_dt_days_in_month(year: cint; month: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_in_month';
function dg_dt_days_in_year(year: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_in_year';
function dg_dt_is_valid_date(year: cint; month: cint; day: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_is_valid_date';
function dg_dt_is_valid_time(hour: cint; minute: cint; second: cint; ms: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_is_valid_time';
function dg_dt_is_valid_datetime(year: cint; month: cint; day: cint; hour: cint; minute: cint; second: cint; ms: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_is_valid_datetime';
function dg_dt_encode_date(year: cint; month: cint; day: cint; out_: Pdg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_encode_date';
function dg_dt_encode_time(hour: cint; minute: cint; second: cint; ms: cint; out_: Pdg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_encode_time';
function dg_dt_encode_datetime(year: cint; month: cint; day: cint; hour: cint; minute: cint; second: cint; ms: cint; out_: Pdg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_encode_datetime';
procedure dg_dt_decode_date(dt: dg_datetime; year: pcint; month: pcint; day: pcint); cdecl; external LIBDGLIB_DLL name 'dg_dt_decode_date';
procedure dg_dt_decode_time(dt: dg_datetime; hour: pcint; minute: pcint; second: pcint; ms: pcint); cdecl; external LIBDGLIB_DLL name 'dg_dt_decode_time';
procedure dg_dt_decode(dt: dg_datetime; out_: Pdg_dt_parts); cdecl; external LIBDGLIB_DLL name 'dg_dt_decode';
function dg_dt_now_utc: dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_now_utc';
function dg_dt_now_local: dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_now_local';
function dg_dt_today: dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_today';
function dg_dt_from_unix(unix_sec: cdouble): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_from_unix';
function dg_dt_to_unix(dt: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_to_unix';
function dg_dt_from_unix_ms(unix_ms: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_from_unix_ms';
function dg_dt_to_unix_ms(dt: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_to_unix_ms';
function dg_dt_from_tm(tm_val: Pdg_tm; ms: cint; out_: Pdg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_from_tm';
function dg_dt_to_tm(dt: dg_datetime; out_tm: Pdg_tm): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_to_tm';
function dg_dt_from_time_t(t: ctime_t): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_from_time_t';
function dg_dt_to_time_t(dt: dg_datetime): ctime_t; cdecl; external LIBDGLIB_DLL name 'dg_dt_to_time_t';
function dg_dt_tick_count64: dg_dt_u64; cdecl; external LIBDGLIB_DLL name 'dg_dt_tick_count64';
function dg_dt_tick_us64: dg_dt_u64; cdecl; external LIBDGLIB_DLL name 'dg_dt_tick_us64';
function dg_dt_to_julian_day(dt: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_to_julian_day';
function dg_dt_from_julian_day(jd: cdouble): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_from_julian_day';
function dg_dt_to_mjd(dt: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_to_mjd';
function dg_dt_from_mjd(mjd: cdouble): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_from_mjd';
function dg_dt_encode_julian_cal(year: cint; month: cint; day: cint; out_: Pdg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_encode_julian_cal';
procedure dg_dt_decode_julian_cal(dt: dg_datetime; year: pcint; month: pcint; day: pcint); cdecl; external LIBDGLIB_DLL name 'dg_dt_decode_julian_cal';
function dg_dt_day_of_week(dt: dg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_day_of_week';
function dg_dt_iso_day_of_week(dt: dg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_iso_day_of_week';
function dg_dt_day_of_year(dt: dg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_day_of_year';
procedure dg_dt_iso_week(dt: dg_datetime; out_iso_year: pcint; out_iso_week: pcint; out_iso_dow: pcint); cdecl; external LIBDGLIB_DLL name 'dg_dt_iso_week';
function dg_dt_date_of(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_date_of';
function dg_dt_time_of(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_time_of';
function dg_dt_start_of_day(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_start_of_day';
function dg_dt_end_of_day(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_end_of_day';
function dg_dt_start_of_month(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_start_of_month';
function dg_dt_end_of_month(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_end_of_month';
function dg_dt_start_of_year(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_start_of_year';
function dg_dt_end_of_year(dt: dg_datetime): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_end_of_year';
function dg_dt_compare(a: dg_datetime; b: dg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_compare';
function dg_dt_compare_date(a: dg_datetime; b: dg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_compare_date';
function dg_dt_same_day(a: dg_datetime; b: dg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_same_day';
function dg_dt_inc_year(dt: dg_datetime; years: cint): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_year';
function dg_dt_inc_month(dt: dg_datetime; months: cint): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_month';
function dg_dt_inc_week(dt: dg_datetime; weeks: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_week';
function dg_dt_inc_day(dt: dg_datetime; days: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_day';
function dg_dt_inc_hour(dt: dg_datetime; hours: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_hour';
function dg_dt_inc_minute(dt: dg_datetime; minutes: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_minute';
function dg_dt_inc_second(dt: dg_datetime; seconds: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_second';
function dg_dt_inc_ms(dt: dg_datetime; ms: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_inc_ms';
function dg_dt_offset(dt: dg_datetime; years: cint; months: cint; days: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset';
function dg_dt_offset_full(dt: dg_datetime; years: cint; months: cint; days: dg_dt_i64; hours: dg_dt_i64; minutes: dg_dt_i64; seconds: dg_dt_i64; ms: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset_full';
function dg_dt_offset_days(dt: dg_datetime; days: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset_days';
function dg_dt_offset_months(dt: dg_datetime; months: cint): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset_months';
function dg_dt_offset_years(dt: dg_datetime; years: cint): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset_years';
function dg_dt_offset_now(years: cint; months: cint; days: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset_now';
function dg_dt_offset_utc_now(years: cint; months: cint; days: dg_dt_i64): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_offset_utc_now';
function dg_dt_years_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_years_between';
function dg_dt_months_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_months_between';
function dg_dt_weeks_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_weeks_between';
function dg_dt_days_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_between';
function dg_dt_hours_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_hours_between';
function dg_dt_minutes_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_minutes_between';
function dg_dt_seconds_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_seconds_between';
function dg_dt_ms_between(a: dg_datetime; b: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_ms_between';
function dg_dt_year_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_year_span';
function dg_dt_month_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_month_span';
function dg_dt_week_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_week_span';
function dg_dt_day_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_day_span';
function dg_dt_hour_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_hour_span';
function dg_dt_minute_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_minute_span';
function dg_dt_second_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_second_span';
function dg_dt_ms_span(a: dg_datetime; b: dg_datetime): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_dt_ms_span';
function dg_dt_days_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_to';
function dg_dt_days_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_since';
function dg_dt_ms_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_ms_to';
function dg_dt_ms_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_ms_since';
function dg_dt_years_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_years_to';
function dg_dt_years_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_years_since';
function dg_dt_months_to(from: dg_datetime; to_: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_months_to';
function dg_dt_months_since(past: dg_datetime; ref: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_months_since';
function dg_dt_days_to_now(target: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_to_now';
function dg_dt_days_since_now(past: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_days_since_now';
function dg_dt_years_to_now(target: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_years_to_now';
function dg_dt_years_since_now(past: dg_datetime): dg_dt_i64; cdecl; external LIBDGLIB_DLL name 'dg_dt_years_since_now';
function dg_dt_easter(year: cint): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_easter';
function dg_dt_easter_orthodox(year: cint): dg_datetime; cdecl; external LIBDGLIB_DLL name 'dg_dt_easter_orthodox';
function dg_dt_moon_phase(dt: dg_datetime; out_: Pdg_moon_info): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_moon_phase';
function dg_dt_moon_phase_name(phase_id: cint): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_dt_moon_phase_name';
function dg_dt_format_iso(dt: dg_datetime; buf: PAnsiChar; cap: size_t; include_ms: cint): size_t; cdecl; external LIBDGLIB_DLL name 'dg_dt_format_iso';
function dg_dt_parse_iso(str: PAnsiChar; out_: Pdg_datetime): cint; cdecl; external LIBDGLIB_DLL name 'dg_dt_parse_iso';

{ --- dgpath.h --- }
function dg_path_combine(p1: PAnsiChar; p2: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_combine';
function dg_path_get_dir(path: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_dir';
function dg_path_get_filename(path: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_filename';
function dg_path_get_stem(path: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_stem';
function dg_path_get_ext(path: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_ext';
function dg_path_change_ext(path: PAnsiChar; new_ext: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_change_ext';
function dg_path_has_trailing_sep(path: PAnsiChar; sep: cchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_has_trailing_sep';
function dg_path_add_trailing_sep(path: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_add_trailing_sep';
function dg_path_remove_trailing_sep(path: PAnsiChar; sep: cchar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_remove_trailing_sep';
function dg_path_is_absolute(path: PAnsiChar; sep: cchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_is_absolute';
function dg_path_is_unc(path: PAnsiChar; sep: cchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_is_unc';
function dg_path_combine_buf(p1: PAnsiChar; p2: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_combine_buf';
function dg_path_get_dir_buf(path: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_dir_buf';
function dg_path_get_filename_buf(path: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_filename_buf';
function dg_path_get_stem_buf(path: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_stem_buf';
function dg_path_get_ext_buf(path: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_ext_buf';
function dg_path_change_ext_buf(path: PAnsiChar; new_ext: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_change_ext_buf';
function dg_path_add_trailing_sep_buf(path: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_add_trailing_sep_buf';
function dg_path_remove_trailing_sep_buf(path: PAnsiChar; sep: cchar; out_: PAnsiChar; out_cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_remove_trailing_sep_buf';
function dg_path_combine_w(p1: pcwchar; p2: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_combine_w';
function dg_path_get_dir_w(path: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_dir_w';
function dg_path_get_filename_w(path: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_filename_w';
function dg_path_get_stem_w(path: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_stem_w';
function dg_path_get_ext_w(path: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_ext_w';
function dg_path_change_ext_w(path: pcwchar; new_ext: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_change_ext_w';
function dg_path_has_trailing_sep_w(path: pcwchar; sep: cwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_has_trailing_sep_w';
function dg_path_add_trailing_sep_w(path: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_add_trailing_sep_w';
function dg_path_remove_trailing_sep_w(path: pcwchar; sep: cwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_remove_trailing_sep_w';
function dg_path_is_absolute_w(path: pcwchar; sep: cwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_is_absolute_w';
function dg_path_is_unc_w(path: pcwchar; sep: cwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_is_unc_w';
function dg_path_to_extended_w(path: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_to_extended_w';
function dg_path_from_extended_w(path: pcwchar): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_from_extended_w';
function dg_path_combine_buf_w(p1: pcwchar; p2: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_combine_buf_w';
function dg_path_get_dir_buf_w(path: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_dir_buf_w';
function dg_path_get_filename_buf_w(path: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_filename_buf_w';
function dg_path_get_stem_buf_w(path: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_stem_buf_w';
function dg_path_get_ext_buf_w(path: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_get_ext_buf_w';
function dg_path_change_ext_buf_w(path: pcwchar; new_ext: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_change_ext_buf_w';
function dg_path_add_trailing_sep_buf_w(path: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_add_trailing_sep_buf_w';
function dg_path_remove_trailing_sep_buf_w(path: pcwchar; sep: cwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_remove_trailing_sep_buf_w';
function dg_path_from_extended_buf_w(path: pcwchar; out_: pcwchar; out_units: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_path_from_extended_buf_w';
function dg_path_exists(path: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_exists';
function dg_path_exists_w(path: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_exists_w';
function dg_path_file_exists(path: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_file_exists';
function dg_path_file_exists_w(path: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_file_exists_w';
function dg_path_dir_exists(path: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_dir_exists';
function dg_path_dir_exists_w(path: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_dir_exists_w';
function dg_path_mkdir(path: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_mkdir';
function dg_path_mkdir_w(path: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_mkdir_w';
function dg_path_mkdir_p(path: PAnsiChar; sep: cchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_mkdir_p';
function dg_path_mkdir_p_w(path: pcwchar; sep: cwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_mkdir_p_w';
function dg_path_rmdir(path: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_rmdir';
function dg_path_rmdir_w(path: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_rmdir_w';
function dg_path_rmdir_r(path: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_rmdir_r';
function dg_path_rmdir_r_w(path: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_path_rmdir_r_w';
function dg_path_get_user_dir(folder: dg_path_folder): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_user_dir';
function dg_path_get_user_dir_w(folder: dg_path_folder): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_user_dir_w';
function dg_path_get_current_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_current_dir';
function dg_path_get_current_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_current_dir_w';
function dg_path_get_home_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_home_dir';
function dg_path_get_home_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_home_dir_w';
function dg_path_get_downloads_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_downloads_dir';
function dg_path_get_downloads_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_downloads_dir_w';
function dg_path_get_documents_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_documents_dir';
function dg_path_get_documents_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_documents_dir_w';
function dg_path_get_pictures_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_pictures_dir';
function dg_path_get_pictures_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_pictures_dir_w';
function dg_path_get_desktop_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_desktop_dir';
function dg_path_get_desktop_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_desktop_dir_w';
function dg_path_get_music_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_music_dir';
function dg_path_get_music_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_music_dir_w';
function dg_path_get_videos_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_videos_dir';
function dg_path_get_videos_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_videos_dir_w';
function dg_path_get_config_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_config_dir';
function dg_path_get_config_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_config_dir_w';
function dg_path_get_cache_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_cache_dir';
function dg_path_get_cache_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_cache_dir_w';
function dg_path_get_data_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_data_dir';
function dg_path_get_data_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_data_dir_w';
function dg_path_get_temp_dir: PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_temp_dir';
function dg_path_get_temp_dir_w: pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_path_get_temp_dir_w';

{ --- dgmem.h --- }
function dg_mem_page_size: size_t; cdecl; external LIBDGLIB_DLL name 'dg_mem_page_size';
function dg_mem_get_info(info: Pdg_mem_info): cint; cdecl; external LIBDGLIB_DLL name 'dg_mem_get_info';
function dg_mem_avail_phys64: dg_mem_u64; cdecl; external LIBDGLIB_DLL name 'dg_mem_avail_phys64';
function dg_mem_total_phys64: dg_mem_u64; cdecl; external LIBDGLIB_DLL name 'dg_mem_total_phys64';
function dg_mem_avail_phys: size_t; cdecl; external LIBDGLIB_DLL name 'dg_mem_avail_phys';
function dg_mem_total_phys: size_t; cdecl; external LIBDGLIB_DLL name 'dg_mem_total_phys';
function dg_mem_compact_heap: cint; cdecl; external LIBDGLIB_DLL name 'dg_mem_compact_heap';
function dg_defrag(amount_to_defrag: size_t; cur_avail: size_t; max_avail: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_defrag';

{ --- dggetopt.h --- }
function dg_getopt_global_state: Pdg_getopt_data; cdecl; external LIBDGLIB_DLL name 'dg_getopt_global_state';
function dg_getopt_global_state_w: Pdg_getopt_data_w; cdecl; external LIBDGLIB_DLL name 'dg_getopt_global_state_w';
procedure dg_getopt_init(d: Pdg_getopt_data); cdecl; external LIBDGLIB_DLL name 'dg_getopt_init';
procedure dg_getopt_init_w(d: Pdg_getopt_data_w); cdecl; external LIBDGLIB_DLL name 'dg_getopt_init_w';
function dg_getopt(argc: cint; argv: ppcchar; optstring: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt';
function dg_getopt_long(argc: cint; argv: ppcchar; optstring: PAnsiChar; longopts: Pdgoption; longindex: pcint): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long';
function dg_getopt_long_only(argc: cint; argv: ppcchar; optstring: PAnsiChar; longopts: Pdgoption; longindex: pcint): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_only';
function dg_getopt_r(argc: cint; argv: ppcchar; optstring: PAnsiChar; d: Pdg_getopt_data): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_r';
function dg_getopt_long_r(argc: cint; argv: ppcchar; optstring: PAnsiChar; longopts: Pdgoption; longindex: pcint; d: Pdg_getopt_data): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_r';
function dg_getopt_long_only_r(argc: cint; argv: ppcchar; optstring: PAnsiChar; longopts: Pdgoption; longindex: pcint; d: Pdg_getopt_data): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_only_r';
function dg_getopt_w(argc: cint; argv: ppcwchar; optstring: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_w';
function dg_getopt_long_w(argc: cint; argv: ppcwchar; optstring: pcwchar; longopts: Pdgoption_w; longindex: pcint): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_w';
function dg_getopt_long_only_w(argc: cint; argv: ppcwchar; optstring: pcwchar; longopts: Pdgoption_w; longindex: pcint): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_only_w';
function dg_getopt_r_w(argc: cint; argv: ppcwchar; optstring: pcwchar; d: Pdg_getopt_data_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_r_w';
function dg_getopt_long_r_w(argc: cint; argv: ppcwchar; optstring: pcwchar; longopts: Pdgoption_w; longindex: pcint; d: Pdg_getopt_data_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_r_w';
function dg_getopt_long_only_r_w(argc: cint; argv: ppcwchar; optstring: pcwchar; longopts: Pdgoption_w; longindex: pcint; d: Pdg_getopt_data_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_getopt_long_only_r_w';
function dg_getopt_format_help_w(buf: pcwchar; cap: size_t; prog_name: pcwchar; usage_suffix: pcwchar; longopts: Pdgoption_w): size_t; cdecl; external LIBDGLIB_DLL name 'dg_getopt_format_help_w';

{ --- dgfft.h --- }
function dg_complex_make(re: cdouble; im: cdouble): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_make';
function dg_complex_from_polar(mag: cdouble; phase_rad: cdouble): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_from_polar';
function dg_complex_add(a: dg_complex; b: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_add';
function dg_complex_sub(a: dg_complex; b: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_sub';
function dg_complex_mul(a: dg_complex; b: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_mul';
function dg_complex_div(a: dg_complex; b: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_div';
function dg_complex_div_safe(a: dg_complex; b: dg_complex; out_: Pdg_complex): cint; cdecl; external LIBDGLIB_DLL name 'dg_complex_div_safe';
function dg_complex_scale(a: dg_complex; s: cdouble): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_scale';
function dg_complex_neg(a: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_neg';
function dg_complex_conj(a: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_conj';
function dg_complex_abs(a: dg_complex): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_complex_abs';
function dg_complex_norm(a: dg_complex): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_complex_norm';
function dg_complex_arg(a: dg_complex): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_complex_arg';
function dg_complex_sqrt(a: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_sqrt';
function dg_complex_exp(a: dg_complex): dg_complex; cdecl; external LIBDGLIB_DLL name 'dg_complex_exp';
function dg_complex_eq(a: dg_complex; b: dg_complex; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_complex_eq';
function dg_fft_is_pow2(n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_is_pow2';
function dg_fft_next_pow2(n: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_fft_next_pow2';
function dg_fft_plan_create(n: size_t): Pdg_fft_plan; cdecl; external LIBDGLIB_DLL name 'dg_fft_plan_create';
procedure dg_fft_plan_destroy(plan: Pdg_fft_plan); cdecl; external LIBDGLIB_DLL name 'dg_fft_plan_destroy';
function dg_fft_plan_size(plan: Pdg_fft_plan): size_t; cdecl; external LIBDGLIB_DLL name 'dg_fft_plan_size';
function dg_fft_exec(plan: Pdg_fft_plan; in_: Pdg_complex; out_: Pdg_complex; dir: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_exec';
function dg_fft(data: Pdg_complex; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft';
function dg_ifft(data: Pdg_complex; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_ifft';
function dg_fft_real(in_: pcdouble; out_: Pdg_complex; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_real';
function dg_ifft_real(in_: Pdg_complex; out_: pcdouble; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_ifft_real';
function dg_fft_magnitude(spec: Pdg_complex; out_mag: pcdouble; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_magnitude';
function dg_fft_power(spec: Pdg_complex; out_pow: pcdouble; n: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_power';
function dg_fft_apply_window(samples: pcdouble; n: size_t; window_type: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_apply_window';
function dg_fft_convolve(a: pcdouble; na: size_t; b: pcdouble; nb: size_t; out_: pcdouble; out_len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_fft_convolve';

{ --- dgmatrix.h --- }
procedure dg_matrix_pool_shutdown; cdecl; external LIBDGLIB_DLL name 'dg_matrix_pool_shutdown';
function dg_mat2d_init(rows: size_t; cols: size_t; storage: dg_mat_storage): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_init';
function dg_mat2d_init_pooled(rows: size_t; cols: size_t; storage: dg_mat_storage): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_init_pooled';
function dg_mat2d_use_pool(m: Pdg_mat2d; use_pool: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_use_pool';
function dg_mat2d_is_pooled(m: Pdg_mat2d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_pooled';
procedure dg_mat2d_kill(m: Pdg_mat2d); cdecl; external LIBDGLIB_DLL name 'dg_mat2d_kill';
function dg_mat2d_clone(src: Pdg_mat2d): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_clone';
function dg_mat2d_from_array(rows: size_t; cols: size_t; values: pcdouble; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_from_array';
function dg_mat2d_null(rows: size_t; cols: size_t; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_null';
function dg_mat2d_identity(n: size_t; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_identity';
function dg_mat2d_scalar(n: size_t; value: cdouble; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_scalar';
function dg_mat2d_diagonal(diag_vals: pcdouble; n: size_t; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_diagonal';
function dg_mat2d_upper_tri(rows: size_t; cols: size_t; values: pcdouble; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_upper_tri';
function dg_mat2d_lower_tri(rows: size_t; cols: size_t; values: pcdouble; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_lower_tri';
function dg_mat2d_symmetric(n: size_t; values: pcdouble; from_upper: cint; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_symmetric';
function dg_mat2d_antisymmetric(n: size_t; values: pcdouble; from_upper: cint; storage: dg_mat_storage; pooled: cint): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_antisymmetric';
function dg_mat2d_rows(m: Pdg_mat2d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_rows';
function dg_mat2d_cols(m: Pdg_mat2d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_cols';
function dg_mat2d_nnz(m: Pdg_mat2d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_nnz';
function dg_mat2d_density(m: Pdg_mat2d): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_density';
function dg_mat2d_is_sparse(m: Pdg_mat2d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_sparse';
function dg_mat2d_is_dense(m: Pdg_mat2d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_dense';
function dg_mat2d_data(m: Pdg_mat2d): pcdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_data';
function dg_mat2d_get(m: Pdg_mat2d; row: size_t; col: size_t): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_get';
function dg_mat2d_set(m: Pdg_mat2d; row: size_t; col: size_t; val: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_set';
procedure dg_mat2d_clear(m: Pdg_mat2d); cdecl; external LIBDGLIB_DLL name 'dg_mat2d_clear';
function dg_mat2d_fill(m: Pdg_mat2d; val: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_fill';
function dg_mat2d_to_sparse(m: Pdg_mat2d; eps: cdouble): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_to_sparse';
function dg_mat2d_to_dense(m: Pdg_mat2d): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_to_dense';
function dg_mat2d_bsearch_row(m: Pdg_mat2d; row: size_t; target: cdouble; eps: cdouble; out_col: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_bsearch_row';
function dg_mat2d_is_square(m: Pdg_mat2d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_square';
function dg_mat2d_is_null(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_null';
function dg_mat2d_is_diagonal(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_diagonal';
function dg_mat2d_is_scalar(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_scalar';
function dg_mat2d_is_identity(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_identity';
function dg_mat2d_is_upper_tri(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_upper_tri';
function dg_mat2d_is_lower_tri(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_lower_tri';
function dg_mat2d_is_staircase(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_staircase';
function dg_mat2d_is_symmetric(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_symmetric';
function dg_mat2d_is_antisymmetric(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_antisymmetric';
function dg_mat2d_is_transpose_of(a: Pdg_mat2d; b: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_transpose_of';
function dg_mat2d_is_invertible(m: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_is_invertible';
function dg_mat2d_classify(m: Pdg_mat2d; eps: cdouble): cuint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_classify';
function dg_mat2d_add(a: Pdg_mat2d; b: Pdg_mat2d): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_add';
function dg_mat2d_sub(a: Pdg_mat2d; b: Pdg_mat2d): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_sub';
function dg_mat2d_scale(m: Pdg_mat2d; s: cdouble): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_scale';
procedure dg_mat2d_scale_inplace(m: Pdg_mat2d; s: cdouble); cdecl; external LIBDGLIB_DLL name 'dg_mat2d_scale_inplace';
function dg_mat2d_mul(a: Pdg_mat2d; b: Pdg_mat2d): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_mul';
function dg_mat2d_mul_vec(m: Pdg_mat2d; vec: pcdouble; out_vec: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_mul_vec';
function dg_mat2d_transpose(m: Pdg_mat2d): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_transpose';
function dg_mat2d_transpose_inplace(m: Pdg_mat2d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_transpose_inplace';
function dg_mat2d_trace(m: Pdg_mat2d): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_trace';
function dg_mat2d_frobenius_norm(m: Pdg_mat2d): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_frobenius_norm';
function dg_mat2d_det(m: Pdg_mat2d; eps: cdouble; out_det: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_det';
function dg_mat2d_inverse(m: Pdg_mat2d; eps: cdouble): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_inverse';
function dg_mat2d_solve(a: Pdg_mat2d; b: pcdouble; x_out: pcdouble; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_solve';
function dg_mat2d_to_staircase(m: Pdg_mat2d; eps: cdouble): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_to_staircase';
function dg_mat2d_rank(m: Pdg_mat2d; eps: cdouble): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_rank';
function dg_mat2d_equals(a: Pdg_mat2d; b: Pdg_mat2d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat2d_equals';
function dg_mat3d_init(depth: size_t; rows: size_t; cols: size_t; storage: dg_mat_storage): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_init';
function dg_mat3d_init_pooled(depth: size_t; rows: size_t; cols: size_t; storage: dg_mat_storage): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_init_pooled';
function dg_mat3d_use_pool(m: Pdg_mat3d; use_pool: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_use_pool';
function dg_mat3d_is_pooled(m: Pdg_mat3d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_pooled';
procedure dg_mat3d_kill(m: Pdg_mat3d); cdecl; external LIBDGLIB_DLL name 'dg_mat3d_kill';
function dg_mat3d_clone(src: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_clone';
function dg_mat3d_from_array(depth: size_t; rows: size_t; cols: size_t; values: pcdouble; storage: dg_mat_storage; pooled: cint): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_from_array';
function dg_mat3d_null(depth: size_t; rows: size_t; cols: size_t; storage: dg_mat_storage; pooled: cint): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_null';
function dg_mat3d_identity(depth: size_t; n: size_t; storage: dg_mat_storage; pooled: cint): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_identity';
function dg_mat3d_scalar(depth: size_t; n: size_t; value: cdouble; storage: dg_mat_storage; pooled: cint): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_scalar';
function dg_mat3d_diagonal(depth: size_t; diag_vals: pcdouble; n: size_t; storage: dg_mat_storage; pooled: cint): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_diagonal';
function dg_mat3d_depth(m: Pdg_mat3d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_depth';
function dg_mat3d_rows(m: Pdg_mat3d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_rows';
function dg_mat3d_cols(m: Pdg_mat3d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_cols';
function dg_mat3d_nnz(m: Pdg_mat3d): size_t; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_nnz';
function dg_mat3d_density(m: Pdg_mat3d): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_density';
function dg_mat3d_is_sparse(m: Pdg_mat3d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_sparse';
function dg_mat3d_is_dense(m: Pdg_mat3d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_dense';
function dg_mat3d_data(m: Pdg_mat3d): pcdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_data';
function dg_mat3d_get(m: Pdg_mat3d; z: size_t; row: size_t; col: size_t): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_get';
function dg_mat3d_set(m: Pdg_mat3d; z: size_t; row: size_t; col: size_t; val: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_set';
procedure dg_mat3d_clear(m: Pdg_mat3d); cdecl; external LIBDGLIB_DLL name 'dg_mat3d_clear';
function dg_mat3d_fill(m: Pdg_mat3d; val: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_fill';
function dg_mat3d_to_sparse(m: Pdg_mat3d; eps: cdouble): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_to_sparse';
function dg_mat3d_to_dense(m: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_to_dense';
function dg_mat3d_bsearch_row(m: Pdg_mat3d; z: size_t; row: size_t; target: cdouble; eps: cdouble; out_col: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_bsearch_row';
function dg_mat3d_extract_slice(m: Pdg_mat3d; z: size_t): Pdg_mat2d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_extract_slice';
function dg_mat3d_set_slice(m: Pdg_mat3d; z: size_t; slice: Pdg_mat2d): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_set_slice';
function dg_mat3d_add(a: Pdg_mat3d; b: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_add';
function dg_mat3d_sub(a: Pdg_mat3d; b: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_sub';
function dg_mat3d_hadamard(a: Pdg_mat3d; b: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_hadamard';
function dg_mat3d_scale(m: Pdg_mat3d; s: cdouble): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_scale';
procedure dg_mat3d_scale_inplace(m: Pdg_mat3d; s: cdouble); cdecl; external LIBDGLIB_DLL name 'dg_mat3d_scale_inplace';
function dg_mat3d_batch_mul(a: Pdg_mat3d; b: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_batch_mul';
function dg_mat3d_transpose_slices(m: Pdg_mat3d): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_transpose_slices';
function dg_mat3d_permute(m: Pdg_mat3d; axis0: cint; axis1: cint; axis2: cint): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_permute';
function dg_mat3d_inverse_slices(m: Pdg_mat3d; eps: cdouble): Pdg_mat3d; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_inverse_slices';
function dg_mat3d_frobenius_norm(m: Pdg_mat3d): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_frobenius_norm';
function dg_mat3d_equals(a: Pdg_mat3d; b: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_equals';
function dg_mat3d_classify(m: Pdg_mat3d; eps: cdouble): cuint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_classify';
function dg_mat3d_is_null(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_null';
function dg_mat3d_is_diagonal(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_diagonal';
function dg_mat3d_is_scalar(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_scalar';
function dg_mat3d_is_identity(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_identity';
function dg_mat3d_is_upper_tri(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_upper_tri';
function dg_mat3d_is_lower_tri(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_lower_tri';
function dg_mat3d_is_staircase(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_staircase';
function dg_mat3d_is_symmetric(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_symmetric';
function dg_mat3d_is_antisymmetric(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_antisymmetric';
function dg_mat3d_is_invertible(m: Pdg_mat3d; eps: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'dg_mat3d_is_invertible';

{ --- dghash.h --- }
function dg_crc32_update(crc: dg_hash_u32; data: Pointer; len: size_t): dg_hash_u32; cdecl; external LIBDGLIB_DLL name 'dg_crc32_update';
function dg_crc32(data: Pointer; len: size_t): dg_hash_u32; cdecl; external LIBDGLIB_DLL name 'dg_crc32';
function dg_adler32_update(adler: dg_hash_u32; data: Pointer; len: size_t): dg_hash_u32; cdecl; external LIBDGLIB_DLL name 'dg_adler32_update';
function dg_adler32(data: Pointer; len: size_t): dg_hash_u32; cdecl; external LIBDGLIB_DLL name 'dg_adler32';
function dg_fnv1a_32(data: Pointer; len: size_t): dg_hash_u32; cdecl; external LIBDGLIB_DLL name 'dg_fnv1a_32';
function dg_fnv1a_64(data: Pointer; len: size_t): dg_hash_u64; cdecl; external LIBDGLIB_DLL name 'dg_fnv1a_64';
procedure dg_md5_init(ctx: Pdg_md5_ctx); cdecl; external LIBDGLIB_DLL name 'dg_md5_init';
procedure dg_md5_update(ctx: Pdg_md5_ctx; data: Pointer; len: size_t); cdecl; external LIBDGLIB_DLL name 'dg_md5_update';
procedure dg_md5_final(ctx: Pdg_md5_ctx; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_md5_final';
procedure dg_md5(data: Pointer; len: size_t; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_md5';
procedure dg_md5_hex(data: Pointer; len: size_t; out_hex: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_md5_hex';
procedure dg_sha1_init(ctx: Pdg_sha1_ctx); cdecl; external LIBDGLIB_DLL name 'dg_sha1_init';
procedure dg_sha1_update(ctx: Pdg_sha1_ctx; data: Pointer; len: size_t); cdecl; external LIBDGLIB_DLL name 'dg_sha1_update';
procedure dg_sha1_final(ctx: Pdg_sha1_ctx; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_sha1_final';
procedure dg_sha1(data: Pointer; len: size_t; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_sha1';
procedure dg_sha1_hex(data: Pointer; len: size_t; out_hex: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_sha1_hex';
procedure dg_sha256_init(ctx: Pdg_sha256_ctx); cdecl; external LIBDGLIB_DLL name 'dg_sha256_init';
procedure dg_sha256_update(ctx: Pdg_sha256_ctx; data: Pointer; len: size_t); cdecl; external LIBDGLIB_DLL name 'dg_sha256_update';
procedure dg_sha256_final(ctx: Pdg_sha256_ctx; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_sha256_final';
procedure dg_sha256(data: Pointer; len: size_t; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_sha256';
procedure dg_sha256_hex(data: Pointer; len: size_t; out_hex: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_sha256_hex';
procedure dg_hmac_sha256(key: Pointer; key_len: size_t; data: Pointer; data_len: size_t; out_: pcuchar); cdecl; external LIBDGLIB_DLL name 'dg_hmac_sha256';
procedure dg_hmac_sha256_hex(key: Pointer; key_len: size_t; data: Pointer; data_len: size_t; out_hex: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_hmac_sha256_hex';
procedure dg_hash_to_hex(bytes: pcuchar; len: size_t; out_hex: PAnsiChar; uppercase: cint); cdecl; external LIBDGLIB_DLL name 'dg_hash_to_hex';
function dg_hash_from_hex(hex: PAnsiChar; out_bytes: pcuchar; max_len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_hash_from_hex';
function dg_hash_consttime_eq(a: Pointer; b: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_hash_consttime_eq';
procedure dg_guid_seed(seed: dg_hash_u64); cdecl; external LIBDGLIB_DLL name 'dg_guid_seed';
function dg_rand_bytes(out_: Pointer; len: size_t; salt: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_rand_bytes';
function dg_guid_generate(out_: Pdg_guid; salt: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_guid_generate';
function dg_guid_from_name(out_: Pdg_guid; salt: PAnsiChar; name_: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_guid_from_name';
function dg_guid_format(g: Pdg_guid; buf: PAnsiChar; cap: size_t; flags: cint): size_t; cdecl; external LIBDGLIB_DLL name 'dg_guid_format';
function dg_guid_parse(str: PAnsiChar; out_: Pdg_guid): cint; cdecl; external LIBDGLIB_DLL name 'dg_guid_parse';
function dg_guid_compare(a: Pdg_guid; b: Pdg_guid): cint; cdecl; external LIBDGLIB_DLL name 'dg_guid_compare';
function dg_guid_is_nil(g: Pdg_guid): cint; cdecl; external LIBDGLIB_DLL name 'dg_guid_is_nil';

{ --- dgpasswd.h --- }
procedure dg_password_generate(strongbuf: PAnsiChar; strongbuf_len: size_t; easybuf: PAnsiChar; easybuf_len: size_t; easypwd_salt: cint); cdecl; external LIBDGLIB_DLL name 'dg_password_generate';
procedure dg_password_generate_w(strongbuf: pcwchar; strongbuf_len: size_t; easybuf: pcwchar; easybuf_len: size_t; easypwd_salt: cint); cdecl; external LIBDGLIB_DLL name 'dg_password_generate_w';
function dg_password_entropy(pwd: PAnsiChar): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_password_entropy';
function dg_password_entropy_w(pwd: pcwchar): cdouble; cdecl; external LIBDGLIB_DLL name 'dg_password_entropy_w';

{ --- dgthread.h --- }
function dg_mutex_create: Pdg_mutex; cdecl; external LIBDGLIB_DLL name 'dg_mutex_create';
procedure dg_mutex_destroy(mtx: Pdg_mutex); cdecl; external LIBDGLIB_DLL name 'dg_mutex_destroy';
procedure dg_mutex_lock(mtx: Pdg_mutex); cdecl; external LIBDGLIB_DLL name 'dg_mutex_lock';
function dg_mutex_trylock(mtx: Pdg_mutex): cint; cdecl; external LIBDGLIB_DLL name 'dg_mutex_trylock';
procedure dg_mutex_unlock(mtx: Pdg_mutex); cdecl; external LIBDGLIB_DLL name 'dg_mutex_unlock';
function dg_event_create(manual_reset: cint; initial_state: cint): Pdg_event; cdecl; external LIBDGLIB_DLL name 'dg_event_create';
procedure dg_event_destroy(ev: Pdg_event); cdecl; external LIBDGLIB_DLL name 'dg_event_destroy';
function dg_event_set(ev: Pdg_event): cint; cdecl; external LIBDGLIB_DLL name 'dg_event_set';
function dg_event_reset(ev: Pdg_event): cint; cdecl; external LIBDGLIB_DLL name 'dg_event_reset';
function dg_event_wait(ev: Pdg_event; timeout_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_event_wait';
procedure dg_thread_config_init(cfg: Pdg_thread_config); cdecl; external LIBDGLIB_DLL name 'dg_thread_config_init';
function dg_thread_create(cfg: Pdg_thread_config): Pdg_thread; cdecl; external LIBDGLIB_DLL name 'dg_thread_create';
function dg_thread_create_oneshot(work_fn: dg_thread_fn; notify_fn: dg_thread_notify_fn; user_ctx: Pointer; start_suspended: cint): Pdg_thread; cdecl; external LIBDGLIB_DLL name 'dg_thread_create_oneshot';
function dg_thread_create_timer(work_fn: dg_thread_fn; notify_fn: dg_thread_notify_fn; user_ctx: Pointer; interval_ms: culong; start_suspended: cint): Pdg_thread; cdecl; external LIBDGLIB_DLL name 'dg_thread_create_timer';
function dg_thread_resume(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_resume';
function dg_thread_start(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_start';
function dg_thread_suspend(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_suspend';
function dg_thread_trigger(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_trigger';
function dg_thread_set_interval(th: Pdg_thread; interval_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_set_interval';
function dg_thread_stop(th: Pdg_thread; timeout_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_stop';
function dg_thread_join(th: Pdg_thread; timeout_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_join';
procedure dg_thread_destroy(th: Pdg_thread); cdecl; external LIBDGLIB_DLL name 'dg_thread_destroy';
function dg_thread_should_stop(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_should_stop';
function dg_thread_state(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_state';
function dg_thread_exit_code(th: Pdg_thread): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_exit_code';
function dg_thread_id(th: Pdg_thread): culong; cdecl; external LIBDGLIB_DLL name 'dg_thread_id';
procedure dg_thread_lock(th: Pdg_thread); cdecl; external LIBDGLIB_DLL name 'dg_thread_lock';
procedure dg_thread_unlock(th: Pdg_thread); cdecl; external LIBDGLIB_DLL name 'dg_thread_unlock';
procedure dg_thread_set_ctx(th: Pdg_thread; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_thread_set_ctx';
function dg_thread_get_ctx(th: Pdg_thread): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_thread_get_ctx';
function dg_thread_get_perf(th: Pdg_thread; out_: Pdg_thread_perf): cint; cdecl; external LIBDGLIB_DLL name 'dg_thread_get_perf';
procedure dg_thread_reset_perf(th: Pdg_thread); cdecl; external LIBDGLIB_DLL name 'dg_thread_reset_perf';
procedure dg_thread_sleep_ms(ms: culong); cdecl; external LIBDGLIB_DLL name 'dg_thread_sleep_ms';
function dg_thread_current_id: culong; cdecl; external LIBDGLIB_DLL name 'dg_thread_current_id';

{ --- dglog.h --- }
function dg_log_create: Pdg_logger; cdecl; external LIBDGLIB_DLL name 'dg_log_create';
procedure dg_log_destroy(log: Pdg_logger); cdecl; external LIBDGLIB_DLL name 'dg_log_destroy';
function dg_log_default: Pdg_logger; cdecl; external LIBDGLIB_DLL name 'dg_log_default';
procedure dg_log_global_shutdown; cdecl; external LIBDGLIB_DLL name 'dg_log_global_shutdown';
function dg_log_create_file(log: Pdg_logger; filename: PAnsiChar; append_existing: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_create_file';
function dg_log_create_file_w(log: Pdg_logger; filename: pcwchar; append_existing: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_create_file_w';
function dg_log_flush(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_flush';
procedure dg_log_finish(log: Pdg_logger); cdecl; external LIBDGLIB_DLL name 'dg_log_finish';
procedure dg_log_lock(log: Pdg_logger); cdecl; external LIBDGLIB_DLL name 'dg_log_lock';
procedure dg_log_unlock(log: Pdg_logger); cdecl; external LIBDGLIB_DLL name 'dg_log_unlock';
procedure dg_log_set_enabled(log: Pdg_logger; enabled: cint); cdecl; external LIBDGLIB_DLL name 'dg_log_set_enabled';
function dg_log_get_enabled(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_enabled';
procedure dg_log_set_verbose(log: Pdg_logger; enabled: cint); cdecl; external LIBDGLIB_DLL name 'dg_log_set_verbose';
function dg_log_get_verbose(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_verbose';
procedure dg_log_set_debug(log: Pdg_logger; enabled: cint); cdecl; external LIBDGLIB_DLL name 'dg_log_set_debug';
function dg_log_get_debug(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_debug';
procedure dg_log_set_warning(log: Pdg_logger; enabled: cint); cdecl; external LIBDGLIB_DLL name 'dg_log_set_warning';
function dg_log_get_warning(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_warning';
procedure dg_log_set_to_console(log: Pdg_logger; enabled: cint); cdecl; external LIBDGLIB_DLL name 'dg_log_set_to_console';
function dg_log_get_to_console(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_to_console';
procedure dg_log_set_to_file(log: Pdg_logger; enabled: cint; append: cint); cdecl; external LIBDGLIB_DLL name 'dg_log_set_to_file';
function dg_log_get_to_file(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_to_file';
function dg_log_get_file_append(log: Pdg_logger): cint; cdecl; external LIBDGLIB_DLL name 'dg_log_get_file_append';
procedure dg_log_set_callback(log: Pdg_logger; fn: dg_log_fn); cdecl; external LIBDGLIB_DLL name 'dg_log_set_callback';
function dg_log_get_callback(log: Pdg_logger): dg_log_fn; cdecl; external LIBDGLIB_DLL name 'dg_log_get_callback';
procedure dg_log_set_user_ctx(log: Pdg_logger; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_log_set_user_ctx';
function dg_log_get_user_ctx(log: Pdg_logger): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_log_get_user_ctx';
function dg_log_syserror_msg(sys_err: culong; buf: PAnsiChar; buf_size: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_log_syserror_msg';
procedure dg_log_write(log: Pdg_logger; level: dg_log_level; msg: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_log_write';
procedure dg_log_info(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_info';
procedure dg_log_verbose(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_verbose';
procedure dg_log_debug(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_debug';
procedure dg_log_warning(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_warning';
procedure dg_log_error(log: Pdg_logger; sys_err: culong; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_error';
procedure dg_log_error_str(log: Pdg_logger; sys_err: culong; msg: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_log_error_str';
procedure dg_log_safe_write(log: Pdg_logger; level: dg_log_level; msg: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_log_safe_write';
procedure dg_log_safe_info(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_safe_info';
procedure dg_log_safe_verbose(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_safe_verbose';
procedure dg_log_safe_debug(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_safe_debug';
procedure dg_log_safe_warning(log: Pdg_logger; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_safe_warning';
procedure dg_log_safe_error(log: Pdg_logger; sys_err: culong; fmt: PAnsiChar); cdecl; varargs; external LIBDGLIB_DLL name 'dg_log_safe_error';
procedure dg_log_safe_error_str(log: Pdg_logger; sys_err: culong; msg: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_log_safe_error_str';

{ --- dgnet.h --- }
function dg_net_init: cint; cdecl; external LIBDGLIB_DLL name 'dg_net_init';
procedure dg_net_shutdown; cdecl; external LIBDGLIB_DLL name 'dg_net_shutdown';
function dg_net_last_error: cint; cdecl; external LIBDGLIB_DLL name 'dg_net_last_error';
function dg_tcp_client_connect(host: PAnsiChar; port: cushort; timeout_ms: culong): Pdg_tcp_client; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_connect';
function dg_tcp_client_set_timeouts(client: Pdg_tcp_client; recv_timeout_ms: culong; send_timeout_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_set_timeouts';
function dg_tcp_client_set_nodelay(client: Pdg_tcp_client; nodelay: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_set_nodelay';
function dg_tcp_client_send(client: Pdg_tcp_client; data: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_send';
function dg_tcp_client_send_all(client: Pdg_tcp_client; data: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_send_all';
function dg_tcp_client_recv(client: Pdg_tcp_client; buf: Pointer; cap: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_recv';
function dg_tcp_client_recv_exact(client: Pdg_tcp_client; buf: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_recv_exact';
function dg_tcp_client_recv_line(client: Pdg_tcp_client; buf: PAnsiChar; cap: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_recv_line';
function dg_tcp_client_get_peer(client: Pdg_tcp_client; out_: Pdg_net_addr): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_get_peer';
function dg_tcp_client_get_local(client: Pdg_tcp_client; out_: Pdg_net_addr): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_get_local';
function dg_tcp_client_is_connected(client: Pdg_tcp_client): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_is_connected';
procedure dg_tcp_client_close(client: Pdg_tcp_client); cdecl; external LIBDGLIB_DLL name 'dg_tcp_client_close';
procedure dg_tcp_server_config_init(cfg: Pdg_tcp_server_config); cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_config_init';
function dg_tcp_server_create(cfg: Pdg_tcp_server_config): Pdg_tcp_server; cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_create';
function dg_tcp_server_start(srv: Pdg_tcp_server): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_start';
procedure dg_tcp_server_stop(srv: Pdg_tcp_server); cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_stop';
procedure dg_tcp_server_destroy(srv: Pdg_tcp_server); cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_destroy';
function dg_tcp_server_is_running(srv: Pdg_tcp_server): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_is_running';
function dg_tcp_server_port(srv: Pdg_tcp_server): cushort; cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_port';
function dg_tcp_server_get_stats(srv: Pdg_tcp_server; out_: Pdg_tcp_stats): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_get_stats';
procedure dg_tcp_server_set_user_ctx(srv: Pdg_tcp_server; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_set_user_ctx';
function dg_tcp_server_get_user_ctx(srv: Pdg_tcp_server): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_tcp_server_get_user_ctx';
function dg_tcp_conn_send(conn: Pdg_tcp_conn; data: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_send';
function dg_tcp_conn_send_all(conn: Pdg_tcp_conn; data: Pointer; len: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_send_all';
function dg_tcp_conn_recv(conn: Pdg_tcp_conn; buf: Pointer; cap: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_recv';
function dg_tcp_conn_recv_exact(conn: Pdg_tcp_conn; buf: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_recv_exact';
function dg_tcp_conn_recv_line(conn: Pdg_tcp_conn; buf: PAnsiChar; cap: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_recv_line';
function dg_tcp_conn_get_peer(conn: Pdg_tcp_conn; out_: Pdg_net_addr): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_get_peer';
function dg_tcp_conn_should_stop(conn: Pdg_tcp_conn): cint; cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_should_stop';
procedure dg_tcp_conn_close(conn: Pdg_tcp_conn); cdecl; external LIBDGLIB_DLL name 'dg_tcp_conn_close';
function dg_udp_client_create(family: cint): Pdg_udp_client; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_create';
function dg_udp_client_bind(client: Pdg_udp_client; bind_addr: PAnsiChar; port: cushort): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_bind';
function dg_udp_client_set_timeouts(client: Pdg_udp_client; recv_timeout_ms: culong; send_timeout_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_set_timeouts';
function dg_udp_client_set_broadcast(client: Pdg_udp_client; enable: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_set_broadcast';
function dg_udp_client_sendto(client: Pdg_udp_client; host: PAnsiChar; port: cushort; data: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_sendto';
function dg_udp_client_recvfrom(client: Pdg_udp_client; buf: Pointer; cap: size_t; out_sender: Pdg_net_addr): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_recvfrom';
function dg_udp_client_get_local(client: Pdg_udp_client; out_: Pdg_net_addr): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_client_get_local';
procedure dg_udp_client_close(client: Pdg_udp_client); cdecl; external LIBDGLIB_DLL name 'dg_udp_client_close';
procedure dg_udp_server_config_init(cfg: Pdg_udp_server_config); cdecl; external LIBDGLIB_DLL name 'dg_udp_server_config_init';
function dg_udp_server_create(cfg: Pdg_udp_server_config): Pdg_udp_server; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_create';
function dg_udp_server_start(srv: Pdg_udp_server): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_start';
procedure dg_udp_server_stop(srv: Pdg_udp_server); cdecl; external LIBDGLIB_DLL name 'dg_udp_server_stop';
procedure dg_udp_server_destroy(srv: Pdg_udp_server); cdecl; external LIBDGLIB_DLL name 'dg_udp_server_destroy';
function dg_udp_server_sendto(srv: Pdg_udp_server; dest: Pdg_net_addr; data: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_sendto';
function dg_udp_server_sendto_host(srv: Pdg_udp_server; host: PAnsiChar; port: cushort; data: Pointer; len: size_t): ssize_t; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_sendto_host';
function dg_udp_server_is_running(srv: Pdg_udp_server): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_is_running';
function dg_udp_server_port(srv: Pdg_udp_server): cushort; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_port';
function dg_udp_server_get_stats(srv: Pdg_udp_server; out_: Pdg_udp_stats): cint; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_get_stats';
procedure dg_udp_server_set_user_ctx(srv: Pdg_udp_server; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_udp_server_set_user_ctx';
function dg_udp_server_get_user_ctx(srv: Pdg_udp_server): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_udp_server_get_user_ctx';

{ --- dgscan.h --- }
function dg_scan_ipv4_parse(str: PAnsiChar; out_ip: Pdg_scan_ipv4): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_ipv4_parse';
function dg_scan_ipv4_format(ip: dg_scan_ipv4; buf: PAnsiChar; cap: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'dg_scan_ipv4_format';
function dg_scan_parse_cidr(cidr: PAnsiChar; out_start: Pdg_scan_ipv4; out_end: Pdg_scan_ipv4): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_parse_cidr';
function dg_scan_parse_range(spec: PAnsiChar; out_start: Pdg_scan_ipv4; out_end: Pdg_scan_ipv4): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_parse_range';
function dg_scan_parse_ports(spec: PAnsiChar; out_ports: pcushort; max_ports: size_t; out_count: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_parse_ports';
procedure dg_scan_config_init(cfg: Pdg_scan_config); cdecl; external LIBDGLIB_DLL name 'dg_scan_config_init';
function dg_scan_create(cfg: Pdg_scan_config): Pdg_scanner; cdecl; external LIBDGLIB_DLL name 'dg_scan_create';
procedure dg_scan_destroy(scanner: Pdg_scanner); cdecl; external LIBDGLIB_DLL name 'dg_scan_destroy';
function dg_scan_start(scanner: Pdg_scanner): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_start';
function dg_scan_run(scanner: Pdg_scanner): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_run';
procedure dg_scan_cancel(scanner: Pdg_scanner); cdecl; external LIBDGLIB_DLL name 'dg_scan_cancel';
function dg_scan_wait(scanner: Pdg_scanner; timeout_ms: culong): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_wait';
function dg_scan_is_running(scanner: Pdg_scanner): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_is_running';
function dg_scan_get_stats(scanner: Pdg_scanner; out_: Pdg_scan_stats): cint; cdecl; external LIBDGLIB_DLL name 'dg_scan_get_stats';
procedure dg_scan_set_user_ctx(scanner: Pdg_scanner; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_scan_set_user_ctx';
function dg_scan_get_user_ctx(scanner: Pdg_scanner): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_scan_get_user_ctx';

{ --- dgsort.h --- }
function dg_qsort(base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_qsort';
function dg_shellsort(base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_shellsort';
function dg_mergesort(base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_mergesort';
function dg_mergesort_buf(base: Pointer; nmemb: size_t; size: size_t; scratch: Pointer; cmp: dg_sort_cmp_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_mergesort_buf';
function dg_bsearch(key: Pointer; base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): Pointer; cdecl; external LIBDGLIB_DLL name 'dg_bsearch';
function dg_bsearch_index(key: Pointer; base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dg_bsearch_index';
function dg_lower_bound(key: Pointer; base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dg_lower_bound';
function dg_upper_bound(key: Pointer; base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): size_t; cdecl; external LIBDGLIB_DLL name 'dg_upper_bound';
function dg_is_sorted(base: Pointer; nmemb: size_t; size: size_t; cmp: dg_sort_cmp_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_is_sorted';

{ --- dgdirlist.h --- }
procedure dg_dirlist_options_init(opts: Pdg_dirlist_options); cdecl; external LIBDGLIB_DLL name 'dg_dirlist_options_init';
procedure dg_dirlist_options_init_w(opts: Pdg_dirlist_options_w); cdecl; external LIBDGLIB_DLL name 'dg_dirlist_options_init_w';
function dg_dirlist_scan(root_dir: PAnsiChar; opts: Pdg_dirlist_options; out_stats: Pdg_dirlist_stats): cint; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_scan';
function dg_dirlist_scan_w(root_dir: pcwchar; opts: Pdg_dirlist_options_w; out_stats: Pdg_dirlist_stats): cint; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_scan_w';
function dg_dirlist_list(root_dir: PAnsiChar; pattern: PAnsiChar; flags: cuint; on_dir: dg_dirlist_on_directory_found; on_file: dg_dirlist_on_file_found; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_list';
function dg_dirlist_list_w(root_dir: pcwchar; pattern: pcwchar; flags: cuint; on_dir: dg_dirlist_on_directory_found_w; on_file: dg_dirlist_on_file_found_w; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_list_w';
function dg_dirlist_match(pattern: PAnsiChar; str: PAnsiChar; icase: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_match';
function dg_dirlist_match_w(pattern: pcwchar; str: pcwchar; icase: cint): cint; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_match_w';
function dg_dirlist_format_mode(mode: cuint; buf: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_format_mode';
function dg_dirlist_format_size(bytes: dg_dl_u64; buf: PAnsiChar; cap: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_dirlist_format_size';

{ --- e6b.h --- }
function e6b_ground_speed(distance_in_nm: cdouble; flight_time_in_ms: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_ground_speed';
function e6b_distance(speed_in_kts: cdouble; flight_time_in_ms: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_distance';
function e6b_endurance_and_range(fuel_on_board_in_pounds: cdouble; fuel_flow_in_pounds_per_hour: cdouble; ground_speed_in_kts: cdouble; endurance_in_ms: pcdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_endurance_and_range';
function e6b_fuel_consumption(flight_time_in_ms: cdouble; fuel_flow_in_pph: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_fuel_consumption';
function e6b_magnetic_and_compass_heading(true_heading_in_radians: cdouble; variation_in_radians: cdouble; deviation_in_radians: cdouble; compass_heading_in_radians: pcdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_magnetic_and_compass_heading';
function e6b_true_airspeed(pressure_altitude_ft: cdouble; outside_air_temp_degc: cdouble; indicated_airspeed: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_true_airspeed';
function e6b_indicated_airspeed(pressure_altitude_ft: cdouble; outside_air_temp_degc: cdouble; true_airspeed: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_indicated_airspeed';
function e6b_dewpoint(air_temp: cdouble; is_celsius: cint; relative_humidity_pct: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_dewpoint';
function e6b_relative_humidity(air_temp: cdouble; is_celsius: cint; dewpoint: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_relative_humidity';
function e6b_gcdist(lat1: cdouble; lon1: cdouble; lat2: cdouble; lon2: cdouble; bearing: pcdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_gcdist';
function e6b_gcoffset(lat2: pcdouble; lon2: pcdouble; lat1: cdouble; lon1: cdouble; heading: cdouble; dist: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_gcoffset';
function e6b_fuel_weight(val_in_pounds: cdouble; density: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_fuel_weight';
function e6b_wind_correction_angle(true_course_radians: cdouble; true_air_speed_knots: cdouble; wind_direction_radians: cdouble; wind_speed_knots: cdouble; heading_radians: pcdouble; ground_speed_knots: pcdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_wind_correction_angle';
function e6b_wind_direction(heading_radians: cdouble; course_radians: cdouble; true_airspeed_knots: cdouble; ground_speed_knots: cdouble; wind_speed_knots: pcdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_wind_direction';
function e6b_format_elapsed_time(elapsed_time_milliseconds: cdouble; centuries: Pe6b_i64; years: pcint; months: pcint; days: pcint; hours: pcint; minutes: pcint; seconds: pcint; milliseconds: pcint): cint; cdecl; external LIBDGLIB_DLL name 'e6b_format_elapsed_time';
function e6b_format_elapsed_time_u64(elapsed_time_milliseconds: e6b_u64; centuries: Pe6b_i64; years: pcint; months: pcint; days: pcint; hours: pcint; minutes: pcint; seconds: pcint; milliseconds: pcint): cint; cdecl; external LIBDGLIB_DLL name 'e6b_format_elapsed_time_u64';
function e6b_decode_metar(buffer: PAnsiChar; out_: Pe6b_metar): cint; cdecl; external LIBDGLIB_DLL name 'e6b_decode_metar';
function e6b_ctos(x: cdouble; y: cdouble; z: cdouble; lat: pcdouble; lon: pcdouble; r: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_ctos';
function e6b_stoc(x: pcdouble; y: pcdouble; z: pcdouble; lat: cdouble; lon: cdouble; r: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_stoc';
function e6b_stoce(x: pcdouble; y: pcdouble; z: pcdouble; lat: cdouble; lon: cdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_stoce';
function e6b_gcdist_interpolate(lat1: cdouble; lon1: cdouble; lat2: cdouble; lon2: cdouble; percent: cdouble; lat3: pcdouble; lon3: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_gcdist_interpolate';
function e6b_midpoint(slat: cdouble; slon: cdouble; elat: cdouble; elon: cdouble; mlat: pcdouble; mlon: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_midpoint';
function e6b_normalize_angle(value: cdouble; minval: cdouble; maxval: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_normalize_angle';
function e6b_get_wind_correction_angle(tas: cdouble; crs: cdouble; winddir: cdouble; windspeed: cdouble; wca: pcdouble; gs: pcdouble; hdg: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_get_wind_correction_angle';
function e6b_ang(dx: cdouble; dy: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_ang';
function e6b_c2p(dx: cdouble; dy: cdouble; dz: cdouble; daz: pcdouble; del: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_c2p';
function e6b_p2c(daz: cdouble; del: cdouble; dx: pcdouble; dy: pcdouble; dz: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_p2c';
function e6b_get_sun_data(lat: cdouble; lon: cdouble; tzn: cint; month: cint; day: cint; hour: cint; min: cint; azimuth: pcdouble; elevation: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_get_sun_data';
function e6b_gcbearing(lat1: cdouble; lon1: cdouble; lat2: cdouble; lon2: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_gcbearing';
function e6b_pcorr_from_alt(alt_m: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_pcorr_from_alt';
function e6b_mach_from_tas_oat(oat_c: cdouble; tas_kts: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_mach_from_tas_oat';
function e6b_tas_from_mach_oat(oat_c: cdouble; mach: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_tas_from_mach_oat';
function e6b_ias_from_mach(alt_m: cdouble; mach: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_ias_from_mach';
function e6b_mach_from_ias(alt_m: cdouble; ias_kts: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_mach_from_ias';
function e6b_tas_to_gs(tas_kts: cdouble; mag_var_rad: cdouble; course_rad: cdouble; wind_speed_kts: cdouble; wind_dir_rad: cdouble; wca_rad: pcdouble; gs_kts: pcdouble; mag_hdg_rad: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_tas_to_gs';
function e6b_isa_temp(alt_m: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_isa_temp';
function e6b_isa_deviation(alt_m: cdouble; oat_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_isa_deviation';
function e6b_pressure_altitude(field_elev_m: cdouble; qnh_hpa: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_pressure_altitude';
function e6b_density_altitude(pa_m: cdouble; oat_c: cdouble; dewpoint_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_density_altitude';
function e6b_true_altitude(ind_alt_m: cdouble; station_elev_m: cdouble; oat_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_true_altitude';
function e6b_cloud_base(oat_c: cdouble; dewpoint_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_cloud_base';
function e6b_freezing_level(alt_m: cdouble; oat_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_freezing_level';
function e6b_tat_from_sat_mach(sat_c: cdouble; mach: cdouble; recovery: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_tat_from_sat_mach';
function e6b_sat_from_tat_mach(tat_c: cdouble; mach: cdouble; recovery: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_sat_from_tat_mach';
function e6b_qfe_from_qnh(qnh_hpa: cdouble; field_elev_m: cdouble; oat_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_qfe_from_qnh';
function e6b_qnh_from_qfe(qfe_hpa: cdouble; field_elev_m: cdouble; oat_c: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_qnh_from_qfe';
function e6b_wind_components(runway_hdg_rad: cdouble; wind_dir_rad: cdouble; wind_speed_kts: cdouble; headwind_kts: pcdouble; crosswind_kts: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_wind_components';
function e6b_flight_time(distance_in_nm: cdouble; ground_speed_in_kts: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_flight_time';
function e6b_top_of_descent(start_alt_m: cdouble; target_alt_m: cdouble; gs_kts: cdouble; descent_angle_rad: cdouble; dist_nm: pcdouble; vs_mps: pcdouble; time_ms: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_top_of_descent';
function e6b_climb_gradient_to_roc(gradient_pct: cdouble; gs_kts: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_climb_gradient_to_roc';
function e6b_turn_performance(tas_kts: cdouble; bank_rad: cdouble; radius_m: pcdouble; rate_rad_s: pcdouble; load_factor: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_turn_performance';
function e6b_standard_rate_bank(tas_kts: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_standard_rate_bank';
function e6b_weight_and_balance(weights: pcdouble; arms: pcdouble; count: size_t; total_weight: pcdouble; cg_arm: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_weight_and_balance';
function e6b_cross_track_error(lat1: cdouble; lon1: cdouble; lat2: cdouble; lon2: cdouble; cur_lat: cdouble; cur_lon: cdouble; xte_m: pcdouble; atd_m: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_cross_track_error';
function e6b_gc_intersection(lat1: cdouble; lon1: cdouble; brg1_rad: cdouble; lat2: cdouble; lon2: cdouble; brg2_rad: cdouble; ilat: pcdouble; ilon: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_gc_intersection';
function e6b_equal_time_point(total_dist_nm: cdouble; gs_out_kts: cdouble; gs_back_kts: cdouble; etp_dist_nm: pcdouble; etp_time_ms: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_equal_time_point';
function e6b_point_of_no_return(endurance_ms: cdouble; gs_out_kts: cdouble; gs_home_kts: cdouble; pnr_dist_nm: pcdouble; pnr_time_ms: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_point_of_no_return';
function e6b_radio_horizon(tx_alt_m: cdouble; rx_alt_m: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_radio_horizon';
function e6b_slant_to_ground_dist(slant_dist_m: cdouble; alt_diff_m: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_slant_to_ground_dist';
function e6b_sunrise_sunset(lat: cdouble; lon: cdouble; tzn: cint; month: cint; day: cint; sunrise_hr: pcdouble; sunset_hr: pcdouble; civil_dawn_hr: pcdouble; civil_dusk_hr: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_sunrise_sunset';
procedure e6b_aircraft_init(aircraft: Pe6b_aircraft); cdecl; external LIBDGLIB_DLL name 'e6b_aircraft_init';
function e6b_perf_cost_index_adjust(cost_index: cdouble; base_mach: cdouble; max_mach: cdouble; eff_mach: pcdouble; ff_scale: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_perf_cost_index_adjust';
function e6b_perf_key_cmp(a: Pointer; b: Pointer; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'e6b_perf_key_cmp';
function e6b_perf_table_create: Pmultimap; cdecl; external LIBDGLIB_DLL name 'e6b_perf_table_create';
function e6b_perf_table_add(table: Pmultimap; key: Pe6b_perf_key; point: Pe6b_perf_point): cint; cdecl; external LIBDGLIB_DLL name 'e6b_perf_table_add';
function e6b_perf_interpolate(table: Pmultimap; flight_level: cdouble; gross_weight_kg: cdouble; cruise_mach: cdouble; cost_index: cdouble; wind_component_kts: cdouble; isa_dev_c: cdouble; tas_kts: pcdouble; gs_kts: pcdouble; fuel_flow_kgh: pcdouble; vs_fpm: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'e6b_perf_interpolate';
function e6b_calc_flight_range(aircraft: Pe6b_aircraft; climb_table: Pmultimap; cruise_table: Pmultimap; descent_table: Pmultimap; out_result: Pe6b_range_result): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_calc_flight_range';
function e6b_ymd_to_julian_day(year: cint; month: cint; day: cint): culong; cdecl; external LIBDGLIB_DLL name 'e6b_ymd_to_julian_day';
function e6b_calc_magvar(lat_deg: cdouble; lon_deg: cdouble; alt_m: cdouble; decimal_year: cdouble; model: e6b_wmm_model; out_result: Pe6b_magvar_result): cint; cdecl; external LIBDGLIB_DLL name 'e6b_calc_magvar';
function e6b_calc_magvar_ymd(lat_deg: cdouble; lon_deg: cdouble; alt_m: cdouble; year: cint; month: cint; day: cint; model: e6b_wmm_model; out_result: Pe6b_magvar_result): cint; cdecl; external LIBDGLIB_DLL name 'e6b_calc_magvar_ymd';
function e6b_calc_magvar_jd(lat_deg: cdouble; lon_deg: cdouble; alt_m: cdouble; julian_day: culong; model: e6b_wmm_model; out_result: Pe6b_magvar_result): cint; cdecl; external LIBDGLIB_DLL name 'e6b_calc_magvar_jd';
function e6b_get_magvar(lat_deg: cdouble; lon_deg: cdouble; alt_m: cdouble; year: cint; month: cint; day: cint; model: e6b_wmm_model): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_get_magvar';
function e6b_get_magvar_now(lat_deg: cdouble; lon_deg: cdouble; alt_m: cdouble; model: e6b_wmm_model): cdouble; cdecl; external LIBDGLIB_DLL name 'e6b_get_magvar_now';

{ --- regexp.h --- }
function dg_pcre2_general_context_create(private_malloc: dg_pcre2_malloc_fn; private_free: dg_pcre2_free_fn; memory_data: Pointer): Pdg_pcre2_general_context; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_general_context_create';
function dg_pcre2_general_context_copy(gcontext: Pdg_pcre2_general_context): Pdg_pcre2_general_context; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_general_context_copy';
procedure dg_pcre2_general_context_free(gcontext: Pdg_pcre2_general_context); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_general_context_free';
function dg_pcre2_compile_context_create(gcontext: Pdg_pcre2_general_context): Pdg_pcre2_compile_context; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_compile_context_create';
function dg_pcre2_compile_context_copy(ccontext: Pdg_pcre2_compile_context): Pdg_pcre2_compile_context; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_compile_context_copy';
procedure dg_pcre2_compile_context_free(ccontext: Pdg_pcre2_compile_context); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_compile_context_free';
function dg_pcre2_set_newline(ccontext: Pdg_pcre2_compile_context; value: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_set_newline';
function dg_pcre2_set_parens_nest_limit(ccontext: Pdg_pcre2_compile_context; value: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_set_parens_nest_limit';
function dg_pcre2_match_context_create(gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_context; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_context_create';
function dg_pcre2_match_context_copy(mcontext: Pdg_pcre2_match_context): Pdg_pcre2_match_context; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_context_copy';
procedure dg_pcre2_match_context_free(mcontext: Pdg_pcre2_match_context); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_context_free';
function dg_pcre2_set_match_limit(mcontext: Pdg_pcre2_match_context; value: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_set_match_limit';
function dg_pcre2_set_depth_limit(mcontext: Pdg_pcre2_match_context; value: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_set_depth_limit';
function dg_pcre2_compile(pattern: dg_pcre2_sptr; length: dg_pcre2_size; options: dg_pcre2_uint32; errorcode: pcint; erroroffset: Pdg_pcre2_size; ccontext: Pdg_pcre2_compile_context): Pdg_pcre2_code; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_compile';
function dg_pcre2_code_copy(code: Pdg_pcre2_code): Pdg_pcre2_code; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_code_copy';
procedure dg_pcre2_code_free(code: Pdg_pcre2_code); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_code_free';
function dg_pcre2_pattern_info(code: Pdg_pcre2_code; what: dg_pcre2_uint32; where: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_pattern_info';
function dg_pcre2_match_data_create(ovecsize: dg_pcre2_uint32; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_data_create';
function dg_pcre2_match_data_create_from_pattern(code: Pdg_pcre2_code; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_data_create_from_pattern';
procedure dg_pcre2_match_data_free(match_data: Pdg_pcre2_match_data); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_data_free';
function dg_pcre2_get_ovector_pointer(match_data: Pdg_pcre2_match_data): Pdg_pcre2_size; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_ovector_pointer';
function dg_pcre2_get_ovector_count(match_data: Pdg_pcre2_match_data): dg_pcre2_uint32; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_ovector_count';
function dg_pcre2_get_startchar(match_data: Pdg_pcre2_match_data): dg_pcre2_size; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_startchar';
function dg_pcre2_match(code: Pdg_pcre2_code; subject: dg_pcre2_sptr; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data; mcontext: Pdg_pcre2_match_context): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match';
function dg_pcre2_dfa_match(code: Pdg_pcre2_code; subject: dg_pcre2_sptr; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data; mcontext: Pdg_pcre2_match_context; workspace: pcint; wscount: dg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_dfa_match';
function dg_pcre2_substring_number_from_name(code: Pdg_pcre2_code; name_: dg_pcre2_sptr): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_number_from_name';
function dg_pcre2_substring_length_bynumber(match_data: Pdg_pcre2_match_data; number: dg_pcre2_uint32; length: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_length_bynumber';
function dg_pcre2_substring_length_byname(match_data: Pdg_pcre2_match_data; name_: dg_pcre2_sptr; length: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_length_byname';
function dg_pcre2_substring_copy_bynumber(match_data: Pdg_pcre2_match_data; number: dg_pcre2_uint32; buffer: Pdg_pcre2_uchar; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_copy_bynumber';
function dg_pcre2_substring_copy_byname(match_data: Pdg_pcre2_match_data; name_: dg_pcre2_sptr; buffer: Pdg_pcre2_uchar; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_copy_byname';
function dg_pcre2_substring_get_bynumber(match_data: Pdg_pcre2_match_data; number: dg_pcre2_uint32; bufferptr: PPdg_pcre2_uchar; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_get_bynumber';
function dg_pcre2_substring_get_byname(match_data: Pdg_pcre2_match_data; name_: dg_pcre2_sptr; bufferptr: PPdg_pcre2_uchar; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_get_byname';
procedure dg_pcre2_substring_free(buffer: Pdg_pcre2_uchar); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_free';
function dg_pcre2_substitute(code: Pdg_pcre2_code; subject: dg_pcre2_sptr; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data; mcontext: Pdg_pcre2_match_context; replacement: dg_pcre2_sptr; rlength: dg_pcre2_size; outputbuffer: Pdg_pcre2_uchar; outlengthptr: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substitute';
function dg_pcre2_get_error_message(errorcode: cint; buffer: Pdg_pcre2_uchar; bufflen: dg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_error_message';
function dg_pcre2_config(what: dg_pcre2_uint32; where: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_config';
function dg_regcompile(pattern: PAnsiChar; options: dg_pcre2_uint32; err: Pdg_regexp_error): Pdg_pcre2_code; cdecl; external LIBDGLIB_DLL name 'dg_regcompile';
procedure dg_regfree(re: Pdg_pcre2_code); cdecl; external LIBDGLIB_DLL name 'dg_regfree';
function dg_regcapture_count(re: Pdg_pcre2_code): cint; cdecl; external LIBDGLIB_DLL name 'dg_regcapture_count';
function dg_regnamed_group(re: Pdg_pcre2_code; name_: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'dg_regnamed_group';
procedure dg_regset_match_limit(re: Pdg_pcre2_code; max_steps: culong); cdecl; external LIBDGLIB_DLL name 'dg_regset_match_limit';
procedure dg_regset_dfa_cache_limit(re: Pdg_pcre2_code; max_states: culong); cdecl; external LIBDGLIB_DLL name 'dg_regset_dfa_cache_limit';
function dg_regmatch_dfa(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; start_offset: size_t; exec_opts: dg_pcre2_uint32; out_start: psize_t; out_end: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_regmatch_dfa';
function dg_regsearch(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; start_offset: size_t; exec_opts: dg_pcre2_uint32; match: Pdg_regexp_match): cint; cdecl; external LIBDGLIB_DLL name 'dg_regsearch';
function dg_regsearch_cstr(re: Pdg_pcre2_code; subject: PAnsiChar; match: Pdg_regexp_match): cint; cdecl; external LIBDGLIB_DLL name 'dg_regsearch_cstr';
function dg_regmatch_start(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; exec_opts: dg_pcre2_uint32; match: Pdg_regexp_match): cint; cdecl; external LIBDGLIB_DLL name 'dg_regmatch_start';
function dg_regfind_all(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; exec_opts: dg_pcre2_uint32; cb: dg_regexp_iter_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_regfind_all';
function dg_reggroup_slice(match: Pdg_regexp_match; group: cint; subject: PAnsiChar; out_ptr: ppcchar; out_len: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_reggroup_slice';
function dg_reggroup_copy(match: Pdg_regexp_match; group: cint; subject: PAnsiChar; dst: PAnsiChar; dst_size: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_reggroup_copy';
function dg_regreplace(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; replacement: PAnsiChar; global: cint; exec_opts: dg_pcre2_uint32; out_len: psize_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_regreplace';
function dg_regreplace_cb(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; cb: dg_regexp_replace_fn; user_ctx: Pointer; global: cint; exec_opts: dg_pcre2_uint32; out_len: psize_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_regreplace_cb';
function dg_regsplit(re: Pdg_pcre2_code; subject: PAnsiChar; len: size_t; max_splits: size_t; exec_opts: dg_pcre2_uint32; out_count: psize_t): ppcchar; cdecl; external LIBDGLIB_DLL name 'dg_regsplit';
procedure dg_regsplit_free(parts: ppcchar; count: size_t); cdecl; external LIBDGLIB_DLL name 'dg_regsplit_free';
function dg_regescape(literal: PAnsiChar; len: size_t; out_len: psize_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_regescape';
procedure dg_regstrfree(str: PAnsiChar); cdecl; external LIBDGLIB_DLL name 'dg_regstrfree';

{ --- regexp_w.h --- }
function dg_regcompile_w(pattern: pcwchar; options: dg_pcre2_uint32; err: Pdg_regexp_error_w): Pdg_regexp_w; cdecl; external LIBDGLIB_DLL name 'dg_regcompile_w';
function dg_regcompile_len_w(pattern: pcwchar; pattern_len: size_t; options: dg_pcre2_uint32; err: Pdg_regexp_error_w): Pdg_regexp_w; cdecl; external LIBDGLIB_DLL name 'dg_regcompile_len_w';
procedure dg_regfree_w(re: Pdg_regexp_w); cdecl; external LIBDGLIB_DLL name 'dg_regfree_w';
function dg_regcapture_count_w(re: Pdg_regexp_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_regcapture_count_w';
function dg_regnamed_group_w(re: Pdg_regexp_w; name_: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_regnamed_group_w';
procedure dg_regset_match_limit_w(re: Pdg_regexp_w; max_steps: culong); cdecl; external LIBDGLIB_DLL name 'dg_regset_match_limit_w';
procedure dg_regset_dfa_cache_limit_w(re: Pdg_regexp_w; max_states: culong); cdecl; external LIBDGLIB_DLL name 'dg_regset_dfa_cache_limit_w';
function dg_regis_dfa_eligible_w(re: Pdg_regexp_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_regis_dfa_eligible_w';
function dg_regmatch_dfa_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; start_offset: size_t; exec_opts: dg_pcre2_uint32; out_start: psize_t; out_end: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_regmatch_dfa_w';
function dg_regsearch_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; start_offset: size_t; exec_opts: dg_pcre2_uint32; match: Pdg_regexp_match_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_regsearch_w';
function dg_regsearch_cstr_w(re: Pdg_regexp_w; subject: pcwchar; match: Pdg_regexp_match_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_regsearch_cstr_w';
function dg_regmatch_start_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; exec_opts: dg_pcre2_uint32; match: Pdg_regexp_match_w): cint; cdecl; external LIBDGLIB_DLL name 'dg_regmatch_start_w';
function dg_regfind_all_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; exec_opts: dg_pcre2_uint32; cb: dg_regexp_iter_fn_w; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_regfind_all_w';
function dg_reggroup_slice_w(match: Pdg_regexp_match_w; group: cint; subject: pcwchar; out_ptr: ppcwchar; out_len: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_reggroup_slice_w';
function dg_reggroup_copy_w(match: Pdg_regexp_match_w; group: cint; subject: pcwchar; dst: pcwchar; dst_size: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_reggroup_copy_w';
function dg_regreplace_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; replacement: pcwchar; global_: cint; exec_opts: dg_pcre2_uint32; out_len: psize_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_regreplace_w';
function dg_regreplace_cb_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; cb: dg_regexp_replace_fn_w; user_ctx: Pointer; global_: cint; exec_opts: dg_pcre2_uint32; out_len: psize_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_regreplace_cb_w';
function dg_regsplit_w(re: Pdg_regexp_w; subject: pcwchar; len: size_t; max_splits: size_t; exec_opts: dg_pcre2_uint32; out_count: psize_t): ppcwchar; cdecl; external LIBDGLIB_DLL name 'dg_regsplit_w';
procedure dg_regsplit_free_w(parts: ppcwchar; count: size_t); cdecl; external LIBDGLIB_DLL name 'dg_regsplit_free_w';
function dg_regescape_w(literal: pcwchar; len: size_t; out_len: psize_t): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_regescape_w';
procedure dg_regstrfree_w(str: pcwchar); cdecl; external LIBDGLIB_DLL name 'dg_regstrfree_w';
function dg_regerror_msg_w(errorcode: cint; buffer: pcwchar; bufflen: size_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_regerror_msg_w';
function dg_utf8_validate(src: pcuchar; len: size_t; err_offset: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf8_validate';
function dg_utf16_validate(src: Pdg_pcre2_uchar16; len: size_t; err_offset: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf16_validate';
function dg_utf8_decode_one(src: pcuchar; len: size_t; out_cp: Pdg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf8_decode_one';
function dg_utf8_encode_one(cp: dg_pcre2_uint32; dst: pcuchar): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf8_encode_one';
function dg_utf16_decode_one(src: Pdg_pcre2_uchar16; len: size_t; out_cp: Pdg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf16_decode_one';
function dg_utf16_encode_one(cp: dg_pcre2_uint32; dst: Pdg_pcre2_uchar16): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf16_encode_one';
function dg_utf8_to_utf16(src: pcuchar; src_len: size_t; dst: Pdg_pcre2_uchar16; dst_len: psize_t; flags: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf8_to_utf16';
function dg_utf16_to_utf8(src: Pdg_pcre2_uchar16; src_len: size_t; dst: pcuchar; dst_len: psize_t; flags: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf16_to_utf8';
function dg_utf8_to_utf32(src: pcuchar; src_len: size_t; dst: Pdg_pcre2_uchar32; dst_len: psize_t; flags: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf8_to_utf32';
function dg_utf32_to_utf8(src: Pdg_pcre2_uchar32; src_len: size_t; dst: pcuchar; dst_len: psize_t; flags: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf32_to_utf8';
function dg_utf16_to_utf32(src: Pdg_pcre2_uchar16; src_len: size_t; dst: Pdg_pcre2_uchar32; dst_len: psize_t; flags: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf16_to_utf32';
function dg_utf32_to_utf16(src: Pdg_pcre2_uchar32; src_len: size_t; dst: Pdg_pcre2_uchar16; dst_len: psize_t; flags: dg_pcre2_uint32): cint; cdecl; external LIBDGLIB_DLL name 'dg_utf32_to_utf16';
function dg_utf8_to_utf16_alloc(src: pcuchar; src_len: size_t; out_len: psize_t; flags: dg_pcre2_uint32): Pdg_pcre2_uchar16; cdecl; external LIBDGLIB_DLL name 'dg_utf8_to_utf16_alloc';
function dg_utf16_to_utf8_alloc(src: Pdg_pcre2_uchar16; src_len: size_t; out_len: psize_t; flags: dg_pcre2_uint32): pcuchar; cdecl; external LIBDGLIB_DLL name 'dg_utf16_to_utf8_alloc';
function dg_utf8_to_wstr_alloc(src: PAnsiChar; src_len: size_t; out_len: psize_t; flags: dg_pcre2_uint32): pcwchar; cdecl; external LIBDGLIB_DLL name 'dg_utf8_to_wstr_alloc';
function dg_wstr_to_utf8_alloc(src: pcwchar; src_len: size_t; out_len: psize_t; flags: dg_pcre2_uint32): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'dg_wstr_to_utf8_alloc';
procedure dg_utf16_swap_endian(buf: Pdg_pcre2_uchar16; len: size_t); cdecl; external LIBDGLIB_DLL name 'dg_utf16_swap_endian';
procedure dg_utf_free(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'dg_utf_free';
function dg_pcre2_compile_16(pattern: dg_pcre2_sptr16; length: dg_pcre2_size; options: dg_pcre2_uint32; errorcode: pcint; erroroffset: Pdg_pcre2_size; ccontext: Pdg_pcre2_compile_context): Pdg_pcre2_code_16; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_compile_16';
function dg_pcre2_code_copy_16(code: Pdg_pcre2_code_16): Pdg_pcre2_code_16; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_code_copy_16';
procedure dg_pcre2_code_free_16(code: Pdg_pcre2_code_16); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_code_free_16';
function dg_pcre2_pattern_info_16(code: Pdg_pcre2_code_16; what: dg_pcre2_uint32; where: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_pattern_info_16';
function dg_pcre2_match_data_create_16(ovecsize: dg_pcre2_uint32; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data_16; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_data_create_16';
function dg_pcre2_match_data_create_from_pattern_16(code: Pdg_pcre2_code_16; gcontext: Pdg_pcre2_general_context): Pdg_pcre2_match_data_16; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_data_create_from_pattern_16';
procedure dg_pcre2_match_data_free_16(match_data: Pdg_pcre2_match_data_16); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_data_free_16';
function dg_pcre2_get_ovector_pointer_16(match_data: Pdg_pcre2_match_data_16): Pdg_pcre2_size; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_ovector_pointer_16';
function dg_pcre2_get_ovector_count_16(match_data: Pdg_pcre2_match_data_16): dg_pcre2_uint32; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_ovector_count_16';
function dg_pcre2_get_startchar_16(match_data: Pdg_pcre2_match_data_16): dg_pcre2_size; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_startchar_16';
function dg_pcre2_match_16(code: Pdg_pcre2_code_16; subject: dg_pcre2_sptr16; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data_16; mcontext: Pdg_pcre2_match_context): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_match_16';
function dg_pcre2_substring_number_from_name_16(code: Pdg_pcre2_code_16; name_: dg_pcre2_sptr16): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_number_from_name_16';
function dg_pcre2_substring_length_bynumber_16(match_data: Pdg_pcre2_match_data_16; number: dg_pcre2_uint32; length: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_length_bynumber_16';
function dg_pcre2_substring_length_byname_16(match_data: Pdg_pcre2_match_data_16; name_: dg_pcre2_sptr16; length: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_length_byname_16';
function dg_pcre2_substring_copy_bynumber_16(match_data: Pdg_pcre2_match_data_16; number: dg_pcre2_uint32; buffer: Pdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_copy_bynumber_16';
function dg_pcre2_substring_copy_byname_16(match_data: Pdg_pcre2_match_data_16; name_: dg_pcre2_sptr16; buffer: Pdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_copy_byname_16';
function dg_pcre2_substring_get_bynumber_16(match_data: Pdg_pcre2_match_data_16; number: dg_pcre2_uint32; bufferptr: PPdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_get_bynumber_16';
function dg_pcre2_substring_get_byname_16(match_data: Pdg_pcre2_match_data_16; name_: dg_pcre2_sptr16; bufferptr: PPdg_pcre2_uchar16; bufflen: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_get_byname_16';
procedure dg_pcre2_substring_free_16(buffer: Pdg_pcre2_uchar16); cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substring_free_16';
function dg_pcre2_substitute_16(code: Pdg_pcre2_code_16; subject: dg_pcre2_sptr16; length: dg_pcre2_size; startoffset: dg_pcre2_size; options: dg_pcre2_uint32; match_data: Pdg_pcre2_match_data_16; mcontext: Pdg_pcre2_match_context; replacement: dg_pcre2_sptr16; rlength: dg_pcre2_size; outputbuffer: Pdg_pcre2_uchar16; outlengthptr: Pdg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_substitute_16';
function dg_pcre2_get_error_message_16(errorcode: cint; buffer: Pdg_pcre2_uchar16; bufflen: dg_pcre2_size): cint; cdecl; external LIBDGLIB_DLL name 'dg_pcre2_get_error_message_16';

{ --- json.h --- }
function json_sax_parse_str(src: PAnsiChar; len: size_t; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: cint): cint; cdecl; external LIBDGLIB_DLL name 'json_sax_parse_str';
function json_sax_parse_file(filename: PAnsiChar; wfilename: pcwchar; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: cint): cint; cdecl; external LIBDGLIB_DLL name 'json_sax_parse_file';
function json_parse_str(src: PAnsiChar; len: size_t; encoding: cint; err: Pjson_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'json_parse_str';
function json_parse_file(filename: PAnsiChar; wfilename: pcwchar; encoding: cint; err: Pjson_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'json_parse_file';
procedure json_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'json_freenode';
procedure json_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'json_freenode_cb';
procedure json_kill(doc: Pdom_tree); cdecl; external LIBDGLIB_DLL name 'json_kill';
function json_root(doc: Pdom_tree): Pjson_node; cdecl; external LIBDGLIB_DLL name 'json_root';
function json_object_get(obj: Pjson_node; key: PAnsiChar): Pjson_node; cdecl; external LIBDGLIB_DLL name 'json_object_get';
function json_array_get(arr: Pjson_node; index_: size_t): Pjson_node; cdecl; external LIBDGLIB_DLL name 'json_array_get';
function json_get_cstr(node: Pjson_node; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'json_get_cstr';
function json_get_num(node: Pjson_node; fallback: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'json_get_num';
function json_get_int(node: Pjson_node; fallback: clong): clong; cdecl; external LIBDGLIB_DLL name 'json_get_int';
function json_get_bool(node: Pjson_node; fallback: cint): cint; cdecl; external LIBDGLIB_DLL name 'json_get_bool';
function json_to_sbuf(doc: Pdom_tree; out_: Psbuf; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'json_to_sbuf';
function json_dump_tofile(doc: Pdom_tree; astr: PAnsiChar; wstr: pcwchar; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'json_dump_tofile';

{ --- ini.h --- }
function ini_create: Pdom_tree; cdecl; external LIBDGLIB_DLL name 'ini_create';
function ini_parse_str(src: PAnsiChar; len: size_t; err: Pini_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'ini_parse_str';
function ini_parse_file(filename: PAnsiChar; wfilename: pcwchar; err: Pini_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'ini_parse_file';
function ini_to_sbuf(doc: Pdom_tree; out_: Psbuf; crlf: cint): cint; cdecl; external LIBDGLIB_DLL name 'ini_to_sbuf';
function ini_save_file(doc: Pdom_tree; filename: PAnsiChar; wfilename: pcwchar; crlf: cint): cint; cdecl; external LIBDGLIB_DLL name 'ini_save_file';
procedure ini_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'ini_freenode';
procedure ini_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'ini_freenode_cb';
procedure ini_kill(doc: Pdom_tree); cdecl; external LIBDGLIB_DLL name 'ini_kill';
function ini_find_section(doc: Pdom_tree; section: PAnsiChar): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_find_section';
function ini_ensure_section(doc: Pdom_tree; section: PAnsiChar): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_ensure_section';
function ini_find_entry(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_find_entry';
function ini_delete_key(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'ini_delete_key';
function ini_delete_section(doc: Pdom_tree; section: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'ini_delete_section';
function ini_add_comment(doc: Pdom_tree; section: PAnsiChar; comment: PAnsiChar; comment_char: cchar): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_add_comment';
function ini_insert_comment_before(doc: Pdom_tree; target: Pini_node; comment: PAnsiChar; comment_char: cchar): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_insert_comment_before';
function ini_set_inline_comment(node: Pini_node; comment: PAnsiChar; comment_char: cchar): cint; cdecl; external LIBDGLIB_DLL name 'ini_set_inline_comment';
function ini_get_str(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'ini_get_str';
function ini_get_int(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: clong): clong; cdecl; external LIBDGLIB_DLL name 'ini_get_int';
function ini_get_double(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: cdouble): cdouble; cdecl; external LIBDGLIB_DLL name 'ini_get_double';
function ini_get_bool(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; fallback: cint): cint; cdecl; external LIBDGLIB_DLL name 'ini_get_bool';
function ini_set_str(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: PAnsiChar): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_set_str';
function ini_set_int(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: clong): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_set_int';
function ini_set_double(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: cdouble): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_set_double';
function ini_set_bool(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; value: cint): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_set_bool';
function ini_set_hex(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; data: Pointer; len: size_t; uppercase: cint): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_set_hex';
function ini_get_hex(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_buf: Pointer; max_len: size_t; out_len: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'ini_get_hex';
function ini_get_hex_sbuf(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_bin: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'ini_get_hex_sbuf';
function ini_set_base64(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; data: Pointer; len: size_t): Pini_node; cdecl; external LIBDGLIB_DLL name 'ini_set_base64';
function ini_get_base64(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_buf: Pointer; max_len: size_t; out_len: psize_t): cint; cdecl; external LIBDGLIB_DLL name 'ini_get_base64';
function ini_get_base64_sbuf(doc: Pdom_tree; section: PAnsiChar; key: PAnsiChar; out_bin: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'ini_get_base64_sbuf';
function ini_encode_hex(data: Pointer; len: size_t; uppercase: cint; out_: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'ini_encode_hex';
function ini_decode_hex(hex_str: PAnsiChar; hex_len: size_t; out_bin: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'ini_decode_hex';
function ini_encode_base64(data: Pointer; len: size_t; out_: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'ini_encode_base64';
function ini_decode_base64(b64_str: PAnsiChar; b64_len: size_t; out_bin: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'ini_decode_base64';

{ --- xml.h --- }
function xml_sax_parse_str(src: PAnsiChar; len: size_t; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: cint; options: cint): cint; cdecl; external LIBDGLIB_DLL name 'xml_sax_parse_str';
function xml_sax_parse_file(filename: PAnsiChar; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: cint; options: cint): cint; cdecl; external LIBDGLIB_DLL name 'xml_sax_parse_file';
function xml_parse_str(src: PAnsiChar; len: size_t; encoding: cint; options: cint; err: Pxml_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'xml_parse_str';
function xml_parse_file(filename: PAnsiChar; encoding: cint; options: cint; err: Pxml_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'xml_parse_file';
function xml_new_element(name_: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_new_element';
function xml_new_attr(name_: PAnsiChar; value: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_new_attr';
function xml_new_text(text_: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_new_text';
function xml_new_cdata(data: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_new_cdata';
function xml_new_comment(text_: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_new_comment';
function xml_new_pi(target: PAnsiChar; data: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_new_pi';
procedure xml_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'xml_freenode';
procedure xml_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'xml_freenode_cb';
procedure xml_kill(doc: Pdom_tree); cdecl; external LIBDGLIB_DLL name 'xml_kill';
function xml_root(doc: Pdom_tree): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_root';
function xml_first_attr(elem: Pxml_node): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_first_attr';
function xml_next_attr(attr: Pxml_node): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_next_attr';
function xml_get_attr(elem: Pxml_node; name_: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_get_attr';
function xml_get_attr_cstr(elem: Pxml_node; name_: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'xml_get_attr_cstr';
function xml_set_attr(doc: Pdom_tree; elem: Pxml_node; name_: PAnsiChar; value: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_set_attr';
function xml_remove_attr(doc: Pdom_tree; elem: Pxml_node; name_: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'xml_remove_attr';
function xml_first_child_elem(parent: Pxml_node): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_first_child_elem';
function xml_next_sibling_elem(elem: Pxml_node): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_next_sibling_elem';
function xml_find_elem(parent: Pxml_node; tag_name: PAnsiChar): Pxml_node; cdecl; external LIBDGLIB_DLL name 'xml_find_elem';
function xml_elem_text(elem: Pxml_node; out_: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'xml_elem_text';
function xml_elem_text_cstr(elem: Pxml_node; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'xml_elem_text_cstr';
function xml_to_sbuf(doc: Pdom_tree; out_: Psbuf; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'xml_to_sbuf';
function xml_dump_tofile(doc: Pdom_tree; filename: PAnsiChar; wfilename: pcwchar; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'xml_dump_tofile';

{ --- html.h --- }
function html_sax_parse_str(src: PAnsiChar; len: size_t; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_sax_parse_str';
function html_sax_parse_file(filename: PAnsiChar; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_sax_parse_file';
function html_sax_extract_links(src: PAnsiChar; len: size_t; on_res: html_res_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'html_sax_extract_links';
function html_sax_extract_images(src: PAnsiChar; len: size_t; on_res: html_res_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'html_sax_extract_images';
function html_sax_extract_stylesheets(src: PAnsiChar; len: size_t; on_res: html_res_visit_fn; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'html_sax_extract_stylesheets';
function html_parse_str(src: PAnsiChar; len: size_t; base_url: PAnsiChar; options: cint; err: Phtml_error): Phtml_doc; cdecl; external LIBDGLIB_DLL name 'html_parse_str';
function html_parse_file(filename: PAnsiChar; base_url: PAnsiChar; options: cint; err: Phtml_error): Phtml_doc; cdecl; external LIBDGLIB_DLL name 'html_parse_file';
procedure html_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'html_freenode';
procedure html_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'html_freenode_cb';
procedure html_kill(doc: Phtml_doc); cdecl; external LIBDGLIB_DLL name 'html_kill';
function html_doc_links(doc: Phtml_doc): Phtml_resource; cdecl; external LIBDGLIB_DLL name 'html_doc_links';
function html_doc_images(doc: Phtml_doc): Phtml_resource; cdecl; external LIBDGLIB_DLL name 'html_doc_images';
function html_doc_stylesheets(doc: Phtml_doc): Phtml_resource; cdecl; external LIBDGLIB_DLL name 'html_doc_stylesheets';
function html_doc_scripts(doc: Phtml_doc): Phtml_resource; cdecl; external LIBDGLIB_DLL name 'html_doc_scripts';
function html_doc_all_resources(doc: Phtml_doc): Phtml_resource; cdecl; external LIBDGLIB_DLL name 'html_doc_all_resources';
function html_doc_refresh_resources(doc: Phtml_doc; base_url: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_doc_refresh_resources';
function html_new_element(tag: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_new_element';
function html_new_attr(name_: PAnsiChar; value: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_new_attr';
function html_new_text(text_: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_new_text';
function html_new_comment(comment: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_new_comment';
function html_root(doc: Phtml_doc): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_root';
function html_get_element_by_id(doc: Phtml_doc; id: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_get_element_by_id';
function html_first_attr(elem: Phtml_node): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_first_attr';
function html_next_attr(attr: Phtml_node): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_next_attr';
function html_get_attr(elem: Phtml_node; name_: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_get_attr';
function html_get_attr_cstr(elem: Phtml_node; name_: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'html_get_attr_cstr';
function html_set_attr(doc: Phtml_doc; elem: Phtml_node; name_: PAnsiChar; value: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_set_attr';
function html_remove_attr(doc: Phtml_doc; elem: Phtml_node; name_: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_remove_attr';
function html_first_child_elem(parent: Phtml_node): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_first_child_elem';
function html_next_sibling_elem(elem: Phtml_node): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_next_sibling_elem';
function html_find_elem(subtree_root: Phtml_node; tag_name: PAnsiChar): Phtml_node; cdecl; external LIBDGLIB_DLL name 'html_find_elem';
function html_inner_text(elem: Phtml_node; out_: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'html_inner_text';
function html_script_get_code(script_elem: Phtml_node): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'html_script_get_code';
function html_script_set_code(doc: Phtml_doc; script_elem: Phtml_node; js_code: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_script_set_code';
function html_doc_get_all_js(doc: Phtml_doc; out_: Psbuf; separator: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_doc_get_all_js';
function html_style_get_code(style_elem: Phtml_node): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'html_style_get_code';
function html_style_set_code(doc: Phtml_doc; style_elem: Phtml_node; css_code: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_style_set_code';
function html_to_sbuf(doc: Phtml_doc; out_: Psbuf; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_to_sbuf';
function html_save_file(doc: Phtml_doc; filename: PAnsiChar; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_save_file';
function html_uri_init: Phtml_uri; cdecl; external LIBDGLIB_DLL name 'html_uri_init';
procedure html_uri_clear(uri: Phtml_uri); cdecl; external LIBDGLIB_DLL name 'html_uri_clear';
procedure html_uri_kill(uri: Phtml_uri); cdecl; external LIBDGLIB_DLL name 'html_uri_kill';
function html_uri_parse(uri: Phtml_uri; str: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_parse';
function html_uri_compose(uri: Phtml_uri; out_: Psbuf; include_fragment: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_compose';
function html_uri_resolve(base: Phtml_uri; rel: Phtml_uri; out_: Phtml_uri): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_resolve';
function html_uri_resolve_str(base_url: PAnsiChar; rel_url: PAnsiChar; out_url: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_resolve_str';
function html_uri_normalize(uri: Phtml_uri): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_normalize';
function html_uri_encode(str: PAnsiChar; len: size_t; out_: Psbuf; encode_slash: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_encode';
function html_uri_decode(str: PAnsiChar; len: size_t; out_: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_decode';
function html_uri_get_query_param(uri: Phtml_uri; key: PAnsiChar; out_val: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_get_query_param';
function html_uri_set_query_param(uri: Phtml_uri; key: PAnsiChar; val: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_set_query_param';
function html_uri_remove_query_param(uri: Phtml_uri; key: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_remove_query_param';
function html_uri_is_fetchable(uri: Phtml_uri): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_is_fetchable';
function html_uri_is_same_host(a: Phtml_uri; b: Phtml_uri): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_is_same_host';
function html_uri_is_same_domain(candidate: Phtml_uri; domain: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_is_same_domain';
function html_uri_is_in_scope(root_scope: Phtml_uri; target: Phtml_uri): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_is_in_scope';
function html_uri_to_local_path(uri: Phtml_uri; root_dir: PAnsiChar; default_index: PAnsiChar; out_path: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_to_local_path';
function html_uri_make_relative(from_file: PAnsiChar; to_file: PAnsiChar; out_rel: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'html_uri_make_relative';
function html_crawl_set_init: Phtml_crawl_set; cdecl; external LIBDGLIB_DLL name 'html_crawl_set_init';
procedure html_crawl_set_kill(cs: Phtml_crawl_set); cdecl; external LIBDGLIB_DLL name 'html_crawl_set_kill';
function html_crawl_set_allow_type(cs: Phtml_crawl_set; type_: html_res_type; enabled: cint): cint; cdecl; external LIBDGLIB_DLL name 'html_crawl_set_allow_type';
function html_crawl_set_is_type_allowed(cs: Phtml_crawl_set; type_: html_res_type): cint; cdecl; external LIBDGLIB_DLL name 'html_crawl_set_is_type_allowed';
function html_crawl_set_mark_visited(cs: Phtml_crawl_set; url: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_crawl_set_mark_visited';
function html_crawl_set_has_visited(cs: Phtml_crawl_set; url: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'html_crawl_set_has_visited';

{ --- css.h --- }
function css_parse_str(src: PAnsiChar; len: size_t; options: cint; err: Pcss_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'css_parse_str';
function css_parse_file(filename: PAnsiChar; wfilename: pcwchar; options: cint; err: Pcss_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'css_parse_file';
function css_new_stylesheet: Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_new_stylesheet';
function css_new_rule(selector: PAnsiChar): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_new_rule';
function css_new_declaration(prop: PAnsiChar; value: PAnsiChar; important: cint): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_new_declaration';
function css_new_at_rule(name_: PAnsiChar; prelude: PAnsiChar; is_block: cint): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_new_at_rule';
function css_new_comment(text_: PAnsiChar): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_new_comment';
procedure css_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'css_freenode';
procedure css_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'css_freenode_cb';
procedure css_kill(doc: Pdom_tree); cdecl; external LIBDGLIB_DLL name 'css_kill';
function css_root(doc: Pdom_tree): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_root';
function css_selector_list_match(selector_list: PAnsiChar; single_selector: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'css_selector_list_match';
function css_find_rule(scope: Pcss_node; selector: PAnsiChar): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_find_rule';
function css_find_at_rule(scope: Pcss_node; name_: PAnsiChar; prelude_substr: PAnsiChar): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_find_at_rule';
function css_get_decl(rule_or_at: Pcss_node; prop: PAnsiChar): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_get_decl';
function css_get_prop(rule_or_at: Pcss_node; prop: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'css_get_prop';
function css_set_prop(doc: Pdom_tree; rule_or_at: Pcss_node; prop: PAnsiChar; value: PAnsiChar; important: cint): Pcss_node; cdecl; external LIBDGLIB_DLL name 'css_set_prop';
function css_remove_prop(doc: Pdom_tree; rule_or_at: Pcss_node; prop: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'css_remove_prop';
function css_to_sbuf(doc: Pdom_tree; out_: Psbuf; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'css_to_sbuf';
function css_save_file(doc: Pdom_tree; filename: PAnsiChar; wfilename: pcwchar; pretty: cint): cint; cdecl; external LIBDGLIB_DLL name 'css_save_file';

{ --- csv.h --- }
procedure csv_options_default(opts: Pcsv_options); cdecl; external LIBDGLIB_DLL name 'csv_options_default';
function csv_sax_parse_str(data: PAnsiChar; len: size_t; opts: Pcsv_options; cb: Pcsv_sax_callbacks; user_ctx: Pointer; err_out: Pcsv_error): cint; cdecl; external LIBDGLIB_DLL name 'csv_sax_parse_str';
function csv_sax_parse_file(path: PAnsiChar; opts: Pcsv_options; cb: Pcsv_sax_callbacks; user_ctx: Pointer; err_out: Pcsv_error): cint; cdecl; external LIBDGLIB_DLL name 'csv_sax_parse_file';
function csv_doc_create(opts: Pcsv_options): Pcsv_doc; cdecl; external LIBDGLIB_DLL name 'csv_doc_create';
function csv_parse_str(data: PAnsiChar; len: size_t; opts: Pcsv_options; err_out: Pcsv_error): Pcsv_doc; cdecl; external LIBDGLIB_DLL name 'csv_parse_str';
function csv_parse_file(path: PAnsiChar; opts: Pcsv_options; err_out: Pcsv_error): Pcsv_doc; cdecl; external LIBDGLIB_DLL name 'csv_parse_file';
procedure csv_doc_destroy(doc: Pcsv_doc); cdecl; external LIBDGLIB_DLL name 'csv_doc_destroy';
function csv_doc_row_count(doc: Pcsv_doc): size_t; cdecl; external LIBDGLIB_DLL name 'csv_doc_row_count';
function csv_doc_col_count(doc: Pcsv_doc; row_idx: size_t): size_t; cdecl; external LIBDGLIB_DLL name 'csv_doc_col_count';
function csv_doc_header_count(doc: Pcsv_doc): size_t; cdecl; external LIBDGLIB_DLL name 'csv_doc_header_count';
function csv_doc_header(doc: Pcsv_doc; col_idx: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'csv_doc_header';
function csv_doc_col_index(doc: Pcsv_doc; col_name: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_col_index';
function csv_doc_get(doc: Pcsv_doc; row_idx: size_t; col_idx: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'csv_doc_get';
function csv_doc_get_by_name(doc: Pcsv_doc; row_idx: size_t; col_name: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'csv_doc_get_by_name';
function csv_doc_get_long(doc: Pcsv_doc; row_idx: size_t; col_idx: size_t; out_val: pclong): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_get_long';
function csv_doc_get_double(doc: Pcsv_doc; row_idx: size_t; col_idx: size_t; out_val: pcdouble): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_get_double';
function csv_doc_foreach_row(doc: Pcsv_doc; visit: csv_row_visit; user_ctx: Pointer): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_foreach_row';
function csv_doc_set_headers(doc: Pcsv_doc; names: ppcchar; count: size_t): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_set_headers';
function csv_doc_add_row(doc: Pcsv_doc; fields: ppcchar; count: size_t): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_add_row';
function csv_doc_set_cell(doc: Pcsv_doc; row_idx: size_t; col_idx: size_t; val: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_set_cell';
function csv_doc_remove_row(doc: Pcsv_doc; row_idx: size_t): cint; cdecl; external LIBDGLIB_DLL name 'csv_doc_remove_row';
function csv_to_sbuf(doc: Pcsv_doc; out_: Psbuf; quote_all: cint): cint; cdecl; external LIBDGLIB_DLL name 'csv_to_sbuf';
function csv_save_file(doc: Pcsv_doc; path: PAnsiChar; quote_all: cint): cint; cdecl; external LIBDGLIB_DLL name 'csv_save_file';

{ --- netrc.h --- }
function netrc_parse_str(src: PAnsiChar; len: size_t; options: cint; err: Pnetrc_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'netrc_parse_str';
function netrc_parse_file(filename: PAnsiChar; wfilename: pcwchar; options: cint; err: Pnetrc_error): Pdom_tree; cdecl; external LIBDGLIB_DLL name 'netrc_parse_file';
function netrc_new_root: Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_root';
function netrc_new_machine(hostname: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_machine';
function netrc_new_default: Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_default';
function netrc_new_field(type_: netrc_type; value: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_field';
function netrc_new_macdef(name_: PAnsiChar; body: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_macdef';
function netrc_new_comment(text_: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_comment';
function netrc_new_blank: Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_new_blank';
procedure netrc_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'netrc_freenode';
procedure netrc_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'netrc_freenode_cb';
procedure netrc_kill(doc: Pdom_tree); cdecl; external LIBDGLIB_DLL name 'netrc_kill';
function netrc_root(doc: Pdom_tree): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_root';
function netrc_find_machine(doc: Pdom_tree; hostname: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_find_machine';
function netrc_find_default(doc: Pdom_tree): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_find_default';
function netrc_lookup(doc: Pdom_tree; hostname: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_lookup';
function netrc_get_login(machine: Pnetrc_node): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'netrc_get_login';
function netrc_get_password(machine: Pnetrc_node): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'netrc_get_password';
function netrc_get_account(machine: Pnetrc_node): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'netrc_get_account';
function netrc_get_macdef(machine: Pnetrc_node; macro_name: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'netrc_get_macdef';
function netrc_get_credentials(doc: Pdom_tree; hostname: PAnsiChar; out_login: ppcchar; out_password: ppcchar; out_account: ppcchar): cint; cdecl; external LIBDGLIB_DLL name 'netrc_get_credentials';
function netrc_set_field(doc: Pdom_tree; machine: Pnetrc_node; type_: netrc_type; value: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'netrc_set_field';
function netrc_set_machine(doc: Pdom_tree; hostname: PAnsiChar; login: PAnsiChar; password: PAnsiChar; account: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_set_machine';
function netrc_set_default(doc: Pdom_tree; login: PAnsiChar; password: PAnsiChar; account: PAnsiChar): Pnetrc_node; cdecl; external LIBDGLIB_DLL name 'netrc_set_default';
function netrc_remove_machine(doc: Pdom_tree; hostname: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'netrc_remove_machine';
function netrc_to_sbuf(doc: Pdom_tree; out_: Psbuf): cint; cdecl; external LIBDGLIB_DLL name 'netrc_to_sbuf';
function netrc_save_file(doc: Pdom_tree; filename: PAnsiChar; wfilename: pcwchar): cint; cdecl; external LIBDGLIB_DLL name 'netrc_save_file';

{ --- httpconf.h --- }
function httpd_sax_parse_str(src: PAnsiChar; len: size_t; base_dir: PAnsiChar; cb: Phttpd_sax_callbacks; user_ctx: Pointer; options: cint; err: Phttpd_error): cint; cdecl; external LIBDGLIB_DLL name 'httpd_sax_parse_str';
function httpd_sax_parse_file(filename: PAnsiChar; wfilename: pcwchar; cb: Phttpd_sax_callbacks; user_ctx: Pointer; options: cint; err: Phttpd_error): cint; cdecl; external LIBDGLIB_DLL name 'httpd_sax_parse_file';
function httpd_parse_str(src: PAnsiChar; len: size_t; base_dir: PAnsiChar; options: cint; err: Phttpd_error): Phttpd_conf; cdecl; external LIBDGLIB_DLL name 'httpd_parse_str';
function httpd_parse_file(filename: PAnsiChar; wfilename: pcwchar; options: cint; err: Phttpd_error): Phttpd_conf; cdecl; external LIBDGLIB_DLL name 'httpd_parse_file';
procedure httpd_kill(conf: Phttpd_conf); cdecl; external LIBDGLIB_DLL name 'httpd_kill';
function httpd_root(conf: Phttpd_conf): Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_root';
function httpd_find_first(conf: Phttpd_conf; name_: PAnsiChar): Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_find_first';
function httpd_next_match(node: Phttpd_node): Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_next_match';
function httpd_node_file(conf: Phttpd_conf; node: Phttpd_node): Phttpd_file; cdecl; external LIBDGLIB_DLL name 'httpd_node_file';
function httpd_get_arg(node: Phttpd_node; idx: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'httpd_get_arg';
function httpd_new_directive(name_: PAnsiChar; argv: ppcchar; argc: size_t): Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_new_directive';
function httpd_new_section(name_: PAnsiChar; argv: ppcchar; argc: size_t): Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_new_section';
function httpd_new_comment(text_: PAnsiChar): Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_new_comment';
function httpd_new_blank: Phttpd_node; cdecl; external LIBDGLIB_DLL name 'httpd_new_blank';
procedure httpd_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'httpd_freenode';
procedure httpd_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'httpd_freenode_cb';
function httpd_append_node(conf: Phttpd_conf; parent: Phttpd_node; child: Phttpd_node): cint; cdecl; external LIBDGLIB_DLL name 'httpd_append_node';
function httpd_set_directive_args(conf: Phttpd_conf; node: Phttpd_node; argv: ppcchar; argc: size_t): cint; cdecl; external LIBDGLIB_DLL name 'httpd_set_directive_args';
function httpd_remove_node(conf: Phttpd_conf; node: Phttpd_node): cint; cdecl; external LIBDGLIB_DLL name 'httpd_remove_node';
function httpd_to_sbuf(conf: Phttpd_conf; subtree: Phttpd_node; out_: Psbuf; expand_includes: cint): cint; cdecl; external LIBDGLIB_DLL name 'httpd_to_sbuf';
function httpd_save_file(conf: Phttpd_conf; filename: PAnsiChar; wfilename: pcwchar; expand_includes: cint): cint; cdecl; external LIBDGLIB_DLL name 'httpd_save_file';
function httpd_save_dirty(conf: Phttpd_conf): cint; cdecl; external LIBDGLIB_DLL name 'httpd_save_dirty';

{ --- smbconf.h --- }
function smb_sax_parse_str(src: PAnsiChar; len: size_t; base_dir: PAnsiChar; cb: Psmb_sax_callbacks; user_ctx: Pointer; options: cint; err: Psmb_error): cint; cdecl; external LIBDGLIB_DLL name 'smb_sax_parse_str';
function smb_sax_parse_file(filename: PAnsiChar; wfilename: pcwchar; cb: Psmb_sax_callbacks; user_ctx: Pointer; options: cint; err: Psmb_error): cint; cdecl; external LIBDGLIB_DLL name 'smb_sax_parse_file';
function smb_create: Psmb_conf; cdecl; external LIBDGLIB_DLL name 'smb_create';
function smb_parse_str(src: PAnsiChar; len: size_t; base_dir: PAnsiChar; options: cint; err: Psmb_error): Psmb_conf; cdecl; external LIBDGLIB_DLL name 'smb_parse_str';
function smb_parse_file(filename: PAnsiChar; wfilename: pcwchar; options: cint; err: Psmb_error): Psmb_conf; cdecl; external LIBDGLIB_DLL name 'smb_parse_file';
procedure smb_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'smb_freenode';
procedure smb_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'smb_freenode_cb';
procedure smb_kill(conf: Psmb_conf); cdecl; external LIBDGLIB_DLL name 'smb_kill';
function smb_root(conf: Psmb_conf): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_root';
function smb_node_file(conf: Psmb_conf; node: Psmb_node): Psmb_file; cdecl; external LIBDGLIB_DLL name 'smb_node_file';
function smb_find_section(conf: Psmb_conf; section: PAnsiChar): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_find_section';
function smb_find_param(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_find_param';
function smb_get_str(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'smb_get_str';
function smb_get_str_effective(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; fallback: PAnsiChar): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'smb_get_str_effective';
function smb_get_int(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; fallback: clong): clong; cdecl; external LIBDGLIB_DLL name 'smb_get_int';
function smb_get_bool(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; fallback: cint): cint; cdecl; external LIBDGLIB_DLL name 'smb_get_bool';
function smb_ensure_section(conf: Psmb_conf; section: PAnsiChar): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_ensure_section';
function smb_set_str(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; value: PAnsiChar): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_set_str';
function smb_set_int(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; value: clong): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_set_int';
function smb_set_octal(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; value: culong): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_set_octal';
function smb_set_bool(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar; value: cint): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_set_bool';
function smb_add_comment(conf: Psmb_conf; section: PAnsiChar; text_: PAnsiChar; comment_char: cchar): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_add_comment';
function smb_insert_comment_before(conf: Psmb_conf; target: Psmb_node; text_: PAnsiChar; comment_char: cchar): Psmb_node; cdecl; external LIBDGLIB_DLL name 'smb_insert_comment_before';
function smb_delete_param(conf: Psmb_conf; section: PAnsiChar; key: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'smb_delete_param';
function smb_delete_section(conf: Psmb_conf; section: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'smb_delete_section';
function smb_to_sbuf(conf: Psmb_conf; subtree: Psmb_node; out_: Psbuf; expand_includes: cint): cint; cdecl; external LIBDGLIB_DLL name 'smb_to_sbuf';
function smb_save_file(conf: Psmb_conf; filename: PAnsiChar; wfilename: pcwchar; expand_includes: cint): cint; cdecl; external LIBDGLIB_DLL name 'smb_save_file';
function smb_save_dirty(conf: Psmb_conf): cint; cdecl; external LIBDGLIB_DLL name 'smb_save_dirty';

{ --- sqconf.h --- }
function squid_sax_parse_str(src: PAnsiChar; len: size_t; base_dir: PAnsiChar; cb: Psquid_sax_callbacks; user_ctx: Pointer; options: cint; err: Psquid_error): cint; cdecl; external LIBDGLIB_DLL name 'squid_sax_parse_str';
function squid_sax_parse_file(filename: PAnsiChar; wfilename: pcwchar; cb: Psquid_sax_callbacks; user_ctx: Pointer; options: cint; err: Psquid_error): cint; cdecl; external LIBDGLIB_DLL name 'squid_sax_parse_file';
function squid_parse_str(src: PAnsiChar; len: size_t; base_dir: PAnsiChar; options: cint; err: Psquid_error): Psquid_conf; cdecl; external LIBDGLIB_DLL name 'squid_parse_str';
function squid_parse_file(filename: PAnsiChar; wfilename: pcwchar; options: cint; err: Psquid_error): Psquid_conf; cdecl; external LIBDGLIB_DLL name 'squid_parse_file';
procedure squid_kill(conf: Psquid_conf); cdecl; external LIBDGLIB_DLL name 'squid_kill';
function squid_root(conf: Psquid_conf): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_root';
function squid_find_first(conf: Psquid_conf; name_: PAnsiChar): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_find_first';
function squid_next_match(node: Psquid_node): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_next_match';
function squid_find_acl(conf: Psquid_conf; acl_name: PAnsiChar): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_find_acl';
function squid_next_acl(acl_node: Psquid_node): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_next_acl';
function squid_node_file(conf: Psquid_conf; node: Psquid_node): Psquid_file; cdecl; external LIBDGLIB_DLL name 'squid_node_file';
function squid_get_arg(node: Psquid_node; idx: size_t): PAnsiChar; cdecl; external LIBDGLIB_DLL name 'squid_get_arg';
function squid_new_directive(name_: PAnsiChar; argv: ppcchar; argc: size_t): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_new_directive';
function squid_new_if(argv: ppcchar; argc: size_t): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_new_if';
function squid_new_comment(text_: PAnsiChar): Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_new_comment';
function squid_new_blank: Psquid_node; cdecl; external LIBDGLIB_DLL name 'squid_new_blank';
procedure squid_freenode(ptr: Pointer); cdecl; external LIBDGLIB_DLL name 'squid_freenode';
procedure squid_freenode_cb(ptr: Pointer; user_ctx: Pointer); cdecl; external LIBDGLIB_DLL name 'squid_freenode_cb';
function squid_append_node(conf: Psquid_conf; parent: Psquid_node; child: Psquid_node): cint; cdecl; external LIBDGLIB_DLL name 'squid_append_node';
function squid_set_directive_args(conf: Psquid_conf; node: Psquid_node; argv: ppcchar; argc: size_t): cint; cdecl; external LIBDGLIB_DLL name 'squid_set_directive_args';
function squid_set_inline_comment(conf: Psquid_conf; node: Psquid_node; comment: PAnsiChar): cint; cdecl; external LIBDGLIB_DLL name 'squid_set_inline_comment';
function squid_remove_node(conf: Psquid_conf; node: Psquid_node): cint; cdecl; external LIBDGLIB_DLL name 'squid_remove_node';
function squid_to_sbuf(conf: Psquid_conf; subtree: Psquid_node; out_: Psbuf; expand_includes: cint): cint; cdecl; external LIBDGLIB_DLL name 'squid_to_sbuf';
function squid_save_file(conf: Psquid_conf; filename: PAnsiChar; wfilename: pcwchar; expand_includes: cint): cint; cdecl; external LIBDGLIB_DLL name 'squid_save_file';
function squid_save_dirty(conf: Psquid_conf): cint; cdecl; external LIBDGLIB_DLL name 'squid_save_dirty';

{ ==============================================================================
  Native Delphi / Free Pascal TStream Counterparts for Omitted C FILE * Routines
  (All 41 C FILE * dump / save / parse / getopt-help / getline functions)
============================================================================== }
type
  { Delphi TStream print callback used by avl_dump, rb_dump, heap_dump,
    dom_dump, dg_dump, mmap_dump, and trie_dump (pass nil for hex address). }
  TdgStreamPrintFn = procedure(Stream: TStream; data: Pointer; user_ctx: Pointer);

{ --- Container Dumpers (TStream) --- }
procedure avl_dump(t: Pavltree; Stream: TStream; print_fn: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure rb_dump(t: Prbtree; Stream: TStream; print_fn: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure heap_dump(h: Pheap; Stream: TStream; print_fn: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure dom_dump(t: Pdom_tree; Stream: TStream; print_fn: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure dom_dump_subtree(subtree_root: Pointer; Stream: TStream; print_fn: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure dg_dump(g: Pdigraph; Stream: TStream; print_v: TdgStreamPrintFn = nil; print_e: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure mmap_dump(mm: Pmultimap; Stream: TStream; print_key: TdgStreamPrintFn = nil; print_val: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure trie_dump(t: Ptrie; Stream: TStream; print_fn: TdgStreamPrintFn = nil; user_ctx: Pointer = nil);
procedure dg_mat2d_dump(m: Pdg_mat2d; Stream: TStream);
procedure dg_mat3d_dump(m: Pdg_mat3d; Stream: TStream);

{ --- Parser Stream Loaders, Serializers & Tree Dumpers (TStream) --- }
function  json_sax_parse_stream(Stream: TStream; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: cint): cint;
function  json_parse_stream(Stream: TStream; encoding: cint; err: Pjson_error): Pdom_tree;
function  json_dump(doc: Pdom_tree; Stream: TStream; pretty: cint): cint;
procedure json_dump_tree(doc: Pdom_tree; Stream: TStream);

function  xml_sax_parse_stream(Stream: TStream; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: cint; options: cint): cint;
function  xml_parse_stream(Stream: TStream; encoding: cint; options: cint; err: Pxml_error): Pdom_tree;
function  xml_dump(doc: Pdom_tree; Stream: TStream; pretty: cint): cint;
procedure xml_dump_tree(doc: Pdom_tree; Stream: TStream);

function  html_sax_parse_stream(Stream: TStream; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: cint): cint;
function  html_parse_stream(Stream: TStream; base_url: PAnsiChar; options: cint; err: Phtml_error): Phtml_doc;
procedure html_dump_tree(doc: Phtml_doc; Stream: TStream);

function  css_parse_stream(Stream: TStream; options: cint; err: Pcss_error): Pdom_tree;
function  css_save_stream(doc: Pdom_tree; Stream: TStream; pretty: cint): cint;
procedure css_dump_tree(doc: Pdom_tree; Stream: TStream);

function  csv_sax_parse_stream(Stream: TStream; opts: Pcsv_options; cb: Pcsv_sax_callbacks; user_ctx: Pointer; err_out: Pcsv_error): cint;
function  csv_parse_stream(Stream: TStream; opts: Pcsv_options; err_out: Pcsv_error): Pcsv_doc;

function  ini_parse_stream(Stream: TStream; err: Pini_error): Pdom_tree;
function  ini_save_stream(doc: Pdom_tree; Stream: TStream; crlf: cint): cint;
procedure ini_dump_tree(doc: Pdom_tree; Stream: TStream);

function  netrc_parse_stream(Stream: TStream; options: cint; err: Pnetrc_error): Pdom_tree;
function  netrc_save_stream(doc: Pdom_tree; Stream: TStream): cint;
procedure netrc_dump_tree(doc: Pdom_tree; Stream: TStream; mask_secrets: cint);

procedure httpd_dump_tree(conf: Phttpd_conf; Stream: TStream);
procedure smb_dump_tree(conf: Psmb_conf; Stream: TStream);
procedure squid_dump_tree(conf: Psquid_conf; Stream: TStream);

{ --- Stream Utilities: Getopt Help & Delimited Line Readers (TStream) --- }
procedure dg_getopt_print_help(Stream: TStream; prog_name: PAnsiChar; usage_suffix: PAnsiChar; longopts: Pdgoption);
procedure dg_getopt_print_help_w(Stream: TStream; prog_name: pcwchar; usage_suffix: pcwchar; longopts: Pdgoption_w);

function  dg_getdelim(Stream: TStream; delim: cint; out Line: AnsiString): ssize_t;
function  dg_getline(Stream: TStream; out Line: AnsiString): ssize_t;
function  dg_getdelim_to_sbuf(out_sb: Psbuf; delim: cint; Stream: TStream): ssize_t;
function  dg_getline_to_sbuf(out_sb: Psbuf; Stream: TStream): ssize_t;
function  dg_getdelim_w(Stream: TStream; delim: cwchar; out Line: UnicodeString): ssize_t;
function  dg_getline_w(Stream: TStream; out Line: UnicodeString): ssize_t;

implementation

{ ==============================================================================
  Intrusive Header / User-Space Inline Helper Implementations
============================================================================== }
function AVL_USERSPACE(n: Pavl_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(avl_node))
  else
    Result := nil;
end;

function AVL_HEADER(n: Pointer): Pavl_node;
begin
  if n <> nil then
    Result := Pavl_node(PAnsiChar(n) - SizeOf(avl_node))
  else
    Result := nil;
end;

function DG_V_USERSPACE(n: Pdg_vertex): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(dg_vertex))
  else
    Result := nil;
end;

function DG_V_HEADER(n: Pointer): Pdg_vertex;
begin
  if n <> nil then
    Result := Pdg_vertex(PAnsiChar(n) - SizeOf(dg_vertex))
  else
    Result := nil;
end;

function DG_E_USERSPACE(n: Pdg_edge): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(dg_edge))
  else
    Result := nil;
end;

function DG_E_HEADER(n: Pointer): Pdg_edge;
begin
  if n <> nil then
    Result := Pdg_edge(PAnsiChar(n) - SizeOf(dg_edge))
  else
    Result := nil;
end;

function DLST_USERSPACE(n: Pdlist_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(dlist_node))
  else
    Result := nil;
end;

function DLST_HEADER(n: Pointer): Pdlist_node;
begin
  if n <> nil then
    Result := Pdlist_node(PAnsiChar(n) - SizeOf(dlist_node))
  else
    Result := nil;
end;

function DOM_USERSPACE(n: Pdom_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(dom_node))
  else
    Result := nil;
end;

function DOM_HEADER(n: Pointer): Pdom_node;
begin
  if n <> nil then
    Result := Pdom_node(PAnsiChar(n) - SizeOf(dom_node))
  else
    Result := nil;
end;

function HEAP_USERSPACE(n: Pheap_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(heap_node))
  else
    Result := nil;
end;

function HEAP_HEADER(n: Pointer): Pheap_node;
begin
  if n <> nil then
    Result := Pheap_node(PAnsiChar(n) - SizeOf(heap_node))
  else
    Result := nil;
end;

function MMAP_KEY_USERSPACE(n: Pmmap_key_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(mmap_key_node))
  else
    Result := nil;
end;

function MMAP_KEY_HEADER(n: Pointer): Pmmap_key_node;
begin
  if n <> nil then
    Result := Pmmap_key_node(PAnsiChar(n) - SizeOf(mmap_key_node))
  else
    Result := nil;
end;

function MMAP_VAL_USERSPACE(n: Pmmap_val_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(mmap_val_node))
  else
    Result := nil;
end;

function MMAP_VAL_HEADER(n: Pointer): Pmmap_val_node;
begin
  if n <> nil then
    Result := Pmmap_val_node(PAnsiChar(n) - SizeOf(mmap_val_node))
  else
    Result := nil;
end;

function QUEUE_USERSPACE(n: Pqueue_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(queue_node))
  else
    Result := nil;
end;

function QUEUE_HEADER(n: Pointer): Pqueue_node;
begin
  if n <> nil then
    Result := Pqueue_node(PAnsiChar(n) - SizeOf(queue_node))
  else
    Result := nil;
end;

function RB_USERSPACE(n: Prb_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(rb_node))
  else
    Result := nil;
end;

function RB_HEADER(n: Pointer): Prb_node;
begin
  if n <> nil then
    Result := Prb_node(PAnsiChar(n) - SizeOf(rb_node))
  else
    Result := nil;
end;

function LIST_USERSPACE(n: Plist_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(list_node))
  else
    Result := nil;
end;

function LIST_HEADER(n: Pointer): Plist_node;
begin
  if n <> nil then
    Result := Plist_node(PAnsiChar(n) - SizeOf(list_node))
  else
    Result := nil;
end;

function STACK_USERSPACE(n: Pstack_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(stack_node))
  else
    Result := nil;
end;

function STACK_HEADER(n: Pointer): Pstack_node;
begin
  if n <> nil then
    Result := Pstack_node(PAnsiChar(n) - SizeOf(stack_node))
  else
    Result := nil;
end;

function TRIE_USERSPACE(n: Ptrie_node): Pointer;
begin
  if n <> nil then
    Result := Pointer(PAnsiChar(n) + SizeOf(trie_node))
  else
    Result := nil;
end;

function TRIE_HEADER(n: Pointer): Ptrie_node;
begin
  if n <> nil then
    Result := Ptrie_node(PAnsiChar(n) - SizeOf(trie_node))
  else
    Result := nil;
end;

function ARENA_BLOCK_DATA(b: Parena_block): pcuchar;
var
  hdrSize: size_t;
begin
  if b <> nil then
  begin
    hdrSize := (SizeOf(arena_block) + SizeOf(arena_align_u) - 1) and not (size_t(SizeOf(arena_align_u)) - 1);
    Result := pcuchar(PAnsiChar(b) + hdrSize);
  end
  else
    Result := nil;
end;

function MPOOL_CHUNK_DATA(c: Pmpool_chunk): pcuchar;
var
  hdrSize: size_t;
begin
  if c <> nil then
  begin
    hdrSize := (SizeOf(mpool_chunk) + SizeOf(mpool_align_u) - 1) and not (size_t(SizeOf(mpool_align_u)) - 1);
    Result := pcuchar(PAnsiChar(c) + hdrSize);
  end
  else
    Result := nil;
end;

{ ==============================================================================
  Native Delphi / Free Pascal TStream Implementations
============================================================================== }
procedure DgStreamWriteRaw(Stream: TStream; const S: AnsiString);
begin
  if (Stream <> nil) and (Length(S) > 0) then
    Stream.WriteBuffer(S[1], Length(S));
end;

procedure DgStreamWriteLn(Stream: TStream; const S: AnsiString);
const
  CRLF: array[0..1] of AnsiChar = (#13, #10);
begin
  if Stream = nil then Exit;
  if Length(S) > 0 then
    Stream.WriteBuffer(S[1], Length(S));
  Stream.WriteBuffer(CRLF[0], 2);
end;

function DgSbufToAnsi(sb: Psbuf): AnsiString;
var
  n: size_t;
  p: PAnsiChar;
begin
  if sb = nil then
  begin
    Result := '';
    Exit;
  end;
  n := sbuf_len(sb);
  p := sbuf_cstr(sb);
  if (p = nil) or (n = 0) then
    Result := ''
  else
  begin
    SetLength(Result, n);
    Move(p^, Result[1], n);
  end;
end;

function DgIndentStr(depth: Integer): AnsiString;
var
  i: Integer;
begin
  if depth <= 0 then
  begin
    Result := '';
    Exit;
  end;
  SetLength(Result, depth * 2);
  for i := 1 to depth * 2 do
    Result[i] := ' ';
end;

function DgStreamReadAll(Stream: TStream): AnsiString;
var
  rem: Int64;
  chunk: array[0..4095] of AnsiChar;
  n, curLen: Integer;
begin
  Result := '';
  if Stream = nil then Exit;
  rem := Stream.Size - Stream.Position;
  if rem > 0 then
  begin
    SetLength(Result, rem);
    n := Stream.Read(Result[1], rem);
    if n < rem then
      SetLength(Result, n);
  end
  else
  begin
    curLen := 0;
    repeat
      n := Stream.Read(chunk[0], SizeOf(chunk));
      if n > 0 then
      begin
        SetLength(Result, curLen + n);
        Move(chunk[0], Result[curLen + 1], n);
        Inc(curLen, n);
      end;
    until n <= 0;
  end;
end;

function DgStreamWriteSbuf(Stream: TStream; sb: Psbuf): cint;
var
  n: size_t;
  p: PAnsiChar;
begin
  if (Stream = nil) or (sb = nil) then
  begin
    Result := -1;
    Exit;
  end;
  n := sbuf_len(sb);
  p := sbuf_data(sb);
  if (n > 0) and (p <> nil) then
    Stream.WriteBuffer(p^, n);
  Result := 0;
end;

procedure DgStreamPrintItem(Stream: TStream; data, user_ctx: Pointer; fn: TdgStreamPrintFn);
begin
  if Assigned(fn) then
    fn(Stream, data, user_ctx)
  else
    DgStreamWriteRaw(Stream, AnsiString('0x' + IntToHex(NativeUInt(data), SizeOf(Pointer) * 2)));
end;

{ --- Container Dumpers --- }

procedure DgAvlDumpRec(node: Pavl_node; Stream: TStream; depth: Integer;
                       const branch: AnsiString; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
var
  lh, rh: cint;
begin
  if node = nil then Exit;
  if node^.left <> nil then lh := node^.left^.height else lh := 0;
  if node^.right <> nil then rh := node^.right^.height else rh := 0;
  DgStreamWriteRaw(Stream, DgIndentStr(depth) + branch + '[');
  DgStreamPrintItem(Stream, AVL_USERSPACE(node), user_ctx, print_fn);
  DgStreamWriteLn(Stream, AnsiString('] (h=' + IntToStr(node^.height) + ', bf=' + IntToStr(lh - rh) + ')'));
  DgAvlDumpRec(node^.left, Stream, depth + 1, 'L: ', print_fn, user_ctx);
  DgAvlDumpRec(node^.right, Stream, depth + 1, 'R: ', print_fn, user_ctx);
end;

procedure avl_dump(t: Pavltree; Stream: TStream; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
begin
  if (t = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('AVLTree (size=' + IntToStr(t^.size) + '):'));
  if t^.root = nil then
    DgStreamWriteLn(Stream, '  (empty)')
  else
    DgAvlDumpRec(t^.root, Stream, 1, 'ROOT: ', print_fn, user_ctx);
end;

procedure DgRbDumpRec(node: Prb_node; Stream: TStream; depth: Integer;
                      const branch: AnsiString; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
var
  colStr: AnsiString;
begin
  if node = nil then Exit;
  if node^.color = 0 then colStr := 'R' else colStr := 'B';
  DgStreamWriteRaw(Stream, DgIndentStr(depth) + branch + '[');
  DgStreamPrintItem(Stream, RB_USERSPACE(node), user_ctx, print_fn);
  DgStreamWriteLn(Stream, '] (' + colStr + ')');
  DgRbDumpRec(node^.left, Stream, depth + 1, 'L: ', print_fn, user_ctx);
  DgRbDumpRec(node^.right, Stream, depth + 1, 'R: ', print_fn, user_ctx);
end;

procedure rb_dump(t: Prbtree; Stream: TStream; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
begin
  if (t = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('RBTree (size=' + IntToStr(t^.size) + '):'));
  if t^.root = nil then
    DgStreamWriteLn(Stream, '  (empty)')
  else
    DgRbDumpRec(t^.root, Stream, 1, 'ROOT: ', print_fn, user_ctx);
end;

procedure heap_dump(h: Pheap; Stream: TStream; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
var
  i: size_t;
  node: Pheap_node;
begin
  if (h = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('Heap (size=' + IntToStr(h^.size) + ', cap=' + IntToStr(h^.capacity) + '):'));
  if h^.size = 0 then
  begin
    DgStreamWriteLn(Stream, '  (empty)');
    Exit;
  end;
  i := 0;
  while i < h^.size do
  begin
    node := Pheap_node(PPointer(PAnsiChar(h^.items) + i * SizeOf(Pointer))^);
    DgStreamWriteRaw(Stream, AnsiString('  [' + IntToStr(i) + '] '));
    DgStreamPrintItem(Stream, HEAP_USERSPACE(node), user_ctx, print_fn);
    DgStreamWriteLn(Stream, '');
    Inc(i);
  end;
end;

procedure DgDomDumpRec(nodePtr: Pointer; Stream: TStream; depth: Integer;
                       print_fn: TdgStreamPrintFn; user_ctx: Pointer);
var
  child: Pointer;
begin
  if nodePtr = nil then Exit;
  DgStreamWriteRaw(Stream, DgIndentStr(depth) + '+-- ');
  DgStreamPrintItem(Stream, nodePtr, user_ctx, print_fn);
  DgStreamWriteLn(Stream, '');
  child := dom_first_child(nodePtr);
  while child <> nil do
  begin
    DgDomDumpRec(child, Stream, depth + 1, print_fn, user_ctx);
    child := dom_next_sibling(child);
  end;
end;

procedure dom_dump(t: Pdom_tree; Stream: TStream; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
begin
  if (t = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('DOMTree (size=' + IntToStr(dom_size(t)) + '):'));
  if dom_root(t) = nil then
    DgStreamWriteLn(Stream, '  (empty)')
  else
    DgDomDumpRec(dom_root(t), Stream, 1, print_fn, user_ctx);
end;

procedure dom_dump_subtree(subtree_root: Pointer; Stream: TStream; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
begin
  if (subtree_root = nil) or (Stream = nil) then Exit;
  DgDomDumpRec(subtree_root, Stream, 0, print_fn, user_ctx);
end;

procedure dg_dump(g: Pdigraph; Stream: TStream; print_v: TdgStreamPrintFn; print_e: TdgStreamPrintFn; user_ctx: Pointer);
var
  v: Pdg_vertex;
  e: Pdg_edge;
begin
  if (g = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('Digraph (vertices=' + IntToStr(g^.v_count) + ', edges=' + IntToStr(g^.e_count) + '):'));
  v := g^.v_head;
  while v <> nil do
  begin
    DgStreamWriteRaw(Stream, '  V[');
    DgStreamPrintItem(Stream, DG_V_USERSPACE(v), user_ctx, print_v);
    DgStreamWriteLn(Stream, AnsiString('] (out=' + IntToStr(v^.out_degree) + ', in=' + IntToStr(v^.in_degree) + ')'));
    e := v^.out_head;
    while e <> nil do
    begin
      DgStreamWriteRaw(Stream, '    -> [');
      DgStreamPrintItem(Stream, DG_V_USERSPACE(e^.to_), user_ctx, print_v);
      DgStreamWriteRaw(Stream, AnsiString('] w=' + FloatToStr(e^.weight)));
      if Assigned(print_e) then
      begin
        DgStreamWriteRaw(Stream, ' (');
        print_e(Stream, DG_E_USERSPACE(e), user_ctx);
        DgStreamWriteRaw(Stream, ')');
      end;
      DgStreamWriteLn(Stream, '');
      e := e^.next_out;
    end;
    v := v^.next;
  end;
end;

procedure DgMmapDumpRec(k: Pmmap_key_node; Stream: TStream;
                        print_key, print_val: TdgStreamPrintFn; user_ctx: Pointer);
var
  v: Pmmap_val_node;
  first: Boolean;
begin
  if k = nil then Exit;
  DgMmapDumpRec(k^.left, Stream, print_key, print_val, user_ctx);
  DgStreamWriteRaw(Stream, '  Key[');
  DgStreamPrintItem(Stream, MMAP_KEY_USERSPACE(k), user_ctx, print_key);
  DgStreamWriteRaw(Stream, AnsiString('] (' + IntToStr(k^.val_count) + '): ['));
  v := k^.head;
  first := True;
  while v <> nil do
  begin
    if not first then DgStreamWriteRaw(Stream, ', ');
    DgStreamPrintItem(Stream, MMAP_VAL_USERSPACE(v), user_ctx, print_val);
    first := False;
    v := v^.next;
  end;
  DgStreamWriteLn(Stream, ']');
  DgMmapDumpRec(k^.right, Stream, print_key, print_val, user_ctx);
end;

procedure mmap_dump(mm: Pmultimap; Stream: TStream; print_key: TdgStreamPrintFn; print_val: TdgStreamPrintFn; user_ctx: Pointer);
begin
  if (mm = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('Multimap (keys=' + IntToStr(mm^.key_count) + ', vals=' + IntToStr(mm^.val_count) + '):'));
  if mm^.root = nil then
    DgStreamWriteLn(Stream, '  (empty)')
  else
    DgMmapDumpRec(mm^.root, Stream, print_key, print_val, user_ctx);
end;

procedure DgTrieDumpRec(node: Ptrie_node; Stream: TStream; const prefix: AnsiString;
                        print_fn: TdgStreamPrintFn; user_ctx: Pointer);
var
  ch: Ptrie_node;
  nextPrefix: AnsiString;
begin
  if node = nil then Exit;
  if node^.is_end <> 0 then
  begin
    DgStreamWriteRaw(Stream, '  "' + prefix + '" -> ');
    if node^.internal_node = 0 then
      DgStreamPrintItem(Stream, TRIE_USERSPACE(node), user_ctx, print_fn)
    else
      DgStreamWriteRaw(Stream, '(nil)');
    DgStreamWriteLn(Stream, '');
  end;
  ch := node^.first_child;
  while ch <> nil do
  begin
    nextPrefix := prefix + AnsiChar(ch^.key_byte);
    DgTrieDumpRec(ch, Stream, nextPrefix, print_fn, user_ctx);
    ch := ch^.next_sibling;
  end;
end;

procedure trie_dump(t: Ptrie; Stream: TStream; print_fn: TdgStreamPrintFn; user_ctx: Pointer);
begin
  if (t = nil) or (Stream = nil) then Exit;
  DgStreamWriteLn(Stream, AnsiString('Trie (size=' + IntToStr(t^.size) + '):'));
  if t^.root = nil then
    DgStreamWriteLn(Stream, '  (empty)')
  else
    DgTrieDumpRec(t^.root, Stream, '', print_fn, user_ctx);
end;

{ --- Parser Stream Loaders, Serializers & Tree Dumpers --- }

function json_sax_parse_stream(Stream: TStream; cb: Pjson_sax_callbacks; user_ctx: Pointer; encoding: cint): cint;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := JSON_ERR_IO; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := json_sax_parse_str(PAnsiChar(raw), Length(raw), cb, user_ctx, encoding)
  else
    Result := json_sax_parse_str(PAnsiChar(''), 0, cb, user_ctx, encoding);
end;

function json_parse_stream(Stream: TStream; encoding: cint; err: Pjson_error): Pdom_tree;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := json_parse_str(PAnsiChar(raw), Length(raw), encoding, err)
  else
    Result := json_parse_str(PAnsiChar(''), 0, encoding, err);
end;

function json_dump(doc: Pdom_tree; Stream: TStream; pretty: cint): cint;
var
  sb: Psbuf;
begin
  if (doc = nil) or (Stream = nil) then begin Result := JSON_ERR_IO; Exit; end;
  sb := sbuf_init(256);
  if sb = nil then begin Result := JSON_ERR_NOMEM; Exit; end;
  try
    Result := json_to_sbuf(doc, sb, pretty);
    if Result = JSON_OK then
      Result := DgStreamWriteSbuf(Stream, sb);
  finally
    sbuf_kill(sb);
  end;
end;

procedure DgJsonDumpTreeRec(n: Pjson_node; Stream: TStream; depth: Integer);
var
  prefix, kstr, vstr: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  if depth = 0 then prefix := '' else prefix := DgIndentStr(depth) + '+-- ';
  kstr := DgSbufToAnsi(n^.key);
  if kstr <> '' then kstr := '"' + kstr + '": ';
  case n^.type_ of
    JSON_OBJECT: vstr := '{object}';
    JSON_ARRAY:  vstr := '[array]';
    JSON_STRING: vstr := '"' + DgSbufToAnsi(n^.str_val) + '"';
    JSON_NUMBER:
      if n^.is_int <> 0 then vstr := AnsiString(IntToStr(n^.int_val))
      else vstr := AnsiString(FloatToStr(n^.num_val));
    JSON_BOOL:
      if n^.bool_val <> 0 then vstr := 'true' else vstr := 'false';
    JSON_NULL:   vstr := 'null';
  else
    vstr := '?';
  end;
  DgStreamWriteLn(Stream, prefix + kstr + vstr);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgJsonDumpTreeRec(Pjson_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure json_dump_tree(doc: Pdom_tree; Stream: TStream);
begin
  if (doc = nil) or (Stream = nil) then Exit;
  DgJsonDumpTreeRec(json_root(doc), Stream, 0);
end;

function xml_sax_parse_stream(Stream: TStream; cb: Pxml_sax_callbacks; user_ctx: Pointer; encoding: cint; options: cint): cint;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := XML_ERR_IO; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := xml_sax_parse_str(PAnsiChar(raw), Length(raw), cb, user_ctx, encoding, options)
  else
    Result := xml_sax_parse_str(PAnsiChar(''), 0, cb, user_ctx, encoding, options);
end;

function xml_parse_stream(Stream: TStream; encoding: cint; options: cint; err: Pxml_error): Pdom_tree;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := xml_parse_str(PAnsiChar(raw), Length(raw), encoding, options, err)
  else
    Result := xml_parse_str(PAnsiChar(''), 0, encoding, options, err);
end;

function xml_dump(doc: Pdom_tree; Stream: TStream; pretty: cint): cint;
var
  sb: Psbuf;
begin
  if (doc = nil) or (Stream = nil) then begin Result := XML_ERR_IO; Exit; end;
  sb := sbuf_init(256);
  if sb = nil then begin Result := XML_ERR_NOMEM; Exit; end;
  try
    Result := xml_to_sbuf(doc, sb, pretty);
    if Result = XML_OK then
      Result := DgStreamWriteSbuf(Stream, sb);
  finally
    sbuf_kill(sb);
  end;
end;

procedure DgXmlDumpTreeRec(n: Pxml_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    XML_ELEMENT:   line := line + '<' + DgSbufToAnsi(n^.name_) + '>';
    XML_ATTRIBUTE: line := line + '@' + DgSbufToAnsi(n^.name_) + '="' + DgSbufToAnsi(n^.value) + '"';
    XML_TEXT:      line := line + 'TEXT "' + DgSbufToAnsi(n^.value) + '"';
    XML_CDATA:     line := line + 'CDATA "' + DgSbufToAnsi(n^.value) + '"';
    XML_COMMENT:   line := line + '<!-- ' + DgSbufToAnsi(n^.value) + ' -->';
    XML_PI:        line := line + '<?' + DgSbufToAnsi(n^.name_) + ' ' + DgSbufToAnsi(n^.value) + '?>';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgXmlDumpTreeRec(Pxml_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure xml_dump_tree(doc: Pdom_tree; Stream: TStream);
begin
  if (doc = nil) or (Stream = nil) then Exit;
  DgXmlDumpTreeRec(xml_root(doc), Stream, 0);
end;

function html_sax_parse_stream(Stream: TStream; cb: Phtml_sax_callbacks; user_ctx: Pointer; options: cint): cint;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := HTML_ERR_IO; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := html_sax_parse_str(PAnsiChar(raw), Length(raw), cb, user_ctx, options)
  else
    Result := html_sax_parse_str(PAnsiChar(''), 0, cb, user_ctx, options);
end;

function html_parse_stream(Stream: TStream; base_url: PAnsiChar; options: cint; err: Phtml_error): Phtml_doc;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := html_parse_str(PAnsiChar(raw), Length(raw), base_url, options, err)
  else
    Result := html_parse_str(PAnsiChar(''), 0, base_url, options, err);
end;

procedure DgHtmlDumpTreeRec(n: Phtml_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    HTML_DOCUMENT:  line := line + 'DOCUMENT';
    HTML_DOCTYPE:   line := line + '<!DOCTYPE ' + DgSbufToAnsi(n^.value) + '>';
    HTML_ELEMENT:   line := line + '<' + DgSbufToAnsi(n^.name_) + '>';
    HTML_ATTRIBUTE: line := line + '@' + DgSbufToAnsi(n^.name_) + '="' + DgSbufToAnsi(n^.value) + '"';
    HTML_TEXT:      line := line + 'TEXT "' + DgSbufToAnsi(n^.value) + '"';
    HTML_COMMENT:   line := line + '<!-- ' + DgSbufToAnsi(n^.value) + ' -->';
    HTML_CDATA:     line := line + 'CDATA "' + DgSbufToAnsi(n^.value) + '"';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgHtmlDumpTreeRec(Phtml_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure html_dump_tree(doc: Phtml_doc; Stream: TStream);
begin
  if (doc = nil) or (Stream = nil) then Exit;
  DgHtmlDumpTreeRec(html_root(doc), Stream, 0);
end;

function css_parse_stream(Stream: TStream; options: cint; err: Pcss_error): Pdom_tree;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := css_parse_str(PAnsiChar(raw), Length(raw), options, err)
  else
    Result := css_parse_str(PAnsiChar(''), 0, options, err);
end;

function css_save_stream(doc: Pdom_tree; Stream: TStream; pretty: cint): cint;
var
  sb: Psbuf;
begin
  if (doc = nil) or (Stream = nil) then begin Result := CSS_ERR_IO; Exit; end;
  sb := sbuf_init(256);
  if sb = nil then begin Result := CSS_ERR_NOMEM; Exit; end;
  try
    Result := css_to_sbuf(doc, sb, pretty);
    if Result = CSS_OK then
      Result := DgStreamWriteSbuf(Stream, sb);
  finally
    sbuf_kill(sb);
  end;
end;

procedure DgCssDumpTreeRec(n: Pcss_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    CSS_STYLESHEET:  line := line + 'STYLESHEET';
    CSS_RULE:        line := line + 'RULE ' + DgSbufToAnsi(n^.name_);
    CSS_DECLARATION:
      begin
        line := line + DgSbufToAnsi(n^.name_) + ': ' + DgSbufToAnsi(n^.value);
        if n^.important <> 0 then line := line + ' !important';
      end;
    CSS_AT_RULE:     line := line + '@' + DgSbufToAnsi(n^.name_) + ' ' + DgSbufToAnsi(n^.value);
    CSS_COMMENT:     line := line + '/* ' + DgSbufToAnsi(n^.value) + ' */';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgCssDumpTreeRec(Pcss_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure css_dump_tree(doc: Pdom_tree; Stream: TStream);
begin
  if (doc = nil) or (Stream = nil) then Exit;
  DgCssDumpTreeRec(css_root(doc), Stream, 0);
end;

function csv_sax_parse_stream(Stream: TStream; opts: Pcsv_options; cb: Pcsv_sax_callbacks; user_ctx: Pointer; err_out: Pcsv_error): cint;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := CSV_ERR_IO; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := csv_sax_parse_str(PAnsiChar(raw), Length(raw), opts, cb, user_ctx, err_out)
  else
    Result := csv_sax_parse_str(PAnsiChar(''), 0, opts, cb, user_ctx, err_out);
end;

function csv_parse_stream(Stream: TStream; opts: Pcsv_options; err_out: Pcsv_error): Pcsv_doc;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := csv_parse_str(PAnsiChar(raw), Length(raw), opts, err_out)
  else
    Result := csv_parse_str(PAnsiChar(''), 0, opts, err_out);
end;

function ini_parse_stream(Stream: TStream; err: Pini_error): Pdom_tree;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := ini_parse_str(PAnsiChar(raw), Length(raw), err)
  else
    Result := ini_parse_str(PAnsiChar(''), 0, err);
end;

function ini_save_stream(doc: Pdom_tree; Stream: TStream; crlf: cint): cint;
var
  sb: Psbuf;
begin
  if (doc = nil) or (Stream = nil) then begin Result := INI_ERR_IO; Exit; end;
  sb := sbuf_init(256);
  if sb = nil then begin Result := INI_ERR_NOMEM; Exit; end;
  try
    Result := ini_to_sbuf(doc, sb, crlf);
    if Result = INI_OK then
      Result := DgStreamWriteSbuf(Stream, sb);
  finally
    sbuf_kill(sb);
  end;
end;

procedure DgIniDumpTreeRec(n: Pini_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    INI_ROOT:    line := line + 'INI_ROOT';
    INI_SECTION: line := line + '[' + DgSbufToAnsi(n^.name_) + ']';
    INI_ENTRY:   line := line + DgSbufToAnsi(n^.name_) + ' = ' + DgSbufToAnsi(n^.value);
    INI_COMMENT: line := line + n^.comment_char + DgSbufToAnsi(n^.value);
    INI_BLANK:   line := line + '(blank)';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgIniDumpTreeRec(Pini_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure ini_dump_tree(doc: Pdom_tree; Stream: TStream);
begin
  if (doc = nil) or (Stream = nil) then Exit;
  DgIniDumpTreeRec(Pini_node(dom_root(doc)), Stream, 0);
end;

function netrc_parse_stream(Stream: TStream; options: cint; err: Pnetrc_error): Pdom_tree;
var
  raw: AnsiString;
begin
  if Stream = nil then begin Result := nil; Exit; end;
  raw := DgStreamReadAll(Stream);
  if Length(raw) > 0 then
    Result := netrc_parse_str(PAnsiChar(raw), Length(raw), options, err)
  else
    Result := netrc_parse_str(PAnsiChar(''), 0, options, err);
end;

function netrc_save_stream(doc: Pdom_tree; Stream: TStream): cint;
var
  sb: Psbuf;
begin
  if (doc = nil) or (Stream = nil) then begin Result := NETRC_ERR_IO; Exit; end;
  sb := sbuf_init(256);
  if sb = nil then begin Result := NETRC_ERR_NOMEM; Exit; end;
  try
    Result := netrc_to_sbuf(doc, sb);
    if Result = NETRC_OK then
      Result := DgStreamWriteSbuf(Stream, sb);
  finally
    sbuf_kill(sb);
  end;
end;

procedure DgNetrcDumpTreeRec(n: Pnetrc_node; Stream: TStream; depth: Integer; mask_secrets: cint);
var
  line, nm, vl: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  nm := DgSbufToAnsi(n^.name_);
  vl := DgSbufToAnsi(n^.value);
  case n^.type_ of
    NETRC_NODE_ROOT: line := line + 'NETRC_ROOT';
    NETRC_MACHINE:
      if n^.is_default <> 0 then line := line + 'default'
      else line := line + 'machine ' + nm;
    NETRC_LOGIN:     line := line + 'login ' + vl;
    NETRC_PASSWORD:
      if mask_secrets <> 0 then line := line + 'password ********'
      else line := line + 'password ' + vl;
    NETRC_ACCOUNT:   line := line + 'account ' + vl;
    NETRC_MACDEF:    line := line + 'macdef ' + nm;
    NETRC_COMMENT:   line := line + '#' + vl;
    NETRC_BLANK:     line := line + '(blank)';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgNetrcDumpTreeRec(Pnetrc_node(ch), Stream, depth + 1, mask_secrets);
    ch := dom_next_sibling(ch);
  end;
end;

procedure netrc_dump_tree(doc: Pdom_tree; Stream: TStream; mask_secrets: cint);
begin
  if (doc = nil) or (Stream = nil) then Exit;
  DgNetrcDumpTreeRec(netrc_root(doc), Stream, 0, mask_secrets);
end;

procedure DgHttpdDumpTreeRec(n: Phttpd_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  i: size_t;
  argSb: Psbuf;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    HTTPD_NODE_ROOT:     line := line + 'HTTPD_ROOT';
    HTTPD_DIRECTIVE:
      begin
        line := line + DgSbufToAnsi(n^.name_);
        i := 0;
        while i < n^.argc do
        begin
          argSb := Psbuf(PPointer(PAnsiChar(n^.args) + i * SizeOf(Pointer))^);
          line := line + ' ' + DgSbufToAnsi(argSb);
          Inc(i);
        end;
      end;
    HTTPD_SECTION:
      begin
        line := line + '<' + DgSbufToAnsi(n^.name_);
        i := 0;
        while i < n^.argc do
        begin
          argSb := Psbuf(PPointer(PAnsiChar(n^.args) + i * SizeOf(Pointer))^);
          line := line + ' ' + DgSbufToAnsi(argSb);
          Inc(i);
        end;
        line := line + '>';
      end;
    HTTPD_INCLUDE:       line := line + 'Include ' + DgSbufToAnsi(n^.raw_text);
    HTTPD_INCLUDED_FILE: line := line + '[Included: ' + DgSbufToAnsi(n^.raw_text) + ']';
    HTTPD_COMMENT:       line := line + '#' + DgSbufToAnsi(n^.raw_text);
    HTTPD_BLANK:         line := line + '(blank)';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgHttpdDumpTreeRec(Phttpd_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure httpd_dump_tree(conf: Phttpd_conf; Stream: TStream);
begin
  if (conf = nil) or (Stream = nil) then Exit;
  DgHttpdDumpTreeRec(httpd_root(conf), Stream, 0);
end;

procedure DgSmbDumpTreeRec(n: Psmb_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    SMB_NODE_ROOT:     line := line + 'SMB_ROOT';
    SMB_SECTION:       line := line + '[' + DgSbufToAnsi(n^.name_) + ']';
    SMB_PARAM:         line := line + DgSbufToAnsi(n^.name_) + ' = ' + DgSbufToAnsi(n^.value);
    SMB_INCLUDE:       line := line + 'include = ' + DgSbufToAnsi(n^.value);
    SMB_INCLUDED_FILE: line := line + '[Included: ' + DgSbufToAnsi(n^.value) + ']';
    SMB_COMMENT:       line := line + n^.comment_char + DgSbufToAnsi(n^.value);
    SMB_BLANK:         line := line + '(blank)';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgSmbDumpTreeRec(Psmb_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure smb_dump_tree(conf: Psmb_conf; Stream: TStream);
begin
  if (conf = nil) or (Stream = nil) then Exit;
  DgSmbDumpTreeRec(smb_root(conf), Stream, 0);
end;

procedure DgSquidDumpTreeRec(n: Psquid_node; Stream: TStream; depth: Integer);
var
  line: AnsiString;
  i: size_t;
  argSb: Psbuf;
  ch: Pointer;
begin
  if n = nil then Exit;
  line := DgIndentStr(depth) + '+-- ';
  case n^.type_ of
    SQUID_NODE_ROOT:     line := line + 'SQUID_ROOT';
    SQUID_DIRECTIVE:
      begin
        line := line + DgSbufToAnsi(n^.name_);
        i := 0;
        while i < n^.argc do
        begin
          argSb := Psbuf(PPointer(PAnsiChar(n^.args) + i * SizeOf(Pointer))^);
          line := line + ' ' + DgSbufToAnsi(argSb);
          Inc(i);
        end;
      end;
    SQUID_IF:            line := line + 'if ' + DgSbufToAnsi(n^.raw_text);
    SQUID_ELSE:          line := line + 'else';
    SQUID_INCLUDE:       line := line + 'include ' + DgSbufToAnsi(n^.raw_text);
    SQUID_INCLUDED_FILE: line := line + '[Included: ' + DgSbufToAnsi(n^.raw_text) + ']';
    SQUID_COMMENT:       line := line + '#' + DgSbufToAnsi(n^.raw_text);
    SQUID_BLANK:         line := line + '(blank)';
  else
    line := line + '?';
  end;
  DgStreamWriteLn(Stream, line);
  ch := dom_first_child(n);
  while ch <> nil do
  begin
    DgSquidDumpTreeRec(Psquid_node(ch), Stream, depth + 1);
    ch := dom_next_sibling(ch);
  end;
end;

procedure squid_dump_tree(conf: Psquid_conf; Stream: TStream);
begin
  if (conf = nil) or (Stream = nil) then Exit;
  DgSquidDumpTreeRec(squid_root(conf), Stream, 0);
end;

{ --- Stream Utilities: Getopt Help & Delimited Line Readers --- }

procedure dg_getopt_print_help(Stream: TStream; prog_name: PAnsiChar; usage_suffix: PAnsiChar; longopts: Pdgoption);
var
  i: size_t;
  opt: Pdgoption;
  hdr, col, desc: AnsiString;
begin
  if Stream = nil then Exit;
  hdr := 'Usage: ';
  if prog_name <> nil then hdr := hdr + AnsiString(prog_name) else hdr := hdr + 'program';
  if (usage_suffix <> nil) and (usage_suffix^ <> #0) then
    hdr := hdr + ' ' + AnsiString(usage_suffix);
  DgStreamWriteLn(Stream, hdr);
  if longopts = nil then Exit;
  DgStreamWriteLn(Stream, '');
  DgStreamWriteLn(Stream, 'Options:');
  i := 0;
  while True do
  begin
    opt := Pdgoption(PAnsiChar(longopts) + i * SizeOf(dgoption));
    if (opt^.name_ = nil) and (opt^.val = 0) and (opt^.desc = nil) then Break;
    col := '  ';
    if (opt^.val >= $21) and (opt^.val <= $7E) then
      col := col + '-' + AnsiChar(opt^.val) + ', '
    else
      col := col + '    ';
    if opt^.name_ <> nil then
      col := col + '--' + AnsiString(opt^.name_);
    if opt^.has_arg = DG_REQUIRED_ARGUMENT then
      col := col + ' <arg>'
    else if opt^.has_arg = DG_OPTIONAL_ARGUMENT then
      col := col + ' [arg]';
    while Length(col) < 24 do
      col := col + ' ';
    if opt^.desc <> nil then desc := AnsiString(opt^.desc) else desc := '';
    DgStreamWriteLn(Stream, col + ' ' + desc);
    Inc(i);
  end;
end;

procedure dg_getopt_print_help_w(Stream: TStream; prog_name: pcwchar; usage_suffix: pcwchar; longopts: Pdgoption_w);
var
  i: size_t;
  opt: Pdgoption_w;
  hdr, col, desc: AnsiString;
begin
  if Stream = nil then Exit;
  hdr := 'Usage: ';
  if prog_name <> nil then hdr := hdr + UTF8Encode(UnicodeString(prog_name)) else hdr := hdr + 'program';
  if (usage_suffix <> nil) and (usage_suffix^ <> #0) then
    hdr := hdr + ' ' + UTF8Encode(UnicodeString(usage_suffix));
  DgStreamWriteLn(Stream, hdr);
  if longopts = nil then Exit;
  DgStreamWriteLn(Stream, '');
  DgStreamWriteLn(Stream, 'Options:');
  i := 0;
  while True do
  begin
    opt := Pdgoption_w(PAnsiChar(longopts) + i * SizeOf(dgoption_w));
    if (opt^.name_ = nil) and (opt^.val = 0) and (opt^.desc = nil) then Break;
    col := '  ';
    if (opt^.val >= $21) and (opt^.val <= $7E) then
      col := col + '-' + AnsiChar(opt^.val) + ', '
    else
      col := col + '    ';
    if opt^.name_ <> nil then
      col := col + '--' + UTF8Encode(UnicodeString(opt^.name_));
    if opt^.has_arg = DG_REQUIRED_ARGUMENT then
      col := col + ' <arg>'
    else if opt^.has_arg = DG_OPTIONAL_ARGUMENT then
      col := col + ' [arg]';
    while Length(col) < 24 do
      col := col + ' ';
    if opt^.desc <> nil then desc := UTF8Encode(UnicodeString(opt^.desc)) else desc := '';
    DgStreamWriteLn(Stream, col + ' ' + desc);
    Inc(i);
  end;
end;

function dg_getdelim(Stream: TStream; delim: cint; out Line: AnsiString): ssize_t;
var
  b: Byte;
  cap, len: Integer;
begin
  Line := '';
  if Stream = nil then begin Result := -1; Exit; end;
  cap := 128;
  len := 0;
  SetLength(Line, cap);
  while Stream.Read(b, 1) = 1 do
  begin
    if len >= cap then
    begin
      cap := cap * 2;
      SetLength(Line, cap);
    end;
    Inc(len);
    Line[len] := AnsiChar(b);
    if cint(b) = delim then Break;
  end;
  SetLength(Line, len);
  if len = 0 then Result := -1 else Result := len;
end;

function dg_getline(Stream: TStream; out Line: AnsiString): ssize_t;
begin
  Result := dg_getdelim(Stream, Ord(#10), Line);
end;

function dg_getdelim_to_sbuf(out_sb: Psbuf; delim: cint; Stream: TStream): ssize_t;
var
  b: Byte;
  cnt: ssize_t;
begin
  if (out_sb = nil) or (Stream = nil) then begin Result := -1; Exit; end;
  sbuf_clear(out_sb);
  cnt := 0;
  while Stream.Read(b, 1) = 1 do
  begin
    if sbuf_append_char(out_sb, AnsiChar(b)) <> 0 then begin Result := -1; Exit; end;
    Inc(cnt);
    if cint(b) = delim then Break;
  end;
  if cnt = 0 then Result := -1 else Result := cnt;
end;

function dg_getline_to_sbuf(out_sb: Psbuf; Stream: TStream): ssize_t;
begin
  Result := dg_getdelim_to_sbuf(out_sb, Ord(#10), Stream);
end;

function dg_getdelim_w(Stream: TStream; delim: cwchar; out Line: UnicodeString): ssize_t;
var
  raw: AnsiString;
  n: ssize_t;
begin
  Line := '';
  n := dg_getdelim(Stream, cint(Ord(delim)), raw);
  if n < 0 then begin Result := -1; Exit; end;
  Line := UTF8ToUnicodeString(raw);
  Result := Length(Line);
end;

function dg_getline_w(Stream: TStream; out Line: UnicodeString): ssize_t;
begin
  Result := dg_getdelim_w(Stream, cwchar(#10), Line);
end;

{ ==============================================================================
  Pascal Memory Manager Bridge for dgalloc (Delphi & Free Pascal / Valgrind)
  ============================================================================== }

function dg_pascal_malloc(size: size_t): Pointer; cdecl;
begin
  if size = 0 then
    size := 1;
  GetMem(Result, NativeInt(size));
end;

function dg_pascal_calloc(nmemb: size_t; size: size_t): Pointer; cdecl;
var
  total: size_t;
begin
  if (nmemb <> 0) and (size > High(size_t) div nmemb) then
  begin
    Result := nil;
    Exit;
  end;
  total := nmemb * size;
  if total = 0 then
    total := 1;
  Result := AllocMem(NativeInt(total));
end;

function dg_pascal_realloc(ptr: Pointer; size: size_t): Pointer; cdecl;
begin
  Result := ptr;
  ReallocMem(Result, NativeInt(size));
end;

procedure dg_pascal_free(ptr: Pointer); cdecl;
begin
  if ptr <> nil then
    FreeMem(ptr);
end;

procedure dg_alloc_use_pascal_mm;
begin
  dg_alloc_set_hooks(dg_pascal_malloc, dg_pascal_calloc,
                     dg_pascal_realloc, dg_pascal_free);
end;

procedure dg_mat2d_dump(m: Pdg_mat2d; Stream: TStream);
var
  r, c, rows, cols: size_t;
  s: AnsiString;
  modeStr: string;
begin
  if Stream = nil then Exit;
  if m = nil then
  begin
    s := 'dg_mat2d(NULL)' + AnsiString(sLineBreak);
    Stream.WriteBuffer(s[1], Length(s));
    Exit;
  end;
  rows := dg_mat2d_rows(m);
  cols := dg_mat2d_cols(m);
  if dg_mat2d_is_sparse(m) <> 0 then modeStr := 'sparse' else modeStr := 'dense';
  s := AnsiString(Format('dg_mat2d[%d x %d] (%s, pooled=%d, nnz=%d):%s',
    [NativeInt(rows), NativeInt(cols), modeStr, dg_mat2d_is_pooled(m),
     NativeInt(dg_mat2d_nnz(m)), sLineBreak]));
  Stream.WriteBuffer(s[1], Length(s));
  for r := 0 to rows - 1 do
  begin
    s := '  [';
    for c := 0 to cols - 1 do
    begin
      if c > 0 then s := s + ', ';
      s := s + AnsiString(Format('%8.4f', [dg_mat2d_get(m, r, c)]));
    end;
    s := s + ']' + AnsiString(sLineBreak);
    Stream.WriteBuffer(s[1], Length(s));
  end;
end;

procedure dg_mat3d_dump(m: Pdg_mat3d; Stream: TStream);
var
  z, r, c, depth, rows, cols: size_t;
  s: AnsiString;
  modeStr: string;
begin
  if Stream = nil then Exit;
  if m = nil then
  begin
    s := 'dg_mat3d(NULL)' + AnsiString(sLineBreak);
    Stream.WriteBuffer(s[1], Length(s));
    Exit;
  end;
  depth := dg_mat3d_depth(m);
  rows := dg_mat3d_rows(m);
  cols := dg_mat3d_cols(m);
  if dg_mat3d_is_sparse(m) <> 0 then modeStr := 'sparse' else modeStr := 'dense';
  s := AnsiString(Format('dg_mat3d[%d x %d x %d] (%s, pooled=%d, nnz=%d):%s',
    [NativeInt(depth), NativeInt(rows), NativeInt(cols), modeStr,
     dg_mat3d_is_pooled(m), NativeInt(dg_mat3d_nnz(m)), sLineBreak]));
  Stream.WriteBuffer(s[1], Length(s));
  for z := 0 to depth - 1 do
  begin
    s := AnsiString(Format('  Slice z=%d:%s', [NativeInt(z), sLineBreak]));
    Stream.WriteBuffer(s[1], Length(s));
    for r := 0 to rows - 1 do
    begin
      s := '    [';
      for c := 0 to cols - 1 do
      begin
        if c > 0 then s := s + ', ';
        s := s + AnsiString(Format('%8.4f', [dg_mat3d_get(m, z, r, c)]));
      end;
      s := s + ']' + AnsiString(sLineBreak);
      Stream.WriteBuffer(s[1], Length(s));
    end;
  end;
end;

end.
