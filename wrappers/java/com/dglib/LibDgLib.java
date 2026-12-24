/*
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Zero-dependency Java 22+ Foreign Function & Memory (FFM) wrapper for libdglib.
 * Directly loads libdglib.dll (Windows) or libdglib.so / libdglib.dylib (POSIX)
 * without JNI glue or third-party JARs.
 */
package com.dglib;

import java.lang.foreign.*;
import java.lang.invoke.MethodHandle;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

/**
 * High-level Java FFM binding for the Dogging God 89 ({@code libdglib}) C89 library.
 *
 * <p>On Windows NT, Java {@code char[]} (UTF-16) maps 1:1 to C {@code wchar_t}
 * with zero UTF-8 conversion overhead for {@link RegexW} and {@code _w} APIs.
 * On POSIX, {@code wchar_t} is transparently marshaled as 32-bit UTF-32.</p>
 */
public final class LibDgLib implements AutoCloseable {

    // Regex compile & execution flags (regexp.h & regexp_w.h)
    public static final int PCRE2_ANCHORED       = 0x80000000;
    public static final int PCRE2_ENDANCHORED    = 0x20000000;
    public static final int PCRE2_CASELESS       = 0x00000008;
    public static final int PCRE2_DOLLAR_ENDONLY = 0x00000010;
    public static final int PCRE2_DOTALL         = 0x00000020;
    public static final int PCRE2_DUPNAMES       = 0x00000040;
    public static final int PCRE2_EXTENDED       = 0x00000080;
    public static final int PCRE2_MULTILINE      = 0x00000400;
    public static final int PCRE2_UNGREEDY       = 0x00040000;
    public static final int PCRE2_UTF            = 0x00080000;
    public static final int PCRE2_DFA_SHORTEST   = 0x00000040;
    public static final int PCRE2_NO_DFA         = 0x00008000;

    // Password salt flags (dgpasswd.h)
    public static final int PASSWD_SALT_NONE     = 0x00;
    public static final int PASSWD_SALT_ALL      = 0x01;
    public static final int PASSWD_SALT_UPPER    = 0x02;
    public static final int PASSWD_SALT_DIGIT    = 0x04;
    public static final int PASSWD_SALT_SYMBOL   = 0x08;

    // GUID formatting flags (dghash.h)
    public static final int GUID_FMT_LOWER       = 0;
    public static final int GUID_FMT_UPPER       = 1;
    public static final int GUID_FMT_BRACES      = 2;

    // WMM models (e6b.h)
    public static final int E6B_WMM_AUTO         = 0;
    public static final int E6B_WMM_2005         = 1;
    public static final int E6B_WMM_2020         = 2;
    public static final int E6B_WMM_2025         = 3;

    // Matrix storage & kinds (dgmatrix.h)
    public static final int MAT_DENSE            = 0;
    public static final int MAT_SPARSE           = 1;
    public static final double MAT_DEFAULT_EPS   = 1.0e-12;
    public static final int MAT_KIND_NULL        = 0x0001;
    public static final int MAT_KIND_DIAGONAL    = 0x0002;
    public static final int MAT_KIND_SCALAR      = 0x0004;
    public static final int MAT_KIND_IDENTITY    = 0x0008;
    public static final int MAT_KIND_UPPER_TRI   = 0x0010;
    public static final int MAT_KIND_LOWER_TRI   = 0x0020;
    public static final int MAT_KIND_STAIRCASE   = 0x0040;
    public static final int MAT_KIND_SYMMETRIC   = 0x0080;
    public static final int MAT_KIND_ANTISYMM    = 0x0100;
    public static final int MAT_KIND_INVERTIBLE  = 0x0200;
    public static final int MAT_KIND_SPARSE      = 0x0400;
    public static final int MAT_KIND_DENSE       = 0x0800;

    private static final StructLayout COMPLEX_LAYOUT = MemoryLayout.structLayout(
        ValueLayout.JAVA_DOUBLE.withName("re"),
        ValueLayout.JAVA_DOUBLE.withName("im")
    );

    public record Complex(double re, double im) {}

    public static final int REGEXP_MAX_CAPTURES  = 64;
    public static final long PCRE2_UNSET         = -1L;
    public static final long PCRE2_ZERO_TERM     = -1L;

    private static final boolean IS_WINDOWS =
        System.getProperty("os.name", "").toLowerCase().contains("win");
    private static final int WCHAR_SIZE = IS_WINDOWS ? 2 : 4;

    private final Arena libArena;
    private final SymbolLookup lookup;
    private final Linker linker;

    // Cached downcall handles
    private final MethodHandle fnGetName;
    private final MethodHandle fnGetDesc;
    private final MethodHandle fnGetVersion;
    private final MethodHandle fnShutdown;

    private final MethodHandle fnAllocInit;
    private final MethodHandle fnAllocSet;
    private final MethodHandle fnAllocSetHooks;
    private final MethodHandle fnAllocGet;
    private final MethodHandle fnAllocReset;
    private final MethodHandle fnAllocIsCustom;

    private final MethodHandle fnSbufFromCstr;
    private final MethodHandle fnSbufAppendCstr;
    private final MethodHandle fnSbufCstr;
    private final MethodHandle fnSbufLen;
    private final MethodHandle fnSbufKill;
    private final MethodHandle fnSbufTrim;
    private final MethodHandle fnSbufLeftTrim;
    private final MethodHandle fnSbufRightTrim;
    private final MethodHandle fnSbufLeft;
    private final MethodHandle fnSbufRight;
    private final MethodHandle fnSbufMid;
    private final MethodHandle fnSbufLeftJustify;
    private final MethodHandle fnSbufCenter;
    private final MethodHandle fnSbufRightJustify;

    private final MethodHandle fnSbufFromMemW;
    private final MethodHandle fnSbufFromUtf8W;
    private final MethodHandle fnSbufToUtf8W;
    private final MethodHandle fnSbufAppendCstrW;
    private final MethodHandle fnSbufCstrW;
    private final MethodHandle fnSbufLenW;
    private final MethodHandle fnSbufKillW;
    private final MethodHandle fnSbufTrimW;
    private final MethodHandle fnSbufLeftTrimW;
    private final MethodHandle fnSbufRightTrimW;
    private final MethodHandle fnSbufLeftW;
    private final MethodHandle fnSbufRightW;
    private final MethodHandle fnSbufMidW;
    private final MethodHandle fnSbufLeftJustifyW;
    private final MethodHandle fnSbufCenterW;
    private final MethodHandle fnSbufRightJustifyW;
    private final MethodHandle fnSbufToLowerW;
    private final MethodHandle fnSbufToUpperW;

    private final MethodHandle fnStrFree;
    private final MethodHandle fnStrFreeW;
    private final MethodHandle fnStrLeftJustify;
    private final MethodHandle fnStrCenter;
    private final MethodHandle fnStrRightJustify;
    private final MethodHandle fnStrLeftJustifyW;
    private final MethodHandle fnStrCenterW;
    private final MethodHandle fnStrRightJustifyW;

    private final MethodHandle fnCrc32;
    private final MethodHandle fnAdler32;
    private final MethodHandle fnFnv1a64;
    private final MethodHandle fnMd5Hex;
    private final MethodHandle fnSha1Hex;
    private final MethodHandle fnSha256Hex;
    private final MethodHandle fnHmacSha256Hex;
    private final MethodHandle fnGuidGenerate;
    private final MethodHandle fnGuidFormat;

    private final MethodHandle fnPasswdGen;
    private final MethodHandle fnPasswdGenW;
    private final MethodHandle fnPasswdEntropy;

    private final MethodHandle fnRegCompile;
    private final MethodHandle fnRegFree;
    private final MethodHandle fnRegMatchDfa;
    private final MethodHandle fnRegReplace;
    private final MethodHandle fnRegStrFree;

    private final MethodHandle fnRegCompileLenW;
    private final MethodHandle fnRegFreeW;
    private final MethodHandle fnRegCaptureCountW;
    private final MethodHandle fnRegNamedGroupW;
    private final MethodHandle fnRegIsDfaEligibleW;
    private final MethodHandle fnRegMatchDfaW;
    private final MethodHandle fnRegSearchW;
    private final MethodHandle fnRegReplaceW;
    private final MethodHandle fnRegSplitW;
    private final MethodHandle fnRegSplitFreeW;
    private final MethodHandle fnRegEscapeW;
    private final MethodHandle fnRegStrFreeW;

    private final MethodHandle fnE6bIsaTemp;
    private final MethodHandle fnE6bTasFromMachOat;
    private final MethodHandle fnE6bGcDist;
    private final MethodHandle fnE6bGcBearing;
    private final MethodHandle fnDtTickCount64;
    private final MethodHandle fnPathFileExists;

    private final MethodHandle fnComplexAdd;
    private final MethodHandle fnComplexSub;
    private final MethodHandle fnComplexMul;
    private final MethodHandle fnComplexDiv;
    private final MethodHandle fnComplexAbs;
    private final MethodHandle fnMat2dFromArray;
    private final MethodHandle fnMat2dIdentity;
    private final MethodHandle fnMat2dKill;
    private final MethodHandle fnMat2dGet;
    private final MethodHandle fnMat2dMul;
    private final MethodHandle fnMat2dInverse;
    private final MethodHandle fnMat2dDet;
    private final MethodHandle fnMat2dClassify;
    private final MethodHandle fnMat2dEquals;
    private final MethodHandle fnMat3dIdentity;
    private final MethodHandle fnMat3dKill;
    private final MethodHandle fnMat3dClassify;

    /** Load libdglib automatically from LIBDGLIB_PATH or standard repo locations. */
    public static LibDgLib loadDefault() {
        String envPath = System.getenv("LIBDGLIB_PATH");
        if (envPath != null && !envPath.isEmpty()) {
            Path p = Path.of(envPath);
            if (Files.exists(p)) {
                return new LibDgLib(p);
            }
        }
        String libName = IS_WINDOWS ? "libdglib.dll" : "libdglib.so";
        Path[] candidates = new Path[] {
            Path.of(libName),
            Path.of("lib", libName),
            Path.of("..", "..", "lib", libName),
            Path.of("..", "..", "msvc", "bin", "x64", "Release", libName),
            Path.of("msvc", "bin", "x64", "Release", libName)
        };
        for (Path c : candidates) {
            if (Files.exists(c)) {
                return new LibDgLib(c.toAbsolutePath());
            }
        }
        return new LibDgLib(null);
    }

    /** Load libdglib from an explicit shared-library path (or system library path if null). */
    public LibDgLib(Path libraryPath) {
        this.libArena = Arena.ofShared();
        this.linker = Linker.nativeLinker();
        if (libraryPath != null) {
            this.lookup = SymbolLookup.libraryLookup(libraryPath, libArena);
        } else {
            this.lookup = SymbolLookup.libraryLookup(IS_WINDOWS ? "libdglib.dll" : "libdglib.so", libArena);
        }

        // version.h
        fnGetName = downcall("libdglib_getname", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnGetDesc = downcall("libdglib_getdescription", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnGetVersion = downcall("libdglib_getversion", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnShutdown = downcall("dglib_shutdown", FunctionDescriptor.ofVoid());

        // dgalloc.h
        fnAllocInit = downcall("dg_alloc_init", FunctionDescriptor.ofVoid());
        fnAllocSet = downcall("dg_alloc_set", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnAllocSetHooks = downcall("dg_alloc_set_hooks",
            FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnAllocGet = downcall("dg_alloc_get", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnAllocReset = downcall("dg_alloc_reset", FunctionDescriptor.ofVoid());
        fnAllocIsCustom = downcall("dg_alloc_is_custom", FunctionDescriptor.of(ValueLayout.JAVA_INT));

        // sbuf.h
        fnSbufFromCstr = downcall("sbuf_from_cstr", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufAppendCstr = downcall("sbuf_append_cstr", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufCstr = downcall("sbuf_cstr", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufLen = downcall("sbuf_len", FunctionDescriptor.of(ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnSbufKill = downcall("sbuf_kill", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufTrim = downcall("sbuf_trim", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufLeftTrim = downcall("sbuf_left_trim", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufRightTrim = downcall("sbuf_right_trim", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufLeft = downcall("sbuf_left", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufRight = downcall("sbuf_right", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufMid = downcall("sbuf_mid", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_LONG));
        fnSbufLeftJustify = downcall("sbuf_left_justify", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufCenter = downcall("sbuf_center", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufRightJustify = downcall("sbuf_right_justify", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));

        // sbuf_w.h
        fnSbufFromMemW = downcall("sbuf_from_mem_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufFromUtf8W = downcall("sbuf_from_utf8_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufToUtf8W = downcall("sbuf_to_utf8_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufAppendCstrW = downcall("sbuf_append_cstr_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufCstrW = downcall("sbuf_cstr_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnSbufLenW = downcall("sbuf_len_w", FunctionDescriptor.of(ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnSbufKillW = downcall("sbuf_kill_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufTrimW = downcall("sbuf_trim_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufLeftTrimW = downcall("sbuf_left_trim_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufRightTrimW = downcall("sbuf_right_trim_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufLeftW = downcall("sbuf_left_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufRightW = downcall("sbuf_right_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufMidW = downcall("sbuf_mid_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_LONG));
        fnSbufLeftJustifyW = downcall("sbuf_left_justify_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufCenterW = downcall("sbuf_center_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufRightJustifyW = downcall("sbuf_right_justify_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnSbufToLowerW = downcall("sbuf_to_lower_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnSbufToUpperW = downcall("sbuf_to_upper_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));

        // dgstr.h
        fnStrFree = downcall("dg_strfree", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnStrFreeW = downcall("dg_strfree_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnStrLeftJustify = downcall("dg_strleft_justify", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnStrCenter = downcall("dg_strcenter", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnStrRightJustify = downcall("dg_strright_justify", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnStrLeftJustifyW = downcall("dg_strleft_justify_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnStrCenterW = downcall("dg_strcenter_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnStrRightJustifyW = downcall("dg_strright_justify_w", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));

        // dghash.h
        fnCrc32 = downcall("dg_crc32", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnAdler32 = downcall("dg_adler32", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnFnv1a64 = downcall("dg_fnv1a_64", FunctionDescriptor.of(ValueLayout.JAVA_LONG, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnMd5Hex = downcall("dg_md5_hex", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnSha1Hex = downcall("dg_sha1_hex", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnSha256Hex = downcall("dg_sha256_hex", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnHmacSha256Hex = downcall("dg_hmac_sha256_hex",
            FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnGuidGenerate = downcall("dg_guid_generate", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnGuidFormat = downcall("dg_guid_format",
            FunctionDescriptor.of(ValueLayout.JAVA_LONG, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT));

        // dgpasswd.h
        fnPasswdGen = downcall("dg_password_generate",
            FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT));
        fnPasswdGenW = downcall("dg_password_generate_w",
            FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT));
        fnPasswdEntropy = downcall("dg_password_entropy", FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, ValueLayout.ADDRESS));

        // regexp.h
        fnRegCompile = downcall("dg_regcompile",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegFree = downcall("dg_regfree", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnRegMatchDfa = downcall("dg_regmatch_dfa",
            FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                                  ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnRegReplace = downcall("dg_regreplace",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                                  ValueLayout.ADDRESS, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegStrFree = downcall("dg_regstrfree", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));

        // regexp_w.h
        fnRegCompileLenW = downcall("dg_regcompile_len_w",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegFreeW = downcall("dg_regfree_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnRegCaptureCountW = downcall("dg_regcapture_count_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegNamedGroupW = downcall("dg_regnamed_group_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnRegIsDfaEligibleW = downcall("dg_regis_dfa_eligible_w", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegMatchDfaW = downcall("dg_regmatch_dfa_w",
            FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                                  ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnRegSearchW = downcall("dg_regsearch_w",
            FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                                  ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegReplaceW = downcall("dg_regreplace_w",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                                  ValueLayout.ADDRESS, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegSplitW = downcall("dg_regsplit_w",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG,
                                  ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.ADDRESS));
        fnRegSplitFreeW = downcall("dg_regsplit_free_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG));
        fnRegEscapeW = downcall("dg_regescape_w",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS));
        fnRegStrFreeW = downcall("dg_regstrfree_w", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));

        // e6b.h / dgdatetime.h / dgpath.h
        fnE6bIsaTemp = downcall("e6b_isa_temp", FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE));
        fnE6bTasFromMachOat = downcall("e6b_tas_from_mach_oat",
            FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE));
        fnE6bGcDist = downcall("e6b_gcdist",
            FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.ADDRESS));
        fnE6bGcBearing = downcall("e6b_gcbearing",
            FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE, ValueLayout.JAVA_DOUBLE));
        fnDtTickCount64 = downcall("dg_dt_tick_count64", FunctionDescriptor.of(ValueLayout.JAVA_LONG));
        fnPathFileExists = downcall("dg_path_file_exists", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS));

        // dgfft.h (dg_complex) & dgmatrix.h
        fnComplexAdd = downcall("dg_complex_add", FunctionDescriptor.of(COMPLEX_LAYOUT, COMPLEX_LAYOUT, COMPLEX_LAYOUT));
        fnComplexSub = downcall("dg_complex_sub", FunctionDescriptor.of(COMPLEX_LAYOUT, COMPLEX_LAYOUT, COMPLEX_LAYOUT));
        fnComplexMul = downcall("dg_complex_mul", FunctionDescriptor.of(COMPLEX_LAYOUT, COMPLEX_LAYOUT, COMPLEX_LAYOUT));
        fnComplexDiv = downcall("dg_complex_div", FunctionDescriptor.of(COMPLEX_LAYOUT, COMPLEX_LAYOUT, COMPLEX_LAYOUT));
        fnComplexAbs = downcall("dg_complex_abs", FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, COMPLEX_LAYOUT));
        fnMat2dFromArray = downcall("dg_mat2d_from_array",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_LONG, ValueLayout.ADDRESS, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT));
        fnMat2dIdentity = downcall("dg_mat2d_identity",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT));
        fnMat2dKill = downcall("dg_mat2d_kill", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnMat2dGet = downcall("dg_mat2d_get",
            FunctionDescriptor.of(ValueLayout.JAVA_DOUBLE, ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_LONG));
        fnMat2dMul = downcall("dg_mat2d_mul", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.ADDRESS));
        fnMat2dInverse = downcall("dg_mat2d_inverse", FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_DOUBLE));
        fnMat2dDet = downcall("dg_mat2d_det",
            FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_DOUBLE, ValueLayout.ADDRESS));
        fnMat2dClassify = downcall("dg_mat2d_classify", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_DOUBLE));
        fnMat2dEquals = downcall("dg_mat2d_equals",
            FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.ADDRESS, ValueLayout.JAVA_DOUBLE));
        fnMat3dIdentity = downcall("dg_mat3d_identity",
            FunctionDescriptor.of(ValueLayout.ADDRESS, ValueLayout.JAVA_LONG, ValueLayout.JAVA_LONG, ValueLayout.JAVA_INT, ValueLayout.JAVA_INT));
        fnMat3dKill = downcall("dg_mat3d_kill", FunctionDescriptor.ofVoid(ValueLayout.ADDRESS));
        fnMat3dClassify = downcall("dg_mat3d_classify", FunctionDescriptor.of(ValueLayout.JAVA_INT, ValueLayout.ADDRESS, ValueLayout.JAVA_DOUBLE));
    }

    private MethodHandle downcall(String name, FunctionDescriptor desc) {
        MemorySegment sym = lookup.find(name)
            .orElseThrow(() -> new UnsatisfiedLinkError("Symbol not found in libdglib: " + name));
        return linker.downcallHandle(sym, desc);
    }

    // --- Native wchar_t marshaling (UTF-16LE on Windows NT, UTF-32 on POSIX) ---

    private static MemorySegment allocWide(Arena arena, String s) {
        if (IS_WINDOWS) {
            char[] chars = s.toCharArray();
            MemorySegment seg = arena.allocate((long)(chars.length + 1) * 2L, 2L);
            MemorySegment.copy(chars, 0, seg, ValueLayout.JAVA_CHAR, 0L, chars.length);
            seg.set(ValueLayout.JAVA_CHAR, (long)chars.length * 2L, '\0');
            return seg;
        } else {
            int[] cps = s.codePoints().toArray();
            MemorySegment seg = arena.allocate((long)(cps.length + 1) * 4L, 4L);
            MemorySegment.copy(cps, 0, seg, ValueLayout.JAVA_INT, 0L, cps.length);
            seg.set(ValueLayout.JAVA_INT, (long)cps.length * 4L, 0);
            return seg;
        }
    }

    private static long wideUnitLength(String s) {
        return IS_WINDOWS ? s.length() : s.codePointCount(0, s.length());
    }

    private static String readWide(MemorySegment ptr, long unitLen) {
        if (ptr.equals(MemorySegment.NULL)) return null;
        if (unitLen < 0) {
            MemorySegment view = ptr.reinterpret(1L << 24);
            long len = 0;
            if (IS_WINDOWS) {
                while (view.get(ValueLayout.JAVA_CHAR, len * 2L) != '\0') len++;
            } else {
                while (view.get(ValueLayout.JAVA_INT, len * 4L) != 0) len++;
            }
            unitLen = len;
        }
        if (unitLen == 0) return "";
        MemorySegment view = ptr.reinterpret(unitLen * WCHAR_SIZE);
        if (IS_WINDOWS) {
            char[] chars = new char[(int)unitLen];
            MemorySegment.copy(view, ValueLayout.JAVA_CHAR, 0L, chars, 0, (int)unitLen);
            return new String(chars);
        } else {
            int[] cps = new int[(int)unitLen];
            MemorySegment.copy(view, ValueLayout.JAVA_INT, 0L, cps, 0, (int)unitLen);
            return new String(cps, 0, cps.length);
        }
    }

    private static String readCString(MemorySegment ptr) {
        if (ptr.equals(MemorySegment.NULL)) return null;
        return ptr.reinterpret(1L << 20).getString(0L, StandardCharsets.UTF_8);
    }

    // --- Version & Lifecycle ---

    public String name() {
        try { return readCString((MemorySegment) fnGetName.invokeExact(MemorySegment.NULL)); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String description() {
        try { return readCString((MemorySegment) fnGetDesc.invokeExact(MemorySegment.NULL)); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String version() {
        try { return readCString((MemorySegment) fnGetVersion.invokeExact(MemorySegment.NULL)); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public void shutdown() {
        try { fnShutdown.invokeExact(); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- Zero-Overhead Pluggable Global Allocator (dgalloc.h) ---

    public void allocInit() {
        try { fnAllocInit.invokeExact(); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public void allocSet(MemorySegment allocStruct) {
        try { fnAllocSet.invokeExact(allocStruct); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public void allocSetHooks(MemorySegment mallocFn, MemorySegment callocFn,
                              MemorySegment reallocFn, MemorySegment freeFn) {
        try { fnAllocSetHooks.invokeExact(mallocFn, callocFn, reallocFn, freeFn); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    /** Returns the 4 active native function pointers [malloc_fn, calloc_fn, realloc_fn, free_fn]. */
    public MemorySegment[] allocGet() {
        long ptrSize = ValueLayout.ADDRESS.byteSize();
        try (Arena a = Arena.ofConfined()) {
            MemorySegment out = a.allocate(ptrSize * 4L, ValueLayout.ADDRESS.byteAlignment());
            fnAllocGet.invokeExact(out);
            return new MemorySegment[] {
                out.get(ValueLayout.ADDRESS, 0L),
                out.get(ValueLayout.ADDRESS, ptrSize),
                out.get(ValueLayout.ADDRESS, ptrSize * 2L),
                out.get(ValueLayout.ADDRESS, ptrSize * 3L)
            };
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public void allocReset() {
        try { fnAllocReset.invokeExact(); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public boolean allocIsCustom() {
        try { return ((int) fnAllocIsCustom.invokeExact()) != 0; }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    @Override
    public void close() {
        shutdown();
        libArena.close();
    }

    // --- Hashes & GUIDs ---

    public int crc32(byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment buf = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            return (int) fnCrc32.invokeExact(buf, (long) data.length);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public int adler32(byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment buf = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            return (int) fnAdler32.invokeExact(buf, (long) data.length);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public long fnv1a64(byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment buf = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            return (long) fnFnv1a64.invokeExact(buf, (long) data.length);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String md5Hex(byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment in = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            MemorySegment out = a.allocate(33L);
            fnMd5Hex.invokeExact(in, (long) data.length, out);
            return out.getString(0L, StandardCharsets.US_ASCII);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String sha1Hex(byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment in = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            MemorySegment out = a.allocate(41L);
            fnSha1Hex.invokeExact(in, (long) data.length, out);
            return out.getString(0L, StandardCharsets.US_ASCII);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String sha256Hex(byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment in = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            MemorySegment out = a.allocate(65L);
            fnSha256Hex.invokeExact(in, (long) data.length, out);
            return out.getString(0L, StandardCharsets.US_ASCII);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String hmacSha256Hex(byte[] key, byte[] data) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment k = a.allocateFrom(ValueLayout.JAVA_BYTE, key);
            MemorySegment d = a.allocateFrom(ValueLayout.JAVA_BYTE, data);
            MemorySegment out = a.allocate(65L);
            fnHmacSha256Hex.invokeExact(k, (long) key.length, d, (long) data.length, out);
            return out.getString(0L, StandardCharsets.US_ASCII);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String guidGenerate(String salt, int flags) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment guid = a.allocate(16L);
            MemorySegment s = (salt != null) ? a.allocateFrom(salt, StandardCharsets.UTF_8) : MemorySegment.NULL;
            int unused = (int) fnGuidGenerate.invokeExact(guid, s);
            MemorySegment out = a.allocate(40L);
            long written = (long) fnGuidFormat.invokeExact(guid, out, 40L, flags);
            return (written > 0 && unused == 0) ? out.getString(0L, StandardCharsets.US_ASCII) : "";
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- Password Generator (dgpasswd.h) ---

    public String passwordStrong(int length) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment out = a.allocate((long) length + 1L);
            fnPasswdGen.invokeExact(out, (long) length + 1L, MemorySegment.NULL, 0L, PASSWD_SALT_NONE);
            return out.getString(0L, StandardCharsets.US_ASCII);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String passwordEasy(int length, int saltFlags) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment out = a.allocate((long) length + 1L);
            fnPasswdGen.invokeExact(MemorySegment.NULL, 0L, out, (long) length + 1L, saltFlags);
            return out.getString(0L, StandardCharsets.US_ASCII);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String[] passwordGenerateWide(int strongLen, int easyLen, int saltFlags) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment sb = a.allocate((long)(strongLen + 1) * WCHAR_SIZE, WCHAR_SIZE);
            MemorySegment eb = a.allocate((long)(easyLen + 1) * WCHAR_SIZE, WCHAR_SIZE);
            fnPasswdGenW.invokeExact(sb, (long) strongLen + 1L, eb, (long) easyLen + 1L, saltFlags);
            return new String[] { readWide(sb, strongLen), readWide(eb, easyLen) };
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public double passwordEntropy(String pwd) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment p = a.allocateFrom(pwd, StandardCharsets.UTF_8);
            return (double) fnPasswdEntropy.invokeExact(p);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- Sbuf wrapper ---

    public final class Sbuf implements AutoCloseable {
        private MemorySegment handle;

        public Sbuf(String initial) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment c = a.allocateFrom(initial, StandardCharsets.UTF_8);
                this.handle = (MemorySegment) fnSbufFromCstr.invokeExact(c);
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public void append(String s) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment c = a.allocateFrom(s, StandardCharsets.UTF_8);
                int rc = (int) fnSbufAppendCstr.invokeExact(handle, c);
                if (rc != 0) throw new OutOfMemoryError("sbuf_append_cstr failed");
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public long length() {
            try { return (long) fnSbufLen.invokeExact(handle); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }

        public void trim() { try { fnSbufTrim.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void leftTrim() { try { fnSbufLeftTrim.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void rightTrim() { try { fnSbufRightTrim.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void left(long count) { try { fnSbufLeft.invokeExact(handle, count); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void right(long count) { try { fnSbufRight.invokeExact(handle, count); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void mid(long start, long count) { try { fnSbufMid.invokeExact(handle, start, count); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void leftJustify(long spaces) { try { if ((int) fnSbufLeftJustify.invokeExact(handle, spaces) != 0) throw new OutOfMemoryError(); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void center(long spaces) { try { if ((int) fnSbufCenter.invokeExact(handle, spaces) != 0) throw new OutOfMemoryError(); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void rightJustify(long spaces) { try { if ((int) fnSbufRightJustify.invokeExact(handle, spaces) != 0) throw new OutOfMemoryError(); } catch (Throwable t) { throw new RuntimeException(t); } }

        @Override
        public String toString() {
            try { return readCString((MemorySegment) fnSbufCstr.invokeExact(handle)); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }

        @Override
        public void close() {
            if (handle != null && !handle.equals(MemorySegment.NULL)) {
                try { fnSbufKill.invokeExact(handle); }
                catch (Throwable t) { throw new RuntimeException(t); }
                handle = MemorySegment.NULL;
            }
        }
    }

    // --- Native Wide-Character SbufW wrapper (sbuf_w.h) ---

    public final class SbufW implements AutoCloseable {
        private MemorySegment handle;

        public SbufW(String initial) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment w = allocWide(a, initial);
                this.handle = (MemorySegment) fnSbufFromMemW.invokeExact(w, wideUnitLength(initial));
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        private SbufW(MemorySegment raw) {
            this.handle = raw;
        }

        public SbufW fromUtf8(String utf8) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment c = a.allocateFrom(utf8, StandardCharsets.UTF_8);
                return new SbufW((MemorySegment) fnSbufFromUtf8W.invokeExact(c));
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public String toUtf8String() {
            try {
                MemorySegment sb = (MemorySegment) fnSbufToUtf8W.invokeExact(handle);
                if (sb.equals(MemorySegment.NULL)) return null;
                try {
                    return readCString((MemorySegment) fnSbufCstr.invokeExact(sb));
                } finally {
                    fnSbufKill.invokeExact(sb);
                }
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public void append(String s) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment w = allocWide(a, s);
                if ((int) fnSbufAppendCstrW.invokeExact(handle, w) != 0) throw new OutOfMemoryError("sbuf_append_cstr_w failed");
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public long length() { try { return (long) fnSbufLenW.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void trim() { try { fnSbufTrimW.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void leftTrim() { try { fnSbufLeftTrimW.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void rightTrim() { try { fnSbufRightTrimW.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void left(long count) { try { fnSbufLeftW.invokeExact(handle, count); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void right(long count) { try { fnSbufRightW.invokeExact(handle, count); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void mid(long start, long count) { try { fnSbufMidW.invokeExact(handle, start, count); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void leftJustify(long spaces) { try { if ((int) fnSbufLeftJustifyW.invokeExact(handle, spaces) != 0) throw new OutOfMemoryError(); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void center(long spaces) { try { if ((int) fnSbufCenterW.invokeExact(handle, spaces) != 0) throw new OutOfMemoryError(); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void rightJustify(long spaces) { try { if ((int) fnSbufRightJustifyW.invokeExact(handle, spaces) != 0) throw new OutOfMemoryError(); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void toLower() { try { fnSbufToLowerW.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }
        public void toUpper() { try { fnSbufToUpperW.invokeExact(handle); } catch (Throwable t) { throw new RuntimeException(t); } }

        @Override
        public String toString() {
            try { return readWide((MemorySegment) fnSbufCstrW.invokeExact(handle), length()); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }

        @Override
        public void close() {
            if (handle != null && !handle.equals(MemorySegment.NULL)) {
                try { fnSbufKillW.invokeExact(handle); }
                catch (Throwable t) { throw new RuntimeException(t); }
                handle = MemorySegment.NULL;
            }
        }
    }

    // --- Extended String Justification Helpers (dgstr.h) ---

    public String strLeftJustify(String s, long spaces) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment c = a.allocateFrom(s, StandardCharsets.UTF_8);
            MemorySegment p = (MemorySegment) fnStrLeftJustify.invokeExact(c, spaces);
            if (p.equals(MemorySegment.NULL)) return null;
            try { return readCString(p); } finally { fnStrFree.invokeExact(p); }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String strCenter(String s, long spaces) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment c = a.allocateFrom(s, StandardCharsets.UTF_8);
            MemorySegment p = (MemorySegment) fnStrCenter.invokeExact(c, spaces);
            if (p.equals(MemorySegment.NULL)) return null;
            try { return readCString(p); } finally { fnStrFree.invokeExact(p); }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String strRightJustify(String s, long spaces) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment c = a.allocateFrom(s, StandardCharsets.UTF_8);
            MemorySegment p = (MemorySegment) fnStrRightJustify.invokeExact(c, spaces);
            if (p.equals(MemorySegment.NULL)) return null;
            try { return readCString(p); } finally { fnStrFree.invokeExact(p); }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String strLeftJustifyWide(String s, long spaces) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment w = allocWide(a, s);
            MemorySegment p = (MemorySegment) fnStrLeftJustifyW.invokeExact(w, spaces);
            if (p.equals(MemorySegment.NULL)) return null;
            try { return readWide(p, -1L); } finally { fnStrFreeW.invokeExact(p); }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String strCenterWide(String s, long spaces) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment w = allocWide(a, s);
            MemorySegment p = (MemorySegment) fnStrCenterW.invokeExact(w, spaces);
            if (p.equals(MemorySegment.NULL)) return null;
            try { return readWide(p, -1L); } finally { fnStrFreeW.invokeExact(p); }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public String strRightJustifyWide(String s, long spaces) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment w = allocWide(a, s);
            MemorySegment p = (MemorySegment) fnStrRightJustifyW.invokeExact(w, spaces);
            if (p.equals(MemorySegment.NULL)) return null;
            try { return readWide(p, -1L); } finally { fnStrFreeW.invokeExact(p); }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- Narrow 8-bit Regex (regexp.h) ---

    public final class Regex implements AutoCloseable {
        private MemorySegment handle;

        public Regex(String pattern, int options) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment pat = a.allocateFrom(pattern, StandardCharsets.UTF_8);
                MemorySegment err = a.allocate(160L, 8L);
                this.handle = (MemorySegment) fnRegCompile.invokeExact(pat, options, err);
                if (this.handle.equals(MemorySegment.NULL)) {
                    int code = err.get(ValueLayout.JAVA_INT, 0L);
                    throw new IllegalArgumentException("dg_regcompile failed (code=" + code + ")");
                }
            } catch (IllegalArgumentException e) {
                throw e;
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public boolean isMatch(String subject) {
            try (Arena a = Arena.ofConfined()) {
                byte[] bytes = subject.getBytes(StandardCharsets.UTF_8);
                MemorySegment sub = a.allocateFrom(ValueLayout.JAVA_BYTE, bytes);
                int rc = (int) fnRegMatchDfa.invokeExact(handle, sub, (long) bytes.length, 0L, 0, MemorySegment.NULL, MemorySegment.NULL);
                return rc == 1;
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public String replaceAll(String subject, String replacement) {
            try (Arena a = Arena.ofConfined()) {
                byte[] bytes = subject.getBytes(StandardCharsets.UTF_8);
                MemorySegment sub = a.allocateFrom(ValueLayout.JAVA_BYTE, bytes);
                MemorySegment rep = a.allocateFrom(replacement, StandardCharsets.UTF_8);
                MemorySegment outLen = a.allocate(ValueLayout.JAVA_LONG);
                MemorySegment res = (MemorySegment) fnRegReplace.invokeExact(handle, sub, (long) bytes.length, rep, 1, 0, outLen);
                if (res.equals(MemorySegment.NULL)) return null;
                try {
                    return readCString(res);
                } finally {
                    fnRegStrFree.invokeExact(res);
                }
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        @Override
        public void close() {
            if (handle != null && !handle.equals(MemorySegment.NULL)) {
                try { fnRegFree.invokeExact(handle); }
                catch (Throwable t) { throw new RuntimeException(t); }
                handle = MemorySegment.NULL;
            }
        }
    }

    // --- Native Wide-Character Unicode Regex (regexp_w.h) ---

    public record WideMatch(long start, long end, List<String> groups) {}

    public final class RegexW implements AutoCloseable {
        private MemorySegment handle;

        public RegexW(String pattern, int options) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment wpat = allocWide(a, pattern);
                long wlen = wideUnitLength(pattern);
                MemorySegment err = a.allocate(16L + 128L * WCHAR_SIZE, 8L);
                this.handle = (MemorySegment) fnRegCompileLenW.invokeExact(wpat, wlen, options, err);
                if (this.handle.equals(MemorySegment.NULL)) {
                    int code = err.get(ValueLayout.JAVA_INT, 0L);
                    long off = err.get(ValueLayout.JAVA_LONG, 8L);
                    String msg = readWide(err.asSlice(16L), -1L);
                    throw new IllegalArgumentException("dg_regcompile_w failed (code=" + code + " at " + off + "): " + msg);
                }
            } catch (IllegalArgumentException e) {
                throw e;
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public int captureCount() {
            try { return (int) fnRegCaptureCountW.invokeExact(handle); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }

        public int namedGroup(String name) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment wn = allocWide(a, name);
                return (int) fnRegNamedGroupW.invokeExact(handle, wn);
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public boolean isDfaEligible() {
            try { return ((int) fnRegIsDfaEligibleW.invokeExact(handle)) != 0; }
            catch (Throwable t) { throw new RuntimeException(t); }
        }

        public boolean isMatchDfa(String subject) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment ws = allocWide(a, subject);
                long wlen = wideUnitLength(subject);
                int rc = (int) fnRegMatchDfaW.invokeExact(handle, ws, wlen, 0L, 0, MemorySegment.NULL, MemorySegment.NULL);
                return rc == 1;
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public WideMatch search(String subject) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment ws = allocWide(a, subject);
                long wlen = wideUnitLength(subject);
                // struct dg_regexp_match_w: int count (4 + 4 pad), size_t start[64], size_t end[64]
                long startOff = 8L;
                long endOff = 8L + REGEXP_MAX_CAPTURES * 8L;
                MemorySegment m = a.allocate(8L + REGEXP_MAX_CAPTURES * 16L, 8L);
                int rc = (int) fnRegSearchW.invokeExact(handle, ws, wlen, 0L, 0, m);
                if (rc != 1) return null;
                int count = m.get(ValueLayout.JAVA_INT, 0L);
                List<String> groups = new ArrayList<>(count);
                for (int g = 0; g < count; g++) {
                    long s = m.get(ValueLayout.JAVA_LONG, startOff + g * 8L);
                    long e = m.get(ValueLayout.JAVA_LONG, endOff + g * 8L);
                    if (s == PCRE2_UNSET || e == PCRE2_UNSET) {
                        groups.add(null);
                    } else {
                        groups.add(readWide(ws.asSlice(s * WCHAR_SIZE), e - s));
                    }
                }
                return new WideMatch(m.get(ValueLayout.JAVA_LONG, startOff),
                                     m.get(ValueLayout.JAVA_LONG, endOff),
                                     groups);
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public String replaceAll(String subject, String replacement) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment ws = allocWide(a, subject);
                long wlen = wideUnitLength(subject);
                MemorySegment wr = allocWide(a, replacement);
                MemorySegment outLen = a.allocate(ValueLayout.JAVA_LONG);
                MemorySegment res = (MemorySegment) fnRegReplaceW.invokeExact(handle, ws, wlen, wr, 1, 0, outLen);
                if (res.equals(MemorySegment.NULL)) return null;
                try {
                    return readWide(res, outLen.get(ValueLayout.JAVA_LONG, 0L));
                } finally {
                    fnRegStrFreeW.invokeExact(res);
                }
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        public List<String> split(String subject, long maxSplits) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment ws = allocWide(a, subject);
                long wlen = wideUnitLength(subject);
                MemorySegment outCnt = a.allocate(ValueLayout.JAVA_LONG);
                MemorySegment parts = (MemorySegment) fnRegSplitW.invokeExact(handle, ws, wlen, maxSplits, 0, outCnt);
                long count = outCnt.get(ValueLayout.JAVA_LONG, 0L);
                List<String> result = new ArrayList<>((int) count);
                if (!parts.equals(MemorySegment.NULL)) {
                    try {
                        MemorySegment arr = parts.reinterpret(count * 8L);
                        for (long i = 0; i < count; i++) {
                            MemorySegment elem = arr.get(ValueLayout.ADDRESS, i * 8L);
                            result.add(readWide(elem, -1L));
                        }
                    } finally {
                        fnRegSplitFreeW.invokeExact(parts, count);
                    }
                }
                return result;
            } catch (Throwable t) { throw new RuntimeException(t); }
        }

        @Override
        public void close() {
            if (handle != null && !handle.equals(MemorySegment.NULL)) {
                try { fnRegFreeW.invokeExact(handle); }
                catch (Throwable t) { throw new RuntimeException(t); }
                handle = MemorySegment.NULL;
            }
        }
    }

    public String regexEscapeWide(String literal) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment wl = allocWide(a, literal);
            long wlen = wideUnitLength(literal);
            MemorySegment outLen = a.allocate(ValueLayout.JAVA_LONG);
            MemorySegment res = (MemorySegment) fnRegEscapeW.invokeExact(wl, wlen, outLen);
            if (res.equals(MemorySegment.NULL)) return null;
            try {
                return readWide(res, outLen.get(ValueLayout.JAVA_LONG, 0L));
            } finally {
                fnRegStrFreeW.invokeExact(res);
            }
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- E6B, DateTime, Path ---

    public double e6bIsaTemp(double altMeters) {
        try { return (double) fnE6bIsaTemp.invokeExact(altMeters); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public double e6bTasFromMachOat(double oatC, double mach) {
        try { return (double) fnE6bTasFromMachOat.invokeExact(oatC, mach); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public double e6bGcDistMeters(double lat1, double lon1, double lat2, double lon2) {
        try { return (double) fnE6bGcDist.invokeExact(lat1, lon1, lat2, lon2, MemorySegment.NULL); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public double e6bGcBearingRad(double lat1, double lon1, double lat2, double lon2) {
        try { return (double) fnE6bGcBearing.invokeExact(lat1, lon1, lat2, lon2); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public long tickCount64() {
        try { return (long) fnDtTickCount64.invokeExact(); }
        catch (Throwable t) { throw new RuntimeException(t); }
    }

    public boolean pathFileExists(String path) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment p = a.allocateFrom(path, StandardCharsets.UTF_8);
            return ((int) fnPathFileExists.invokeExact(p)) != 0;
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- dg_complex arithmetic (dgfft.h) ---

    private static MemorySegment allocComplex(Arena a, Complex z) {
        MemorySegment s = a.allocate(COMPLEX_LAYOUT);
        s.set(ValueLayout.JAVA_DOUBLE, 0L, z.re());
        s.set(ValueLayout.JAVA_DOUBLE, 8L, z.im());
        return s;
    }

    private Complex complexBinOp(MethodHandle fn, Complex a, Complex b) {
        try (Arena ar = Arena.ofConfined()) {
            MemorySegment res = (MemorySegment) fn.invokeExact((SegmentAllocator) ar, allocComplex(ar, a), allocComplex(ar, b));
            return new Complex(res.get(ValueLayout.JAVA_DOUBLE, 0L), res.get(ValueLayout.JAVA_DOUBLE, 8L));
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public Complex complexAdd(Complex a, Complex b) { return complexBinOp(fnComplexAdd, a, b); }
    public Complex complexSub(Complex a, Complex b) { return complexBinOp(fnComplexSub, a, b); }
    public Complex complexMul(Complex a, Complex b) { return complexBinOp(fnComplexMul, a, b); }
    public Complex complexDiv(Complex a, Complex b) { return complexBinOp(fnComplexDiv, a, b); }
    public double complexAbs(Complex a) {
        try (Arena ar = Arena.ofConfined()) {
            return (double) fnComplexAbs.invokeExact(allocComplex(ar, a));
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    // --- Poolable 2D & 3D Matrices (dgmatrix.h) ---

    public final class Mat2D implements AutoCloseable {
        private MemorySegment handle;
        private Mat2D(MemorySegment h) {
            if (h.equals(MemorySegment.NULL)) throw new OutOfMemoryError("dg_mat2d allocation failed");
            this.handle = h;
        }
        public double get(long r, long c) {
            try { return (double) fnMat2dGet.invokeExact(handle, r, c); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }
        public double det(double eps) {
            try (Arena a = Arena.ofConfined()) {
                MemorySegment out = a.allocate(ValueLayout.JAVA_DOUBLE);
                int rc = (int) fnMat2dDet.invokeExact(handle, eps, out);
                if (rc != 0) throw new IllegalStateException("dg_mat2d_det failed: " + rc);
                return out.get(ValueLayout.JAVA_DOUBLE, 0L);
            } catch (Throwable t) { throw new RuntimeException(t); }
        }
        public Mat2D mul(Mat2D other) {
            try { return new Mat2D((MemorySegment) fnMat2dMul.invokeExact(handle, other.handle)); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }
        public Mat2D inverse(double eps) {
            try { return new Mat2D((MemorySegment) fnMat2dInverse.invokeExact(handle, eps)); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }
        public int classify(double eps) {
            try { return (int) fnMat2dClassify.invokeExact(handle, eps); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }
        public boolean equalsMatrix(Mat2D other, double eps) {
            try { return ((int) fnMat2dEquals.invokeExact(handle, other.handle, eps)) != 0; }
            catch (Throwable t) { throw new RuntimeException(t); }
        }
        @Override
        public void close() {
            if (handle != null && !handle.equals(MemorySegment.NULL)) {
                try { fnMat2dKill.invokeExact(handle); } catch (Throwable ignored) {}
                handle = MemorySegment.NULL;
            }
        }
    }

    public Mat2D mat2dFromArray(long rows, long cols, double[] vals, boolean sparse, boolean pooled) {
        try (Arena a = Arena.ofConfined()) {
            MemorySegment buf = a.allocateFrom(ValueLayout.JAVA_DOUBLE, vals);
            MemorySegment h = (MemorySegment) fnMat2dFromArray.invokeExact(
                rows, cols, buf, sparse ? MAT_SPARSE : MAT_DENSE, pooled ? 1 : 0);
            return new Mat2D(h);
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public Mat2D mat2dIdentity(long n, boolean sparse, boolean pooled) {
        try {
            return new Mat2D((MemorySegment) fnMat2dIdentity.invokeExact(
                n, sparse ? MAT_SPARSE : MAT_DENSE, pooled ? 1 : 0));
        } catch (Throwable t) { throw new RuntimeException(t); }
    }

    public final class Mat3D implements AutoCloseable {
        private MemorySegment handle;
        private Mat3D(MemorySegment h) {
            if (h.equals(MemorySegment.NULL)) throw new OutOfMemoryError("dg_mat3d allocation failed");
            this.handle = h;
        }
        public int classify(double eps) {
            try { return (int) fnMat3dClassify.invokeExact(handle, eps); }
            catch (Throwable t) { throw new RuntimeException(t); }
        }
        @Override
        public void close() {
            if (handle != null && !handle.equals(MemorySegment.NULL)) {
                try { fnMat3dKill.invokeExact(handle); } catch (Throwable ignored) {}
                handle = MemorySegment.NULL;
            }
        }
    }

    public Mat3D mat3dIdentity(long depth, long n, boolean sparse, boolean pooled) {
        try {
            return new Mat3D((MemorySegment) fnMat3dIdentity.invokeExact(
                depth, n, sparse ? MAT_SPARSE : MAT_DENSE, pooled ? 1 : 0));
        } catch (Throwable t) { throw new RuntimeException(t); }
    }
}
