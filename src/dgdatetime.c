/******************************************************************************
 * MIT License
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
 * @file dgdatetime.c
 * @brief Portable strict ANSI C89 Delphi @c TDateTime date, time, calendar,
 *        astronomical, and 64-bit monotonic tick implementation.
 */

#if !defined(_WIN32) && !defined(_WIN64)
#  ifndef _POSIX_C_SOURCE
#    define _POSIX_C_SOURCE 200809L
#  endif
#  include <time.h>
#endif

#include "libdglib.h"
#include "dgdatetime.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

#define DG_DT_PI             3.14159265358979323846264338327950288
#define DG_DT_DEG2RAD        (DG_DT_PI / 180.0)
#define DG_DT_APPROX_YEAR    365.2425
#define DG_DT_APPROX_MONTH   30.436875
#define DG_DT_MS_PER_DAY_I64 ((dg_dt_i64)86400000L)
#define DG_DT_UNIX_EPOCH_I64 ((dg_dt_i64)25569L)
#define DG_DT_JDN_EPOCH_I64  ((dg_dt_i64)2415019L)

/****************************************************************************
 * Internal Delphi TDateTime linearization & exact integer calendar math
 ****************************************************************************/
static double dg_trunc_d(double x)
{
    return (x >= 0.0) ? floor(x) : ceil(x);
}

/* Convert Delphi TDateTime (discontinuous across 0.0) to continuous linear days */
static double dg_dt_to_linear(dg_datetime dt)
{
    double d = dg_trunc_d(dt);
    double f = fabs(dt - d);
    return d + f;
}

/* Convert continuous linear days back to Delphi TDateTime */
static dg_datetime dg_linear_to_dt(double lin)
{
    double d = floor(lin);
    double f = lin - d;
    if (d < 0.0) {
        return d - f;
    }
    return d + f;
}

/* Split linear days into exact rounded integer (delphi_day, ms_of_day in [0, 86400000)) */
static void dg_dt_split_day_ms(dg_datetime dt, dg_dt_i64 *out_day, int *out_ms)
{
    double lin;
    double d_floor;
    double ms_f;
    dg_dt_i64 day;
    dg_dt_i64 ms;

    lin = dg_dt_to_linear(dt);
    d_floor = floor(lin);
    day = (dg_dt_i64)d_floor;
    ms_f = floor((lin - d_floor) * DG_DT_MS_PER_DAY + 0.5);
    ms = (dg_dt_i64)ms_f;

    while (ms >= DG_DT_MS_PER_DAY_I64) {
        ms -= DG_DT_MS_PER_DAY_I64;
        day += 1;
    }
    while (ms < 0) {
        ms += DG_DT_MS_PER_DAY_I64;
        day -= 1;
    }

    if (out_day != NULL) {
        *out_day = day;
    }
    if (out_ms != NULL) {
        *out_ms = (int)ms;
    }
}

/* Howard Hinnant exact Gregorian civil -> days relative to 1970-01-01 */
static dg_dt_i64 dg_greg_to_unix_days(int y, int m, int d)
{
    dg_dt_i64 yy;
    dg_dt_i64 era;
    dg_dt_i64 yoe;
    dg_dt_i64 doy;
    dg_dt_i64 doe;

    yy  = (dg_dt_i64)y - ((m <= 2) ? 1 : 0);
    era = ((yy >= 0) ? yy : (yy - 399)) / 400;
    yoe = yy - era * 400;
    doy = (153 * (m + ((m > 2) ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

/* Howard Hinnant exact days relative to 1970-01-01 -> Gregorian civil */
static void dg_unix_days_to_greg(dg_dt_i64 z, int *out_y, int *out_m, int *out_d)
{
    dg_dt_i64 zz;
    dg_dt_i64 era;
    dg_dt_i64 doe;
    dg_dt_i64 yoe;
    dg_dt_i64 yy;
    dg_dt_i64 doy;
    dg_dt_i64 mp;
    int d;
    int m;
    int y;

    zz  = z + 719468;
    era = ((zz >= 0) ? zz : (zz - 146096)) / 146097;
    doe = zz - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    yy  = yoe + era * 400;
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp  = (5 * doy + 2) / 153;
    d   = (int)(doy - (153 * mp + 2) / 5 + 1);
    m   = (int)(mp + ((mp < 10) ? 3 : -9));
    y   = (int)(yy + ((m <= 2) ? 1 : 0));

    if (out_y != NULL) *out_y = y;
    if (out_m != NULL) *out_m = m;
    if (out_d != NULL) *out_d = d;
}

/* Floor modulo helper returning value in [0, mod - 1] */
static int dg_floor_mod(dg_dt_i64 a, int mod)
{
    int r = (int)(a % (dg_dt_i64)mod);
    return (r < 0) ? (r + mod) : r;
}

static double dg_norm_deg(double deg)
{
    double r = fmod(deg, 360.0);
    return (r < 0.0) ? (r + 360.0) : r;
}

/****************************************************************************
 * Validation, leap years, calendar properties, & encode/decode
 ****************************************************************************/
int EXPORT dg_dt_is_leap_year(int year)
{
    return (((year % 4) == 0 && (year % 100) != 0) || ((year % 400) == 0)) ? 1 : 0;
}

int EXPORT dg_dt_is_leap_year_julian(int year)
{
    return ((year % 4) == 0) ? 1 : 0;
}

int EXPORT dg_dt_days_in_month(int year, int month)
{
    static const int k_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (month < 1 || month > 12) {
        return 0;
    }
    if (month == 2 && dg_dt_is_leap_year(year)) {
        return 29;
    }
    return k_days[month - 1];
}

int EXPORT dg_dt_days_in_year(int year)
{
    return dg_dt_is_leap_year(year) ? 366 : 365;
}

int EXPORT dg_dt_is_valid_date(int year, int month, int day)
{
    int dim;
    dim = dg_dt_days_in_month(year, month);
    return (dim > 0 && day >= 1 && day <= dim) ? 1 : 0;
}

int EXPORT dg_dt_is_valid_time(int hour, int minute, int second, int ms)
{
    return (hour >= 0 && hour <= 23 &&
            minute >= 0 && minute <= 59 &&
            second >= 0 && second <= 59 &&
            ms >= 0 && ms <= 999) ? 1 : 0;
}

int EXPORT dg_dt_is_valid_datetime(int year, int month, int day,
                                   int hour, int minute, int second, int ms)
{
    return (dg_dt_is_valid_date(year, month, day) &&
            dg_dt_is_valid_time(hour, minute, second, ms)) ? 1 : 0;
}

int EXPORT dg_dt_encode_date(int year, int month, int day, dg_datetime *out)
{
    dg_dt_i64 delphi_days;

    if (out == NULL || !dg_dt_is_valid_date(year, month, day)) {
        return DG_DT_ERR_INVALID;
    }
    delphi_days = dg_greg_to_unix_days(year, month, day) + DG_DT_UNIX_EPOCH_I64;
    *out = (dg_datetime)delphi_days;
    return DG_DT_OK;
}

int EXPORT dg_dt_encode_time(int hour, int minute, int second, int ms,
                             dg_datetime *out)
{
    double total_ms;

    if (out == NULL || !dg_dt_is_valid_time(hour, minute, second, ms)) {
        return DG_DT_ERR_INVALID;
    }
    total_ms = (double)hour * 3600000.0 +
               (double)minute * 60000.0 +
               (double)second * 1000.0 +
               (double)ms;
    *out = total_ms / DG_DT_MS_PER_DAY;
    return DG_DT_OK;
}

int EXPORT dg_dt_encode_datetime(int year, int month, int day,
                                 int hour, int minute, int second, int ms,
                                 dg_datetime *out)
{
    dg_datetime dpart;
    dg_datetime tpart;

    if (out == NULL ||
        dg_dt_encode_date(year, month, day, &dpart) != DG_DT_OK ||
        dg_dt_encode_time(hour, minute, second, ms, &tpart) != DG_DT_OK) {
        return DG_DT_ERR_INVALID;
    }

    /* Delphi negative-date convention: subtract time fraction when day < 0 */
    if (dpart < 0.0) {
        *out = dpart - tpart;
    } else {
        *out = dpart + tpart;
    }
    return DG_DT_OK;
}

void EXPORT dg_dt_decode(dg_datetime dt, dg_dt_parts *out)
{
    dg_dt_i64 delphi_day;
    int ms_of_day;

    if (out == NULL) {
        return;
    }

    dg_dt_split_day_ms(dt, &delphi_day, &ms_of_day);
    dg_unix_days_to_greg(delphi_day - DG_DT_UNIX_EPOCH_I64,
                         &out->year, &out->month, &out->day);

    out->hour        = ms_of_day / 3600000;
    ms_of_day       %= 3600000;
    out->minute      = ms_of_day / 60000;
    ms_of_day       %= 60000;
    out->second      = ms_of_day / 1000;
    out->millisecond = ms_of_day % 1000;
}

void EXPORT dg_dt_decode_date(dg_datetime dt, int *year, int *month, int *day)
{
    dg_dt_parts p;
    dg_dt_decode(dt, &p);
    if (year  != NULL) *year  = p.year;
    if (month != NULL) *month = p.month;
    if (day   != NULL) *day   = p.day;
}

void EXPORT dg_dt_decode_time(dg_datetime dt, int *hour, int *minute,
                              int *second, int *ms)
{
    dg_dt_parts p;
    dg_dt_decode(dt, &p);
    if (hour   != NULL) *hour   = p.hour;
    if (minute != NULL) *minute = p.minute;
    if (second != NULL) *second = p.second;
    if (ms     != NULL) *ms     = p.millisecond;
}

/****************************************************************************
 * Clock, Unix timestamps, C struct tm / time_t, & 64-bit monotonic ticks
 ****************************************************************************/
dg_datetime EXPORT dg_dt_from_unix(double unix_sec)
{
    double lin = DG_DT_UNIX_EPOCH_DAYS + (unix_sec / DG_DT_SECS_PER_DAY);
    return dg_linear_to_dt(lin);
}

double EXPORT dg_dt_to_unix(dg_datetime dt)
{
    return (dg_dt_to_linear(dt) - DG_DT_UNIX_EPOCH_DAYS) * DG_DT_SECS_PER_DAY;
}

dg_datetime EXPORT dg_dt_from_unix_ms(dg_dt_i64 unix_ms)
{
    double lin = DG_DT_UNIX_EPOCH_DAYS + ((double)unix_ms / DG_DT_MS_PER_DAY);
    return dg_linear_to_dt(lin);
}

dg_dt_i64 EXPORT dg_dt_to_unix_ms(dg_datetime dt)
{
    double ms = (dg_dt_to_linear(dt) - DG_DT_UNIX_EPOCH_DAYS) * DG_DT_MS_PER_DAY;
    return (dg_dt_i64)floor(ms + 0.5);
}

int EXPORT dg_dt_from_tm(const struct tm *tm_val, int ms, dg_datetime *out)
{
    int sec;

    if (tm_val == NULL || out == NULL) {
        return DG_DT_ERR_INVALID;
    }
    sec = (tm_val->tm_sec == 60) ? 59 : tm_val->tm_sec;
    return dg_dt_encode_datetime(tm_val->tm_year + 1900,
                                 tm_val->tm_mon + 1,
                                 tm_val->tm_mday,
                                 tm_val->tm_hour,
                                 tm_val->tm_min,
                                 sec,
                                 ms,
                                 out);
}

int EXPORT dg_dt_to_tm(dg_datetime dt, struct tm *out_tm)
{
    dg_dt_parts p;

    if (out_tm == NULL) {
        return DG_DT_ERR_INVALID;
    }
    dg_dt_decode(dt, &p);
    memset(out_tm, 0, sizeof(struct tm));
    out_tm->tm_year  = p.year - 1900;
    out_tm->tm_mon   = p.month - 1;
    out_tm->tm_mday  = p.day;
    out_tm->tm_hour  = p.hour;
    out_tm->tm_min   = p.minute;
    out_tm->tm_sec   = p.second;
    out_tm->tm_wday  = dg_dt_day_of_week(dt) - 1; /* 0=Sun..6=Sat */
    out_tm->tm_yday  = dg_dt_day_of_year(dt) - 1; /* 0..365 */
    out_tm->tm_isdst = -1;
    return DG_DT_OK;
}

dg_datetime EXPORT dg_dt_from_time_t(time_t t)
{
    return dg_dt_from_unix((double)t);
}

time_t EXPORT dg_dt_to_time_t(dg_datetime dt)
{
    double sec = dg_dt_to_unix(dt);
    return (time_t)floor(sec + 0.5);
}

dg_datetime EXPORT dg_dt_now_utc(void)
{
#if defined(_WIN32) || defined(_WIN64)
    SYSTEMTIME st;
    dg_datetime dt;
    GetSystemTime(&st);
    if (dg_dt_encode_datetime((int)st.wYear, (int)st.wMonth, (int)st.wDay,
                              (int)st.wHour, (int)st.wMinute, (int)st.wSecond,
                              (int)st.wMilliseconds, &dt) == DG_DT_OK) {
        return dt;
    }
    return 0.0;
#elif defined(CLOCK_REALTIME)
    struct timespec ts;
    if (clock_gettime(CLOCK_REALTIME, &ts) == 0) {
        return dg_dt_from_unix((double)ts.tv_sec + (double)ts.tv_nsec * 1.0e-9);
    }
    return dg_dt_from_unix((double)time(NULL));
#else
    return dg_dt_from_unix((double)time(NULL));
#endif
}

dg_datetime EXPORT dg_dt_now_local(void)
{
#if defined(_WIN32) || defined(_WIN64)
    SYSTEMTIME st;
    dg_datetime dt;
    GetLocalTime(&st);
    if (dg_dt_encode_datetime((int)st.wYear, (int)st.wMonth, (int)st.wDay,
                              (int)st.wHour, (int)st.wMinute, (int)st.wSecond,
                              (int)st.wMilliseconds, &dt) == DG_DT_OK) {
        return dt;
    }
    return 0.0;
#else
    time_t now_t;
    struct tm *lt;
    dg_datetime dt;
    now_t = time(NULL);
    lt = localtime(&now_t);
    if (lt != NULL && dg_dt_from_tm(lt, 0, &dt) == DG_DT_OK) {
        return dt;
    }
    return dg_dt_from_unix((double)now_t);
#endif
}

dg_datetime EXPORT dg_dt_today(void)
{
    return dg_dt_date_of(dg_dt_now_local());
}

dg_dt_u64 EXPORT dg_dt_tick_count64(void)
{
#if defined(_WIN32) || defined(_WIN64)
    LARGE_INTEGER freq;
    LARGE_INTEGER cnt;
    dg_dt_u64 f;
    dg_dt_u64 c;

    if (QueryPerformanceFrequency(&freq) && QueryPerformanceCounter(&cnt) &&
        freq.QuadPart > 0) {
        f = (dg_dt_u64)freq.QuadPart;
        c = (dg_dt_u64)cnt.QuadPart;
        /* Split quotient & remainder so c * 1000 never overflows 64-bit */
        return (c / f) * 1000 + ((c % f) * 1000) / f;
    }
    return (dg_dt_u64)GetTickCount();
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (dg_dt_u64)ts.tv_sec * 1000 + (dg_dt_u64)(ts.tv_nsec / 1000000L);
    }
    return (dg_dt_u64)(((double)clock() * 1000.0) / (double)CLOCKS_PER_SEC);
#else
    return (dg_dt_u64)(((double)clock() * 1000.0) / (double)CLOCKS_PER_SEC);
#endif
}

dg_dt_u64 EXPORT dg_dt_tick_us64(void)
{
#if defined(_WIN32) || defined(_WIN64)
    LARGE_INTEGER freq;
    LARGE_INTEGER cnt;
    dg_dt_u64 f;
    dg_dt_u64 c;

    if (QueryPerformanceFrequency(&freq) && QueryPerformanceCounter(&cnt) &&
        freq.QuadPart > 0) {
        f = (dg_dt_u64)freq.QuadPart;
        c = (dg_dt_u64)cnt.QuadPart;
        return (c / f) * 1000000 + ((c % f) * 1000000) / f;
    }
    return (dg_dt_u64)GetTickCount() * 1000;
#elif defined(CLOCK_MONOTONIC)
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) == 0) {
        return (dg_dt_u64)ts.tv_sec * 1000000 + (dg_dt_u64)(ts.tv_nsec / 1000L);
    }
    return (dg_dt_u64)(((double)clock() * 1000000.0) / (double)CLOCKS_PER_SEC);
#else
    return (dg_dt_u64)(((double)clock() * 1000000.0) / (double)CLOCKS_PER_SEC);
#endif
}

/****************************************************************************
 * Astronomical Julian Date (JD / MJD) & Old Style Julian Calendar
 ****************************************************************************/
double EXPORT dg_dt_to_julian_day(dg_datetime dt)
{
    return dg_dt_to_linear(dt) + DG_DT_JD_AT_EPOCH;
}

dg_datetime EXPORT dg_dt_from_julian_day(double jd)
{
    return dg_linear_to_dt(jd - DG_DT_JD_AT_EPOCH);
}

double EXPORT dg_dt_to_mjd(dg_datetime dt)
{
    return dg_dt_to_julian_day(dt) - DG_DT_MJD_OFFSET;
}

dg_datetime EXPORT dg_dt_from_mjd(double mjd)
{
    return dg_dt_from_julian_day(mjd + DG_DT_MJD_OFFSET);
}

int EXPORT dg_dt_encode_julian_cal(int year, int month, int day, dg_datetime *out)
{
    static const int k_days[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    int dim;
    dg_dt_i64 yy;
    dg_dt_i64 era;
    dg_dt_i64 yoe;
    dg_dt_i64 doy;
    dg_dt_i64 jdn;

    if (out == NULL || month < 1 || month > 12) {
        return DG_DT_ERR_INVALID;
    }
    dim = (month == 2 && dg_dt_is_leap_year_julian(year)) ? 29 : k_days[month - 1];
    if (day < 1 || day > dim) {
        return DG_DT_ERR_INVALID;
    }

    yy  = (dg_dt_i64)year - ((month <= 2) ? 1 : 0);
    era = ((yy >= 0) ? yy : (yy - 3)) / 4;
    yoe = yy - era * 4;
    doy = (153 * (month + ((month > 2) ? -3 : 9)) + 2) / 5 + day - 1;
    jdn = era * 1461 + yoe * 365 + doy + 1721118;

    *out = (dg_datetime)(jdn - DG_DT_JDN_EPOCH_I64);
    return DG_DT_OK;
}

void EXPORT dg_dt_decode_julian_cal(dg_datetime dt, int *year, int *month, int *day)
{
    dg_dt_i64 delphi_day;
    dg_dt_i64 jdn;
    dg_dt_i64 z;
    dg_dt_i64 era;
    dg_dt_i64 doe;
    dg_dt_i64 yoe;
    dg_dt_i64 yy;
    dg_dt_i64 doy;
    dg_dt_i64 mp;
    int d;
    int m;
    int y;

    dg_dt_split_day_ms(dt, &delphi_day, NULL);
    jdn = delphi_day + DG_DT_JDN_EPOCH_I64;
    z   = jdn - 1721118;
    era = ((z >= 0) ? z : (z - 1460)) / 1461;
    doe = z - era * 1461;
    yoe = (doe - doe / 1460) / 365;
    yy  = yoe + era * 4;
    doy = doe - 365 * yoe;
    mp  = (5 * doy + 2) / 153;
    d   = (int)(doy - (153 * mp + 2) / 5 + 1);
    m   = (int)(mp + ((mp < 10) ? 3 : -9));
    y   = (int)(yy + ((m <= 2) ? 1 : 0));

    if (year  != NULL) *year  = y;
    if (month != NULL) *month = m;
    if (day   != NULL) *day   = d;
}

/****************************************************************************
 * Day of week, ISO-8601 week, parts, boundaries, & comparisons
 ****************************************************************************/
int EXPORT dg_dt_day_of_week(dg_datetime dt)
{
    dg_dt_i64 delphi_day;
    /* 1899-12-30 (day 0) was Saturday (7 in Delphi 1=Sun..7=Sat) */
    dg_dt_split_day_ms(dt, &delphi_day, NULL);
    return dg_floor_mod(delphi_day + 6, 7) + 1;
}

int EXPORT dg_dt_iso_day_of_week(dg_datetime dt)
{
    dg_dt_i64 delphi_day;
    /* 1899-12-30 (day 0) was Saturday (6 in ISO 1=Mon..7=Sun) */
    dg_dt_split_day_ms(dt, &delphi_day, NULL);
    return dg_floor_mod(delphi_day + 5, 7) + 1;
}

int EXPORT dg_dt_day_of_year(dg_datetime dt)
{
    dg_dt_parts p;
    dg_dt_i64 d_cur;
    dg_dt_i64 d_jan1;

    dg_dt_decode(dt, &p);
    d_cur  = dg_greg_to_unix_days(p.year, p.month, p.day);
    d_jan1 = dg_greg_to_unix_days(p.year, 1, 1);
    return (int)(d_cur - d_jan1) + 1;
}

void EXPORT dg_dt_iso_week(dg_datetime dt, int *out_iso_year,
                           int *out_iso_week, int *out_iso_dow)
{
    dg_dt_i64 delphi_day;
    int dow;
    dg_dt_i64 thu_day;
    int iso_year;
    int thu_doy;
    dg_dt_i64 thu_unix;
    dg_dt_i64 jan1_unix;

    dg_dt_split_day_ms(dt, &delphi_day, NULL);
    dow = dg_floor_mod(delphi_day + 5, 7) + 1; /* 1=Mon..7=Sun */
    /* Thursday of this ISO week determines the ISO week-numbering year */
    thu_day  = delphi_day + (4 - dow);
    thu_unix = thu_day - DG_DT_UNIX_EPOCH_I64;
    dg_unix_days_to_greg(thu_unix, &iso_year, NULL, NULL);
    jan1_unix = dg_greg_to_unix_days(iso_year, 1, 1);
    thu_doy   = (int)(thu_unix - jan1_unix) + 1;

    if (out_iso_year != NULL) *out_iso_year = iso_year;
    if (out_iso_week != NULL) *out_iso_week = (thu_doy - 1) / 7 + 1;
    if (out_iso_dow  != NULL) *out_iso_dow  = dow;
}

dg_datetime EXPORT dg_dt_date_of(dg_datetime dt)
{
    dg_dt_i64 delphi_day;
    dg_dt_split_day_ms(dt, &delphi_day, NULL);
    return (dg_datetime)delphi_day;
}

dg_datetime EXPORT dg_dt_time_of(dg_datetime dt)
{
    int ms;
    dg_dt_split_day_ms(dt, NULL, &ms);
    return (double)ms / DG_DT_MS_PER_DAY;
}

dg_datetime EXPORT dg_dt_start_of_day(dg_datetime dt)
{
    return dg_dt_date_of(dt);
}

dg_datetime EXPORT dg_dt_end_of_day(dg_datetime dt)
{
    dg_dt_parts p;
    dg_datetime out;
    dg_dt_decode(dt, &p);
    (void)dg_dt_encode_datetime(p.year, p.month, p.day, 23, 59, 59, 999, &out);
    return out;
}

dg_datetime EXPORT dg_dt_start_of_month(dg_datetime dt)
{
    dg_dt_parts p;
    dg_datetime out;
    dg_dt_decode(dt, &p);
    (void)dg_dt_encode_date(p.year, p.month, 1, &out);
    return out;
}

dg_datetime EXPORT dg_dt_end_of_month(dg_datetime dt)
{
    dg_dt_parts p;
    dg_datetime out;
    dg_dt_decode(dt, &p);
    (void)dg_dt_encode_datetime(p.year, p.month, dg_dt_days_in_month(p.year, p.month),
                                23, 59, 59, 999, &out);
    return out;
}

dg_datetime EXPORT dg_dt_start_of_year(dg_datetime dt)
{
    dg_dt_parts p;
    dg_datetime out;
    dg_dt_decode(dt, &p);
    (void)dg_dt_encode_date(p.year, 1, 1, &out);
    return out;
}

dg_datetime EXPORT dg_dt_end_of_year(dg_datetime dt)
{
    dg_dt_parts p;
    dg_datetime out;
    dg_dt_decode(dt, &p);
    (void)dg_dt_encode_datetime(p.year, 12, 31, 23, 59, 59, 999, &out);
    return out;
}

int EXPORT dg_dt_compare(dg_datetime a, dg_datetime b)
{
    double diff_ms = (dg_dt_to_linear(a) - dg_dt_to_linear(b)) * DG_DT_MS_PER_DAY;
    if (fabs(diff_ms) < 0.5) {
        return 0;
    }
    return (diff_ms < 0.0) ? -1 : 1;
}

int EXPORT dg_dt_compare_date(dg_datetime a, dg_datetime b)
{
    dg_dt_i64 da;
    dg_dt_i64 db;
    dg_dt_split_day_ms(a, &da, NULL);
    dg_dt_split_day_ms(b, &db, NULL);
    if (da < db) return -1;
    if (da > db) return 1;
    return 0;
}

int EXPORT dg_dt_same_day(dg_datetime a, dg_datetime b)
{
    return (dg_dt_compare_date(a, b) == 0) ? 1 : 0;
}

/****************************************************************************
 * Calendar & elapsed arithmetic (Inc*)
 ****************************************************************************/
dg_datetime EXPORT dg_dt_inc_year(dg_datetime dt, int years)
{
    dg_dt_parts p;
    int ny;
    int dim;
    dg_datetime out;

    dg_dt_decode(dt, &p);
    ny  = p.year + years;
    dim = dg_dt_days_in_month(ny, p.month);
    if (p.day > dim) {
        p.day = dim;
    }
    (void)dg_dt_encode_datetime(ny, p.month, p.day,
                                p.hour, p.minute, p.second, p.millisecond, &out);
    return out;
}

dg_datetime EXPORT dg_dt_inc_month(dg_datetime dt, int months)
{
    dg_dt_parts p;
    dg_dt_i64 total_m;
    int ny;
    int nm;
    int dim;
    dg_datetime out;

    dg_dt_decode(dt, &p);
    total_m = (dg_dt_i64)p.year * 12 + (dg_dt_i64)(p.month - 1) + (dg_dt_i64)months;
    nm = dg_floor_mod(total_m, 12) + 1;
    ny = (int)((total_m - (dg_dt_i64)(nm - 1)) / 12);
    dim = dg_dt_days_in_month(ny, nm);
    if (p.day > dim) {
        p.day = dim;
    }
    (void)dg_dt_encode_datetime(ny, nm, p.day,
                                p.hour, p.minute, p.second, p.millisecond, &out);
    return out;
}

dg_datetime EXPORT dg_dt_inc_week(dg_datetime dt, dg_dt_i64 weeks)
{
    return dg_linear_to_dt(dg_dt_to_linear(dt) + (double)(weeks * 7));
}

dg_datetime EXPORT dg_dt_inc_day(dg_datetime dt, dg_dt_i64 days)
{
    return dg_linear_to_dt(dg_dt_to_linear(dt) + (double)days);
}

dg_datetime EXPORT dg_dt_inc_hour(dg_datetime dt, dg_dt_i64 hours)
{
    return dg_linear_to_dt(dg_dt_to_linear(dt) + ((double)hours / DG_DT_HOURS_PER_DAY));
}

dg_datetime EXPORT dg_dt_inc_minute(dg_datetime dt, dg_dt_i64 minutes)
{
    return dg_linear_to_dt(dg_dt_to_linear(dt) + ((double)minutes / DG_DT_MINS_PER_DAY));
}

dg_datetime EXPORT dg_dt_inc_second(dg_datetime dt, dg_dt_i64 seconds)
{
    return dg_linear_to_dt(dg_dt_to_linear(dt) + ((double)seconds / DG_DT_SECS_PER_DAY));
}

dg_datetime EXPORT dg_dt_inc_ms(dg_datetime dt, dg_dt_i64 ms)
{
    return dg_linear_to_dt(dg_dt_to_linear(dt) + ((double)ms / DG_DT_MS_PER_DAY));
}

dg_datetime EXPORT dg_dt_offset(dg_datetime dt, int years, int months, dg_dt_i64 days)
{
    dg_datetime res = dt;
    dg_dt_i64 total_months = (dg_dt_i64)years * 12 + (dg_dt_i64)months;

    if (total_months != 0) {
        dg_dt_parts p;
        dg_dt_i64 m_abs;
        int ny;
        int nm;
        int dim;

        dg_dt_decode(res, &p);
        m_abs = (dg_dt_i64)p.year * 12 + (dg_dt_i64)(p.month - 1) + total_months;
        nm = dg_floor_mod(m_abs, 12) + 1;
        ny = (int)((m_abs - (dg_dt_i64)(nm - 1)) / 12);
        dim = dg_dt_days_in_month(ny, nm);
        if (p.day > dim) {
            p.day = dim;
        }
        (void)dg_dt_encode_datetime(ny, nm, p.day,
                                    p.hour, p.minute, p.second, p.millisecond, &res);
    }

    if (days != 0) {
        res = dg_dt_inc_day(res, days);
    }
    return res;
}

dg_datetime EXPORT dg_dt_offset_full(dg_datetime dt, int years, int months,
                                     dg_dt_i64 days, dg_dt_i64 hours,
                                     dg_dt_i64 minutes, dg_dt_i64 seconds,
                                     dg_dt_i64 ms)
{
    dg_datetime res = dg_dt_offset(dt, years, months, days);
    double frac_days = ((double)hours   / DG_DT_HOURS_PER_DAY) +
                       ((double)minutes / DG_DT_MINS_PER_DAY)  +
                       ((double)seconds / DG_DT_SECS_PER_DAY)  +
                       ((double)ms      / DG_DT_MS_PER_DAY);
    if (frac_days != 0.0) {
        res = dg_linear_to_dt(dg_dt_to_linear(res) + frac_days);
    }
    return res;
}

dg_datetime EXPORT dg_dt_offset_days(dg_datetime dt, dg_dt_i64 days)
{
    return dg_dt_inc_day(dt, days);
}

dg_datetime EXPORT dg_dt_offset_months(dg_datetime dt, int months)
{
    return dg_dt_inc_month(dt, months);
}

dg_datetime EXPORT dg_dt_offset_years(dg_datetime dt, int years)
{
    return dg_dt_inc_year(dt, years);
}

dg_datetime EXPORT dg_dt_offset_now(int years, int months, dg_dt_i64 days)
{
    return dg_dt_offset(dg_dt_now_local(), years, months, days);
}

dg_datetime EXPORT dg_dt_offset_utc_now(int years, int months, dg_dt_i64 days)
{
    return dg_dt_offset(dg_dt_now_utc(), years, months, days);
}

/****************************************************************************
 * Intervals: Between, Span, To, Since, & Relative-to-Now
 ****************************************************************************/
static dg_dt_i64 dg_signed_ms_diff(dg_datetime from, dg_datetime to)
{
    double diff = (dg_dt_to_linear(to) - dg_dt_to_linear(from)) * DG_DT_MS_PER_DAY;
    return (dg_dt_i64)floor(diff + 0.5);
}

dg_dt_i64 EXPORT dg_dt_years_to(dg_datetime from, dg_datetime to)
{
    int cmp;
    dg_dt_parts pa;
    dg_dt_parts pb;
    int years;

    cmp = dg_dt_compare(from, to);
    if (cmp == 0) {
        return 0;
    }
    if (cmp > 0) {
        return -dg_dt_years_to(to, from);
    }

    dg_dt_decode(from, &pa);
    dg_dt_decode(to, &pb);
    years = pb.year - pa.year;
    if (years > 0 && dg_dt_compare(dg_dt_inc_year(from, years), to) > 0) {
        years--;
    }
    return (dg_dt_i64)years;
}

dg_dt_i64 EXPORT dg_dt_years_since(dg_datetime past, dg_datetime ref)
{
    return dg_dt_years_to(past, ref);
}

dg_dt_i64 EXPORT dg_dt_months_to(dg_datetime from, dg_datetime to)
{
    int cmp;
    dg_dt_parts pa;
    dg_dt_parts pb;
    int months;

    cmp = dg_dt_compare(from, to);
    if (cmp == 0) {
        return 0;
    }
    if (cmp > 0) {
        return -dg_dt_months_to(to, from);
    }

    dg_dt_decode(from, &pa);
    dg_dt_decode(to, &pb);
    months = (pb.year - pa.year) * 12 + (pb.month - pa.month);
    if (months > 0 && dg_dt_compare(dg_dt_inc_month(from, months), to) > 0) {
        months--;
    }
    return (dg_dt_i64)months;
}

dg_dt_i64 EXPORT dg_dt_months_since(dg_datetime past, dg_datetime ref)
{
    return dg_dt_months_to(past, ref);
}

dg_dt_i64 EXPORT dg_dt_days_to(dg_datetime from, dg_datetime to)
{
    dg_dt_i64 ms = dg_signed_ms_diff(from, to);
    return ms / DG_DT_MS_PER_DAY_I64;
}

dg_dt_i64 EXPORT dg_dt_days_since(dg_datetime past, dg_datetime ref)
{
    return dg_dt_days_to(past, ref);
}

dg_dt_i64 EXPORT dg_dt_ms_to(dg_datetime from, dg_datetime to)
{
    return dg_signed_ms_diff(from, to);
}

dg_dt_i64 EXPORT dg_dt_ms_since(dg_datetime past, dg_datetime ref)
{
    return dg_signed_ms_diff(past, ref);
}

dg_dt_i64 EXPORT dg_dt_years_between(dg_datetime a, dg_datetime b)
{
    dg_dt_i64 y = dg_dt_years_to(a, b);
    return (y < 0) ? -y : y;
}

dg_dt_i64 EXPORT dg_dt_months_between(dg_datetime a, dg_datetime b)
{
    dg_dt_i64 m = dg_dt_months_to(a, b);
    return (m < 0) ? -m : m;
}

dg_dt_i64 EXPORT dg_dt_ms_between(dg_datetime a, dg_datetime b)
{
    dg_dt_i64 ms = dg_signed_ms_diff(a, b);
    return (ms < 0) ? -ms : ms;
}

dg_dt_i64 EXPORT dg_dt_seconds_between(dg_datetime a, dg_datetime b)
{
    return dg_dt_ms_between(a, b) / 1000;
}

dg_dt_i64 EXPORT dg_dt_minutes_between(dg_datetime a, dg_datetime b)
{
    return dg_dt_ms_between(a, b) / 60000;
}

dg_dt_i64 EXPORT dg_dt_hours_between(dg_datetime a, dg_datetime b)
{
    return dg_dt_ms_between(a, b) / 3600000;
}

dg_dt_i64 EXPORT dg_dt_days_between(dg_datetime a, dg_datetime b)
{
    return dg_dt_ms_between(a, b) / DG_DT_MS_PER_DAY_I64;
}

dg_dt_i64 EXPORT dg_dt_weeks_between(dg_datetime a, dg_datetime b)
{
    return dg_dt_days_between(a, b) / 7;
}

double EXPORT dg_dt_day_span(dg_datetime a, dg_datetime b)
{
    return fabs(dg_dt_to_linear(a) - dg_dt_to_linear(b));
}

double EXPORT dg_dt_year_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) / DG_DT_APPROX_YEAR;
}

double EXPORT dg_dt_month_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) / DG_DT_APPROX_MONTH;
}

double EXPORT dg_dt_week_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) / 7.0;
}

double EXPORT dg_dt_hour_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) * DG_DT_HOURS_PER_DAY;
}

double EXPORT dg_dt_minute_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) * DG_DT_MINS_PER_DAY;
}

double EXPORT dg_dt_second_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) * DG_DT_SECS_PER_DAY;
}

double EXPORT dg_dt_ms_span(dg_datetime a, dg_datetime b)
{
    return dg_dt_day_span(a, b) * DG_DT_MS_PER_DAY;
}

dg_dt_i64 EXPORT dg_dt_days_to_now(dg_datetime target)
{
    return dg_dt_days_to(dg_dt_now_utc(), target);
}

dg_dt_i64 EXPORT dg_dt_days_since_now(dg_datetime past)
{
    return dg_dt_days_since(past, dg_dt_now_utc());
}

dg_dt_i64 EXPORT dg_dt_years_to_now(dg_datetime target)
{
    return dg_dt_years_to(dg_dt_now_utc(), target);
}

dg_dt_i64 EXPORT dg_dt_years_since_now(dg_datetime past)
{
    return dg_dt_years_since(past, dg_dt_now_utc());
}

/****************************************************************************
 * Easter (Western Gregorian & Eastern Orthodox) and Meeus Moon Phase
 ****************************************************************************/
dg_datetime EXPORT dg_dt_easter(int year)
{
    int a, b, c, d, e, f, g, h, i, k, l, m;
    int month, day;
    dg_datetime out;

    /* Anonymous Gregorian algorithm (Meeus/Jones/Butcher) */
    a = year % 19;
    if (a < 0) a += 19;
    b = year / 100;
    c = year % 100;
    d = b / 4;
    e = b % 4;
    f = (b + 8) / 25;
    g = (b - f + 1) / 3;
    h = (19 * a + b - d - g + 15) % 30;
    if (h < 0) h += 30;
    i = c / 4;
    k = c % 4;
    l = (32 + 2 * e + 2 * i - h - k) % 7;
    if (l < 0) l += 7;
    m = (a + 11 * h + 22 * l) / 451;
    month = (h + l - 7 * m + 114) / 31;
    day   = ((h + l - 7 * m + 114) % 31) + 1;

    (void)dg_dt_encode_date(year, month, day, &out);
    return out;
}

dg_datetime EXPORT dg_dt_easter_orthodox(int year)
{
    int a, b, c, d, e;
    int jmonth, jday;
    dg_datetime out;

    /* Meeus Julian Easter algorithm -> convert Julian date to Gregorian TDateTime */
    a = year % 4;  if (a < 0) a += 4;
    b = year % 7;  if (b < 0) b += 7;
    c = year % 19; if (c < 0) c += 19;
    d = (19 * c + 15) % 30;
    e = (2 * a + 4 * b - d + 34) % 7;
    if (e < 0) e += 7;
    jmonth = (d + e + 114) / 31;
    jday   = ((d + e + 114) % 31) + 1;

    (void)dg_dt_encode_julian_cal(year, jmonth, jday, &out);
    return out;
}

int EXPORT dg_dt_moon_phase(dg_datetime dt, dg_moon_info *out)
{
    double jd;
    double t;
    double t2;
    double d_deg;
    double m_deg;
    double mp_deg;
    double d_rad;
    double m_rad;
    double mp_rad;
    double elong_deg;
    double phase_angle;
    double phase;
    int pid;

    if (out == NULL) {
        return DG_DT_ERR_INVALID;
    }

    jd = dg_dt_to_julian_day(dt);
    t  = (jd - 2451545.0) / 36525.0; /* Julian centuries from J2000.0 */
    t2 = t * t;

    /* Jean Meeus, Astronomical Algorithms (2nd ed.), Ch. 47 & 48 */
    d_deg  = dg_norm_deg(297.8501921 + 445267.1114034 * t - 0.0018819 * t2);
    m_deg  = dg_norm_deg(357.5291092 +  35999.0502909 * t - 0.0001536 * t2);
    mp_deg = dg_norm_deg(134.9633964 + 477198.8675055 * t + 0.0087414 * t2);

    d_rad  = d_deg  * DG_DT_DEG2RAD;
    m_rad  = m_deg  * DG_DT_DEG2RAD;
    mp_rad = mp_deg * DG_DT_DEG2RAD;

    /* True elongation including major lunar/solar anomalies */
    elong_deg = d_deg
                + 6.289 * sin(mp_rad)
                - 2.100 * sin(m_rad)
                + 1.274 * sin(2.0 * d_rad - mp_rad)
                + 0.658 * sin(2.0 * d_rad)
                + 0.214 * sin(2.0 * mp_rad)
                + 0.110 * sin(d_rad);
    elong_deg = dg_norm_deg(elong_deg);

    phase_angle = 180.0 - elong_deg;
    if (phase_angle < 0.0) {
        phase_angle = -phase_angle;
    }
    if (phase_angle > 180.0) {
        phase_angle = 360.0 - phase_angle;
    }

    phase = elong_deg / 360.0;
    if (phase >= 1.0) {
        phase -= 1.0;
    }

    out->phase        = phase;
    out->illumination = 0.5 * (1.0 + cos(phase_angle * DG_DT_DEG2RAD));
    out->age_days     = phase * DG_DT_SYNODIC_MONTH;
    out->phase_angle  = phase_angle;

    /* Map [0, 1) into 8 equal octants centered on New/Q1/Full/Q3 */
    pid = (int)floor(phase * 8.0 + 0.5) & 7;
    out->phase_id = pid;
    return DG_DT_OK;
}

const char EXPORT *dg_dt_moon_phase_name(int phase_id)
{
    switch (phase_id) {
        case DG_MOON_NEW:             return "New Moon";
        case DG_MOON_WAXING_CRESCENT: return "Waxing Crescent";
        case DG_MOON_FIRST_QUARTER:   return "First Quarter";
        case DG_MOON_WAXING_GIBBOUS:  return "Waxing Gibbous";
        case DG_MOON_FULL:            return "Full Moon";
        case DG_MOON_WANING_GIBBOUS:  return "Waning Gibbous";
        case DG_MOON_LAST_QUARTER:    return "Last Quarter";
        case DG_MOON_WANING_CRESCENT: return "Waning Crescent";
        default:                      return "Unknown";
    }
}

/****************************************************************************
 * Zero-allocation ISO-8601 Formatting & Parsing
 ****************************************************************************/
size_t EXPORT dg_dt_format_iso(dg_datetime dt, char *buf, size_t cap, int include_ms)
{
    dg_dt_parts p;
    char tmp[64];
    int n;

    if (buf == NULL || cap == 0) {
        return 0;
    }
    dg_dt_decode(dt, &p);

    if (include_ms) {
        n = sprintf(tmp, "%04d-%02d-%02dT%02d:%02d:%02d.%03d",
                    p.year, p.month, p.day,
                    p.hour, p.minute, p.second, p.millisecond);
    } else {
        n = sprintf(tmp, "%04d-%02d-%02dT%02d:%02d:%02d",
                    p.year, p.month, p.day,
                    p.hour, p.minute, p.second);
    }

    if (n < 0 || (size_t)n >= cap) {
        buf[0] = '\0';
        return 0;
    }
    memcpy(buf, tmp, (size_t)n + 1);
    return (size_t)n;
}

static int dg_parse_ndigits(const char *s, int n, int *out)
{
    int i;
    int val = 0;

    for (i = 0; i < n; i++) {
        if (s[i] < '0' || s[i] > '9') {
            return 0;
        }
        val = val * 10 + (s[i] - '0');
    }
    *out = val;
    return 1;
}

int EXPORT dg_dt_parse_iso(const char *str, dg_datetime *out)
{
    const char *p;
    int neg_year = 0;
    int y = 0, m = 0, d = 0;
    int hh = 0, mm = 0, ss = 0, ms = 0;

    if (str == NULL || out == NULL) {
        return DG_DT_ERR_INVALID;
    }

    p = str;
    if (*p == '-') {
        neg_year = 1;
        p++;
    }
    if (!dg_parse_ndigits(p, 4, &y) || p[4] != '-') {
        return DG_DT_ERR_INVALID;
    }
    if (neg_year) {
        y = -y;
    }
    p += 5;

    if (!dg_parse_ndigits(p, 2, &m) || p[2] != '-') {
        return DG_DT_ERR_INVALID;
    }
    p += 3;

    if (!dg_parse_ndigits(p, 2, &d)) {
        return DG_DT_ERR_INVALID;
    }
    p += 2;

    if (*p == 'T' || *p == 't' || *p == ' ') {
        p++;
        if (!dg_parse_ndigits(p, 2, &hh) || p[2] != ':') {
            return DG_DT_ERR_INVALID;
        }
        p += 3;
        if (!dg_parse_ndigits(p, 2, &mm)) {
            return DG_DT_ERR_INVALID;
        }
        p += 2;
        if (*p == ':') {
            p++;
            if (!dg_parse_ndigits(p, 2, &ss)) {
                return DG_DT_ERR_INVALID;
            }
            p += 2;
            if (*p == '.') {
                int mult = 100;
                p++;
                if (*p < '0' || *p > '9') {
                    return DG_DT_ERR_INVALID;
                }
                while (*p >= '0' && *p <= '9') {
                    if (mult > 0) {
                        ms += (*p - '0') * mult;
                        mult /= 10;
                    }
                    p++;
                }
            }
        }
    }

    if (*p == 'Z' || *p == 'z') {
        p++;
    }
    if (*p != '\0') {
        return DG_DT_ERR_INVALID;
    }

    return dg_dt_encode_datetime(y, m, d, hh, mm, ss, ms, out);
}
