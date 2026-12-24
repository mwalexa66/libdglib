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
 * @file sample_dgdatetime.c
 * @brief Beginner walkthrough and benchmark for the @c dgdatetime module
 *        (Delphi @c TDateTime toolkit, C @c <time.h> interop, calendars,
 *        Easter, lunar phase, and 64-bit monotonic tick counters).
 *
 * Demonstrates:
 *  1. Delphi @c TDateTime encode/decode, pre-1899 negative dates, validation,
 *     leap years, ISO-8601 zero-allocation format/parse, system clocks,
 *     day-of-week, ISO week numbering, and day/month/year boundaries.
 *  2. Unix seconds/milliseconds, standard C @c struct @c tm and @c time_t
 *     interop, and 64-bit monotonic tick counters.
 *  3. Calendar arithmetic (@c dg_dt_inc_*) with leap/end-of-month clamping,
 *     and exact/fractional/signed intervals (@c *_between, @c *_span,
 *     @c *_to, @c *_since, @c *_now).
 *  4. Astronomical Julian Date (J2000.0) & MJD, Old Style Julian calendar
 *     conversion (1582 reform), Western vs Orthodox Easter (2024..2028),
 *     and Jean Meeus lunar phase calculation.
 *  5. Throughput benchmarks (100,000 iterations each).
 */

#include "libdglib.h"
#include "dgdatetime.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DGDT_BENCH_ITERS 100000UL

static const char *dgdt_dow_name(int iso_dow)
{
    static const char *names[8] = {
        "?", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"
    };
    if (iso_dow < 1 || iso_dow > 7) {
        return names[0];
    }
    return names[iso_dow];
}

/* =========================================================================
 * Part 1: Delphi TDateTime Core, Pre-1899 Negative Dates & ISO-8601
 * ========================================================================= */
static int dgdt_part1_core(void)
{
    dg_datetime dt_neg;
    dg_datetime dt_now_utc;
    dg_datetime dt_now_loc;
    dg_datetime dt_today;
    dg_datetime dt_parsed;
    dg_dt_parts p;
    char iso1[32];
    char iso2[32];
    int iso_y;
    int iso_w;
    int iso_d;
    int ok;

    printf("=== Part 1: Delphi TDateTime Core, Pre-1899 Dates & ISO-8601 ===\n");
    ok = 1;

    printf("Leap years: 1900(Greg=%d,Jul=%d), 2000(Greg=%d), 2024(Greg=%d, days=%d), 2026(Greg=%d, Feb=%d)\n",
           dg_dt_is_leap_year(1900), dg_dt_is_leap_year_julian(1900),
           dg_dt_is_leap_year(2000),
           dg_dt_is_leap_year(2024), dg_dt_days_in_year(2024),
           dg_dt_is_leap_year(2026), dg_dt_days_in_month(2026, 2));

    if (dg_dt_is_leap_year(1900) != 0 || dg_dt_is_leap_year_julian(1900) != 1 ||
        dg_dt_is_leap_year(2000) != 1 || dg_dt_is_valid_date(2026, 2, 29) != 0 ||
        dg_dt_is_valid_date(2024, 2, 29) != 1 || dg_dt_is_valid_time(23, 59, 59, 999) != 1) {
        ok = 0;
    }

    /* Pre-1899 Delphi negative TDateTime: 1899-12-29 06:00:00 == -1.25 */
    if (dg_dt_encode_datetime(1899, 12, 29, 6, 0, 0, 0, &dt_neg) != DG_DT_OK ||
        fabs(dt_neg - (-1.25)) > 1e-9) {
        ok = 0;
    }
    dg_dt_decode(dt_neg, &p);
    dg_dt_format_iso(dt_neg, iso1, sizeof(iso1), 1);
    printf("Pre-1899 negative TDateTime: 1899-12-29 06:00 -> %.2f -> ISO \"%s\" (cmp vs epoch 0.0: %d)\n",
           dt_neg, iso1, dg_dt_compare(dt_neg, 0.0));
    if (p.year != 1899 || p.month != 12 || p.day != 29 || p.hour != 6 ||
        dg_dt_compare(dt_neg, 0.0) != -1) {
        ok = 0;
    }

    /* ISO-8601 parse & format round-trip */
    if (dg_dt_parse_iso("2026-12-14T10:49:30.750Z", &dt_parsed) != DG_DT_OK) {
        ok = 0;
    }
    dg_dt_format_iso(dt_parsed, iso1, sizeof(iso1), 1);
    dg_dt_iso_week(dt_parsed, &iso_y, &iso_w, &iso_d);
    printf("ISO-8601 parse/format: \"%s\" -> TDateTime=%.6f, %s, DOY=%d, ISO %d-W%02d-%d\n",
           iso1, dt_parsed, dgdt_dow_name(iso_d),
           dg_dt_day_of_year(dt_parsed), iso_y, iso_w, iso_d);
    if (strcmp(iso1, "2026-12-14T10:49:30.750") != 0 ||
        dg_dt_day_of_week(dt_parsed) != 2 || /* Monday = 2 in Delphi DayOfWeek */
        dg_dt_iso_day_of_week(dt_parsed) != 1) {
        ok = 0;
    }

    /* Boundary helpers */
    dg_dt_format_iso(dg_dt_start_of_month(dt_parsed), iso1, sizeof(iso1), 1);
    dg_dt_format_iso(dg_dt_end_of_month(dt_parsed), iso2, sizeof(iso2), 1);
    printf("Month boundaries     : [%s .. %s]\n", iso1, iso2);
    if (!dg_dt_same_day(dg_dt_start_of_day(dt_parsed), dg_dt_end_of_day(dt_parsed)) ||
        dg_dt_compare_date(dg_dt_date_of(dt_parsed), dt_parsed) != 0) {
        ok = 0;
    }

    /* Live system clocks */
    dt_now_utc = dg_dt_now_utc();
    dt_now_loc = dg_dt_now_local();
    dt_today = dg_dt_today();
    dg_dt_format_iso(dt_now_utc, iso1, sizeof(iso1), 1);
    dg_dt_format_iso(dt_now_loc, iso2, sizeof(iso2), 1);
    printf("Live clocks          : UTC=%s | Local=%s (same_day(today)=%d)\n",
           iso1, iso2, dg_dt_same_day(dt_now_loc, dt_today));

    printf("Core verification    : %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Unix Timestamps, C <time.h> (struct tm / time_t) & 64-Bit Ticks
 * ========================================================================= */
static int dgdt_part2_interop(void)
{
    dg_datetime dt;
    dg_datetime dt_rt;
    struct tm tm_val;
    time_t t_val;
    double ux_sec;
    dg_dt_i64 ux_ms;
    char iso1[32];
    char iso2[32];
    dg_dt_u64 tick_ms;
    dg_dt_u64 tick_us;
    int ok;

    printf("\n=== Part 2: C <time.h> Interop, Unix Epoch & 64-Bit Ticks ===\n");
    ok = 1;

    /* Known instant: 2026-07-04 15:30:45.250 UTC */
    if (dg_dt_encode_datetime(2026, 7, 4, 15, 30, 45, 250, &dt) != DG_DT_OK) {
        return -1;
    }

    ux_sec = dg_dt_to_unix(dt);
    ux_ms = dg_dt_to_unix_ms(dt);
    dt_rt = dg_dt_from_unix_ms(ux_ms);
    if (dg_dt_compare(dt, dt_rt) != 0 || dg_dt_compare(dt, dg_dt_from_unix(ux_sec)) != 0) {
        ok = 0;
    }
    dg_dt_format_iso(dt, iso1, sizeof(iso1), 1);
    printf("Unix round-trip      : %s -> %.3f s (%.0f ms) -> match=%d\n",
           iso1, ux_sec, (double)ux_ms, dg_dt_compare(dt, dt_rt) == 0);

    /* Delphi TDateTime <-> C struct tm */
    if (dg_dt_to_tm(dt, &tm_val) != DG_DT_OK ||
        dg_dt_from_tm(&tm_val, 250, &dt_rt) != DG_DT_OK ||
        dg_dt_compare(dt, dt_rt) != 0) {
        ok = 0;
    }
    dg_dt_format_iso(dt_rt, iso2, sizeof(iso2), 1);
    printf("struct tm round-trip : tm=%04d-%02d-%02d %02d:%02d:%02d (wday=%d, yday=%d) -> %s\n",
           tm_val.tm_year + 1900, tm_val.tm_mon + 1, tm_val.tm_mday,
           tm_val.tm_hour, tm_val.tm_min, tm_val.tm_sec,
           tm_val.tm_wday, tm_val.tm_yday, iso2);

    /* Delphi TDateTime <-> C time_t (1-second resolution) */
    t_val = dg_dt_to_time_t(dt);
    dt_rt = dg_dt_from_time_t(t_val);
    dg_dt_format_iso(dt_rt, iso2, sizeof(iso2), 0);
    printf("time_t round-trip    : time_t=%.0f -> %s\n", (double)t_val, iso2);
    if (strcmp(iso2, "2026-07-04T15:30:45") != 0) {
        ok = 0;
    }

    /* Monotonic 64-bit ticks */
    tick_ms = dg_dt_tick_count64();
    tick_us = dg_dt_tick_us64();
    printf("Monotonic 64-bit tick: %.0f ms | %.0f us\n",
           (double)tick_ms, (double)tick_us);

    printf("Interop verification : %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Calendar Arithmetic (Inc*) & Intervals (Between / Span / To / Since)
 * ========================================================================= */
static int dgdt_part3_intervals(void)
{
    dg_datetime dt_leap;
    dg_datetime dt_plus1y;
    dg_datetime dt_jan31;
    dg_datetime dt_feb;
    dg_datetime dt_a;
    dg_datetime dt_b;
    dg_datetime dt_cross;
    dg_datetime dt_y2k;
    char iso1[32];
    char iso2[32];
    int ok;

    printf("\n=== Part 3: Calendar Arithmetic (Inc*) & Intervals ===\n");
    ok = 1;

    /* Leap-day and end-of-month clamping */
    dg_dt_encode_date(2024, 2, 29, &dt_leap);
    dt_plus1y = dg_dt_inc_year(dt_leap, 1);
    dg_dt_encode_date(2024, 1, 31, &dt_jan31);
    dt_feb = dg_dt_inc_month(dt_jan31, 1);
    dg_dt_format_iso(dt_plus1y, iso1, sizeof(iso1), 0);
    dg_dt_format_iso(dt_feb, iso2, sizeof(iso2), 0);
    printf("Clamping arithmetic  : 2024-02-29 + 1y = %s | 2024-01-31 + 1m = %s\n",
           iso1, iso2);
    if (strcmp(iso1, "2025-02-28T00:00:00") != 0 ||
        strcmp(iso2, "2024-02-29T00:00:00") != 0) {
        ok = 0;
    }

    /* Signed date offsets (forward & backward days, months, years) */
    {
        dg_datetime dec1;
        dg_datetime plus90;
        dg_datetime minus90;
        dg_datetime compound;
        dg_datetime leap_ym;
        char s_fwd[32], s_bwd[32], s_cmp[32], s_lym[32];

        dg_dt_encode_date(2026, 12, 1, &dec1);
        plus90   = dg_dt_offset_days(dec1, 90);
        minus90  = dg_dt_offset_days(dec1, -90);
        compound = dg_dt_offset(dec1, -1, 3, -15);
        leap_ym  = dg_dt_offset(dt_leap, 1, 1, 0); /* 2024-02-29 + 1y 1m = 2025-03-29 */

        dg_dt_format_iso(plus90,   s_fwd, sizeof(s_fwd), 0);
        dg_dt_format_iso(minus90,  s_bwd, sizeof(s_bwd), 0);
        dg_dt_format_iso(compound, s_cmp, sizeof(s_cmp), 0);
        dg_dt_format_iso(leap_ym,  s_lym, sizeof(s_lym), 0);
        printf("Signed date offsets  : 2026-12-01 +90d=%s | -90d=%s | (-1y,+3m,-15d)=%s\n",
               s_fwd, s_bwd, s_cmp);
        if (strcmp(s_fwd, "2027-03-01T00:00:00") != 0 ||
            strcmp(s_bwd, "2026-09-02T00:00:00") != 0 ||
            strcmp(s_cmp, "2026-02-14T00:00:00") != 0 ||
            strcmp(s_lym, "2025-03-29T00:00:00") != 0) {
            ok = 0;
        }
    }

    /* Linearized arithmetic crossing the 1899-12-30 epoch */
    dg_dt_encode_datetime(1899, 12, 28, 18, 0, 0, 0, &dt_cross);
    dt_cross = dg_dt_inc_day(dt_cross, 4);
    dt_cross = dg_dt_inc_hour(dt_cross, 6);
    dg_dt_format_iso(dt_cross, iso1, sizeof(iso1), 0);
    printf("Epoch-crossing inc   : 1899-12-28 18:00 + 4d 6h = %s\n", iso1);
    if (strcmp(iso1, "1900-01-02T00:00:00") != 0) {
        ok = 0;
    }

    /* Between, Span, To, Since */
    dg_dt_encode_datetime(2020, 3, 15, 8, 0, 0, 0, &dt_a);
    dg_dt_encode_datetime(2026, 12, 14, 20, 30, 0, 500, &dt_b);
    printf("Interval 2020-03-15 08:00 -> 2026-12-14 20:30:00.500:\n");
    printf("  years_between=%ld, months_between=%ld, weeks_between=%ld, days_between=%ld\n",
           (long)dg_dt_years_between(dt_a, dt_b),
           (long)dg_dt_months_between(dt_a, dt_b),
           (long)dg_dt_weeks_between(dt_a, dt_b),
           (long)dg_dt_days_between(dt_a, dt_b));
    printf("  hours_between=%ld, mins_between=%ld, secs_between=%.0f, ms_between=%.0f\n",
           (long)dg_dt_hours_between(dt_a, dt_b),
           (long)dg_dt_minutes_between(dt_a, dt_b),
           (double)dg_dt_seconds_between(dt_a, dt_b),
           (double)dg_dt_ms_between(dt_a, dt_b));
    printf("  day_span=%.4f days, year_span=%.4f yrs | days_to(a,b)=%ld, days_to(b,a)=%ld\n",
           dg_dt_day_span(dt_a, dt_b), dg_dt_year_span(dt_a, dt_b),
           (long)dg_dt_days_to(dt_a, dt_b), (long)dg_dt_days_to(dt_b, dt_a));
    if (dg_dt_years_between(dt_a, dt_b) != 6 ||
        dg_dt_months_between(dt_a, dt_b) != 80 ||
        dg_dt_days_to(dt_a, dt_b) != -dg_dt_days_to(dt_b, dt_a) ||
        dg_dt_days_since(dt_a, dt_b) != dg_dt_days_to(dt_a, dt_b)) {
        ok = 0;
    }

    /* Relative to current UTC clock (*_since_now) */
    dg_dt_encode_date(2000, 1, 1, &dt_y2k);
    printf("Since Y2K (2000-01-01): %ld whole days (%ld whole years)\n",
           (long)dg_dt_days_since_now(dt_y2k),
           (long)dg_dt_years_since_now(dt_y2k));

    printf("Interval verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Julian Date / Calendar, Easter (West & East) & Meeus Lunar Phases
 * ========================================================================= */
static int dgdt_part4_astronomy(void)
{
    dg_datetime dt_j2000;
    dg_datetime dt_jul;
    dg_datetime dt_greg;
    double jd;
    double mjd;
    int jy;
    int jm;
    int jday;
    int yr;
    int step;
    dg_datetime dt_base;
    dg_moon_info moon;
    char iso1[32];
    char iso2[32];
    int ok;

    printf("\n=== Part 4: Julian Calendars, Easter & Meeus Lunar Phases ===\n");
    ok = 1;

    /* J2000.0 astronomical epoch: 2000-01-01 12:00:00 UT -> JD 2451545.0, MJD 51544.5 */
    dg_dt_encode_datetime(2000, 1, 1, 12, 0, 0, 0, &dt_j2000);
    jd = dg_dt_to_julian_day(dt_j2000);
    mjd = dg_dt_to_mjd(dt_j2000);
    printf("J2000.0 (2000-01-01 12:00 UT): JD=%.1f, MJD=%.1f (round-trip=%d)\n",
           jd, mjd,
           dg_dt_compare(dt_j2000, dg_dt_from_julian_day(jd)) == 0 &&
           dg_dt_compare(dt_j2000, dg_dt_from_mjd(mjd)) == 0);
    if (fabs(jd - 2451545.0) > 1e-6 || fabs(mjd - 51544.5) > 1e-6) {
        ok = 0;
    }

    /* Gregorian reform: Old Style Julian 1582-10-05 == Gregorian 1582-10-15 */
    dg_dt_encode_julian_cal(1582, 10, 5, &dt_jul);
    dg_dt_encode_date(1582, 10, 15, &dt_greg);
    dg_dt_decode_julian_cal(dt_greg, &jy, &jm, &jday);
    printf("1582 Calendar Reform : Julian 1582-10-05 == Gregorian 1582-10-15 (match=%d, decoded=%04d-%02d-%02d)\n",
           dg_dt_compare(dt_jul, dt_greg) == 0, jy, jm, jday);
    if (dg_dt_compare(dt_jul, dt_greg) != 0 || jy != 1582 || jm != 10 || jday != 5) {
        ok = 0;
    }

    /* Western vs Eastern Orthodox Easter (2024..2028) */
    printf("Easter Sundays (2024..2028):\n");
    for (yr = 2024; yr <= 2028; yr++) {
        dg_datetime e_west;
        dg_datetime e_east;
        e_west = dg_dt_easter(yr);
        e_east = dg_dt_easter_orthodox(yr);
        dg_dt_format_iso(e_west, iso1, sizeof(iso1), 0);
        dg_dt_format_iso(e_east, iso2, sizeof(iso2), 0);
        iso1[10] = '\0';
        iso2[10] = '\0';
        printf("  %d: Western=%s (%s) | Orthodox=%s (%s)\n",
               yr,
               iso1, dgdt_dow_name(dg_dt_iso_day_of_week(e_west)),
               iso2, dgdt_dow_name(dg_dt_iso_day_of_week(e_east)));
        if (dg_dt_iso_day_of_week(e_west) != 7 || dg_dt_iso_day_of_week(e_east) != 7) {
            ok = 0;
        }
    }

    /* Lunar cycle walkthrough (8 samples across ~29.5 days from 2026-12-01) */
    dg_dt_encode_datetime(2026, 12, 1, 0, 0, 0, 0, &dt_base);
    printf("Lunar cycle (Dec 2026, every 4 days):\n");
    for (step = 0; step < 8; step++) {
        dg_datetime d;
        d = dg_dt_inc_day(dt_base, (dg_dt_i64)(step * 4));
        if (dg_dt_moon_phase(d, &moon) != DG_DT_OK) {
            ok = 0;
            break;
        }
        dg_dt_format_iso(d, iso1, sizeof(iso1), 0);
        iso1[10] = '\0';
        printf("  %s: %-15s | age=%5.2f d | illum=%5.1f%% | phase=%.3f\n",
               iso1, dg_dt_moon_phase_name(moon.phase_id),
               moon.age_days, moon.illumination * 100.0, moon.phase);
    }

    /* Live UTC moon phase right now */
    if (dg_dt_moon_phase(dg_dt_now_utc(), &moon) == DG_DT_OK) {
        printf("Current UTC Moon     : %s (age=%.2f d, illum=%.1f%%, angle=%.1f deg)\n",
               dg_dt_moon_phase_name(moon.phase_id),
               moon.age_days, moon.illumination * 100.0, moon.phase_angle);
    } else {
        ok = 0;
    }

    printf("Astronomy verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 5: Throughput Benchmark (100,000 iterations per operation)
 * ========================================================================= */
static int dgdt_part5_benchmark(void)
{
    unsigned long i;
    dg_dt_u64 t0;
    double ms_encdec;
    double ms_iso;
    double ms_moon;
    double ms_easter;
    double sink;
    dg_datetime dt;
    dg_dt_parts p;
    dg_moon_info moon;
    char iso[32];

    printf("\n=== Part 5: Throughput Benchmark (%lu iterations each) ===\n",
           DGDT_BENCH_ITERS);

    sink = 0.0;

    /* 1. Encode + Decode round-trip */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGDT_BENCH_ITERS; i++) {
        dg_dt_encode_datetime(1900 + (int)(i % 200UL),
                              1 + (int)(i % 12UL),
                              1 + (int)(i % 28UL),
                              (int)(i % 24UL),
                              (int)(i % 60UL),
                              (int)((i * 7UL) % 60UL),
                              (int)(i % 1000UL),
                              &dt);
        dg_dt_decode(dt, &p);
        sink += (double)p.year + (double)p.millisecond;
    }
    ms_encdec = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 2. ISO-8601 format + parse round-trip */
    dg_dt_encode_datetime(2026, 12, 14, 10, 49, 30, 500, &dt);
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGDT_BENCH_ITERS; i++) {
        dg_datetime out_dt;
        dg_dt_format_iso(dt + (double)(i & 1023UL), iso, sizeof(iso), 1);
        dg_dt_parse_iso(iso, &out_dt);
        sink += out_dt;
    }
    ms_iso = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 3. Meeus lunar phase calculation */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGDT_BENCH_ITERS; i++) {
        dg_dt_moon_phase(dt + (double)i * 0.25, &moon);
        sink += moon.illumination;
    }
    ms_moon = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* 4. Western + Orthodox Easter calculation */
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGDT_BENCH_ITERS; i++) {
        int y;
        y = 1600 + (int)(i % 1000UL);
        sink += dg_dt_easter(y) + dg_dt_easter_orthodox(y);
    }
    ms_easter = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  1. Encode + Decode  : %7.3f ms | %10.0f ops/s\n",
           ms_encdec, (ms_encdec > 0.0) ? ((double)DGDT_BENCH_ITERS * 1000.0 / ms_encdec) : 0.0);
    printf("  2. ISO Format+Parse : %7.3f ms | %10.0f ops/s\n",
           ms_iso, (ms_iso > 0.0) ? ((double)DGDT_BENCH_ITERS * 1000.0 / ms_iso) : 0.0);
    printf("  3. Meeus Moon Phase : %7.3f ms | %10.0f ops/s\n",
           ms_moon, (ms_moon > 0.0) ? ((double)DGDT_BENCH_ITERS * 1000.0 / ms_moon) : 0.0);
    printf("  4. West+East Easter : %7.3f ms | %10.0f pairs/s (sink=%.1f)\n",
           ms_easter, (ms_easter > 0.0) ? ((double)DGDT_BENCH_ITERS * 1000.0 / ms_easter) : 0.0,
           fmod(sink, 1000.0));

    return 0;
}

int dgdatetime_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dgdt_part1_core() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgdt_part2_interop() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgdt_part3_intervals() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgdt_part4_astronomy() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgdt_part5_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dgdatetime_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgdatetime_test(argc, argv);
}
#endif
