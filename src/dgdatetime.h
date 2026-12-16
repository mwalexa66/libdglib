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
 * @file dgdatetime.h
 * @brief Portable strict ANSI C89 Delphi-compatible @c TDateTime date, time,
 *        calendar, and astronomical toolkit.
 *
 * Implements Delphi / OLE Automation @c TDateTime (@c double):
 *  - Epoch @c 0.0 is **1899-12-30 00:00:00.000**.
 *  - The integer part counts whole days relative to the epoch; the absolute
 *    fractional part represents time of day in @c [0.0, 1.0).
 *  - Negative @c TDateTime values (dates prior to 1899-12-30) faithfully
 *    follow Delphi's signed-integer / unsigned-fraction convention (e.g.
 *    @c -1.25 is 1899-12-29 06:00:00), and all comparison, arithmetic, span,
 *    Unix, and Julian routines linearize seamlessly across the 1899 epoch.
 *
 * Includes:
 *  - Encode/decode, validation, leap years, days-in-month/year, day-of-week,
 *    ISO-8601 week numbering, and day/month/year boundary helpers.
 *  - Unix timestamp (seconds & milliseconds) and current UTC/local clock.
 *  - Astronomical Julian Date (JD), Modified Julian Date (MJD), and historical
 *    Old Style Julian calendar encode/decode.
 *  - Western Gregorian Easter (Meeus/Jones/Butcher) and Eastern Orthodox Easter.
 *  - Meeus lunar phase calculation (phase cycle, age in days, illumination,
 *    and 8 named lunar phases).
 *  - Exact calendar & elapsed intervals: @c *_between, @c *_span, @c *_to,
 *    @c *_since, @c *_to_now, @c *_since_now, and @c dg_dt_inc_* arithmetic.
 *  - Zero-allocation ISO-8601 formatting and parsing.
 */

#ifndef DGDATETIME_H
#define DGDATETIME_H

#include "libdglib.h"
#include <stddef.h>
#include <limits.h>
#include <time.h>

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

#ifndef EXPORT
#  define EXPORT
#endif

/**
 * @brief Delphi-compatible @c TDateTime representation (days since 1899-12-30).
 */
typedef double dg_datetime;

/**
 * @brief Portable signed & unsigned 64-bit integer types for spans and 64-bit ticks.
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef int64_t  dg_dt_i64; /**< Signed 64-bit integer. */
typedef uint64_t dg_dt_u64; /**< Unsigned 64-bit integer (64-bit tick counters). */
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef signed   __int64 dg_dt_i64; /**< Signed 64-bit integer. */
typedef unsigned __int64 dg_dt_u64; /**< Unsigned 64-bit integer. */
#elif defined(ULONG_MAX) && (ULONG_MAX > 0xFFFFFFFFUL)
typedef long          dg_dt_i64; /**< Signed 64-bit integer (LP64). */
typedef unsigned long dg_dt_u64; /**< Unsigned 64-bit integer (LP64). */
#elif defined(__GNUC__)
__extension__ typedef long long          dg_dt_i64; /**< Signed 64-bit integer (GCC). */
__extension__ typedef unsigned long long dg_dt_u64; /**< Unsigned 64-bit integer (GCC). */
#else
typedef long          dg_dt_i64; /**< Fallback signed integer. */
typedef unsigned long dg_dt_u64; /**< Fallback unsigned integer. */
#endif

/**
 * @defgroup dgdt_constants Date/Time Constants & Lunar Phase Codes
 * @{
 */
#define DG_DT_HOURS_PER_DAY     24.0          /**< Hours per day (24). */
#define DG_DT_MINS_PER_DAY      1440.0        /**< Minutes per day (1,440). */
#define DG_DT_SECS_PER_DAY      86400.0       /**< Seconds per day (86,400). */
#define DG_DT_MS_PER_DAY        86400000.0    /**< Milliseconds per day (86,400,000). */
#define DG_DT_UNIX_EPOCH_DAYS   25569.0       /**< 1970-01-01 00:00:00 in TDateTime. */
#define DG_DT_JD_AT_EPOCH       2415018.5     /**< Julian Date of 1899-12-30 00:00:00 UT. */
#define DG_DT_MJD_OFFSET        2400000.5     /**< JD - MJD constant. */
#define DG_DT_SYNODIC_MONTH     29.530588853  /**< Mean synodic lunar month in days. */

#define DG_DT_OK                 0            /**< Operation succeeded. */
#define DG_DT_ERR_INVALID       -1            /**< Invalid date/time component or NULL pointer. */

/* 8 principal lunar phases returned in dg_moon_info.phase_id */
#define DG_MOON_NEW              0 /**< New Moon. */
#define DG_MOON_WAXING_CRESCENT  1 /**< Waxing Crescent. */
#define DG_MOON_FIRST_QUARTER    2 /**< First Quarter. */
#define DG_MOON_WAXING_GIBBOUS   3 /**< Waxing Gibbous. */
#define DG_MOON_FULL             4 /**< Full Moon. */
#define DG_MOON_WANING_GIBBOUS   5 /**< Waning Gibbous. */
#define DG_MOON_LAST_QUARTER     6 /**< Last Quarter. */
#define DG_MOON_WANING_CRESCENT  7 /**< Waning Crescent. */
/** @} */

/**
 * @struct dg_dt_parts
 * @brief Broken-down Gregorian calendar date and time components.
 */
typedef struct dg_dt_parts {
    int year;        /**< Astronomical Gregorian year (e.g. 2026; 0 = 1 BCE). */
    int month;       /**< Month of year (1..12). */
    int day;         /**< Day of month (1..31). */
    int hour;        /**< Hour of day (0..23). */
    int minute;      /**< Minute of hour (0..59). */
    int second;      /**< Second of minute (0..59). */
    int millisecond; /**< Millisecond of second (0..999). */
} dg_dt_parts;

/**
 * @struct dg_moon_info
 * @brief Lunar phase parameters computed via Jean Meeus's algorithms.
 */
typedef struct dg_moon_info {
    double phase;        /**< Normalized lunation cycle in [0.0, 1.0): 0=New, 0.5=Full. */
    double illumination; /**< Illuminated fraction of lunar disk in [0.0, 1.0]. */
    double age_days;     /**< Approximate lunar age in days since New Moon [0, 29.53). */
    double phase_angle;  /**< Geocentric phase angle in degrees [0, 180]. */
    int    phase_id;     /**< One of DG_MOON_NEW .. DG_MOON_WANING_CRESCENT. */
} dg_moon_info;

#ifdef __cplusplus
extern "C" {
#endif

/* =========================================================================
 * Validation, leap years, calendar properties, & encode/decode
 * ========================================================================= */

/**
 * @brief Test whether @p year is a leap year in the Gregorian calendar.
 * @param year Gregorian year.
 * @return @c 1 if leap year, @c 0 otherwise.
 */
int EXPORT dg_dt_is_leap_year(int year);

/**
 * @brief Test whether @p year is a leap year in the Old Style Julian calendar.
 * @param year Julian calendar year.
 * @return @c 1 if leap year, @c 0 otherwise.
 */
int EXPORT dg_dt_is_leap_year_julian(int year);

/**
 * @brief Return the number of days in @p month (1..12) of Gregorian @p year.
 * @param year  Gregorian year.
 * @param month Month (1..12).
 * @return Days in month (28..31), or @c 0 if @p month is out of range.
 */
int EXPORT dg_dt_days_in_month(int year, int month);

/**
 * @brief Return the number of days in Gregorian @p year (365 or 366).
 * @param year Gregorian year.
 * @return @c 366 if leap year, @c 365 otherwise.
 */
int EXPORT dg_dt_days_in_year(int year);

/**
 * @brief Check whether (@p year, @p month, @p day) is a valid Gregorian date.
 * @return @c 1 if valid, @c 0 otherwise.
 */
int EXPORT dg_dt_is_valid_date(int year, int month, int day);

/**
 * @brief Check whether (@p hour, @p min, @p sec, @p ms) is a valid time of day.
 * @return @c 1 if valid, @c 0 otherwise.
 */
int EXPORT dg_dt_is_valid_time(int hour, int minute, int second, int ms);

/**
 * @brief Check whether all Gregorian date and time fields are valid.
 * @return @c 1 if valid, @c 0 otherwise.
 */
int EXPORT dg_dt_is_valid_datetime(int year, int month, int day,
                                   int hour, int minute, int second, int ms);

/**
 * @brief Encode a Gregorian date into a Delphi ::dg_datetime (00:00:00.000).
 * @param year  Gregorian year.
 * @param month Month (1..12).
 * @param day   Day of month (1..31).
 * @param out   Receives encoded ::dg_datetime (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_encode_date(int year, int month, int day, dg_datetime *out);

/**
 * @brief Encode a time of day into a fractional Delphi ::dg_datetime in [0, 1).
 * @param hour   Hour (0..23).
 * @param minute Minute (0..59).
 * @param second Second (0..59).
 * @param ms     Millisecond (0..999).
 * @param out    Receives encoded time fraction (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_encode_time(int hour, int minute, int second, int ms,
                             dg_datetime *out);

/**
 * @brief Encode a full Gregorian date and time into a Delphi ::dg_datetime.
 *
 * Correctly encodes dates before 1899-12-30 using Delphi's negative-date
 * convention (e.g. 1899-12-29 06:00:00 -> @c -1.25).
 *
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_encode_datetime(int year, int month, int day,
                                 int hour, int minute, int second, int ms,
                                 dg_datetime *out);

/**
 * @brief Decode a Delphi ::dg_datetime into its Gregorian year, month, and day.
 * @param dt    Input ::dg_datetime.
 * @param year  Optional output year.
 * @param month Optional output month (1..12).
 * @param day   Optional output day (1..31).
 */
void EXPORT dg_dt_decode_date(dg_datetime dt, int *year, int *month, int *day);

/**
 * @brief Decode the time-of-day portion of a Delphi ::dg_datetime.
 * @param dt     Input ::dg_datetime.
 * @param hour   Optional output hour (0..23).
 * @param minute Optional output minute (0..59).
 * @param second Optional output second (0..59).
 * @param ms     Optional output millisecond (0..999).
 */
void EXPORT dg_dt_decode_time(dg_datetime dt, int *hour, int *minute,
                              int *second, int *ms);

/**
 * @brief Decode all Gregorian date and time fields of @p dt into ::dg_dt_parts.
 *
 * Handles millisecond rounding carry (e.g. 23:59:59.9999 -> next day 00:00:00.000).
 *
 * @param dt  Input ::dg_datetime.
 * @param out Output ::dg_dt_parts struct (no-op if NULL).
 */
void EXPORT dg_dt_decode(dg_datetime dt, dg_dt_parts *out);

/* =========================================================================
 * Current clock, Unix timestamps, & Julian calendars
 * ========================================================================= */

/**
 * @brief Return the current system UTC date and time as a ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_now_utc(void);

/**
 * @brief Return the current local system date and time as a ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_now_local(void);

/**
 * @brief Return today's local date at 00:00:00.000.
 */
dg_datetime EXPORT dg_dt_today(void);

/**
 * @brief Convert a Unix timestamp (seconds since 1970-01-01 UT) to ::dg_datetime.
 * @param unix_sec Unix time in seconds (fractional seconds preserved).
 * @return Corresponding Delphi ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_from_unix(double unix_sec);

/**
 * @brief Convert a ::dg_datetime to a Unix timestamp in seconds (fractional preserved).
 * @param dt Input ::dg_datetime (assumed UTC).
 * @return Seconds relative to 1970-01-01 00:00:00 UT.
 */
double EXPORT dg_dt_to_unix(dg_datetime dt);

/**
 * @brief Convert a Unix timestamp in milliseconds to ::dg_datetime.
 * @param unix_ms Milliseconds since 1970-01-01 00:00:00 UT.
 * @return Corresponding Delphi ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_from_unix_ms(dg_dt_i64 unix_ms);

/**
 * @brief Convert a ::dg_datetime to a Unix timestamp in whole milliseconds (rounded).
 * @param dt Input ::dg_datetime (assumed UTC).
 * @return Milliseconds relative to 1970-01-01 00:00:00 UT.
 */
dg_dt_i64 EXPORT dg_dt_to_unix_ms(dg_datetime dt);

/* =========================================================================
 * Standard C <time.h> struct tm / time_t & 64-bit monotonic tick count
 * ========================================================================= */

/**
 * @brief Convert a standard C @c struct @c tm (plus optional milliseconds) to ::dg_datetime.
 *
 * Expects standard C conventions (@c tm_year = years since 1900, @c tm_mon = 0..11,
 * @c tm_mday = 1..31, @c tm_hour = 0..23, @c tm_min = 0..59, @c tm_sec = 0..59;
 * leap second @c tm_sec == 60 is clamped to 59).
 *
 * @param tm_val Source @c struct @c tm pointer (must not be NULL).
 * @param ms     Milliseconds in 0..999.
 * @param out    Receives encoded ::dg_datetime (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_from_tm(const struct tm *tm_val, int ms, dg_datetime *out);

/**
 * @brief Convert a ::dg_datetime into a standard C @c struct @c tm.
 *
 * Populates @c tm_year, @c tm_mon (0..11), @c tm_mday (1..31), @c tm_hour,
 * @c tm_min, @c tm_sec, @c tm_wday (0=Sun..6=Sat), @c tm_yday (0..365), and
 * sets @c tm_isdst = -1.
 *
 * @param dt     Input ::dg_datetime.
 * @param out_tm Destination @c struct @c tm pointer (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_to_tm(dg_datetime dt, struct tm *out_tm);

/**
 * @brief Convert a standard C @c time_t (UTC seconds since 1970-01-01) to ::dg_datetime.
 * @param t Standard C @c time_t value.
 * @return Corresponding UTC ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_from_time_t(time_t t);

/**
 * @brief Convert a UTC ::dg_datetime to a standard C @c time_t (rounded to nearest second).
 * @param dt Input UTC ::dg_datetime.
 * @return Corresponding @c time_t value.
 */
time_t EXPORT dg_dt_to_time_t(dg_datetime dt);

/**
 * @brief Return a monotonic 64-bit tick count in milliseconds.
 *
 * Never wraps at 49.7 days and is unaffected by system wall-clock adjustments:
 *  - Windows (@c _WIN32 / @c _WIN64): @c QueryPerformanceCounter() (overflow-safe).
 *  - POSIX (Linux / macOS / BSD): @c clock_gettime(CLOCK_MONOTONIC).
 *  - Fallback: ANSI C @c clock().
 *
 * @return Monotonic elapsed milliseconds as unsigned 64-bit integer.
 */
dg_dt_u64 EXPORT dg_dt_tick_count64(void);

/**
 * @brief Return a monotonic 64-bit tick count in microseconds (high-resolution).
 *
 * Uses @c QueryPerformanceCounter() on Windows and @c clock_gettime(CLOCK_MONOTONIC)
 * on POSIX. Ideal for profiling and sub-millisecond timing.
 *
 * @return Monotonic elapsed microseconds as unsigned 64-bit integer.
 */
dg_dt_u64 EXPORT dg_dt_tick_us64(void);

/**
 * @brief Convert a ::dg_datetime to an astronomical Julian Date (JD, noon-based).
 * @param dt Input ::dg_datetime (UT).
 * @return Julian Date (e.g. 2000-01-01 12:00:00 UT -> 2451545.0).
 */
double EXPORT dg_dt_to_julian_day(dg_datetime dt);

/**
 * @brief Convert an astronomical Julian Date (JD) to ::dg_datetime.
 * @param jd Julian Date.
 * @return Corresponding Delphi ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_from_julian_day(double jd);

/**
 * @brief Convert a ::dg_datetime to a Modified Julian Date (MJD = JD - 2400000.5).
 */
double EXPORT dg_dt_to_mjd(dg_datetime dt);

/**
 * @brief Convert a Modified Julian Date (MJD) to ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_from_mjd(double mjd);

/**
 * @brief Encode an Old Style Julian calendar date into a Gregorian ::dg_datetime.
 *
 * For example, Julian 1582-10-05 encodes to the same instant as Gregorian 1582-10-15.
 *
 * @param year  Julian calendar year.
 * @param month Julian month (1..12).
 * @param day   Julian day (1..31).
 * @param out   Receives corresponding ::dg_datetime (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_encode_julian_cal(int year, int month, int day, dg_datetime *out);

/**
 * @brief Decode a ::dg_datetime into its Old Style Julian calendar year, month, and day.
 *
 * @param dt    Input ::dg_datetime.
 * @param year  Optional output Julian year.
 * @param month Optional output Julian month (1..12).
 * @param day   Optional output Julian day (1..31).
 */
void EXPORT dg_dt_decode_julian_cal(dg_datetime dt, int *year, int *month, int *day);

/* =========================================================================
 * Day-of-week, ISO-8601 weeks, parts, boundaries, & comparisons
 * ========================================================================= */

/**
 * @brief Return day of week using Delphi's @c DayOfWeek convention (1=Sunday..7=Saturday).
 */
int EXPORT dg_dt_day_of_week(dg_datetime dt);

/**
 * @brief Return ISO-8601 day of week / Delphi @c DayOfTheWeek (1=Monday..7=Sunday).
 */
int EXPORT dg_dt_iso_day_of_week(dg_datetime dt);

/**
 * @brief Return the 1-based day of the year (1..366).
 */
int EXPORT dg_dt_day_of_year(dg_datetime dt);

/**
 * @brief Compute the ISO-8601 week-numbering year, week (1..53), and weekday (1..7).
 *
 * @param dt           Input ::dg_datetime.
 * @param out_iso_year Optional ISO week-numbering year.
 * @param out_iso_week Optional ISO week number (1..53).
 * @param out_iso_dow  Optional ISO day of week (1=Mon..7=Sun).
 */
void EXPORT dg_dt_iso_week(dg_datetime dt, int *out_iso_year,
                           int *out_iso_week, int *out_iso_dow);

/**
 * @brief Extract the date portion of @p dt (time cleared to 00:00:00.000).
 */
dg_datetime EXPORT dg_dt_date_of(dg_datetime dt);

/**
 * @brief Extract the non-negative time-of-day fraction of @p dt in [0.0, 1.0).
 */
dg_datetime EXPORT dg_dt_time_of(dg_datetime dt);

/**
 * @brief Return the start of the day containing @p dt (00:00:00.000).
 */
dg_datetime EXPORT dg_dt_start_of_day(dg_datetime dt);

/**
 * @brief Return the end of the day containing @p dt (23:59:59.999).
 */
dg_datetime EXPORT dg_dt_end_of_day(dg_datetime dt);

/**
 * @brief Return the first instant of @p dt's month (day 1, 00:00:00.000).
 */
dg_datetime EXPORT dg_dt_start_of_month(dg_datetime dt);

/**
 * @brief Return the last instant of @p dt's month (last day, 23:59:59.999).
 */
dg_datetime EXPORT dg_dt_end_of_month(dg_datetime dt);

/**
 * @brief Return the first instant of @p dt's year (Jan 1, 00:00:00.000).
 */
dg_datetime EXPORT dg_dt_start_of_year(dg_datetime dt);

/**
 * @brief Return the last instant of @p dt's year (Dec 31, 23:59:59.999).
 */
dg_datetime EXPORT dg_dt_end_of_year(dg_datetime dt);

/**
 * @brief Chronologically compare two ::dg_datetime values (safe for pre-1899 negative dates).
 * @return @c -1 if @p a < @p b, @c 0 if equal (within 0.5 ms), @c +1 if @p a > @p b.
 */
int EXPORT dg_dt_compare(dg_datetime a, dg_datetime b);

/**
 * @brief Compare only the calendar dates of @p a and @p b (ignoring time of day).
 * @return @c -1 if date(a) < date(b), @c 0 if same day, @c +1 if date(a) > date(b).
 */
int EXPORT dg_dt_compare_date(dg_datetime a, dg_datetime b);

/**
 * @brief Test whether @p a and @p b fall on the same Gregorian calendar day.
 * @return @c 1 if same calendar day, @c 0 otherwise.
 */
int EXPORT dg_dt_same_day(dg_datetime a, dg_datetime b);

/* =========================================================================
 * Calendar & elapsed arithmetic (Inc*)
 * ========================================================================= */

/** @brief Add signed @p years to @p dt (clamps Feb 29 -> Feb 28 on non-leap years). */
dg_datetime EXPORT dg_dt_inc_year(dg_datetime dt, int years);

/** @brief Add signed @p months to @p dt (clamps end-of-month day to target month length). */
dg_datetime EXPORT dg_dt_inc_month(dg_datetime dt, int months);

/** @brief Add signed @p weeks to @p dt. */
dg_datetime EXPORT dg_dt_inc_week(dg_datetime dt, dg_dt_i64 weeks);

/** @brief Add signed @p days to @p dt (linearized cleanly across 1899-12-30). */
dg_datetime EXPORT dg_dt_inc_day(dg_datetime dt, dg_dt_i64 days);

/** @brief Add signed @p hours to @p dt. */
dg_datetime EXPORT dg_dt_inc_hour(dg_datetime dt, dg_dt_i64 hours);

/** @brief Add signed @p minutes to @p dt. */
dg_datetime EXPORT dg_dt_inc_minute(dg_datetime dt, dg_dt_i64 minutes);

/** @brief Add signed @p seconds to @p dt. */
dg_datetime EXPORT dg_dt_inc_second(dg_datetime dt, dg_dt_i64 seconds);

/** @brief Add signed @p ms milliseconds to @p dt. */
dg_datetime EXPORT dg_dt_inc_ms(dg_datetime dt, dg_dt_i64 ms);

/**
 * @brief Compute a date/time offset from @p dt by signed @p years, @p months, and @p days.
 *
 * Positive values offset forward in time; negative values offset backward
 * (for example, @c dg_dt_offset(dec1, 0, 0, 90) advances ~3 months to March,
 * while @c dg_dt_offset(dec1, 0, 0, -90) steps backward ~3 months to September).
 *
 * Applies calendar @p years and @p months together first (clamping end-of-month
 * days cleanly across leap years), then adds exact signed @p days while
 * preserving the time-of-day fraction cleanly across the 1899-12-30 epoch.
 *
 * @param dt     Reference ::dg_datetime.
 * @param years  Signed calendar year offset (may be negative, zero, or positive).
 * @param months Signed calendar month offset (may be negative, zero, or positive).
 * @param days   Signed day offset (may be negative, zero, or positive).
 * @return Offset ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset(dg_datetime dt, int years, int months, dg_dt_i64 days);

/**
 * @brief Compute a full signed date & time offset from @p dt in one call.
 *
 * Applies calendar @p years and @p months first, then signed @p days,
 * @p hours, @p minutes, @p seconds, and @p ms milliseconds.
 *
 * @param dt      Reference ::dg_datetime.
 * @param years   Signed calendar year offset.
 * @param months  Signed calendar month offset.
 * @param days    Signed day offset.
 * @param hours   Signed hour offset.
 * @param minutes Signed minute offset.
 * @param seconds Signed second offset.
 * @param ms      Signed millisecond offset.
 * @return Offset ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset_full(dg_datetime dt, int years, int months,
                                     dg_dt_i64 days, dg_dt_i64 hours,
                                     dg_dt_i64 minutes, dg_dt_i64 seconds,
                                     dg_dt_i64 ms);

/**
 * @brief Offset @p dt forward (> 0) or backward (< 0) by @p days days.
 * @param dt   Reference ::dg_datetime.
 * @param days Signed number of days (e.g. @c +90 or @c -90).
 * @return Offset ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset_days(dg_datetime dt, dg_dt_i64 days);

/**
 * @brief Offset @p dt forward (> 0) or backward (< 0) by @p months calendar months.
 * @param dt     Reference ::dg_datetime.
 * @param months Signed number of months (clamps end-of-month days).
 * @return Offset ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset_months(dg_datetime dt, int months);

/**
 * @brief Offset @p dt forward (> 0) or backward (< 0) by @p years calendar years.
 * @param dt    Reference ::dg_datetime.
 * @param years Signed number of years (clamps Feb 29 -> Feb 28 on non-leap years).
 * @return Offset ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset_years(dg_datetime dt, int years);

/**
 * @brief Compute a signed date offset relative to the current local clock.
 * @param years  Signed calendar year offset.
 * @param months Signed calendar month offset.
 * @param days   Signed day offset.
 * @return Offset local ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset_now(int years, int months, dg_dt_i64 days);

/**
 * @brief Compute a signed date offset relative to the current UTC clock.
 * @param years  Signed calendar year offset.
 * @param months Signed calendar month offset.
 * @param days   Signed day offset.
 * @return Offset UTC ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_offset_utc_now(int years, int months, dg_dt_i64 days);

/* =========================================================================
 * Intervals: Between (absolute), Span (fractional), To & Since (signed)
 * ========================================================================= */

/** @brief Exact whole calendar years between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_years_between(dg_datetime a, dg_datetime b);

/** @brief Exact whole calendar months between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_months_between(dg_datetime a, dg_datetime b);

/** @brief Whole weeks between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_weeks_between(dg_datetime a, dg_datetime b);

/** @brief Whole 24-hour days between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_days_between(dg_datetime a, dg_datetime b);

/** @brief Whole hours between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_hours_between(dg_datetime a, dg_datetime b);

/** @brief Whole minutes between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_minutes_between(dg_datetime a, dg_datetime b);

/** @brief Whole seconds between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_seconds_between(dg_datetime a, dg_datetime b);

/** @brief Whole milliseconds between @p a and @p b (non-negative). */
dg_dt_i64 EXPORT dg_dt_ms_between(dg_datetime a, dg_datetime b);

/** @brief Fractional approximate years between @p a and @p b (non-negative). */
double EXPORT dg_dt_year_span(dg_datetime a, dg_datetime b);

/** @brief Fractional approximate months between @p a and @p b (non-negative). */
double EXPORT dg_dt_month_span(dg_datetime a, dg_datetime b);

/** @brief Fractional weeks between @p a and @p b (non-negative). */
double EXPORT dg_dt_week_span(dg_datetime a, dg_datetime b);

/** @brief Fractional days between @p a and @p b (non-negative). */
double EXPORT dg_dt_day_span(dg_datetime a, dg_datetime b);

/** @brief Fractional hours between @p a and @p b (non-negative). */
double EXPORT dg_dt_hour_span(dg_datetime a, dg_datetime b);

/** @brief Fractional minutes between @p a and @p b (non-negative). */
double EXPORT dg_dt_minute_span(dg_datetime a, dg_datetime b);

/** @brief Fractional seconds between @p a and @p b (non-negative). */
double EXPORT dg_dt_second_span(dg_datetime a, dg_datetime b);

/** @brief Fractional milliseconds between @p a and @p b (non-negative). */
double EXPORT dg_dt_ms_span(dg_datetime a, dg_datetime b);

/** @brief Signed whole days from @p from to @p to (positive if @p to > @p from). */
dg_dt_i64 EXPORT dg_dt_days_to(dg_datetime from, dg_datetime to);

/** @brief Signed whole days elapsed since @p past up to @p ref (positive if @p ref > @p past). */
dg_dt_i64 EXPORT dg_dt_days_since(dg_datetime past, dg_datetime ref);

/** @brief Signed whole milliseconds from @p from to @p to. */
dg_dt_i64 EXPORT dg_dt_ms_to(dg_datetime from, dg_datetime to);

/** @brief Signed whole milliseconds elapsed since @p past up to @p ref. */
dg_dt_i64 EXPORT dg_dt_ms_since(dg_datetime past, dg_datetime ref);

/** @brief Signed exact whole calendar years from @p from to @p to. */
dg_dt_i64 EXPORT dg_dt_years_to(dg_datetime from, dg_datetime to);

/** @brief Signed exact whole calendar years elapsed since @p past up to @p ref (exact age). */
dg_dt_i64 EXPORT dg_dt_years_since(dg_datetime past, dg_datetime ref);

/** @brief Signed exact whole calendar months from @p from to @p to. */
dg_dt_i64 EXPORT dg_dt_months_to(dg_datetime from, dg_datetime to);

/** @brief Signed exact whole calendar months elapsed since @p past up to @p ref. */
dg_dt_i64 EXPORT dg_dt_months_since(dg_datetime past, dg_datetime ref);

/** @brief Signed whole days from current UTC clock until @p target. */
dg_dt_i64 EXPORT dg_dt_days_to_now(dg_datetime target);

/** @brief Signed whole days elapsed since @p past up to current UTC clock. */
dg_dt_i64 EXPORT dg_dt_days_since_now(dg_datetime past);

/** @brief Signed whole calendar years from current UTC clock until @p target. */
dg_dt_i64 EXPORT dg_dt_years_to_now(dg_datetime target);

/** @brief Signed whole calendar years elapsed since @p past up to current UTC clock. */
dg_dt_i64 EXPORT dg_dt_years_since_now(dg_datetime past);

/* =========================================================================
 * Easter & Astronomical Lunar Phase Calculations
 * ========================================================================= */

/**
 * @brief Compute Western Gregorian Easter Sunday for @p year (Meeus/Jones/Butcher).
 *
 * Exact for every Gregorian calendar year.
 *
 * @param year Gregorian year.
 * @return Easter Sunday at 00:00:00.000 as a ::dg_datetime.
 */
dg_datetime EXPORT dg_dt_easter(int year);

/**
 * @brief Compute Eastern Orthodox Easter Sunday for @p year (returned in Gregorian calendar).
 *
 * Uses Meeus's Julian Easter algorithm and converts the result from the Old
 * Style Julian calendar to the Gregorian ::dg_datetime.
 *
 * @param year Calendar year.
 * @return Orthodox Easter Sunday (Gregorian date) at 00:00:00.000.
 */
dg_datetime EXPORT dg_dt_easter_orthodox(int year);

/**
 * @brief Compute accurate lunar phase parameters for @p dt (UTC) via Meeus algorithms.
 *
 * Calculates phase cycle [0, 1), illuminated disk fraction [0, 1], lunar age
 * in days, phase angle in degrees, and discrete 8-phase enum (@c DG_MOON_*).
 *
 * @param dt  Input ::dg_datetime (UTC).
 * @param out Output ::dg_moon_info struct (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_moon_phase(dg_datetime dt, dg_moon_info *out);

/**
 * @brief Return the human-readable English name for a @c DG_MOON_* phase constant.
 *
 * @param phase_id Value from ::dg_moon_info.phase_id (0..7).
 * @return Static NUL-terminated phase name (e.g. @c "Full Moon"), or @c "Unknown".
 */
const char EXPORT *dg_dt_moon_phase_name(int phase_id);

/* =========================================================================
 * Zero-allocation ISO-8601 Formatting & Parsing
 * ========================================================================= */

/**
 * @brief Format @p dt as ISO-8601 (@c "YYYY-MM-DDTHH:MM:SS" or with @c ".mmm").
 *
 * @param dt         Input ::dg_datetime.
 * @param buf        Destination character buffer.
 * @param cap        Capacity of @p buf in bytes (recommend >= 28).
 * @param include_ms Non-zero to append @c ".mmm" milliseconds.
 * @return Number of characters written (excluding NUL), or @c 0 on invalid/small buffer.
 */
size_t EXPORT dg_dt_format_iso(dg_datetime dt, char *buf, size_t cap, int include_ms);

/**
 * @brief Parse an ISO-8601 date or date-time string into a ::dg_datetime.
 *
 * Accepts @c "YYYY-MM-DD", @c "YYYY-MM-DD HH:MM:SS", @c "YYYY-MM-DDTHH:MM:SS",
 * optional fractional seconds (@c ".s" / @c ".ss" / @c ".sss"), and optional
 * trailing @c 'Z' or @c 'z'.
 *
 * @param str NUL-terminated ISO-8601 input string.
 * @param out Receives parsed ::dg_datetime (must not be NULL).
 * @return ::DG_DT_OK or ::DG_DT_ERR_INVALID.
 */
int EXPORT dg_dt_parse_iso(const char *str, dg_datetime *out);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_dgdatetime.c
 * Beginner walkthrough and benchmark for the @c dgdatetime module
 */
#endif /* DGDATETIME_H */
