package com.dglib;

import java.nio.charset.StandardCharsets;
import java.util.List;

/**
 * Runnable verification & demo suite for the Java 22+ FFM wrapper around libdglib.
 */
public final class DgLibDemo {
    public static void main(String[] args) {
        try (LibDgLib dg = LibDgLib.loadDefault()) {
            System.out.printf("=== Java FFM Demo for %s %s ===%n", dg.name(), dg.version());

            // 1. Slab-pooled sbuf + native UTF-16 sbuf_w + dgstr justification
            try (LibDgLib.Sbuf sb = dg.new Sbuf("  Hello from ")) {
                sb.append("Java FFM + libdglib!  ");
                sb.leftTrim();
                sb.rightTrim();
                if (!sb.toString().equals("Hello from Java FFM + libdglib!")) {
                    throw new AssertionError("sbuf mismatch: " + sb);
                }
                sb.left(5);
                sb.center(9);
                if (!sb.toString().equals("  Hello  ")) {
                    throw new AssertionError("sbuf center mismatch: [" + sb + "]");
                }
                System.out.println("[sbuf]     centered=\"" + sb + "\" | dgstr=\"" + dg.strRightJustify("DG", 5) + "\"");
            }

            try (LibDgLib.SbufW sbw = dg.new SbufW("  Αθήνα - กรุงเทพ  ")) {
                sbw.leftTrim();
                sbw.rightTrim();
                if (!sbw.toUtf8String().equals("Αθήνα - กรุงเทพ")) {
                    throw new AssertionError("sbuf_w utf8 mismatch");
                }
                sbw.right(7);
                sbw.rightJustify(10);
                if (!sbw.toString().equals("   กรุงเทพ")) {
                    throw new AssertionError("sbuf_w justify mismatch: [" + sbw + "]");
                }
                String wj = dg.strCenterWide("αβ", 6);
                if (!wj.equals("  αβ  ")) {
                    throw new AssertionError("dg_strcenter_w mismatch: [" + wj + "]");
                }
                System.out.println("[sbuf_w]   right_justified=\"" + sbw + "\" | dgstr_w=\"" + wj + "\"");
            }

            // 2. Hashes & GUID
            String sha = dg.sha256Hex("abc".getBytes(StandardCharsets.UTF_8));
            if (!sha.equals("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")) {
                throw new AssertionError("SHA-256 mismatch: " + sha);
            }
            String guid = dg.guidGenerate("java-demo", LibDgLib.GUID_FMT_LOWER);
            System.out.println("[sha256]   " + sha);
            System.out.println("[guid]     " + guid);

            // 3. Password generator (narrow + native wide UTF-16)
            String strong = dg.passwordStrong(15);
            String easy = dg.passwordEasy(12, LibDgLib.PASSWD_SALT_ALL);
            String[] widePair = dg.passwordGenerateWide(15, 11, LibDgLib.PASSWD_SALT_NONE);
            if (strong.length() != 15 || easy.length() != 12 || widePair[0].length() != 15 || widePair[1].length() != 11) {
                throw new AssertionError("password length mismatch");
            }
            System.out.printf("[passwd]   strong=%s (%.1f bits) | easy+salt=%s | easy_w=%s%n",
                              strong, dg.passwordEntropy(strong), easy, widePair[1]);

            // 4. Narrow Regex
            try (LibDgLib.Regex re = dg.new Regex("([a-z]+)-(\\d+)", LibDgLib.PCRE2_CASELESS)) {
                if (!re.isMatch("Flight-777")) throw new AssertionError("Regex match failed");
                String rep = re.replaceAll("VTBS-01 and KJFK-99", "$2:$1");
                if (!rep.equals("01:VTBS and 99:KJFK")) throw new AssertionError("Regex replace mismatch: " + rep);
                System.out.println("[regexp]   " + rep);
            }

            // 5. Native UTF-16 Wide Unicode Regex (dg_regexp_w - zero UTF-8 conversion!)
            try (LibDgLib.RegexW rew = dg.new RegexW(
                    "(?<city>[\\x{0370}-\\x{03FF}\\x{0E00}-\\x{0E7F}\\w]+)\\s*=\\s*(?<val>\\d+)",
                    LibDgLib.PCRE2_CASELESS)) {
                if (!rew.isDfaEligible()) throw new AssertionError("Expected DFA-eligible");
                int gCity = rew.namedGroup("city");
                LibDgLib.WideMatch m = rew.search("Route: กรุงเทพ = 2026 / Αθήνα = 42");
                if (m == null || !m.groups().get(gCity).equals("กรุงเทพ")) {
                    throw new AssertionError("Wide search failed: " + m);
                }
                String swapped = rew.replaceAll("Αθήνα = 10, กรุงเทพ = 20", "${val}:${city}");
                if (!swapped.equals("10:Αθήνα, 20:กรุงเทพ")) {
                    throw new AssertionError("Wide replace failed: " + swapped);
                }
                try (LibDgLib.RegexW sp = dg.new RegexW("\\s*,\\s*", 0)) {
                    List<String> parts = sp.split("α, β, γ, δ", 0);
                    if (!parts.equals(List.of("α", "β", "γ", "δ"))) {
                        throw new AssertionError("Wide split failed: " + parts);
                    }
                    System.out.println("[regexp_w] matched=" + m.groups().get(gCity)
                                       + " | replaced=" + swapped + " | split=" + parts);
                }
            }

            // 6. E6B Aviation
            double distNm = dg.e6bGcDistMeters(13.6811, 100.7473, 51.4700, -0.4543) / 1852.0;
            System.out.printf("[e6b]      VTBS->EGLL = %.1f NM | ISA FL350 = %.1f C%n",
                              distNm, dg.e6bIsaTemp(10668.0));

            // 6b. dg_complex arithmetic & poolable 2D/3D matrices
            var za = new LibDgLib.Complex(3.0, 4.0);
            var zb = new LibDgLib.Complex(1.0, -2.0);
            var zq = dg.complexDiv(za, zb);
            if (Math.abs(zq.re() - (-1.0)) > 1e-12 || Math.abs(zq.im() - 2.0) > 1e-12 ||
                Math.abs(dg.complexAbs(za) - 5.0) > 1e-12) {
                throw new AssertionError("dg_complex mismatch: " + zq);
            }
            try (LibDgLib.Mat2D m2 = dg.mat2dFromArray(2, 2, new double[] {4, 7, 2, 6}, false, true);
                 LibDgLib.Mat2D inv = m2.inverse(LibDgLib.MAT_DEFAULT_EPS);
                 LibDgLib.Mat2D prod = m2.mul(inv);
                 LibDgLib.Mat2D id2 = dg.mat2dIdentity(2, false, true);
                 LibDgLib.Mat3D m3 = dg.mat3dIdentity(2, 3, true, true)) {
                if (!prod.equalsMatrix(id2, 1e-10) ||
                    (m3.classify(LibDgLib.MAT_DEFAULT_EPS) & LibDgLib.MAT_KIND_IDENTITY) == 0) {
                    throw new AssertionError("dgmatrix verification failed");
                }
                System.out.printf("[matrix]   (3+4i)/(1-2i)=(%.1f%+.1fi) | det=%.1f | 3D sparse pooled identity OK%n",
                                  zq.re(), zq.im(), m2.det(LibDgLib.MAT_DEFAULT_EPS));
            }

            // 7. Zero-Overhead Custom Global Allocator (dgalloc.h)
            if (dg.allocIsCustom()) throw new AssertionError("Expected default RTL allocator");
            var hooks = dg.allocGet();
            for (int i = 0; i < 4; i++) {
                if (hooks[i].equals(java.lang.foreign.MemorySegment.NULL)) {
                    throw new AssertionError("Expected auto-initialized non-NULL RTL hook[" + i + "]");
                }
            }
            dg.allocReset();
            System.out.println("[dgalloc]  DllMain/SO auto-init verified (4 non-NULL RTL pointers in g_dg_alloc)");

            System.out.println("Java FFM demo: ALL PASSED");
        }
    }
}
