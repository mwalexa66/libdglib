#define DG_GETOPT_NO_GNU_COMPAT
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "libdglib.h"

#define RAD E6B_RADIANS
#define DEG E6B_DEGREES

static int g_macro_checks = 0;
static int g_macro_fails  = 0;

static void check_near(const char *label, const double got, const double expected, const double rel_tol)
{
    double scale = fabs(expected);
    double tol = (scale > 1.0 ? scale : 1.0) * rel_tol;

    g_macro_checks++;
    if (fabs(got - expected) > tol) {
        g_macro_fails++;
        fprintf(stderr, "  [FAIL] %s: got=%.12g expected=%.12g\n", label, got, expected);
    }
}

/* Verify forward macro FWD(v) against expected and inverse macro INV(FWD(v)) == v */
#define CHECK_PAIR(fwd_name, fwd_val, inv_name, inv_val, orig) \
    do { \
        double _fwd = (fwd_val); \
        double _rt  = (inv_val); \
        check_near(fwd_name " -> " inv_name, _rt, (orig), 1.0e-9); \
        (void)_fwd; \
    } while (0)

#define TEST_RT(A, B, val) \
    do { \
        double _x = (double)(val); \
        double _y = E6B_##A##_TO_##B(_x); \
        double _z = E6B_##B##_TO_##A(_y); \
        check_near("E6B_" #A "_TO_" #B " <-> E6B_" #B "_TO_" #A, _z, _x, 1.0e-9); \
    } while (0)

#define TEST_FUEL_RT(M, V, val, dens) \
    do { \
        double _x = (double)(val); \
        double _y = E6B_##M##_TO_##V(_x, (dens)); \
        double _z = E6B_##V##_TO_##M(_y, (dens)); \
        check_near("E6B_" #M "_TO_" #V " <-> E6B_" #V "_TO_" #M, _z, _x, 1.0e-9); \
    } while (0)

static int run_macro_tests(void)
{
    const double d = E6B_FUEL_DENSITY_JETA1;

    g_macro_checks = 0;
    g_macro_fails  = 0;

    printf("=== Testing All E6B Unit Conversion Macros ===\n");

    /* 1. Distance & Flight Level spot checks + all 45 bidirectional pairs (90 macros) */
    check_near("37000 ft -> FL370",   E6B_FT_TO_FL(37000.0), 370.0,     1.0e-12);
    check_near("FL370 -> 37000 ft",   E6B_FL_TO_FT(370.0),   37000.0,   1.0e-12);
    check_near("FL370 -> metres",     E6B_FL_TO_M(370.0),    11277.6,   1.0e-12);
    check_near("FL370 -> km",         E6B_FL_TO_KM(370.0),   11.2776,   1.0e-12);
    check_near("1 NM -> 1852 m",      E6B_NM_TO_M(1.0),      1852.0,    1.0e-12);
    check_near("1 SM -> 5280 ft",     E6B_SM_TO_FT(1.0),     5280.0,    1.0e-12);
    check_near("1 YD -> 36 in",       E6B_YD_TO_IN(1.0),     36.0,      1.0e-12);
    check_near("1 IN -> 25.4 mm",     E6B_IN_TO_MM(1.0),     25.4,      1.0e-12);

    TEST_RT(NM, SM, 12.5);   TEST_RT(NM, FT, 12.5);   TEST_RT(NM, FL, 12.5);
    TEST_RT(NM, YD, 12.5);   TEST_RT(NM, IN, 12.5);   TEST_RT(NM, KM, 12.5);
    TEST_RT(NM, M,  12.5);   TEST_RT(NM, CM, 12.5);   TEST_RT(NM, MM, 12.5);

    TEST_RT(SM, FT, 5.25);   TEST_RT(SM, FL, 5.25);   TEST_RT(SM, YD, 5.25);
    TEST_RT(SM, IN, 5.25);   TEST_RT(SM, KM, 5.25);   TEST_RT(SM, M,  5.25);
    TEST_RT(SM, CM, 5.25);   TEST_RT(SM, MM, 5.25);

    TEST_RT(FT, FL, 37000.0); TEST_RT(FT, YD, 37000.0); TEST_RT(FT, IN, 37000.0);
    TEST_RT(FT, KM, 37000.0); TEST_RT(FT, M,  37000.0); TEST_RT(FT, CM, 37000.0);
    TEST_RT(FT, MM, 37000.0);

    TEST_RT(FL, YD, 350.0);  TEST_RT(FL, IN, 350.0);  TEST_RT(FL, KM, 350.0);
    TEST_RT(FL, M,  350.0);  TEST_RT(FL, CM, 350.0);  TEST_RT(FL, MM, 350.0);

    TEST_RT(YD, IN, 100.0);  TEST_RT(YD, KM, 100.0);  TEST_RT(YD, M,  100.0);
    TEST_RT(YD, CM, 100.0);  TEST_RT(YD, MM, 100.0);

    TEST_RT(IN, KM, 72.0);   TEST_RT(IN, M,  72.0);   TEST_RT(IN, CM, 72.0);
    TEST_RT(IN, MM, 72.0);

    TEST_RT(KM, M,  42.195); TEST_RT(KM, CM, 42.195); TEST_RT(KM, MM, 42.195);
    TEST_RT(M,  CM, 1852.0); TEST_RT(M,  MM, 1852.0); TEST_RT(CM, MM, 250.0);
    printf("  [OK] Distance & Flight Level macros (90 macros / 45 pairs + 8 exact checks)\n");

    /* 2. Temperature (12 macros / 6 pairs + exact reference points) */
    check_near("0 C -> 32 F",      E6B_C_TO_F(0.0),    32.0,    1.0e-12);
    check_near("0 C -> 273.15 K",  E6B_C_TO_K(0.0),    273.15,  1.0e-12);
    check_near("0 C -> 491.67 R",  E6B_C_TO_R(0.0),    491.67,  1.0e-12);
    check_near("-40 F -> -40 C",   E6B_F_TO_C(-40.0),  -40.0,   1.0e-12);

    TEST_RT(C, F, 15.0);     TEST_RT(C, K, 15.0);     TEST_RT(C, R, 15.0);
    TEST_RT(F, K, 59.0);     TEST_RT(F, R, 59.0);     TEST_RT(K, R, 288.15);
    printf("  [OK] Temperature macros (12 macros / 6 pairs + 4 exact checks)\n");

    /* 3. Area (72 macros / 36 pairs) */
    check_near("1 sqmi -> 640 acre",  E6B_SQMI_TO_ACRE(1.0), 640.0,   1.0e-12);
    check_near("1 sqkm -> 100 ha",    E6B_SQKM_TO_HA(1.0),   100.0,   1.0e-12);

    TEST_RT(SQMI, SQFT, 2.5);  TEST_RT(SQMI, SQIN, 2.5);  TEST_RT(SQMI, SQKM, 2.5);
    TEST_RT(SQMI, SQM,  2.5);  TEST_RT(SQMI, SQCM, 2.5);  TEST_RT(SQMI, SQMM, 2.5);
    TEST_RT(SQMI, ACRE, 2.5);  TEST_RT(SQMI, HA,   2.5);

    TEST_RT(SQFT, SQIN, 500.0); TEST_RT(SQFT, SQKM, 500.0); TEST_RT(SQFT, SQM,  500.0);
    TEST_RT(SQFT, SQCM, 500.0); TEST_RT(SQFT, SQMM, 500.0); TEST_RT(SQFT, ACRE, 500.0);
    TEST_RT(SQFT, HA,   500.0);

    TEST_RT(SQIN, SQKM, 144.0); TEST_RT(SQIN, SQM,  144.0); TEST_RT(SQIN, SQCM, 144.0);
    TEST_RT(SQIN, SQMM, 144.0); TEST_RT(SQIN, ACRE, 144.0); TEST_RT(SQIN, HA,   144.0);

    TEST_RT(SQKM, SQM,  3.2);  TEST_RT(SQKM, SQCM, 3.2);  TEST_RT(SQKM, SQMM, 3.2);
    TEST_RT(SQKM, ACRE, 3.2);  TEST_RT(SQKM, HA,   3.2);

    TEST_RT(SQM,  SQCM, 100.0); TEST_RT(SQM,  SQMM, 100.0); TEST_RT(SQM,  ACRE, 100.0);
    TEST_RT(SQM,  HA,   100.0);

    TEST_RT(SQCM, SQMM, 50.0); TEST_RT(SQCM, ACRE, 50.0); TEST_RT(SQCM, HA,   50.0);
    TEST_RT(SQMM, ACRE, 1.0e6); TEST_RT(SQMM, HA,  1.0e6);
    TEST_RT(ACRE, HA,   64.0);
    printf("  [OK] Area macros (72 macros / 36 pairs + 2 exact checks)\n");

    /* 4. Pressure (30 macros / 15 pairs) */
    check_near("1 atm -> 1013.25 hPa", E6B_ATM_TO_HPA(1.0), 1013.25, 1.0e-12);
    check_near("29.92 inHg -> hPa",    E6B_INHG_TO_HPA(29.92), 1013.20748, 1.0e-5);

    TEST_RT(INHG, HPA,  29.92); TEST_RT(INHG, MMHG, 29.92); TEST_RT(INHG, PA,  29.92);
    TEST_RT(INHG, ATM,  29.92); TEST_RT(INHG, PSI,  29.92);
    TEST_RT(HPA,  MMHG, 1013.25); TEST_RT(HPA, PA, 1013.25); TEST_RT(HPA, ATM, 1013.25);
    TEST_RT(HPA,  PSI,  1013.25);
    TEST_RT(MMHG, PA,   760.0); TEST_RT(MMHG, ATM, 760.0);  TEST_RT(MMHG, PSI, 760.0);
    TEST_RT(PA,   ATM,  101325.0); TEST_RT(PA, PSI, 101325.0);
    TEST_RT(ATM,  PSI,  1.0);
    printf("  [OK] Pressure macros (30 macros / 15 pairs + 2 exact checks)\n");

    /* 5. Volume (30 macros / 15 pairs) */
    check_near("1 US gal -> 4 US qt",  E6B_USGAL_TO_USQT(1.0),   4.0, 1.0e-12);
    check_near("1 imp gal -> 4 imp qt", E6B_IMPGAL_TO_IMPQT(1.0), 4.0, 1.0e-12);

    TEST_RT(L,      ML,     100.0); TEST_RT(L,      USGAL,  100.0); TEST_RT(L,      IMPGAL, 100.0);
    TEST_RT(L,      USQT,   100.0); TEST_RT(L,      IMPQT,  100.0);
    TEST_RT(ML,     USGAL,  5000.0); TEST_RT(ML,    IMPGAL, 5000.0); TEST_RT(ML,    USQT,   5000.0);
    TEST_RT(ML,     IMPQT,  5000.0);
    TEST_RT(USGAL,  IMPGAL, 50.0);  TEST_RT(USGAL,  USQT,   50.0);  TEST_RT(USGAL,  IMPQT,  50.0);
    TEST_RT(IMPGAL, USQT,   40.0);  TEST_RT(IMPGAL, IMPQT,  40.0);
    TEST_RT(USQT,   IMPQT,  12.0);
    printf("  [OK] Volume macros (30 macros / 15 pairs + 2 exact checks)\n");

    /* 6. Fuel Mass & Density Mass<->Volume (24 macros / 12 pairs) */
    TEST_RT(LB, KG, 10000.0); TEST_RT(LB, MT, 10000.0); TEST_RT(KG, MT, 5000.0);
    TEST_FUEL_RT(LB, L,      37000.0, d); TEST_FUEL_RT(LB, USGAL,  37000.0, d); TEST_FUEL_RT(LB, IMPGAL, 37000.0, d);
    TEST_FUEL_RT(KG, L,      15000.0, d); TEST_FUEL_RT(KG, USGAL,  15000.0, d); TEST_FUEL_RT(KG, IMPGAL, 15000.0, d);
    TEST_FUEL_RT(MT, L,         18.5, d); TEST_FUEL_RT(MT, USGAL,     18.5, d); TEST_FUEL_RT(MT, IMPGAL,    18.5, d);
    printf("  [OK] Fuel mass & density macros (24 macros / 12 pairs)\n");

    /* 7. Speed & Vertical Speed macros (20 macros / 10 pairs + exact checks) */
    check_near("100 kts -> km/h",    E6B_KTS_TO_KMH(100.0), 185.2, 1.0e-12);
    check_near("10 m/s -> km/h",     E6B_MPS_TO_KMH(10.0),  36.0,  1.0e-12);
    check_near("1 m/s -> fpm",       E6B_MPS_TO_FPM(1.0),   196.8503937, 1.0e-6);

    TEST_RT(KTS, MPH, 250.0); TEST_RT(KTS, KMH, 250.0); TEST_RT(KTS, MPS, 250.0); TEST_RT(KTS, FPM, 250.0);
    TEST_RT(MPH, KMH, 120.0); TEST_RT(MPH, MPS, 120.0); TEST_RT(MPH, FPM, 120.0);
    TEST_RT(KMH, MPS, 500.0); TEST_RT(KMH, FPM, 500.0);
    TEST_RT(MPS, FPM,  15.0);
    printf("  [OK] Speed & vertical-speed macros (20 macros / 10 pairs + 3 exact checks)\n");

    /* 8. Reciprocal heading, E6B_MODCRS & safe inverse trig macros (5 macros) */
    check_near("Reciprocal 250 deg -> 70",  E6B_RECIPROCAL_DEG(250.0), 70.0,  1.0e-12);
    check_near("Reciprocal 70 deg -> 250",  E6B_RECIPROCAL_DEG(70.0),  250.0, 1.0e-12);
    check_near("Reciprocal out-of-range",   E6B_RECIPROCAL_DEG(400.0), -1.0,  1.0e-12);
    check_near("Reciprocal pi/2 -> 3pi/2",  E6B_RECIPROCAL_RAD(0.5 * E6B_PI), 1.5 * E6B_PI, 1.0e-12);
    check_near("Modcrs(0) -> 2pi",          E6B_MODCRS(0.0),           E6B_TWO_PI, 1.0e-12);
    check_near("Modcrs(-pi/2) -> 3pi/2",    E6B_MODCRS(-E6B_HALF_PI),  1.5 * E6B_PI, 1.0e-12);
    check_near("Modcrs(2.5*pi) -> pi/2",    E6B_MODCRS(2.5 * E6B_PI),  E6B_HALF_PI, 1.0e-12);
    check_near("Safe arcsin(1.5) -> pi/2",  E6B_SAFE_ARCSIN(1.5),  0.5 * E6B_PI, 1.0e-12);
    check_near("Safe arccos(-1.5) -> pi",   E6B_SAFE_ARCCOS(-1.5), E6B_PI,       1.0e-12);
    printf("  [OK] Reciprocal, E6B_MODCRS & safe inverse trig macros (5 macros / 9 checks)\n");

    printf("\nMacro suite summary: %d checks, %d failures -> %s\n",
           g_macro_checks, g_macro_fails, (g_macro_fails == 0) ? "ALL PASSED" : "FAILED");

    return (g_macro_fails == 0) ? 0 : 1;
}

static int run_functional_tests(void)
{
    double minutes, metres, lat, lon;
    double range, mag_heading, compass_heading;
    double heading_radians, ground_speed_knots, wca;
    double wind_speed_knots;

    printf("e6b_ground_speed: %0.2f knots\n", e6b_ground_speed(500, 55 * 60 * 1000));
    printf("e6b_distance: %0.2f nm\n", e6b_distance(423, 55 * 60 * 1000));

    range = e6b_endurance_and_range(2568,
                                    648,
                                    356,
                                    &minutes);
    printf("e6b_endurance_and_range: %0.2f nm, %0.2f minutes\n", range, minutes / 1000 / 60);

    printf("e6b_fuel_consumption: %0.2f pounds\n", e6b_fuel_consumption(217 * 60 * 1000, 430));

    mag_heading = e6b_magnetic_and_compass_heading(330 * E6B_RADIANS,
                                                   2 * E6B_RADIANS,
                                                   4 * E6B_RADIANS,
                                                   &compass_heading);

    printf("e6b_magnetic_and_compass_heading: Mag %0.1fdeg, Compass %0.1fdeg\n",
           mag_heading * E6B_DEGREES, compass_heading * E6B_DEGREES);

    printf("e6b_true_airspeed: %0.1f kts\n", e6b_true_airspeed(37000, -52, 243));
    printf("e6b_indicated_airspeed: %0.1f kts\n", e6b_indicated_airspeed(37000, -54, 492));
    printf("e6b_dewpoint: %0.1f C\n", e6b_dewpoint(32, 1, 68));
    printf("e6b_dewpoint: %0.1f F\n", e6b_dewpoint(89.6, 0, 68));
    printf("e6b_relative_humidity: %0.1f%%\n", e6b_relative_humidity(32, 1, 25.4));
    printf("e6b_relative_humidity: %0.1f%%\n", e6b_relative_humidity(89.6, 0, 77.7));

    metres = e6b_gcdist(45, 10, 46, 11.5, &mag_heading);
    printf("e6b_gcdist: %0.0f metres, %0.1f deg\n", metres, mag_heading);
    e6b_gcoffset(&lat, &lon, 45, 10, 23, 560000);
    printf("e6b_gcoffset: %0.2fN, %0.2fE\n", lat, lon);
    printf("e6b_fuel_weight: %0.1f lts\n", e6b_fuel_weight(37000, 6.7));

    wca = e6b_wind_correction_angle(320 * RAD, 100, 90 * RAD, 23,
                                    &heading_radians,
                                    &ground_speed_knots);

    printf("e6b_wind_correction_angle: %0.1f deg, Heading: %0.f deg, GS: %0.1f kts\n",
           wca * DEG, heading_radians * DEG, ground_speed_knots);

    wca = e6b_wind_direction(330 * RAD,
                             320 * RAD,
                             100,
                             113,
                             &wind_speed_knots);
    printf("e6b_wind_direction: %0.1f deg, Speed: %0.1f kts\n",
           wca * DEG, wind_speed_knots);

    /* Elapsed time formatting (double ms + u64 ms + partial/all-NULL checks) */
    {
        e6b_i64 cen;
        int yr, mo, dy, hr, mn, sc, ms;
        int ok;

        ok = e6b_format_elapsed_time(minutes, NULL, NULL, NULL, NULL, &hr, &mn, &sc, &ms);
        printf("e6b_format_elapsed_time (endurance): ok=%d -> %02d:%02d:%02d.%03d\n",
               ok, hr, mn, sc, ms);

        ok = e6b_format_elapsed_time((2.0 * E6B_MS_PER_DAY) + (5.0 * E6B_MS_PER_HOUR) +
                                     (30.0 * E6B_MS_PER_MINUTE) + (15.0 * E6B_MS_PER_SECOND) + 250.0,
                                     NULL, NULL, NULL, NULL, &hr, &mn, &sc, &ms);
        printf("e6b_format_elapsed_time (roll-down 53h): ok=%d -> %02d:%02d:%02d.%03d\n",
               ok, hr, mn, sc, ms);

        {
            e6b_u64 span_ms = ((e6b_u64)(36524UL + 365UL + 31UL + 5UL) * (e6b_u64)86400000UL) +
                              ((e6b_u64)14UL * (e6b_u64)3600000UL) +
                              ((e6b_u64)22UL * (e6b_u64)60000UL) +
                              ((e6b_u64)9UL  * (e6b_u64)1000UL) + (e6b_u64)876UL;
            ok = e6b_format_elapsed_time_u64(span_ms, &cen, &yr, &mo, &dy, &hr, &mn, &sc, &ms);
            printf("e6b_format_elapsed_time_u64 (full): ok=%d -> %ldc %dy %dm %dd %02d:%02d:%02d.%03d\n",
                   ok, (long)cen, yr, mo, dy, hr, mn, sc, ms);
        }

        ok = e6b_format_elapsed_time(12345.0, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        printf("e6b_format_elapsed_time (all NULL): ok=%d (expected 0)\n", ok);
        ok = e6b_format_elapsed_time_u64((e6b_u64)12345UL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        printf("e6b_format_elapsed_time_u64 (all NULL): ok=%d (expected 0)\n", ok);
    }

    /* METAR / TAF decoder tests */
    {
        const char *taf_vtbs =
            "TAF VTBS 170500Z 1706/1812 05005KT 9999 FEW020\n"
            "BECMG 1714/1716 12005KT\n"
            "BECMG 1721/1723 01005KT\n"
            "BECMG 1802/1804 08005KT";
        const char *metar_vtbs =
            "METAR VTBS 170530Z 05005KT 9999 FEW020 31/24 Q1012 NOSIG";
        const char *speci_kjfk =
            "SPECI KJFK 170551Z 27018G28KT 240V300 1 1/2SM -RA BKN012 OVC020 M02/M05 A2992 RMK AO2 T10221056";
        e6b_metar m;
        int i;

        if (e6b_decode_metar(taf_vtbs, &m)) {
            printf("\n--- Decoded TAF (%s %s valid %s) ---\n",
                   m.station, m.issue_time, m.valid_period);
            printf("  Wind      : %.4f rad (%.0f deg) @ %.1f kts\n",
                   m.wind_dir_rad, m.wind_dir_rad * DEG, m.wind_speed_kts);
            printf("  Visibility: %.0f m | Ceiling: %s (lowest cloud: %.0f ft)\n",
                   m.visibility_m,
                   m.has_ceiling ? "present" : "none/unlimited",
                   m.lowest_cloud_ft);
            printf("  Changes   : %d groups\n", m.change_count);
            for (i = 0; i < m.change_count; i++) {
                printf("    [%d] %s %s -> wind %.4f rad (%.0f deg) @ %.1f kts\n",
                       i + 1, m.changes[i].type, m.changes[i].period,
                       m.changes[i].wind_dir_rad,
                       m.changes[i].wind_dir_rad * DEG,
                       m.changes[i].wind_speed_kts);
            }
        }

        if (e6b_decode_metar(metar_vtbs, &m)) {
            printf("\n--- Decoded METAR (%s %s) ---\n", m.station, m.issue_time);
            printf("  Wind      : %.4f rad (%.0f deg) @ %.1f kts\n",
                   m.wind_dir_rad, m.wind_dir_rad * DEG, m.wind_speed_kts);
            printf("  Visibility: %.0f m | Ceiling: %.0f ft (has=%d) | Lowest cloud: %.0f ft\n",
                   m.visibility_m, m.ceiling_ft, m.has_ceiling, m.lowest_cloud_ft);
            printf("  Temp/Dew  : %.1f C / %.1f C | QNH: %.1f hPa\n",
                   m.temperature_c, m.dewpoint_c, m.altimeter_hpa);
        }

        if (e6b_decode_metar(speci_kjfk, &m)) {
            printf("\n--- Decoded SPECI (%s %s) ---\n", m.station, m.issue_time);
            printf("  Wind      : %.4f rad (%.0f deg) @ %.1f kts G%.1f (var %.0f-%.0f deg)\n",
                   m.wind_dir_rad, m.wind_dir_rad * DEG, m.wind_speed_kts, m.wind_gust_kts,
                   m.wind_var_from_rad * DEG, m.wind_var_to_rad * DEG);
            printf("  Visibility: %.1f m | Ceiling: %.0f ft (layers=%d)\n",
                   m.visibility_m, m.ceiling_ft, m.cloud_count);
            printf("  Temp/Dew  : %.1f C / %.1f C | QNH: %.2f hPa\n",
                   m.temperature_c, m.dewpoint_c, m.altimeter_hpa);
        }
    }

    /* Cartesian <-> Spherical & Great-Circle Interpolation */
    {
        double slat, slon, sr;
        double rx, ry, rz;
        double ilat, ilon;
        double d_total, d_quarter, d_half;

        printf("\n--- e6b_ctos (Cartesian -> Spherical) ---\n");
        if (e6b_ctos(0.0, 0.0, 1.0, &slat, &slon, &sr)) {
            printf("  (0, 0, 1)  -> lat=%.2f deg, lon=%.2f deg, r=%.4f\n", slat, slon, sr);
        }
        if (e6b_ctos(1.0, 0.0, 0.0, &slat, &slon, &sr)) {
            printf("  (1, 0, 0)  -> lat=%.2f deg, lon=%.2f deg, r=%.4f\n", slat, slon, sr);
        }
        if (e6b_ctos(0.0, 1.0, 0.0, &slat, &slon, &sr)) {
            printf("  (0, 1, 0)  -> lat=%.2f deg, lon=%.2f deg, r=%.4f\n", slat, slon, sr);
        }
        if (e6b_ctos(1.0, 1.0, 1.0, &slat, &slon, &sr)) {
            printf("  (1, 1, 1)  -> lat=%.2f deg, lon=%.2f deg, r=%.4f\n", slat, slon, sr);
            if (e6b_stoc(&rx, &ry, &rz, slat, slon, sr)) {
                printf("  round-trip e6b_stoc -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
            }
        }
        if (e6b_ctos(0.0, 0.0, 0.0, &slat, &slon, &sr)) {
            printf("  (0, 0, 0)  -> lat=%.2f deg, lon=%.2f deg, r=%.4f\n", slat, slon, sr);
        }

        printf("\n--- e6b_stoc (Spherical -> Cartesian) ---\n");
        if (e6b_stoc(&rx, &ry, &rz, 0.0, 0.0, 1.0)) {
            printf("  lat= 0, lon= 0, r=1 -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
        }
        if (e6b_stoc(&rx, &ry, &rz, 0.0, 90.0, 1.0)) {
            printf("  lat= 0, lon=90, r=1 -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
        }
        if (e6b_stoc(&rx, &ry, &rz, 90.0, 0.0, 1.0)) {
            printf("  lat=90, lon= 0, r=1 -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
        }

        printf("\n--- e6b_stoce (Unit-Sphere Spherical -> Cartesian) ---\n");
        if (e6b_stoce(&rx, &ry, &rz, 0.0, 0.0)) {
            printf("  lat=  0, lon=  0 -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
        }
        if (e6b_stoce(&rx, &ry, &rz, 0.0, 90.0)) {
            printf("  lat=  0, lon= 90 -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
        }
        if (e6b_stoce(&rx, &ry, &rz, 90.0, 0.0)) {
            printf("  lat= 90, lon=  0 -> (%.4f, %.4f, %.4f)\n", rx, ry, rz);
        }
        if (e6b_stoce(&rx, &ry, &rz, 13.6811, 100.7473)) {
            printf("  VTBS unit vector -> (%.4f, %.4f, %.4f) |norm|=%.6f\n",
                   rx, ry, rz, sqrt((rx * rx) + (ry * ry) + (rz * rz)));
        }

        printf("\n--- e6b_gcdist_interpolate ---\n");
        if (e6b_gcdist_interpolate(0.0, 0.0, 0.0, 90.0, 0.25, &ilat, &ilon)) {
            printf("  (0,0)->(0,90) @ 25%% : lat=%.4f, lon=%.4f (exp 0.0000, 22.5000)\n", ilat, ilon);
        }
        d_total = e6b_gcdist(13.6811, 100.7473, 51.4700, -0.4543, NULL);
        if (e6b_gcdist_interpolate(13.6811, 100.7473, 51.4700, -0.4543, 0.25, &ilat, &ilon)) {
            d_quarter = e6b_gcdist(13.6811, 100.7473, ilat, ilon, NULL);
            printf("  VTBS->EGLL @ 25%%    : %.4fN, %.4fE (%.1f%% of %.0f nm)\n",
                   ilat, ilon, (d_quarter / d_total) * 100.0, E6B_M_TO_NM(d_total));
        }
        if (e6b_gcdist_interpolate(13.6811, 100.7473, 51.4700, -0.4543, 0.50, &ilat, &ilon)) {
            d_half = e6b_gcdist(13.6811, 100.7473, ilat, ilon, NULL);
            printf("  VTBS->EGLL @ 50%%    : %.4fN, %.4fE (%.1f%% of %.0f nm)\n",
                   ilat, ilon, (d_half / d_total) * 100.0, E6B_M_TO_NM(d_total));
        }

        if (e6b_midpoint(13.6811, 100.7473, 51.4700, -0.4543, &ilat, &ilon)) {
            printf("  e6b_midpoint VTBS->EGLL: %.4fN, %.4fE\n", ilat, ilon);
        }

        /* Angle normalization (degrees) & boolean WCA solver (radians) */
        {
            double gwca, ggs, ghdg;
            int gok;

            printf("\n--- e6b_normalize_angle & e6b_get_wind_correction_angle ---\n");
            printf("  norm(-30, 0..360)     = %.1f deg\n", e6b_normalize_angle(-30.0, 0.0, 360.0));
            printf("  norm(745, 0..360)     = %.1f deg\n", e6b_normalize_angle(745.0, 0.0, 360.0));
            printf("  norm(270, -180..180)  = %.1f deg\n", e6b_normalize_angle(270.0, -180.0, 180.0));

            gok = e6b_get_wind_correction_angle(100.0, 320.0 * RAD, 90.0 * RAD, 23.0,
                                                &gwca, &ggs, &ghdg);
            printf("  get_wca (flyable)     : ok=%d WCA=%.2f deg (%.4f rad), HDG=%.2f deg, GS=%.1f kts\n",
                   gok, gwca * DEG, gwca, ghdg * DEG, ggs);

            gok = e6b_get_wind_correction_angle(0.0, 320.0 * RAD, 90.0 * RAD, 23.0,
                                                &gwca, &ggs, &ghdg);
            printf("  get_wca (TAS=0 guard) : ok=%d (expected 0)\n", gok);

            printf("\n--- e6b_ang (2D Vector Angle from +X) ---\n");
            printf("  ang( 1,  0) = %.1f deg | ang( 1,  1) = %.1f deg | ang( 0,  1) = %.1f deg\n",
                   e6b_ang(1.0, 0.0) * DEG, e6b_ang(1.0, 1.0) * DEG, e6b_ang(0.0, 1.0) * DEG);
            printf("  ang(-1,  1) = %.1f deg | ang(-1,  0) = %.1f deg | ang(-1, -1) = %.1f deg\n",
                   e6b_ang(-1.0, 1.0) * DEG, e6b_ang(-1.0, 0.0) * DEG, e6b_ang(-1.0, -1.0) * DEG);
            printf("  ang( 0, -1) = %.1f deg | ang( 0,  0) = %.1f deg\n",
                   e6b_ang(0.0, -1.0) * DEG, e6b_ang(0.0, 0.0) * DEG);

            {
                double px, py, pz, az, el;
                printf("\n--- e6b_p2c & e6b_c2p (Polar AZ/EL <-> Cartesian) ---\n");
                if (e6b_p2c(45.0 * RAD, 30.0 * RAD, &px, &py, &pz) &&
                    e6b_c2p(px, py, pz, &az, &el)) {
                    printf("  P2C(45, 30)  -> (%.4f, %.4f, %.4f) -> C2P -> AZ=%.2f deg, EL=%.2f deg\n",
                           px, py, pz, az * DEG, el * DEG);
                }
                if (e6b_p2c(315.0 * RAD, -20.0 * RAD, &px, &py, &pz) &&
                    e6b_c2p(px, py, pz, &az, &el)) {
                    printf("  P2C(315,-20) -> (%.4f, %.4f, %.4f) -> C2P -> AZ=%.2f deg, EL=%.2f deg\n",
                           px, py, pz, az * DEG, el * DEG);
                }

                printf("\n--- e6b_get_sun_data (Solar Azimuth & Elevation in rad) ---\n");
                {
                    int up;
                    up = e6b_get_sun_data(13.6811, 100.7473, 7, 12, 17, 12, 15, &az, &el);
                    printf("  VTBS Dec 17 12:15+07: up=%d AZ=%.4f rad (%.1f deg), EL=%.4f rad (%.1f deg)\n",
                           up, az, az * DEG, el, el * DEG);
                    up = e6b_get_sun_data(13.6811, 100.7473, 7, 6, 21, 12, 18, &az, &el);
                    printf("  VTBS Jun 21 12:18+07: up=%d AZ=%.4f rad (%.1f deg), EL=%.4f rad (%.1f deg)\n",
                           up, az, az * DEG, el, el * DEG);
                    up = e6b_get_sun_data(13.6811, 100.7473, 7, 12, 17, 0, 0, &az, &el);
                    printf("  VTBS Dec 17 00:00+07: up=%d AZ=%.4f rad (%.1f deg), EL=%.4f rad (%.1f deg)\n",
                           up, az, az * DEG, el, el * DEG);
                }

                printf("\n--- e6b_gcbearing & E6B_MODCRS ---\n");
                {
                    double brg = e6b_gcbearing(45.0, 10.0, 46.0, 11.5);
                    printf("  gcbearing(45,10 -> 46,11.5): %.4f rad (%.1f deg)\n", brg, brg * DEG);
                    brg = e6b_gcbearing(13.6811, 100.7473, 51.4700, -0.4543);
                    printf("  gcbearing(VTBS -> EGLL)    : %.4f rad (%.1f deg)\n", brg, brg * DEG);
                    printf("  E6B_MODCRS(0)=%.4f rad (%.1f deg), E6B_MODCRS(-pi/2)=%.4f rad (%.1f deg)\n",
                           E6B_MODCRS(0.0), E6B_MODCRS(0.0) * DEG,
                           E6B_MODCRS(-E6B_HALF_PI), E6B_MODCRS(-E6B_HALF_PI) * DEG);
                }

                printf("\n--- Mach / IAS / TAS / PCorr & e6b_tas_to_gs ---\n");
                {
                    double alt_m = E6B_FL_TO_M(370.0); /* FL370 = 11277.6 m */
                    double pcorr = e6b_pcorr_from_alt(alt_m);
                    double m_ias = e6b_mach_from_ias(alt_m, 243.0);
                    double ias_rt = e6b_ias_from_mach(alt_m, m_ias);
                    double tas_m = e6b_tas_from_mach_oat(-52.0, m_ias);
                    double m_rt  = e6b_mach_from_tas_oat(-52.0, tas_m);
                    double twca, tgs, tmhdg;
                    int tok;

                    printf("  FL370 (%.1f m): pcorr=%.4f | M(243 IAS)=%.4f -> IAS=%.2f kts\n",
                           alt_m, pcorr, m_ias, ias_rt);
                    printf("  OAT=-52 C: TAS(M%.4f)=%.2f kts -> Mach=%.4f\n",
                           m_ias, tas_m, m_rt);
                    tok = e6b_tas_to_gs(100.0, 2.0 * RAD, 320.0 * RAD, 23.0, 90.0 * RAD,
                                        &twca, &tgs, &tmhdg);
                    printf("  tas_to_gs (var=+2W): ok=%d WCA=%.2f deg, GS=%.1f kts, MagHDG=%.2f deg\n",
                           tok, twca * DEG, tgs, tmhdg * DEG);
                }

                /* Group 1: Atmosphere, Altitudes, TAT/SAT & QFE/QNH */
                printf("\n--- Atmosphere, Altitudes, TAT/SAT & QFE/QNH ---\n");
                {
                    double pa = e6b_pressure_altitude(100.0, 1003.25);
                    double da_dry = e6b_density_altitude(0.0, 35.0, E6B_INVALID_TEMP);
                    double da_wet = e6b_density_altitude(0.0, 35.0, 25.0);
                    double ta_cold = e6b_true_altitude(1000.0, 0.0, -20.0);
                    double tat = e6b_tat_from_sat_mach(-52.0, 0.78, 1.0);
                    double sat = e6b_sat_from_tat_mach(tat, 0.78, 1.0);
                    double qfe = e6b_qfe_from_qnh(1013.25, 100.0, 15.0);
                    double qnh = e6b_qnh_from_qfe(qfe, 100.0, 15.0);

                    printf("  ISA(FL350)=%.2f C | ISA dev(+10)=%.2f C\n",
                           e6b_isa_temp(E6B_FL_TO_M(350.0)),
                           e6b_isa_deviation(E6B_FL_TO_M(350.0), e6b_isa_temp(E6B_FL_TO_M(350.0)) + 10.0));
                    printf("  PA(100m, 1003.25 hPa)=%.1f m | DA(0m, 35C) dry=%.1f m, Td=25C -> %.1f m\n",
                           pa, da_dry, da_wet);
                    printf("  TrueAlt(1000m @ -20C)=%.1f m | CloudBase(31C/24C)=%.0f m | FrzLvl(0m, 26C)=%.0f m\n",
                           ta_cold, e6b_cloud_base(31.0, 24.0), e6b_freezing_level(0.0, 26.0));
                    printf("  TAT(SAT=-52C, M0.78)=%.2f C -> SAT=%.2f C | QFE(100m)=%.2f hPa -> QNH=%.2f hPa\n",
                           tat, sat, qfe, qnh);
                }

                /* Group 2 & 3: Runway Wind, Flight Time, TOD, Climb, Turn & W&B */
                printf("\n--- Runway Wind, VNAV TOD, Turns & Weight/Balance ---\n");
                {
                    double hw, cw, ft_ms;
                    double tod_nm, tod_vs, tod_ms;
                    double rad_m, rate_rs, lf, std_bank;
                    double w_arr[3] = { 1600.0, 340.0, 240.0 };
                    double a_arr[3] = { 38.5, 37.0, 48.0 };
                    double tot_w, cg;

                    e6b_wind_components(190.0 * RAD, 220.0 * RAD, 20.0, &hw, &cw);
                    ft_ms = e6b_flight_time(500.0, 450.0);
                    printf("  RWY19 wind 220/20: HW=%.1f kts, XW=%.1f kts | Time(500nm@450kt)=%.1f min\n",
                           hw, cw, ft_ms / 60000.0);

                    e6b_top_of_descent(E6B_FL_TO_M(370.0), E6B_FT_TO_M(3000.0), 420.0, 3.0 * RAD,
                                       &tod_nm, &tod_vs, &tod_ms);
                    printf("  TOD FL370->3000ft @420kt/3deg: %.1f nm, VS=%.0f fpm (%.1f m/s), %.1f min\n",
                           tod_nm, E6B_MPS_TO_FPM(tod_vs), tod_vs, tod_ms / 60000.0);
                    printf("  SID 3.3%% @150kt -> ROC=%.0f fpm\n",
                           E6B_MPS_TO_FPM(e6b_climb_gradient_to_roc(3.3, 150.0)));

                    std_bank = e6b_standard_rate_bank(120.0);
                    e6b_turn_performance(120.0, std_bank, &rad_m, &rate_rs, &lf);
                    printf("  Std-rate @120kt: bank=%.2f deg, R=%.0f m, rate=%.2f deg/s, %.2f G\n",
                           std_bank * DEG, rad_m, rate_rs * DEG, lf);

                    e6b_weight_and_balance(w_arr, a_arr, 3, &tot_w, &cg);
                    printf("  W&B: total=%.1f lb, CG=%.2f in\n", tot_w, cg);
                }

                /* Group 4 & 5: XTE, GC Intersection, ETP/PNR, Radio Horizon, DME & Sunrise/Sunset */
                printf("\n--- RNAV XTE, GC Intersection, ETP/PNR, Radio & Daylight ---\n");
                {
                    double xte_m, atd_m, ilat, ilon;
                    double etp_nm, etp_ms, pnr_nm, pnr_ms;
                    double sr_h, ss_h, cd_h, ck_h;
                    int sstat;

                    /* Point slightly south (right) of equatorial eastbound leg (0,0)->(0,10) */
                    e6b_cross_track_error(0.0, 0.0, 0.0, 10.0, -0.1, 5.0, &xte_m, &atd_m);
                    printf("  XTE(0,0->0,10 @ -0.1,5): XTE=%.1f nm (right), ATD=%.1f nm\n",
                           E6B_M_TO_NM(xte_m), E6B_M_TO_NM(atd_m));

                    /* Intersect 090 radial from (0,0) and 000 radial from (-5,5) -> exact (0, 5) */
                    if (e6b_gc_intersection(0.0, 0.0, 90.0 * RAD, -5.0, 5.0, 0.0, &ilat, &ilon)) {
                        printf("  GC intersection -> %.4fN, %.4fE (exp 0.0000, 5.0000)\n", ilat, ilon);
                    }

                    e6b_equal_time_point(2000.0, 420.0, 480.0, &etp_nm, &etp_ms);
                    e6b_point_of_no_return(6.0 * E6B_MS_PER_HOUR, 420.0, 480.0, &pnr_nm, &pnr_ms);
                    printf("  ETP(2000nm, 420/480kt)=%.1f nm (%.2f hr) | PNR(6h)=%.1f nm (%.2f hr)\n",
                           etp_nm, etp_ms / E6B_MS_PER_HOUR, pnr_nm, pnr_ms / E6B_MS_PER_HOUR);

                    printf("  Radio horizon (0m -> 10000ft)=%.1f nm | DME slant(10nm @ 18000ft)->gnd=%.2f nm\n",
                           E6B_M_TO_NM(e6b_radio_horizon(0.0, E6B_FT_TO_M(10000.0))),
                           E6B_M_TO_NM(e6b_slant_to_ground_dist(E6B_NM_TO_M(10.0), E6B_FT_TO_M(18000.0))));

                    sstat = e6b_sunrise_sunset(13.6811, 100.7473, 7, 12, 17, &sr_h, &ss_h, &cd_h, &ck_h);
                    printf("  VTBS Dec 17 (+07): stat=%d dawn=%.2fh sunrise=%.2fh sunset=%.2fh dusk=%.2fh\n",
                           sstat, cd_h, sr_h, ss_h, ck_h);
                }

                /* Group 6: Boeing 777-300ER (B77W) 3-Multimap (Climb/Cruise/Descent) Range Engine */
                printf("\n--- Flight Performance Engine (B77W: 3 Multimaps, CI, Reserve & Contingency) ---\n");
                {
                    multimap *climb_tbl   = e6b_perf_table_create();
                    multimap *cruise_tbl  = e6b_perf_table_create();
                    multimap *descent_tbl = e6b_perf_table_create();
                    e6b_aircraft b77w;
                    e6b_range_result rres;
                    double range_m;
                    double i_tas, i_gs, i_ff, i_vs;
                    int s;

                    /* 1. Climb multimap (FL000..FL390, used for initial climb + step climbs) */
                    static const struct {
                        double fl;
                        double w_pt;
                        double tas_kts;
                        double ff_kgh;
                        double vs_fpm;
                    } b77w_climb_rows[] = {
                        {   0.0, 351534.0, 260.0, 19800.0, 2600.0 },
                        {   0.0, 280000.0, 260.0, 19000.0, 3100.0 },
                        {   0.0, 220000.0, 260.0, 18200.0, 3600.0 },
                        { 100.0, 351534.0, 345.0, 17600.0, 2100.0 },
                        { 100.0, 280000.0, 345.0, 16800.0, 2600.0 },
                        { 100.0, 220000.0, 345.0, 16000.0, 3100.0 },
                        { 200.0, 351534.0, 420.0, 15200.0, 1450.0 },
                        { 200.0, 280000.0, 420.0, 14400.0, 1950.0 },
                        { 200.0, 220000.0, 420.0, 13600.0, 2400.0 },
                        { 300.0, 351534.0, 475.0, 12900.0,  750.0 },
                        { 300.0, 280000.0, 475.0, 12100.0, 1200.0 },
                        { 300.0, 220000.0, 475.0, 11400.0, 1650.0 },
                        { 350.0, 310000.0, 482.0, 11200.0,  550.0 },
                        { 350.0, 265000.0, 482.0, 10400.0,  850.0 },
                        { 350.0, 220000.0, 482.0,  9800.0, 1150.0 },
                        { 390.0, 250000.0, 482.0,  9500.0,  450.0 },
                        { 390.0, 220000.0, 482.0,  8900.0,  650.0 }
                    };

                    /* 2. Cruise multimap (FL310..FL390 step-climb weight brackets, M0.84 @ CI 80) */
                    static const struct {
                        double fl;
                        double w_lim;
                        double w_pt;
                        double ff_kgh;
                    } b77w_cruise_rows[] = {
                        { 310.0, 351534.0, 351534.0, 10850.0 },
                        { 310.0, 351534.0, 325000.0, 10100.0 },
                        { 310.0, 351534.0, 295000.0,  9350.0 },
                        { 330.0, 325000.0, 325000.0,  9650.0 },
                        { 330.0, 325000.0, 295000.0,  8900.0 },
                        { 330.0, 325000.0, 265000.0,  8250.0 },
                        { 350.0, 295000.0, 295000.0,  8650.0 },
                        { 350.0, 295000.0, 265000.0,  7950.0 },
                        { 350.0, 295000.0, 235000.0,  7350.0 },
                        { 370.0, 265000.0, 265000.0,  7800.0 },
                        { 370.0, 265000.0, 235000.0,  7150.0 },
                        { 370.0, 265000.0, 205000.0,  660.0 },
                        { 390.0, 235000.0, 235000.0,  7050.0 },
                        { 390.0, 235000.0, 205000.0,  6450.0 }
                    };

                    /* 3. Descent multimap (FL000..FL390 flight-idle descent schedule) */
                    static const struct {
                        double fl;
                        double w_pt;
                        double tas_kts;
                        double ff_kgh;
                        double vs_fpm;
                    } b77w_descent_rows[] = {
                        {   0.0, 260000.0, 230.0, 1800.0, -1200.0 },
                        {   0.0, 200000.0, 225.0, 1650.0, -1200.0 },
                        { 100.0, 260000.0, 300.0, 1450.0, -1700.0 },
                        { 100.0, 200000.0, 295.0, 1350.0, -1700.0 },
                        { 200.0, 260000.0, 380.0, 1250.0, -2100.0 },
                        { 200.0, 200000.0, 375.0, 1150.0, -2100.0 },
                        { 300.0, 260000.0, 445.0, 1100.0, -2200.0 },
                        { 300.0, 200000.0, 440.0, 1000.0, -2200.0 },
                        { 390.0, 260000.0, 475.0, 1050.0, -2000.0 },
                        { 390.0, 200000.0, 470.0,  950.0, -2000.0 }
                    };

                    if (climb_tbl != NULL && cruise_tbl != NULL && descent_tbl != NULL) {
                        size_t idx;

                        for (idx = 0; idx < sizeof(b77w_climb_rows) / sizeof(b77w_climb_rows[0]); idx++) {
                            e6b_perf_key k;
                            e6b_perf_point pt;
                            memset(&k, 0, sizeof(k));
                            memset(&pt, 0, sizeof(pt));
                            k.flight_level     = b77w_climb_rows[idx].fl;
                            pt.gross_weight_kg = b77w_climb_rows[idx].w_pt;
                            pt.tas_kts         = b77w_climb_rows[idx].tas_kts;
                            pt.fuel_flow_kgh   = b77w_climb_rows[idx].ff_kgh;
                            pt.vs_fpm          = b77w_climb_rows[idx].vs_fpm;
                            e6b_perf_table_add(climb_tbl, &k, &pt);
                        }

                        for (idx = 0; idx < sizeof(b77w_cruise_rows) / sizeof(b77w_cruise_rows[0]); idx++) {
                            e6b_perf_key k;
                            e6b_perf_point pt;
                            memset(&k, 0, sizeof(k));
                            memset(&pt, 0, sizeof(pt));
                            k.flight_level     = b77w_cruise_rows[idx].fl;
                            k.weight_limit_kg  = b77w_cruise_rows[idx].w_lim;
                            pt.gross_weight_kg = b77w_cruise_rows[idx].w_pt;
                            pt.mach            = 0.84;
                            pt.fuel_flow_kgh   = b77w_cruise_rows[idx].ff_kgh;
                            e6b_perf_table_add(cruise_tbl, &k, &pt);
                        }

                        for (idx = 0; idx < sizeof(b77w_descent_rows) / sizeof(b77w_descent_rows[0]); idx++) {
                            e6b_perf_key k;
                            e6b_perf_point pt;
                            memset(&k, 0, sizeof(k));
                            memset(&pt, 0, sizeof(pt));
                            k.flight_level     = b77w_descent_rows[idx].fl;
                            pt.gross_weight_kg = b77w_descent_rows[idx].w_pt;
                            pt.tas_kts         = b77w_descent_rows[idx].tas_kts;
                            pt.fuel_flow_kgh   = b77w_descent_rows[idx].ff_kgh;
                            pt.vs_fpm          = b77w_descent_rows[idx].vs_fpm;
                            e6b_perf_table_add(descent_tbl, &k, &pt);
                        }

                        /* Bilinear interpolation check at FL340, 280t, CI 80 (default) */
                        if (e6b_perf_interpolate(cruise_tbl, 340.0, 280000.0, 0.84,
                                                 E6B_DEFAULT_COST_INDEX, 0.0, 0.0,
                                                 &i_tas, &i_gs, &i_ff, &i_vs)) {
                            printf("  Cruise interp FL340 @ 280t (CI 80): TAS=%.1f kts, GS=%.1f kts, FF=%.0f kg/h\n",
                                   i_tas, i_gs, i_ff);
                        }

                        /* Boeing 777-300ER mission (default CI 80, 5% contingency, 10t reserve) */
                        e6b_aircraft_init(&b77w);
                        strcpy(b77w.icao_type, "B77W");
                        b77w.empty_weight_kg = 167829.0;
                        b77w.max_tow_kg      = 351534.0;
                        b77w.max_zfw_kg      = 237682.0;
                        b77w.max_fuel_kg     = 145538.0;
                        b77w.max_payload_kg  =  69853.0;
                        b77w.payload_kg      =  38000.0; /* ~365 pax + bags */
                        b77w.fuel_kg         =      0.0; /* auto-load max fuel within MTOW */
                        b77w.reserve_fuel_kg =  10000.0; /* alternate + 30m final reserve */
                        b77w.contingency_pct =      5.0; /* ICAO 5% contingency fuel */
                        b77w.cruise_mach     =      0.84;
                        b77w.max_mach        =      0.89;

                        range_m = e6b_calc_flight_range(&b77w, climb_tbl, cruise_tbl, descent_tbl, &rres);
                        if (range_m > 0.0) {
                            int rhr, rmn, rsc;
                            e6b_format_elapsed_time(rres.total_time_ms, NULL, NULL, NULL, NULL,
                                                    &rhr, &rmn, &rsc, NULL);
                            printf("  %s CI=%.0f (M%.3f) | TOW=%.0f kg -> LW=%.0f kg\n",
                                   b77w.icao_type, rres.effective_cost_index, rres.effective_mach,
                                   rres.takeoff_weight_kg, rres.landing_weight_kg);
                            printf("  Fuel: Loaded=%.0f kg | Trip=%.0f | Cont(5%%)=%.0f | Res=%.0f kg\n",
                                   rres.loaded_fuel_kg, rres.usable_fuel_kg,
                                   rres.contingency_fuel_kg, rres.reserve_fuel_kg);
                            printf("  Phases: Climb %.1f nm (%.0f kg) | Cruise %.1f nm (%.0f kg) | %d StepClb %.1f nm (%.0f kg) | Desc %.1f nm (%.0f kg)\n",
                                   E6B_M_TO_NM(rres.climb_dist_m), rres.climb_fuel_kg,
                                   E6B_M_TO_NM(rres.cruise_dist_m), rres.cruise_fuel_kg,
                                   rres.step_climb_count,
                                   E6B_M_TO_NM(rres.step_climb_dist_m), rres.step_climb_fuel_kg,
                                   E6B_M_TO_NM(rres.descent_dist_m), rres.descent_fuel_kg);
                            printf("  Total Range: %.0f m (%.1f nm) | Time: %02d:%02d:%02d | Avg TAS=%.1f kts, FF=%.0f kg/h\n",
                                   rres.total_range_m, E6B_M_TO_NM(rres.total_range_m),
                                   rhr, rmn, rsc, rres.avg_tas_kts, rres.avg_ff_kgh);
                            for (s = 0; s < rres.step_count; s++) {
                                printf("    Cruise %d: FL%.0f | %.0f->%.0f kg | %.1f nm | TAS=%.1f kts | FF=%.0f kg/h\n",
                                       s + 1,
                                       rres.steps[s].flight_level,
                                       rres.steps[s].start_weight_kg,
                                       rres.steps[s].end_weight_kg,
                                       E6B_M_TO_NM(rres.steps[s].distance_m),
                                       rres.steps[s].avg_tas_kts,
                                       rres.steps[s].avg_ff_kgh);
                            }
                        }

                        /* Compare Cost Index 0 (MRC) and Cost Index 250 (High-Speed) */
                        b77w.cost_index = 0.0;
                        range_m = e6b_calc_flight_range(&b77w, climb_tbl, cruise_tbl, descent_tbl, &rres);
                        printf("  %s CI=0   (MRC, M%.3f): %.0f m (%.1f nm) | Time=%.2f hr\n",
                               b77w.icao_type, rres.effective_mach, range_m,
                               E6B_M_TO_NM(range_m), rres.total_time_ms / 3600000.0);

                        b77w.cost_index = 250.0;
                        range_m = e6b_calc_flight_range(&b77w, climb_tbl, cruise_tbl, descent_tbl, &rres);
                        printf("  %s CI=250 (Fast, M%.3f): %.0f m (%.1f nm) | Time=%.2f hr\n",
                               b77w.icao_type, rres.effective_mach, range_m,
                               E6B_M_TO_NM(range_m), rres.total_time_ms / 3600000.0);

                        /* Compare -40 kt headwind at default CI 80 */
                        b77w.cost_index         = E6B_COST_INDEX_DEFAULT;
                        b77w.wind_component_kts = -40.0;
                        range_m = e6b_calc_flight_range(&b77w, climb_tbl, cruise_tbl, descent_tbl, NULL);
                        printf("  %s CI=80 (-40 kt headwind): %.0f m (%.1f nm)\n",
                               b77w.icao_type, range_m, E6B_M_TO_NM(range_m));
                    }

                    if (climb_tbl != NULL)   { mmap_kill(climb_tbl, NULL);   }
                    if (cruise_tbl != NULL)  { mmap_kill(cruise_tbl, NULL);  }
                    if (descent_tbl != NULL) { mmap_kill(descent_tbl, NULL); }
                }

                /* Group 7: World Magnetic Model (WMM2005 / WMM2020 / WMM2025) MagVar */
                printf("\n--- World Magnetic Model (WMM2005 / WMM2020 / WMM2025, West=+ / East=-) ---\n");
                {
                    /* Official NOAA NCEI WMM2025 test vectors (note: NOAA D is East+, e6b magvar is West+) */
                    static const struct {
                        double dec_yr;
                        double alt_km;
                        double lat;
                        double lon;
                        double exp_decl_east_deg;
                        double exp_dip_deg;
                        double exp_f_nt;
                    } wmm2025_tv[] = {
                        { 2025.0,   0.0,  80.0,   0.0,   1.28,  83.21, 55178.5 },
                        { 2025.0,   0.0,   0.0, 120.0,  -0.16, -14.93, 41064.3 },
                        { 2025.0,   0.0, -80.0, 240.0,  68.78, -72.00, 54698.2 },
                        { 2025.0, 100.0,  80.0,   0.0,   0.85,  83.26, 52964.9 },
                        { 2025.0, 100.0,   0.0, 120.0,  -0.15, -15.08, 39032.1 },
                        { 2025.0, 100.0, -80.0, 240.0,  68.21, -72.19, 52035.0 },
                        { 2027.5,   0.0,  80.0,   0.0,   2.59,  83.24, 55253.9 },
                        { 2027.5,   0.0,   0.0, 120.0,  -0.24, -14.65, 41036.9 },
                        { 2027.5,   0.0, -80.0, 240.0,  68.49, -71.92, 54474.2 },
                        { 2027.5, 100.0,  80.0,   0.0,   2.16,  83.29, 53034.3 },
                        { 2027.5, 100.0,   0.0, 120.0,  -0.23, -14.81, 39007.4 },
                        { 2027.5, 100.0, -80.0, 240.0,  67.93, -72.10, 51825.7 }
                    };
                    size_t ti;
                    int wmm_fail = 0;
                    e6b_magvar_result mv;
                    unsigned long jd_2025;
                    double mv_jfk_05, mv_jfk_20, mv_jfk_25, mv_sfo, mv_vtbs, mv_egll, mv_now;

                    for (ti = 0; ti < sizeof(wmm2025_tv) / sizeof(wmm2025_tv[0]); ti++) {
                        double got_var_deg, exp_var_deg, got_dip_deg;
                        int ok = e6b_calc_magvar(wmm2025_tv[ti].lat,
                                                 wmm2025_tv[ti].lon,
                                                 wmm2025_tv[ti].alt_km * 1000.0,
                                                 wmm2025_tv[ti].dec_yr,
                                                 E6B_WMM_2025,
                                                 &mv);
                        got_var_deg = mv.magvar_rad * E6B_DEGREES;
                        exp_var_deg = -wmm2025_tv[ti].exp_decl_east_deg; /* West=+ / East=- */
                        got_dip_deg = mv.mag_dip_rad * E6B_DEGREES;
                        if (!ok ||
                            fabs(got_var_deg - exp_var_deg) > 0.02 ||
                            fabs(got_dip_deg - wmm2025_tv[ti].exp_dip_deg) > 0.02 ||
                            fabs(mv.total_nt - wmm2025_tv[ti].exp_f_nt) > 1.5) {
                            wmm_fail++;
                            printf("  [FAIL] WMM2025 %.1f (%.0f,%.0f @%.0fkm): var=%.2f(exp %.2f) dip=%.2f(exp %.2f) F=%.1f(exp %.1f)\n",
                                   wmm2025_tv[ti].dec_yr, wmm2025_tv[ti].lat, wmm2025_tv[ti].lon,
                                   wmm2025_tv[ti].alt_km, got_var_deg, exp_var_deg,
                                   got_dip_deg, wmm2025_tv[ti].exp_dip_deg,
                                   mv.total_nt, wmm2025_tv[ti].exp_f_nt);
                        }
                    }
                    printf("  NOAA WMM2025 official 12 test vectors (2025.0 & 2027.5): %s (failures=%d)\n",
                           (wmm_fail == 0) ? "ALL PASS" : "FAIL", wmm_fail);

                    jd_2025 = e6b_ymd_to_julian_day(2025, 1, 1);
                    e6b_calc_magvar_jd(40.6413, -73.7781, 4.0, jd_2025, E6B_WMM_AUTO, &mv);
                    mv_jfk_05 = e6b_get_magvar(40.6413, -73.7781, 4.0, 2005, 1, 1, E6B_WMM_2005);
                    mv_jfk_20 = e6b_get_magvar(40.6413, -73.7781, 4.0, 2020, 1, 1, E6B_WMM_2020);
                    mv_jfk_25 = e6b_get_magvar(40.6413, -73.7781, 4.0, 2025, 1, 1, E6B_WMM_2025);
                    mv_sfo    = e6b_get_magvar(37.6213, -122.3790, 4.0, 2025, 6, 1, E6B_WMM_AUTO);
                    mv_vtbs   = e6b_get_magvar(13.6811,  100.7473, 2.0, 2025, 6, 1, E6B_WMM_AUTO);
                    mv_egll   = e6b_get_magvar(51.4700,   -0.4543, 25.0, 2025, 6, 1, E6B_WMM_AUTO);
                    mv_now    = e6b_get_magvar_now(13.6811, 100.7473, 2.0, E6B_WMM_AUTO);

                    printf("  KJFK JD(%lu) AUTO->model=%d: var=%.4f rad (%+.2f deg W+/E-), dip=%.2f deg, F=%.0f nT\n",
                           jd_2025, (int)mv.model_used, mv.magvar_rad,
                           mv.magvar_rad * E6B_DEGREES, mv.mag_dip_rad * E6B_DEGREES, mv.total_nt);
                    printf("  KJFK epoch drift: WMM2005=%+.2f deg | WMM2020=%+.2f deg | WMM2025=%+.2f deg\n",
                           mv_jfk_05 * E6B_DEGREES, mv_jfk_20 * E6B_DEGREES, mv_jfk_25 * E6B_DEGREES);
                    printf("  Airports (2025.4 W+/E-): KSFO=%+.2f deg | EGLL=%+.2f deg | VTBS=%+.2f deg (now=%+.2f deg)\n",
                           mv_sfo * E6B_DEGREES, mv_egll * E6B_DEGREES,
                           mv_vtbs * E6B_DEGREES, mv_now * E6B_DEGREES);
                    if (wmm_fail != 0) {
                        return 1;
                    }
                }
            }
        }
    }

    return 0;
}

int main(int argc, char *argv[])
{
    int flag_test_macros = 0;
    int flag_all         = 0;
    int flag_help        = 0;
    dgoption long_opts[4];
    int opt;
    int rc = 0;

    long_opts[0].name    = "testmacros";
    long_opts[0].has_arg = DG_NO_ARGUMENT;
    long_opts[0].flag    = &flag_test_macros;
    long_opts[0].val     = 't';
    long_opts[0].desc    = "Verify all E6B unit conversion macros (distance/FL, temp, area, pressure, volume, fuel)";

    long_opts[1].name    = "all";
    long_opts[1].has_arg = DG_NO_ARGUMENT;
    long_opts[1].flag    = &flag_all;
    long_opts[1].val     = 'a';
    long_opts[1].desc    = "Run both E6B functional tests and conversion macro tests";

    long_opts[2].name    = "help";
    long_opts[2].has_arg = DG_NO_ARGUMENT;
    long_opts[2].flag    = &flag_help;
    long_opts[2].val     = 'h';
    long_opts[2].desc    = "Display this help message and exit";

    long_opts[3].name    = NULL;
    long_opts[3].has_arg = 0;
    long_opts[3].flag    = NULL;
    long_opts[3].val     = 0;
    long_opts[3].desc    = NULL;

    dg_alloc_init();
    dg_getopt_init(NULL);
    while ((opt = dg_getopt_long(argc, argv, "tah", long_opts, NULL)) != -1) {
        if (opt == '?') {
            dg_getopt_print_help(stderr, "teste6b", "[OPTIONS]", long_opts);
            return 1;
        }
    }

    if (flag_help) {
        dg_getopt_print_help(stdout, "teste6b", "[OPTIONS]", long_opts);
        return 0;
    }

    if (flag_all) {
        rc |= run_functional_tests();
        printf("\n");
        rc |= run_macro_tests();
    } else if (flag_test_macros) {
        rc |= run_macro_tests();
    } else {
        rc |= run_functional_tests();
    }

    return rc;
}
