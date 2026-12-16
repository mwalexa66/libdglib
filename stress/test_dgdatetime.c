/*
 * Strict ANSI C89 comprehensive unit & Valgrind test suite for dgdatetime.h / dgdatetime.c.
 */
#include "libdglib.h"
#include "dgdatetime.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

static void test_epoch_and_negative_delphi_dt(void)
{
    dg_datetime dt = 0.0;
    dg_datetime dt2 = 0.0;
    dg_dt_parts p;

    /* Delphi epoch: 1899-12-30 00:00:00 == 0.0 */
    CHECK(dg_dt_encode_date(1899, 12, 30, &dt) == DG_DT_OK && fabs(dt) < 1e-12,
          "1899-12-30 == 0.0");
    /* Unix epoch: 1970-01-01 00:00:00 == 25569.0 */
    CHECK(dg_dt_encode_date(1970, 1, 1, &dt) == DG_DT_OK && fabs(dt - 25569.0) < 1e-12,
          "1970-01-01 == 25569.0");
    /* J2000.0: 2000-01-01 12:00:00 == 36526.5 */
    CHECK(dg_dt_encode_datetime(2000, 1, 1, 12, 0, 0, 0, &dt) == DG_DT_OK &&
          fabs(dt - 36526.5) < 1e-12, "2000-01-01 12:00 == 36526.5");

    /* Negative TDateTime: 1899-12-29 06:00:00 == -1.25 */
    CHECK(dg_dt_encode_datetime(1899, 12, 29, 6, 0, 0, 0, &dt) == DG_DT_OK &&
          fabs(dt - (-1.25)) < 1e-12, "1899-12-29 06:00 == -1.25");
    dg_dt_decode(dt, &p);
    CHECK(p.year == 1899 && p.month == 12 && p.day == 29 &&
          p.hour == 6 && p.minute == 0 && p.second == 0 && p.millisecond == 0,
          "decode -1.25 -> 1899-12-29 06:00:00.000");

    /* -1.75 (1899-12-29 18:00) is AFTER -1.25 (1899-12-29 06:00) */
    CHECK(dg_dt_encode_datetime(1899, 12, 29, 18, 0, 0, 0, &dt2) == DG_DT_OK &&
          fabs(dt2 - (-1.75)) < 1e-12, "1899-12-29 18:00 == -1.75");
    CHECK(dg_dt_compare(dt2, dt) == 1 && dg_dt_compare(dt, dt2) == -1,
          "chronological compare of negative TDateTime (-1.75 > -1.25)");
    CHECK(dg_dt_hours_between(dt, 0.25) == 24,
          "hours_between(-1.25, +0.25) == 24 (across 1899 epoch)");
    CHECK(fabs(dg_dt_inc_hour(dt2, 12) - 0.25) < 1e-9,
          "inc_hour(-1.75, +12) == +0.25 (1899-12-30 06:00)");

    /* Deep historical date round-trip */
    CHECK(dg_dt_encode_datetime(1776, 7, 4, 14, 30, 45, 500, &dt) == DG_DT_OK,
          "encode 1776-07-04");
    dg_dt_decode(dt, &p);
    CHECK(p.year == 1776 && p.month == 7 && p.day == 4 &&
          p.hour == 14 && p.minute == 30 && p.second == 45 && p.millisecond == 500,
          "decode 1776-07-04 exact");
}

static void test_leap_unix_tm_and_julian(void)
{
    dg_datetime dt, dt_jul;
    struct tm tm_in, tm_out;
    int jy = 0, jm = 0, jd = 0;

    /* Leap years */
    CHECK(dg_dt_is_leap_year(2000) == 1 && dg_dt_is_leap_year(1900) == 0 &&
          dg_dt_is_leap_year(2024) == 1 && dg_dt_is_leap_year(2023) == 0 &&
          dg_dt_is_leap_year(2100) == 0, "Gregorian leap years");
    CHECK(dg_dt_is_leap_year_julian(1900) == 1 && dg_dt_is_leap_year_julian(1901) == 0,
          "Julian leap years");
    CHECK(dg_dt_days_in_month(2024, 2) == 29 && dg_dt_days_in_month(2023, 2) == 28 &&
          dg_dt_days_in_month(2024, 13) == 0 && dg_dt_days_in_year(2024) == 366,
          "days_in_month / days_in_year");
    CHECK(dg_dt_is_valid_date(2023, 2, 29) == 0 && dg_dt_is_valid_date(2024, 2, 29) == 1 &&
          dg_dt_is_valid_time(23, 59, 59, 999) == 1 && dg_dt_is_valid_time(24, 0, 0, 0) == 0,
          "date/time validators");

    /* Unix seconds & milliseconds */
    dt = dg_dt_from_unix(1700000000.25);
    CHECK(fabs(dg_dt_to_unix(dt) - 1700000000.25) < 1e-4, "unix sec round-trip");
    {
        dg_dt_i64 ums = (dg_dt_i64)1700000000L * 1000 + 123;
        CHECK(dg_dt_to_unix_ms(dg_dt_from_unix_ms(ums)) == ums, "unix ms round-trip");
    }

    /* C struct tm & time_t round-trip */
    memset(&tm_in, 0, sizeof(tm_in));
    tm_in.tm_year = 2026 - 1900;
    tm_in.tm_mon  = 11; /* December */
    tm_in.tm_mday = 12;
    tm_in.tm_hour = 14;
    tm_in.tm_min  = 49;
    tm_in.tm_sec  = 8;
    CHECK(dg_dt_from_tm(&tm_in, 345, &dt) == DG_DT_OK, "dg_dt_from_tm");
    CHECK(dg_dt_to_tm(dt, &tm_out) == DG_DT_OK &&
          tm_out.tm_year == 126 && tm_out.tm_mon == 11 && tm_out.tm_mday == 12 &&
          tm_out.tm_hour == 14 && tm_out.tm_min == 49 && tm_out.tm_sec == 8 &&
          tm_out.tm_wday == 6 && tm_out.tm_yday == 345 && tm_out.tm_isdst == -1,
          "dg_dt_to_tm exact fields (2026-12-12 is Saturday, yday=345)");
    {
        time_t t0 = (time_t)1700000000L;
        CHECK(dg_dt_to_time_t(dg_dt_from_time_t(t0)) == t0, "time_t round-trip");
    }

    /* Astronomical Julian Date & MJD */
    (void)dg_dt_encode_datetime(2000, 1, 1, 12, 0, 0, 0, &dt);
    CHECK(fabs(dg_dt_to_julian_day(dt) - 2451545.0) < 1e-9, "J2000.0 JD == 2451545.0");
    CHECK(dg_dt_compare(dg_dt_from_julian_day(2451545.0), dt) == 0, "from_julian_day J2000");

    (void)dg_dt_encode_date(1858, 11, 17, &dt);
    CHECK(fabs(dg_dt_to_mjd(dt)) < 1e-9 && dg_dt_compare(dg_dt_from_mjd(0.0), dt) == 0,
          "MJD 0.0 == 1858-11-17");

    /* Historical Old Style Julian Calendar */
    (void)dg_dt_encode_date(1582, 10, 15, &dt);
    CHECK(dg_dt_encode_julian_cal(1582, 10, 5, &dt_jul) == DG_DT_OK &&
          dg_dt_same_day(dt, dt_jul) == 1, "Julian 1582-10-05 == Gregorian 1582-10-15");
    dg_dt_decode_julian_cal(dt, &jy, &jm, &jd);
    CHECK(jy == 1582 && jm == 10 && jd == 5, "decode_julian_cal 1582-10-15 -> 1582-10-05");

    (void)dg_dt_encode_date(2000, 1, 7, &dt);
    dg_dt_decode_julian_cal(dt, &jy, &jm, &jd);
    CHECK(jy == 1999 && jm == 12 && jd == 25, "Gregorian 2000-01-07 == Julian 1999-12-25");
}

static void test_easter_moon_and_iso_weeks(void)
{
    dg_datetime dt;
    dg_moon_info moon;
    int y = 0, m = 0, d = 0;
    int iy = 0, iw = 0, id = 0;

    /* Western Gregorian Easter known reference dates */
    dg_dt_decode_date(dg_dt_easter(2000), &y, &m, &d);
    CHECK(y == 2000 && m == 4 && d == 23, "Easter 2000 = Apr 23");
    dg_dt_decode_date(dg_dt_easter(2024), &y, &m, &d);
    CHECK(y == 2024 && m == 3 && d == 31, "Easter 2024 = Mar 31");
    dg_dt_decode_date(dg_dt_easter(2025), &y, &m, &d);
    CHECK(y == 2025 && m == 4 && d == 20, "Easter 2025 = Apr 20");
    dg_dt_decode_date(dg_dt_easter(2026), &y, &m, &d);
    CHECK(y == 2026 && m == 4 && d == 5, "Easter 2026 = Apr 5");
    dg_dt_decode_date(dg_dt_easter(2038), &y, &m, &d);
    CHECK(y == 2038 && m == 4 && d == 25, "Easter 2038 = Apr 25");

    /* Eastern Orthodox Easter (in Gregorian calendar) */
    dg_dt_decode_date(dg_dt_easter_orthodox(2024), &y, &m, &d);
    CHECK(y == 2024 && m == 5 && d == 5, "Orthodox Easter 2024 = May 5");
    dg_dt_decode_date(dg_dt_easter_orthodox(2025), &y, &m, &d);
    CHECK(y == 2025 && m == 4 && d == 20, "Orthodox Easter 2025 = Apr 20");
    dg_dt_decode_date(dg_dt_easter_orthodox(2026), &y, &m, &d);
    CHECK(y == 2026 && m == 4 && d == 12, "Orthodox Easter 2026 = Apr 12");

    /* Meeus Moon Phase against astronomical eclipses / syzygies */
    (void)dg_dt_encode_datetime(2024, 4, 8, 18, 21, 0, 0, &dt); /* Total Solar Eclipse */
    CHECK(dg_dt_moon_phase(dt, &moon) == DG_DT_OK &&
          moon.phase_id == DG_MOON_NEW && moon.illumination < 0.01 &&
          strcmp(dg_dt_moon_phase_name(moon.phase_id), "New Moon") == 0,
          "Moon phase 2024-04-08 eclipse = New Moon");

    (void)dg_dt_encode_datetime(2024, 3, 25, 7, 0, 0, 0, &dt); /* Full Moon */
    CHECK(dg_dt_moon_phase(dt, &moon) == DG_DT_OK &&
          moon.phase_id == DG_MOON_FULL && moon.illumination > 0.99 &&
          strcmp(dg_dt_moon_phase_name(moon.phase_id), "Full Moon") == 0,
          "Moon phase 2024-03-25 = Full Moon");

    (void)dg_dt_encode_datetime(2024, 4, 15, 19, 13, 0, 0, &dt); /* First Quarter */
    CHECK(dg_dt_moon_phase(dt, &moon) == DG_DT_OK &&
          moon.phase_id == DG_MOON_FIRST_QUARTER &&
          fabs(moon.illumination - 0.5) < 0.03,
          "Moon phase 2024-04-15 = First Quarter");

    /* ISO-8601 week numbering tricky year boundaries */
    (void)dg_dt_encode_date(2021, 1, 1, &dt); /* Friday -> 2020-W53-5 */
    dg_dt_iso_week(dt, &iy, &iw, &id);
    CHECK(iy == 2020 && iw == 53 && id == 5, "ISO week 2021-01-01 = 2020-W53-5");

    (void)dg_dt_encode_date(2021, 1, 4, &dt); /* Monday -> 2021-W01-1 */
    dg_dt_iso_week(dt, &iy, &iw, &id);
    CHECK(iy == 2021 && iw == 1 && id == 1 && dg_dt_day_of_week(dt) == 2 &&
          dg_dt_iso_day_of_week(dt) == 1, "ISO week 2021-01-04 = 2021-W01-1");
}

static void test_intervals_arithmetic_iso_and_ticks(void)
{
    dg_datetime a, b, c;
    dg_dt_parts p;
    char iso[32];
    dg_dt_u64 t1, t2, u1, u2;
    volatile unsigned long spin;

    /* Exact calendar years_to / years_since (birthday cutoff) */
    (void)dg_dt_encode_date(1990, 6, 15, &a);
    (void)dg_dt_encode_date(2020, 6, 14, &b);
    (void)dg_dt_encode_date(2020, 6, 15, &c);
    CHECK(dg_dt_years_since(a, b) == 29 && dg_dt_years_since(a, c) == 30 &&
          dg_dt_years_to(c, a) == -30 && dg_dt_years_between(a, c) == 30,
          "exact birthday years_since / years_to / years_between");

    /* Exact days & milliseconds between / to / since */
    (void)dg_dt_encode_datetime(2026, 1, 1, 0, 0, 0, 0, &a);
    (void)dg_dt_encode_datetime(2026, 1, 11, 0, 0, 1, 500, &b);
    CHECK(dg_dt_days_between(a, b) == 10 && dg_dt_days_to(a, b) == 10 &&
          dg_dt_days_to(b, a) == -10 && dg_dt_days_since(a, b) == 10,
          "days_between / days_to / days_since");
    CHECK(dg_dt_ms_between(a, b) == (dg_dt_i64)10 * 86400000 + 1500 &&
          dg_dt_ms_to(b, a) == -((dg_dt_i64)10 * 86400000 + 1500),
          "ms_between / ms_to exact");
    CHECK(dg_dt_seconds_between(a, b) == 864001 && dg_dt_hours_between(a, b) == 240 &&
          dg_dt_weeks_between(a, b) == 1, "seconds/hours/weeks_between");
    CHECK(fabs(dg_dt_day_span(a, b) - (10.0 + 1.5 / 86400.0)) < 1e-9, "day_span");

    /* IncYear & IncMonth clamping */
    (void)dg_dt_encode_date(2024, 2, 29, &a);
    dg_dt_decode(dg_dt_inc_year(a, 1), &p);
    CHECK(p.year == 2025 && p.month == 2 && p.day == 28, "inc_year clamps Feb 29 -> Feb 28");

    (void)dg_dt_encode_date(2024, 1, 31, &a);
    dg_dt_decode(dg_dt_inc_month(a, 1), &p);
    CHECK(p.year == 2024 && p.month == 2 && p.day == 29, "inc_month clamps Jan 31 -> Feb 29 (leap)");

    /* Start/End of month & year */
    dg_dt_decode(dg_dt_end_of_month(dg_dt_inc_month(a, 1)), &p);
    CHECK(p.year == 2024 && p.month == 2 && p.day == 29 &&
          p.hour == 23 && p.minute == 59 && p.second == 59 && p.millisecond == 999,
          "end_of_month leap Feb");

    /* ISO-8601 format & parse round-trip */
    (void)dg_dt_encode_datetime(2026, 12, 12, 14, 49, 8, 123, &a);
    CHECK(dg_dt_format_iso(a, iso, sizeof(iso), 1) == 23 &&
          strcmp(iso, "2026-12-12T14:49:08.123") == 0, "format_iso with ms");
    CHECK(dg_dt_parse_iso("2026-12-12T14:49:08.123Z", &b) == DG_DT_OK &&
          dg_dt_compare(a, b) == 0, "parse_iso round-trip");
    CHECK(dg_dt_parse_iso("2026-02-29", &b) == DG_DT_ERR_INVALID, "parse_iso rejects invalid date");

    /* Relative-to-now sanity checks */
    (void)dg_dt_encode_date(2000, 1, 1, &a);
    CHECK(dg_dt_days_since_now(a) > 9000 && dg_dt_years_since_now(a) >= 25,
          "days_since_now / years_since_now sanity");

    /* 64-bit monotonic tick counters */
    t1 = dg_dt_tick_count64();
    u1 = dg_dt_tick_us64();
    for (spin = 0; spin < 200000UL; spin++) {
    }
    t2 = dg_dt_tick_count64();
    u2 = dg_dt_tick_us64();
    CHECK(t2 >= t1 && u2 >= u1 && u2 > 0, "64-bit monotonic tick_count64 & tick_us64");
}

int main(void)
{
    test_epoch_and_negative_delphi_dt();
    test_leap_unix_tm_and_julian();
    test_easter_moon_and_iso_weeks();
    test_intervals_arithmetic_iso_and_ticks();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
