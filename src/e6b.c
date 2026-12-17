/******************************************************************************
 * MIT License
 * Dogging God 89 Library (c) 1989-2026 Dogging God in Thailand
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
 * @file e6b.c
 * @brief Implementation of high-precision E6B flight computer routines.
 */ 
 
/*#include "libdglib.h"*/
#include <math.h>
#include <float.h>
#include <limits.h>
#include <stddef.h>
#include <string.h>
#include <time.h>
#include "e6b.h"
/* Strict C89 finiteness and range predicates (rejects NaN and +/-Inf) */
static int e6b_is_finite(const double x)
{
    return (x >= -DBL_MAX && x <= DBL_MAX) ? 1 : 0;
}

static int e6b_is_nonneg_finite(const double x)
{
    return (x >= 0.0 && x <= DBL_MAX) ? 1 : 0;
}

static int e6b_is_pos_finite(const double x)
{
    return (x > 0.0 && x <= DBL_MAX) ? 1 : 0;
}

/* Overflow-safe evaluation of (a * b) / E6B_MS_PER_HOUR for finite a > 0, b > 0 */
static double e6b_mul_div_ms_per_hour(const double a, const double b)
{
    double scaled;

    if (b <= 1.0 || a <= DBL_MAX / b) {
        return (a * b) / E6B_MS_PER_HOUR;
    }

    /* Scale the larger operand down first to prevent intermediate overflow */
    if (a >= b) {
        scaled = a / E6B_MS_PER_HOUR;
        if (b > 1.0 && scaled > DBL_MAX / b) {
            return -1.0;
        }
        return scaled * b;
    }

    scaled = b / E6B_MS_PER_HOUR;
    if (a > 1.0 && scaled > DBL_MAX / a) {
        return -1.0;
    }
    return a * scaled;
}

/* Normalize an angle in radians into [0.0, 2*pi) without -0.0 or 2*pi rounding */
static double e6b_normalize_radians(const double rad)
{
    double r;

    r = fmod(rad, E6B_TWO_PI);
    if (r < 0.0) {
        r += E6B_TWO_PI;
    }
    if (r >= E6B_TWO_PI || r == 0.0) {
        r = 0.0;
    }
    return r;
}

/**
 * @brief Compute ground speed in knots from distance and flight time.
 *
 * @param distance_in_nm    Distance flown in nautical miles (must be finite and >= 0.0).
 * @param flight_time_in_ms Elapsed flight time in milliseconds (must be finite and > 0.0).
 * @return Ground speed in knots (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double e6b_ground_speed(const double distance_in_nm,
                        const double flight_time_in_ms)
{
    double num;
    double quotient;

    if (!e6b_is_nonneg_finite(distance_in_nm) ||
        !e6b_is_pos_finite(flight_time_in_ms)) {
        return -1.0;
    }

    if (distance_in_nm == 0.0) {
        return 0.0;
    }

    /* Standard full-precision path when numerator does not overflow */
    if (distance_in_nm <= DBL_MAX / E6B_MS_PER_HOUR) {
        num = distance_in_nm * E6B_MS_PER_HOUR;
        if (flight_time_in_ms >= 1.0 || num <= DBL_MAX * flight_time_in_ms) {
            return num / flight_time_in_ms;
        }
        return -1.0;
    }

    /* High-magnitude distance path: convert ms to hours when >= 1 hour */
    if (flight_time_in_ms >= E6B_MS_PER_HOUR) {
        return distance_in_nm / (flight_time_in_ms / E6B_MS_PER_HOUR);
    }

    /* Distance is near DBL_MAX and duration is < 1 hour */
    if (flight_time_in_ms < 1.0 &&
        distance_in_nm > DBL_MAX * flight_time_in_ms) {
        return -1.0;
    }

    quotient = distance_in_nm / flight_time_in_ms;
    if (quotient > DBL_MAX / E6B_MS_PER_HOUR) {
        return -1.0;
    }

    return quotient * E6B_MS_PER_HOUR;
}

/**
 * @brief Compute distance flown in nautical miles from ground speed and flight time.
 *
 * @param speed_in_kts      Ground speed in knots (must be finite and >= 0.0).
 * @param flight_time_in_ms Elapsed flight time in milliseconds (must be finite and >= 0.0).
 * @return Distance in nautical miles (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double e6b_distance(const double speed_in_kts,
                    const double flight_time_in_ms)
{
    if (!e6b_is_nonneg_finite(speed_in_kts) ||
        !e6b_is_nonneg_finite(flight_time_in_ms)) {
        return -1.0;
    }

    if (speed_in_kts == 0.0 || flight_time_in_ms == 0.0) {
        return 0.0;
    }

    return e6b_mul_div_ms_per_hour(speed_in_kts, flight_time_in_ms);
}

/**
 * @brief Compute endurance and range from fuel on board, fuel flow, and ground speed.
 *
 * @param fuel_on_board_in_pounds      Usable fuel on board in pounds (must be finite and >= 0.0).
 * @param fuel_flow_in_pounds_per_hour Fuel burn rate in pounds per hour (must be finite and > 0.0).
 * @param ground_speed_in_kts          Ground speed in knots (must be finite and >= 0.0).
 * @param endurance_in_ms              Optional out-parameter receiving flight endurance in
 *                                     milliseconds (may be NULL; set to `-1.0` on error).
 * @return Maximum range in nautical miles (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double e6b_endurance_and_range(const double fuel_on_board_in_pounds,
                               const double fuel_flow_in_pounds_per_hour,
                               const double ground_speed_in_kts,
                               double *endurance_in_ms)
{
    double endurance_hours;
    double computed_ms;

    if (!e6b_is_nonneg_finite(fuel_on_board_in_pounds) ||
        !e6b_is_pos_finite(fuel_flow_in_pounds_per_hour) ||
        !e6b_is_nonneg_finite(ground_speed_in_kts)) {
        if (endurance_in_ms != NULL) {
            *endurance_in_ms = -1.0;
        }
        return -1.0;
    }

    if (fuel_on_board_in_pounds == 0.0) {
        if (endurance_in_ms != NULL) {
            *endurance_in_ms = 0.0;
        }
        return 0.0;
    }

    /* Guard against overflow when fuel flow is subnormal */
    if (fuel_flow_in_pounds_per_hour < 1.0 &&
        fuel_on_board_in_pounds > DBL_MAX * fuel_flow_in_pounds_per_hour) {
        if (endurance_in_ms != NULL) {
            *endurance_in_ms = -1.0;
        }
        return -1.0;
    }

    endurance_hours = fuel_on_board_in_pounds / fuel_flow_in_pounds_per_hour;

    computed_ms = 0.0;
    if (endurance_in_ms != NULL) {
        if (endurance_hours > DBL_MAX / E6B_MS_PER_HOUR) {
            *endurance_in_ms = -1.0;
            return -1.0;
        }
        computed_ms = endurance_hours * E6B_MS_PER_HOUR;
    }

    /* Guard against range exceeding DBL_MAX before committing out-parameter */
    if (ground_speed_in_kts > 1.0 &&
        endurance_hours > DBL_MAX / ground_speed_in_kts) {
        if (endurance_in_ms != NULL) {
            *endurance_in_ms = -1.0;
        }
        return -1.0;
    }

    if (endurance_in_ms != NULL) {
        *endurance_in_ms = computed_ms;
    }

    return endurance_hours * ground_speed_in_kts;
}

/**
 * @brief Compute fuel required in pounds from flight time and fuel flow.
 *
 * @param flight_time_in_ms Flight duration in milliseconds (must be finite and >= 0.0).
 * @param fuel_flow_in_pph  Fuel burn rate in pounds per hour (must be finite and >= 0.0).
 * @return Required fuel in pounds (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double e6b_fuel_consumption(const double flight_time_in_ms,
                            const double fuel_flow_in_pph)
{
    if (!e6b_is_nonneg_finite(flight_time_in_ms) ||
        !e6b_is_nonneg_finite(fuel_flow_in_pph)) {
        return -1.0;
    }

    if (flight_time_in_ms == 0.0 || fuel_flow_in_pph == 0.0) {
        return 0.0;
    }

    return e6b_mul_div_ms_per_hour(flight_time_in_ms, fuel_flow_in_pph);
}

/**
 * @brief Compute magnetic heading and optional compass heading in radians.
 *
 * @param true_heading_in_radians    True heading in radians (must be finite).
 * @param variation_in_radians       Magnetic variation in radians, +west / -east (must be finite).
 * @param deviation_in_radians       Compass deviation in radians, +west / -east
 *                                   (validated as finite only when @p compass_heading_in_radians != NULL).
 * @param compass_heading_in_radians Optional out-parameter receiving compass heading in `[0.0, 2*pi)`
 *                                   (may be NULL; set to `-1.0` on error).
 * @return Magnetic heading in radians in `[0.0, 2*pi)`, or `-1.0` if inputs are invalid.
 */
double e6b_magnetic_and_compass_heading(const double true_heading_in_radians,
                                        const double variation_in_radians,
                                        const double deviation_in_radians,
                                        double *compass_heading_in_radians)
{
    double th_norm;
    double var_norm;
    double dev_norm;
    double mag_heading;

    if (!e6b_is_finite(true_heading_in_radians) ||
        !e6b_is_finite(variation_in_radians)) {
        if (compass_heading_in_radians != NULL) {
            *compass_heading_in_radians = -1.0;
        }
        return -1.0;
    }

    if (compass_heading_in_radians != NULL &&
        !e6b_is_finite(deviation_in_radians)) {
        *compass_heading_in_radians = -1.0;
        return -1.0;
    }

    /* Reduce operands first so their sum can never overflow near DBL_MAX */
    th_norm = fmod(true_heading_in_radians, E6B_TWO_PI);
    var_norm = fmod(variation_in_radians, E6B_TWO_PI);
    mag_heading = e6b_normalize_radians(th_norm + var_norm);

    if (compass_heading_in_radians != NULL) {
        dev_norm = fmod(deviation_in_radians, E6B_TWO_PI);
        *compass_heading_in_radians = e6b_normalize_radians(mag_heading + dev_norm);
    }

    return mag_heading;
}

/* ICAO Doc 7488 Standard Atmosphere pressure ratio delta = P / P0
 * Valid for alt_m in [-5000.0, 32000.0] m (-16404 ft to +104986 ft).
 * Returns -1.0 if alt_m is out of supported atmospheric envelope.
 */
static double e6b_isa_pressure_ratio(const double alt_m)
{
    const double g0       = 9.80665;                  /* Standard gravity (m/s^2) */
    const double r_air    = 8314.32 / 28.964420;      /* Dry air gas constant (J/(kg*K)) */
    const double t0       = 288.15;                   /* Sea-level standard temp (K) */
    const double l_trop   = 0.0065;                   /* Troposphere lapse rate (K/m) */
    const double h_trop   = 11000.0;                  /* Tropopause altitude (m) */
    const double t_trop   = 216.65;                   /* Tropopause temperature (K) */
    const double h_strat1 = 20000.0;                  /* Lower stratosphere ceiling (m) */
    const double l_strat2 = 0.001;                    /* Upper stratosphere lapse rate (K/m) */
    const double h_strat2 = 32000.0;                  /* Upper stratosphere ceiling (m) */

    double exp_trop;
    double delta_trop;
    double delta_20;
    double t_isa;

    if (alt_m < -5000.0 || alt_m > h_strat2) {
        return -1.0;
    }

    exp_trop = g0 / (r_air * l_trop);

    /* Layer 0: Troposphere (-5 km to 11 km) */
    if (alt_m <= h_trop) {
        t_isa = t0 - (l_trop * alt_m);
        return pow(t_isa / t0, exp_trop);
    }

    delta_trop = pow(t_trop / t0, exp_trop);

    /* Layer 1: Isothermal lower stratosphere (11 km to 20 km) */
    if (alt_m <= h_strat1) {
        return delta_trop * exp((-g0 * (alt_m - h_trop)) / (r_air * t_trop));
    }

    /* Layer 2: Upper stratosphere (20 km to 32 km) */
    delta_20 = delta_trop * exp((-g0 * (h_strat1 - h_trop)) / (r_air * t_trop));
    t_isa = t_trop + (l_strat2 * (alt_m - h_strat1));
    return delta_20 * pow(t_trop / t_isa, g0 / (r_air * l_strat2));
}

/**
 * @brief Compute True Airspeed (TAS) in knots from pressure altitude, OAT, and IAS.
 *
 * Evaluates the exact subsonic compressible isentropic airspeed conversion
 * (Saint-Venant equation, treating IAS as CAS) using the 3-layer ICAO Doc 7488
 * Standard Atmosphere up to 32 km (~104,986 ft). Guards against invalid inputs,
 * IEEE-754 NaN/infinity, temperatures at or below absolute zero, out-of-envelope
 * altitudes, and floating-point overflow.
 *
 * @param pressure_altitude_ft  Pressure altitude in feet (must be finite,
 *                              within [-16404.199, +104986.876] ft / [-5 km, 32 km]).
 * @param outside_air_temp_degc Outside (static) air temperature in degrees Celsius
 *                              (must be finite and > -273.15).
 * @param indicated_airspeed    Indicated/calibrated airspeed in knots (must be finite and >= 0.0).
 * @return True airspeed in knots (>= 0.0), or `-1.0` if inputs are invalid or out of range.
 */
double e6b_true_airspeed(const double pressure_altitude_ft,
                         const double outside_air_temp_degc,
                         const double indicated_airspeed)
{
    const double ft_to_m    = 0.3048;                 /* Exact international foot (m) */
    const double mps_to_kts = 3600.0 / 1852.0;        /* Exact ICAO knot conversion */
    const double gamma_air  = 1.4;                    /* Specific heat ratio of dry air */
    const double r_air      = 8314.32 / 28.964420;    /* Dry air gas constant (J/(kg*K)) */
    const double t0_kelvin  = 288.15;                 /* ISA sea-level temperature (K) */
    const double k_offset   = 273.15;                 /* Celsius-to-Kelvin offset */

    double alt_m;
    double oat_kelvin;
    double delta;
    double a0_kts;
    double a_local_kts;
    double vc_ratio;
    double qc_over_p0;
    double qc_over_p;
    double mach_term;
    double mach;
    double tas;

    if (!e6b_is_finite(pressure_altitude_ft) ||
        !e6b_is_finite(outside_air_temp_degc) ||
        !e6b_is_nonneg_finite(indicated_airspeed)) {
        return -1.0;
    }

    oat_kelvin = outside_air_temp_degc + k_offset;
    if (!e6b_is_pos_finite(oat_kelvin)) {
        return -1.0;
    }

    alt_m = pressure_altitude_ft * ft_to_m;
    delta = e6b_isa_pressure_ratio(alt_m);
    if (!e6b_is_pos_finite(delta)) {
        return -1.0;
    }

    if (indicated_airspeed == 0.0) {
        return 0.0;
    }

    a0_kts = sqrt(gamma_air * r_air * t0_kelvin) * mps_to_kts;
    vc_ratio = indicated_airspeed / a0_kts;

    /* Prevent intermediate pow(..., 3.5) overflow on unphysical speeds */
    if (vc_ratio > 1.0e40) {
        return -1.0;
    }

    /* Impact pressure ratio qc / P0 from sea-level isentropic calibration */
    qc_over_p0 = pow(1.0 + (0.2 * vc_ratio * vc_ratio), 3.5) - 1.0;
    qc_over_p  = qc_over_p0 / delta;

    /* Local subsonic Mach number from qc / P */
    mach_term = pow(qc_over_p + 1.0, 2.0 / 7.0) - 1.0;
    if (mach_term < 0.0) {
        mach_term = 0.0;
    }
    mach = sqrt(5.0 * mach_term);

    /* Local speed of sound (knots) and True Airspeed */
    a_local_kts = sqrt(gamma_air * r_air * oat_kelvin) * mps_to_kts;
    tas = mach * a_local_kts;

    if (!e6b_is_nonneg_finite(tas)) {
        return -1.0;
    }

    return tas;
}

/**
 * @brief Compute Indicated Airspeed (IAS/CAS) in knots from pressure altitude, OAT, and TAS.
 *
 * Evaluates the exact subsonic compressible isentropic inverse of
 * e6b_true_airspeed() using the 3-layer ICAO Doc 7488 Standard Atmosphere up
 * to 32 km (~104,986 ft). Guards against invalid inputs, IEEE-754 NaN/infinity,
 * temperatures at or below absolute zero, out-of-envelope altitudes, and
 * floating-point overflow.
 *
 * @param pressure_altitude_ft  Pressure altitude in feet (must be finite,
 *                              within [-16404.199, +104986.876] ft / [-5 km, 32 km]).
 * @param outside_air_temp_degc Outside (static) air temperature in degrees Celsius
 *                              (must be finite and > -273.15).
 * @param true_airspeed         True airspeed in knots (must be finite and >= 0.0).
 * @return Indicated/calibrated airspeed in knots (>= 0.0), or `-1.0` if inputs are
 *         invalid or out of range.
 */
double e6b_indicated_airspeed(const double pressure_altitude_ft,
                              const double outside_air_temp_degc,
                              const double true_airspeed)
{
    const double ft_to_m    = 0.3048;                 /* Exact international foot (m) */
    const double mps_to_kts = 3600.0 / 1852.0;        /* Exact ICAO knot conversion */
    const double gamma_air  = 1.4;                    /* Specific heat ratio of dry air */
    const double r_air      = 8314.32 / 28.964420;    /* Dry air gas constant (J/(kg*K)) */
    const double t0_kelvin  = 288.15;                 /* ISA sea-level temperature (K) */
    const double k_offset   = 273.15;                 /* Celsius-to-Kelvin offset */

    double alt_m;
    double oat_kelvin;
    double delta;
    double a0_kts;
    double a_local_kts;
    double mach;
    double qc_over_p;
    double qc_over_p0;
    double ias_term;
    double ias;

    if (!e6b_is_finite(pressure_altitude_ft) ||
        !e6b_is_finite(outside_air_temp_degc) ||
        !e6b_is_nonneg_finite(true_airspeed)) {
        return -1.0;
    }

    oat_kelvin = outside_air_temp_degc + k_offset;
    if (!e6b_is_pos_finite(oat_kelvin)) {
        return -1.0;
    }

    alt_m = pressure_altitude_ft * ft_to_m;
    delta = e6b_isa_pressure_ratio(alt_m);
    if (!e6b_is_pos_finite(delta)) {
        return -1.0;
    }

    if (true_airspeed == 0.0) {
        return 0.0;
    }

    a_local_kts = sqrt(gamma_air * r_air * oat_kelvin) * mps_to_kts;
    mach = true_airspeed / a_local_kts;

    /* Prevent intermediate pow(..., 3.5) overflow on unphysical speeds */
    if (mach > 1.0e40) {
        return -1.0;
    }

    /* Local impact pressure ratio qc / P, scaled to sea-level qc / P0 */
    qc_over_p  = pow(1.0 + (0.2 * mach * mach), 3.5) - 1.0;
    qc_over_p0 = qc_over_p * delta;

    /* Sea-level calibrated/indicated airspeed from qc / P0 */
    ias_term = pow(qc_over_p0 + 1.0, 2.0 / 7.0) - 1.0;
    if (ias_term < 0.0) {
        ias_term = 0.0;
    }

    a0_kts = sqrt(gamma_air * r_air * t0_kelvin) * mps_to_kts;
    ias = a0_kts * sqrt(5.0 * ias_term);

    if (!e6b_is_nonneg_finite(ias)) {
        return -1.0;
    }

    return ias;
}

/**
 * @brief Compute dew point temperature from air temperature and relative humidity.
 *
 * Uses the Magnus-Tetens (Alduchov & Eskridge, 1996) saturation vapor pressure
 * formulation over liquid water (`a = 17.625`, `b = 243.04 C`). Input and
 * output share the temperature scale selected by @p is_celsius. Guards against
 * IEEE-754 NaN/infinity, out-of-envelope temperatures, and invalid humidity
 * values outside `(0.0, 100.0]`.
 *
 * @param air_temp              Ambient air temperature in degrees Celsius
 *                              (`[-100.0, 100.0]` when @p is_celsius != 0) or
 *                              degrees Fahrenheit (`[-148.0, 212.0]` when
 *                              @p is_celsius == 0).
 * @param is_celsius            Non-zero if @p air_temp and the returned dew point
 *                              are in degrees Celsius; `0` for degrees Fahrenheit.
 * @param relative_humidity_pct Relative humidity in percent, must be finite and
 *                              in `(0.0, 100.0]`.
 * @return Dew point in the same unit as @p air_temp (always <= @p air_temp),
 *         or `E6B_INVALID_TEMP` (`-DBL_MAX`) if inputs are invalid or out of range.
 */
double e6b_dewpoint(const double air_temp,
                    const int is_celsius,
                    const double relative_humidity_pct)
{
    const double a = 17.625;  /* Alduchov-Eskridge (1996) coefficient */
    const double b = 243.04;  /* Alduchov-Eskridge (1996) coefficient (deg C) */

    double temp_c;
    double gamma;
    double dew_c;

    if (!e6b_is_finite(air_temp) ||
        !e6b_is_pos_finite(relative_humidity_pct) ||
        relative_humidity_pct > 100.0) {
        return E6B_INVALID_TEMP;
    }

    if (is_celsius) {
        if (air_temp < -100.0 || air_temp > 100.0) {
            return E6B_INVALID_TEMP;
        }
        temp_c = air_temp;
    } else {
        if (air_temp < -148.0 || air_temp > 212.0) {
            return E6B_INVALID_TEMP;
        }
        /* Exact binary-safe scaling: avoid pre-rounded 5.0/9.0 factor */
        temp_c = ((air_temp - 32.0) * 5.0) / 9.0;
    }

    /* Exact saturation fast path avoids rounding drift at 100% RH */
    if (relative_humidity_pct == 100.0) {
        return air_temp;
    }

    gamma = log(relative_humidity_pct / 100.0) + ((a * temp_c) / (b + temp_c));
    dew_c = (b * gamma) / (a - gamma);

    /* Enforce physical invariant Td <= T against 1-ULP rounding near 100% RH */
    if (dew_c > temp_c) {
        dew_c = temp_c;
    }

    if (!is_celsius) {
        return ((dew_c * 9.0) / 5.0) + 32.0;
    }

    return dew_c;
}

/**
 * @brief Compute relative humidity in percent from air temperature and dew point.
 *
 * Evaluates the exact inverse of e6b_dewpoint() using the Magnus-Tetens
 * (Alduchov & Eskridge, 1996) formulation over liquid water (`a = 17.625`,
 * `b = 243.04 C`) in cancellation-free factored form. Both @p air_temp and
 * @p dewpoint must use the temperature scale selected by @p is_celsius. Guards
 * against IEEE-754 NaN/infinity, out-of-envelope temperatures, and unphysical
 * states where `dewpoint > air_temp`.
 *
 * @param air_temp   Ambient air temperature in degrees Celsius
 *                   (`[-100.0, 100.0]` when @p is_celsius != 0) or degrees
 *                   Fahrenheit (`[-148.0, 212.0]` when @p is_celsius == 0).
 * @param is_celsius Non-zero if @p air_temp and @p dewpoint are in degrees
 *                   Celsius; `0` if both are in degrees Fahrenheit.
 * @param dewpoint   Dew point temperature in the same unit as @p air_temp
 *                   (must be <= @p air_temp, and >= `-200.0 C` / `-328.0 F`).
 * @return Relative humidity in percent in `[0.0, 100.0]`, or `-1.0` if inputs
 *         are invalid or out of range.
 */
double e6b_relative_humidity(const double air_temp,
                             const int is_celsius,
                             const double dewpoint)
{
    const double a = 17.625;  /* Alduchov-Eskridge (1996) coefficient */
    const double b = 243.04;  /* Alduchov-Eskridge (1996) coefficient (deg C) */

    double temp_c;
    double dew_c;
    double exponent;
    double rh;

    if (!e6b_is_finite(air_temp) || !e6b_is_finite(dewpoint)) {
        return -1.0;
    }

    /* Dew point cannot exceed air temperature in equilibrium */
    if (dewpoint > air_temp) {
        return -1.0;
    }

    if (is_celsius) {
        if (air_temp < -100.0 || air_temp > 100.0 || dewpoint < -200.0) {
            return -1.0;
        }
        temp_c = air_temp;
        dew_c  = dewpoint;
    } else {
        if (air_temp < -148.0 || air_temp > 212.0 || dewpoint < -328.0) {
            return -1.0;
        }
        /* Exact binary-safe scaling matching e6b_dewpoint() */
        temp_c = ((air_temp - 32.0) * 5.0) / 9.0;
        dew_c  = ((dewpoint - 32.0) * 5.0) / 9.0;
    }

    /* Exact saturation fast path avoids rounding drift at Td == T */
    if (dewpoint == air_temp) {
        return 100.0;
    }

    /* Cancellation-free factored difference: a*Td/(b+Td) - a*T/(b+T) */
    exponent = (a * b * (dew_c - temp_c)) / ((b + dew_c) * (b + temp_c));
    rh = 100.0 * exp(exponent);

    /* Guard against 1-ULP rounding outside [0.0, 100.0] */
    if (rh > 100.0) {
        rh = 100.0;
    } else if (rh < 0.0) {
        rh = 0.0;
    }

    return rh;
}

/**
 * @brief Compute great-circle distance (metres) and optional initial bearing (degrees).
 *
 * Uses the Haversine formulation on a sphere of radius @ref E6B_EARTH_RADIUS
 * and computes initial true bearing in `[0.0, 360.0)` when @p bearing is
 * non-NULL. Input coordinates are in decimal degrees. Guards against
 * IEEE-754 NaN/infinity, out-of-range coordinates, and polar `tan(+-90 deg)`
 * singularities.
 *
 * @param lat1    Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1    Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param lat2    Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2    Destination longitude in degrees (`[-180.0, 180.0]`).
 * @param bearing Optional out-parameter receiving initial true bearing in
 *                degrees `[0.0, 360.0)` (may be NULL; set to `-1.0` on error).
 * @return Great-circle distance in metres (>= 0.0), or `-1.0` if inputs are
 *         invalid or out of range.
 */
double e6b_gcdist(const double lat1,
                  const double lon1,
                  const double lat2,
                  const double lon2,
                  double *bearing)
{
    double dlon;
    double lat1_rad;
    double lat2_rad;
    double coslat1;
    double coslat2;
    double la;
    double lo;
    double x;
    double root_x;
    double brg;

    if (!e6b_is_finite(lat1) || !e6b_is_finite(lon1) ||
        !e6b_is_finite(lat2) || !e6b_is_finite(lon2) ||
        lat1 < -90.0 || lat1 > 90.0 ||
        lat2 < -90.0 || lat2 > 90.0 ||
        lon1 < -180.0 || lon1 > 180.0 ||
        lon2 < -180.0 || lon2 > 180.0) {
        if (bearing != NULL) {
            *bearing = -1.0;
        }
        return -1.0;
    }

    dlon     = (lon2 - lon1) * E6B_RADIANS;
    lat1_rad = lat1 * E6B_RADIANS;
    lat2_rad = lat2 * E6B_RADIANS;
    coslat1  = cos(lat1_rad);
    coslat2  = cos(lat2_rad);

    if (bearing != NULL) {
        /* Algebraically equivalent to the tan(lat2) form, without the +-90 deg pole singularity */
        brg = atan2(sin(dlon) * coslat2,
                    (coslat1 * sin(lat2_rad)) - (sin(lat1_rad) * coslat2 * cos(dlon))) * E6B_DEGREES;
        if (brg < 0.0) {
            brg += 360.0;
        }
        if (brg >= 360.0 || brg == 0.0) {
            brg = 0.0;
        }
        *bearing = brg;
    }

    la = sin((lat2_rad - lat1_rad) * 0.5);
    lo = sin(dlon * 0.5);
    x  = (la * la) + (coslat1 * coslat2 * lo * lo);
    if (x < 0.0) {
        x = 0.0;
    }

    /* Precompute sqrt(x) once so E6B_SAFE_ARCSIN does not evaluate sqrt() multiple times */
    root_x = sqrt(x);

    return 2.0 * E6B_EARTH_RADIUS * E6B_SAFE_ARCSIN(root_x);
}                         
                         
                         
/**
 * @brief Compute destination latitude and longitude from an origin, initial true bearing, and distance.
 *
 * @param lat2    Out-parameter receiving destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2    Out-parameter receiving destination longitude in degrees (`[-180.0, 180.0]`).
 * @param lat1    Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1    Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param heading Initial true bearing in degrees (clockwise from true North, must be finite).
 * @param dist    Great-circle distance in metres (must be finite and >= 0.0).
 * @return `0` on success, or `-1` if inputs or output pointers are invalid.
 */
int e6b_gcoffset(double *lat2,
                 double *lon2,
                 const double lat1,
                 const double lon1,
                 const double heading,
                 const double dist)
{
    double lat1_rad;
    double lon1_rad;
    double head_rad;
    double dist_rad;
    double sin_lat1;
    double cos_dist;
    double e_term;
    double sin_lat2;
    double lat2_rad;
    double dlon;
    double lon2_rad;

    if (lat2 == NULL || lon2 == NULL ||
        !e6b_is_finite(lat1) || !e6b_is_finite(lon1) ||
        !e6b_is_finite(heading) || !e6b_is_nonneg_finite(dist) ||
        lat1 < -90.0 || lat1 > 90.0 ||
        lon1 < -180.0 || lon1 > 180.0) {
        return -1;
    }

    if (dist == 0.0) {
        *lat2 = lat1;
        *lon2 = lon1;
        return 0;
    }

    lat1_rad = lat1 * E6B_RADIANS;
    lon1_rad = lon1 * E6B_RADIANS;
    head_rad = fmod(heading, 360.0) * E6B_RADIANS;
    dist_rad = fmod(dist / E6B_EARTH_RADIUS, E6B_TWO_PI);

    sin_lat1 = sin(lat1_rad);
    cos_dist = cos(dist_rad);
    e_term   = sin(dist_rad) * cos(lat1_rad);

    sin_lat2 = (cos_dist * sin_lat1) + (cos(head_rad) * e_term);
    lat2_rad = E6B_SAFE_ARCSIN(sin_lat2);

    dlon = atan2(sin(head_rad) * e_term,
                 cos_dist - (sin_lat1 * sin(lat2_rad)));

    /* Wrap longitude cleanly into [-pi, +pi] (C fmod preserves negative sign) */
    lon2_rad = fmod(lon1_rad + dlon + E6B_PI, E6B_TWO_PI);
    if (lon2_rad < 0.0) {
        lon2_rad += E6B_TWO_PI;
    }
    lon2_rad -= E6B_PI;
    if (lon2_rad == 0.0) {
        lon2_rad = 0.0;
    }

    *lat2 = lat2_rad * E6B_DEGREES;
    *lon2 = lon2_rad * E6B_DEGREES;

    return 0;
}                         

/**
 * @brief Convert fuel weight in pounds to fuel volume in litres using fuel density.
 *
 * @param val_in_pounds Fuel weight in pounds (must be finite and >= 0.0).
 * @param density       Fuel density in pounds per US gallon (must be finite and > 0.0).
 * @return Fuel volume in litres (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double e6b_fuel_weight(const double val_in_pounds, const double density)
{
    double scaled;
    double us_gal;

    if (!e6b_is_nonneg_finite(val_in_pounds) || !e6b_is_pos_finite(density)) {
        return -1.0;
    }

    if (val_in_pounds == 0.0) {
        return 0.0;
    }

    /* Full-precision path when numerator does not overflow */
    if (val_in_pounds <= DBL_MAX / E6B_L_PER_USGAL) {
        scaled = val_in_pounds * E6B_L_PER_USGAL;
        if (density >= 1.0 || scaled <= DBL_MAX * density) {
            return scaled / density;
        }
        return -1.0;
    }

    /* High-magnitude path near DBL_MAX: divide by density first */
    if (density < 1.0) {
        return -1.0;
    }

    us_gal = val_in_pounds / density;
    if (us_gal > DBL_MAX / E6B_L_PER_USGAL) {
        return -1.0;
    }

    return us_gal * E6B_L_PER_USGAL;
}

/**
 * @brief Compute wind correction angle (WCA), true heading, and ground speed.
 *
 * @param true_course_radians    Desired true course in radians (must be finite).
 * @param true_air_speed_knots   True airspeed in knots (must be finite and > 0.0).
 * @param wind_direction_radians True direction wind is blowing FROM, in radians (must be finite).
 * @param wind_speed_knots       Wind speed in knots (must be finite and >= 0.0).
 * @param heading_radians        Optional out-parameter receiving true heading in
 *                               radians `[0.0, 2*pi)` (may be NULL; set to `-1.0` on error).
 * @param ground_speed_knots     Optional out-parameter receiving ground speed in
 *                               knots (>= 0.0) (may be NULL; set to `-1.0` on error).
 * @return Signed wind correction angle in radians in `[-pi/2, +pi/2]`, or
 *         @ref E6B_INVALID_ANGLE if inputs are invalid or the course cannot be held.
 */
double e6b_wind_correction_angle(const double true_course_radians,
                                 const double true_air_speed_knots,
                                 const double wind_direction_radians,
                                 const double wind_speed_knots,
                                 double *heading_radians,
                                 double *ground_speed_knots)
{
    double course_norm;
    double wind_norm;
    double rel_wind;
    double crosswind;
    double headwind;
    double sin_wca;
    double cos_wca_sq;
    double wca;
    double gs;

    if (!e6b_is_finite(true_course_radians) ||
        !e6b_is_pos_finite(true_air_speed_knots) ||
        !e6b_is_finite(wind_direction_radians) ||
        !e6b_is_nonneg_finite(wind_speed_knots)) {
        if (heading_radians != NULL) {
            *heading_radians = -1.0;
        }
        if (ground_speed_knots != NULL) {
            *ground_speed_knots = -1.0;
        }
        return E6B_INVALID_ANGLE;
    }

    /* Reduce angles first so subtraction never overflows near DBL_MAX */
    course_norm = fmod(true_course_radians, E6B_TWO_PI);
    wind_norm   = fmod(wind_direction_radians, E6B_TWO_PI);
    rel_wind    = wind_norm - course_norm;

    /* Calm-wind fast path */
    if (wind_speed_knots == 0.0) {
        if (heading_radians != NULL) {
            *heading_radians = e6b_normalize_radians(course_norm);
        }
        if (ground_speed_knots != NULL) {
            *ground_speed_knots = true_air_speed_knots;
        }
        return 0.0;
    }

    crosswind = wind_speed_knots * sin(rel_wind);

    /* Unflyable: crosswind component exceeds TAS (check before division to avoid overflow) */
    if (fabs(crosswind) > true_air_speed_knots) {
        if (heading_radians != NULL) {
            *heading_radians = -1.0;
        }
        if (ground_speed_knots != NULL) {
            *ground_speed_knots = -1.0;
        }
        return E6B_INVALID_ANGLE;
    }

    sin_wca = crosswind / true_air_speed_knots;
    wca     = E6B_SAFE_ARCSIN(sin_wca);
    if (wca == 0.0) {
        wca = 0.0; /* eliminate -0.0 */
    }

    /* Cancellation-free cos(wca) = sqrt((1 - sin_wca)(1 + sin_wca)) since wca in [-pi/2, pi/2] */
    cos_wca_sq = (1.0 - sin_wca) * (1.0 + sin_wca);
    if (cos_wca_sq < 0.0) {
        cos_wca_sq = 0.0;
    }

    headwind = wind_speed_knots * cos(rel_wind);
    gs = (true_air_speed_knots * sqrt(cos_wca_sq)) - headwind;

    /* Unflyable (blown backwards along course: gs < 0) or tailwind overflow */
    if (!e6b_is_nonneg_finite(gs)) {
        if (heading_radians != NULL) {
            *heading_radians = -1.0;
        }
        if (ground_speed_knots != NULL) {
            *ground_speed_knots = -1.0;
        }
        return E6B_INVALID_ANGLE;
    }
    if (gs == 0.0) {
        gs = 0.0;
    }

    if (heading_radians != NULL) {
        *heading_radians = e6b_normalize_radians(course_norm + wca);
    }
    if (ground_speed_knots != NULL) {
        *ground_speed_knots = gs;
    }

    return wca;
}

/**
 * @brief Compute true wind direction (FROM) in radians and optional wind speed in knots.
 *
 * @param heading_radians     True heading in radians (must be finite).
 * @param course_radians      True course / ground track in radians (must be finite).
 * @param true_airspeed_knots True airspeed in knots (must be finite and >= 0.0).
 * @param ground_speed_knots  Ground speed in knots (must be finite and >= 0.0).
 * @param wind_speed_knots    Optional out-parameter receiving wind speed in knots
 *                            (>= 0.0; may be NULL; set to `-1.0` on error).
 * @return True wind direction (blowing FROM) in radians in `[0.0, 2*pi)`,
 *         or `-1.0` if inputs are invalid or result overflows.
 */
double e6b_wind_direction(const double heading_radians,
                          const double course_radians,
                          const double true_airspeed_knots,
                          const double ground_speed_knots,
                          double *wind_speed_knots)
{
    double hdg_norm;
    double crs_norm;
    double wn;
    double we;
    double ax;
    double ay;
    double ratio;
    double ws;

    if (!e6b_is_finite(heading_radians) ||
        !e6b_is_finite(course_radians) ||
        !e6b_is_nonneg_finite(true_airspeed_knots) ||
        !e6b_is_nonneg_finite(ground_speed_knots)) {
        if (wind_speed_knots != NULL) {
            *wind_speed_knots = -1.0;
        }
        return -1.0;
    }

    hdg_norm = fmod(heading_radians, E6B_TWO_PI);
    crs_norm = fmod(course_radians, E6B_TWO_PI);

    /* Wind-FROM vector components: North (cos) and East (sin) */
    wn = (true_airspeed_knots * cos(hdg_norm)) - (ground_speed_knots * cos(crs_norm));
    we = (true_airspeed_knots * sin(hdg_norm)) - (ground_speed_knots * sin(crs_norm));

    if (!e6b_is_finite(wn) || !e6b_is_finite(we)) {
        if (wind_speed_knots != NULL) {
            *wind_speed_knots = -1.0;
        }
        return -1.0;
    }

    /* Calm wind: avoid C89 atan2(0.0, 0.0) potential domain error */
    if (wn == 0.0 && we == 0.0) {
        if (wind_speed_knots != NULL) {
            *wind_speed_knots = 0.0;
        }
        return 0.0;
    }

    /* C89-safe scaled hypotenuse avoids overflow/underflow in wn*wn + we*we */
    ax = fabs(wn);
    ay = fabs(we);
    if (ax < ay) {
        double tmp = ax;
        ax = ay;
        ay = tmp;
    }

    ratio = ay / ax;
    ws = ax * sqrt(1.0 + (ratio * ratio));
    if (!e6b_is_nonneg_finite(ws)) {
        if (wind_speed_knots != NULL) {
            *wind_speed_knots = -1.0;
        }
        return -1.0;
    }

    if (wind_speed_knots != NULL) {
        *wind_speed_knots = ws;
    }

    return e6b_normalize_radians(atan2(we, wn));
}

/* Exact proleptic Gregorian day count since 0001-01-01 (y >= 1, m in 1..12, d in 1..31) */
static e6b_u64 e6b_days_since_0001(e6b_u64 y, e6b_u64 m, e6b_u64 d)
{
    e6b_u64 era;
    e6b_u64 yoe;
    e6b_u64 mp;
    e6b_u64 doy;
    e6b_u64 doe;

    if (m <= (e6b_u64)2UL) {
        y -= (e6b_u64)1UL;
    }
    era = y / (e6b_u64)400UL;
    yoe = y - (era * (e6b_u64)400UL);
    mp  = (m > (e6b_u64)2UL) ? (m - (e6b_u64)3UL) : (m + (e6b_u64)9UL);
    doy = (((e6b_u64)153UL * mp + (e6b_u64)2UL) / (e6b_u64)5UL) + d - (e6b_u64)1UL;
    doe = (yoe * (e6b_u64)365UL) + (yoe / (e6b_u64)4UL) - (yoe / (e6b_u64)100UL) + doy;
    return ((era * (e6b_u64)146097UL) + doe) - (e6b_u64)306UL;
}

/* Exact proleptic Gregorian civil date from days since 0001-01-01 */
static void e6b_civil_from_days_0001(const e6b_u64 total_days,
                                     e6b_u64 *out_y,
                                     e6b_u64 *out_m,
                                     e6b_u64 *out_d)
{
    e6b_u64 z;
    e6b_u64 era;
    e6b_u64 doe;
    e6b_u64 yoe;
    e6b_u64 y;
    e6b_u64 doy;
    e6b_u64 mp;
    e6b_u64 d;
    e6b_u64 m;

    z   = total_days + (e6b_u64)306UL;
    era = z / (e6b_u64)146097UL;
    doe = z - (era * (e6b_u64)146097UL);
    yoe = (doe - (doe / (e6b_u64)1460UL) + (doe / (e6b_u64)36524UL) - (doe / (e6b_u64)146096UL))
          / (e6b_u64)365UL;
    y   = yoe + (era * (e6b_u64)400UL);
    doy = doe - ((yoe * (e6b_u64)365UL) + (yoe / (e6b_u64)4UL) - (yoe / (e6b_u64)100UL));
    mp  = ((e6b_u64)5UL * doy + (e6b_u64)2UL) / (e6b_u64)153UL;
    d   = doy - (((e6b_u64)153UL * mp + (e6b_u64)2UL) / (e6b_u64)5UL) + (e6b_u64)1UL;
    m   = (mp < (e6b_u64)10UL) ? (mp + (e6b_u64)3UL) : (mp - (e6b_u64)9UL);
    if (m <= (e6b_u64)2UL) {
        y += (e6b_u64)1UL;
    }

    *out_y = y;
    *out_m = m;
    *out_d = d;
}

/**
 * @brief Decompose an unsigned 64-bit elapsed duration in milliseconds into
 *        calendar & clock units.
 *
 * @param elapsed_time_milliseconds Elapsed duration in milliseconds (@c e6b_u64).
 * @param centuries                 Optional output receiving whole centuries (100 Gregorian years).
 * @param years                     Optional output receiving years.
 * @param months                    Optional output receiving months.
 * @param days                      Optional output receiving days.
 * @param hours                     Optional output receiving hours.
 * @param minutes                   Optional output receiving minutes.
 * @param seconds                   Optional output receiving seconds.
 * @param milliseconds              Optional output receiving milliseconds.
 * @return @c 1 (true) on success, or @c 0 (false) if all output pointers are @c NULL
 *         or a requested output component overflows its integer range.
 */
int e6b_format_elapsed_time_u64(const e6b_u64 elapsed_time_milliseconds,
                                e6b_i64 *centuries,
                                int *years,
                                int *months,
                                int *days,
                                int *hours,
                                int *minutes,
                                int *seconds,
                                int *milliseconds)
{
    const e6b_u64 ms_per_sec  = (e6b_u64)1000UL;
    const e6b_u64 ms_per_min  = (e6b_u64)60000UL;
    const e6b_u64 ms_per_hour = (e6b_u64)3600000UL;
    const e6b_u64 ms_per_day  = (e6b_u64)86400000UL;

    e6b_u64 total_days;
    e6b_u64 rem_ms;
    e6b_u64 civ_y;
    e6b_u64 civ_m;
    e6b_u64 civ_d;
    e6b_u64 total_years;
    e6b_u64 rem_months;
    e6b_u64 anc_y;
    e6b_u64 anc_m;
    e6b_u64 anc_d;
    e6b_u64 anc_days;
    e6b_u64 unconsumed_days;

    e6b_i64 out_c  = 0;
    int     out_y  = 0;
    int     out_mo = 0;
    int     out_d  = 0;
    int     out_h  = 0;
    int     out_mi = 0;
    int     out_s  = 0;
    int     out_ms = 0;

    if (centuries == NULL && years == NULL && months == NULL && days == NULL &&
        hours == NULL && minutes == NULL && seconds == NULL && milliseconds == NULL) {
        return 0;
    }

    total_days = elapsed_time_milliseconds / ms_per_day;
    rem_ms     = elapsed_time_milliseconds % ms_per_day;

    anc_y = (e6b_u64)1UL;
    anc_m = (e6b_u64)1UL;
    anc_d = (e6b_u64)1UL;

    if (centuries != NULL || years != NULL || months != NULL) {
        e6b_civil_from_days_0001(total_days, &civ_y, &civ_m, &civ_d);
        total_years = civ_y - (e6b_u64)1UL;
        rem_months  = civ_m - (e6b_u64)1UL;

        if (centuries != NULL) {
            e6b_u64 c_val = total_years / (e6b_u64)100UL;
            out_c = (e6b_i64)c_val;
            anc_y = (e6b_u64)1UL + (c_val * (e6b_u64)100UL);
        }

        if (years != NULL) {
            e6b_u64 y_val = ((e6b_u64)1UL + total_years) - anc_y;
            if (y_val > (e6b_u64)INT_MAX) {
                return 0;
            }
            out_y = (int)y_val;
            anc_y = (e6b_u64)1UL + total_years;
        }

        if (months != NULL) {
            e6b_u64 mo_val = ((((e6b_u64)1UL + total_years) - anc_y) * (e6b_u64)12UL) + rem_months;
            if (mo_val > (e6b_u64)INT_MAX) {
                return 0;
            }
            out_mo = (int)mo_val;
            anc_y  = (e6b_u64)1UL + total_years;
            anc_m  = (e6b_u64)1UL + rem_months;
        }

        anc_days = e6b_days_since_0001(anc_y, anc_m, anc_d);
        unconsumed_days = total_days - anc_days;
    } else {
        unconsumed_days = total_days;
    }

    if (days != NULL) {
        if (unconsumed_days > (e6b_u64)INT_MAX) {
            return 0;
        }
        out_d = (int)unconsumed_days;
        unconsumed_days = (e6b_u64)0UL;
    }

    if (hours != NULL || minutes != NULL || seconds != NULL || milliseconds != NULL) {
        rem_ms += unconsumed_days * ms_per_day;

        if (hours != NULL) {
            e6b_u64 h_val = rem_ms / ms_per_hour;
            if (h_val > (e6b_u64)INT_MAX) {
                return 0;
            }
            out_h = (int)h_val;
            rem_ms %= ms_per_hour;
        }

        if (minutes != NULL) {
            e6b_u64 mi_val = rem_ms / ms_per_min;
            if (mi_val > (e6b_u64)INT_MAX) {
                return 0;
            }
            out_mi = (int)mi_val;
            rem_ms %= ms_per_min;
        }

        if (seconds != NULL) {
            e6b_u64 s_val = rem_ms / ms_per_sec;
            if (s_val > (e6b_u64)INT_MAX) {
                return 0;
            }
            out_s = (int)s_val;
            rem_ms %= ms_per_sec;
        }

        if (milliseconds != NULL) {
            if (rem_ms > (e6b_u64)INT_MAX) {
                return 0;
            }
            out_ms = (int)rem_ms;
        }
    }

    if (centuries != NULL)    { *centuries    = out_c;  }
    if (years != NULL)        { *years        = out_y;  }
    if (months != NULL)       { *months       = out_mo; }
    if (days != NULL)         { *days         = out_d;  }
    if (hours != NULL)        { *hours        = out_h;  }
    if (minutes != NULL)      { *minutes      = out_mi; }
    if (seconds != NULL)      { *seconds      = out_s;  }
    if (milliseconds != NULL) { *milliseconds = out_ms; }

    return 1;
}

/**
 * @brief Decompose an elapsed duration in milliseconds (@c double, compatible
 *        with @c dg_datetime / @c dg_dt_ms_span) into calendar & clock units.
 *
 * @param elapsed_time_milliseconds Non-negative finite elapsed time in milliseconds.
 * @param centuries                 Optional output receiving whole centuries (100 Gregorian years).
 * @param years                     Optional output receiving years.
 * @param months                    Optional output receiving months.
 * @param days                      Optional output receiving days.
 * @param hours                     Optional output receiving hours.
 * @param minutes                   Optional output receiving minutes.
 * @param seconds                   Optional output receiving seconds.
 * @param milliseconds              Optional output receiving milliseconds.
 * @return @c 1 (true) on success, or @c 0 (false) if all output pointers are @c NULL,
 *         @p elapsed_time_milliseconds is invalid/negative, or an output overflows.
 */
int e6b_format_elapsed_time(const double elapsed_time_milliseconds,
                            e6b_i64 *centuries,
                            int *years,
                            int *months,
                            int *days,
                            int *hours,
                            int *minutes,
                            int *seconds,
                            int *milliseconds)
{
    double rounded;

    if (centuries == NULL && years == NULL && months == NULL && days == NULL &&
        hours == NULL && minutes == NULL && seconds == NULL && milliseconds == NULL) {
        return 0;
    }

    if (!e6b_is_nonneg_finite(elapsed_time_milliseconds)) {
        return 0;
    }

    rounded = floor(elapsed_time_milliseconds + 0.5);

    /* Guard against double-to-u64 conversion overflow */
    if (sizeof(e6b_u64) >= 8) {
        if (rounded > 18446744073709549568.0) {
            return 0;
        }
    } else {
        if (rounded > (double)(~(e6b_u64)0)) {
            return 0;
        }
    }

    return e6b_format_elapsed_time_u64((e6b_u64)rounded,
                                       centuries, years, months, days,
                                       hours, minutes, seconds, milliseconds);
}

/* =========================================================================
 * METAR / SPECI / TAF Buffer Decoder (Zero-Dependency ANSI C89)
 * ========================================================================= */

static int e6b_is_space(const char c)
{
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v') ? 1 : 0;
}

static int e6b_is_digit(const char c)
{
    return (c >= '0' && c <= '9') ? 1 : 0;
}

static int e6b_is_alpha(const char c)
{
    return ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) ? 1 : 0;
}

static char e6b_to_upper(const char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static size_t e6b_next_token(const char **cursor, char *tok, const size_t tok_cap)
{
    const char *p = *cursor;
    size_t len = 0;

    while (*p != '\0' && e6b_is_space(*p)) {
        p++;
    }
    if (*p == '\0') {
        *cursor = p;
        if (tok_cap > 0) {
            tok[0] = '\0';
        }
        return 0;
    }

    while (*p != '\0' && !e6b_is_space(*p)) {
        if (len + 1 < tok_cap) {
            tok[len++] = e6b_to_upper(*p);
        }
        p++;
    }
    *cursor = p;

    /* Strip trailing WMO/ICAO end-of-bulletin '=' markers */
    while (len > 0 && tok[len - 1] == '=') {
        len--;
    }
    if (tok_cap > 0) {
        tok[len] = '\0';
    }
    return len;
}

static int e6b_parse_digits(const char *s, const size_t n, int *out_val)
{
    int v = 0;
    size_t i;

    if (n == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (!e6b_is_digit(s[i])) {
            return 0;
        }
        v = (v * 10) + (int)(s[i] - '0');
    }
    *out_val = v;
    return 1;
}

static int e6b_is_valid_period(const char *tok, const size_t len)
{
    int a, b;
    if (len != 9 || tok[4] != '/') {
        return 0;
    }
    return (e6b_parse_digits(tok, 4, &a) && e6b_parse_digits(tok + 5, 4, &b)) ? 1 : 0;
}

static int e6b_is_issue_time(const char *tok, const size_t len)
{
    int v;
    if (len != 7 || tok[6] != 'Z') {
        return 0;
    }
    return e6b_parse_digits(tok, 6, &v);
}

static int e6b_is_station_icao(const char *tok, const size_t len)
{
    size_t i;

    if (len != 4 || !e6b_is_alpha(tok[0])) {
        return 0;
    }
    for (i = 1; i < 4; i++) {
        if (!e6b_is_alpha(tok[i]) && !e6b_is_digit(tok[i])) {
            return 0;
        }
    }
    if (strcmp(tok, "AUTO") == 0 || strcmp(tok, "CORR") == 0 ||
        strcmp(tok, "PROB") == 0 || strcmp(tok, "RMK") == 0) {
        return 0;
    }
    return 1;
}

static int e6b_parse_wind_token(const char *tok,
                                const size_t len,
                                int *out_var,
                                double *out_dir_rad,
                                double *out_spd_kts,
                                double *out_gust_kts)
{
    const double mps_to_kts = 3600.0 / 1852.0;
    const double kmh_to_kts = 1.0 / 1.852;
    size_t body_len;
    double unit_scale;
    int is_var = 0;
    int dir_deg = 0;
    int spd = 0;
    int gust = 0;
    size_t pos;
    size_t spd_start;
    size_t spd_len;

    if (len < 7) {
        return 0;
    }
    if (len >= 2 && tok[len - 2] == 'K' && tok[len - 1] == 'T') {
        body_len = len - 2;
        unit_scale = 1.0;
    } else if (len >= 3 && tok[len - 3] == 'M' && tok[len - 2] == 'P' && tok[len - 1] == 'S') {
        body_len = len - 3;
        unit_scale = mps_to_kts;
    } else if (len >= 3 && tok[len - 3] == 'K' && tok[len - 2] == 'M' && tok[len - 1] == 'H') {
        body_len = len - 3;
        unit_scale = kmh_to_kts;
    } else {
        return 0;
    }

    if (body_len < 5) {
        return 0;
    }

    if (tok[0] == 'V' && tok[1] == 'R' && tok[2] == 'B') {
        is_var = 1;
    } else {
        if (!e6b_parse_digits(tok, 3, &dir_deg) || dir_deg > 360) {
            return 0;
        }
    }

    pos = 3;
    spd_start = pos;
    while (pos < body_len && e6b_is_digit(tok[pos])) {
        pos++;
    }
    spd_len = pos - spd_start;
    if (spd_len < 2 || spd_len > 3 || !e6b_parse_digits(tok + spd_start, spd_len, &spd)) {
        return 0;
    }

    if (pos < body_len) {
        size_t g_len;
        if (tok[pos] != 'G') {
            return 0;
        }
        pos++;
        g_len = body_len - pos;
        if (g_len < 2 || g_len > 3 || !e6b_parse_digits(tok + pos, g_len, &gust)) {
            return 0;
        }
    }

    *out_var      = is_var;
    *out_dir_rad  = is_var ? -1.0 : e6b_normalize_radians(((double)dir_deg) * E6B_RADIANS);
    *out_spd_kts  = ((double)spd) * unit_scale;
    *out_gust_kts = ((double)gust) * unit_scale;
    return 1;
}

static int e6b_parse_wind_var_sector(const char *tok,
                                     const size_t len,
                                     double *from_rad,
                                     double *to_rad)
{
    int a, b;

    if (len != 7 || tok[3] != 'V') {
        return 0;
    }
    if (!e6b_parse_digits(tok, 3, &a) || !e6b_parse_digits(tok + 4, 3, &b)) {
        return 0;
    }
    if (a > 360 || b > 360) {
        return 0;
    }
    *from_rad = e6b_normalize_radians(((double)a) * E6B_RADIANS);
    *to_rad   = e6b_normalize_radians(((double)b) * E6B_RADIANS);
    return 1;
}

static int e6b_parse_vis_sm(const char *tok,
                            const size_t len,
                            const double whole_prefix,
                            double *out_m)
{
    size_t start = 0;
    size_t body_end;
    size_t slash = 0;
    int has_slash = 0;
    size_t i;
    double sm = 0.0;

    if (len < 3 || tok[len - 2] != 'S' || tok[len - 1] != 'M') {
        return 0;
    }
    body_end = len - 2;
    if (tok[0] == 'P' || tok[0] == 'M') {
        start = 1;
    }
    if (start >= body_end) {
        return 0;
    }

    for (i = start; i < body_end; i++) {
        if (tok[i] == '/') {
            if (has_slash) {
                return 0;
            }
            has_slash = 1;
            slash = i;
        } else if (!e6b_is_digit(tok[i])) {
            return 0;
        }
    }

    if (has_slash) {
        int num = 0;
        int den = 0;
        if (slash <= start || slash + 1 >= body_end) {
            return 0;
        }
        if (!e6b_parse_digits(tok + start, slash - start, &num) ||
            !e6b_parse_digits(tok + slash + 1, body_end - (slash + 1), &den) ||
            den <= 0) {
            return 0;
        }
        sm = whole_prefix + (((double)num) / ((double)den));
    } else {
        int whole = 0;
        if (!e6b_parse_digits(tok + start, body_end - start, &whole)) {
            return 0;
        }
        sm = (double)whole;
    }

    *out_m = E6B_SM_TO_M(sm);
    return 1;
}

static int e6b_parse_vis_metric(const char *tok, const size_t len, double *out_m)
{
    int v = 0;

    /* 4-digit ICAO visibility in metres, with optional NDV or compass suffix */
    if (len >= 4 && e6b_parse_digits(tok, 4, &v)) {
        if (len == 4) {
            *out_m = (double)v;
            return 1;
        }
        if (strcmp(tok + 4, "NDV") == 0 ||
            strcmp(tok + 4, "N") == 0  || strcmp(tok + 4, "NE") == 0 ||
            strcmp(tok + 4, "E") == 0  || strcmp(tok + 4, "SE") == 0 ||
            strcmp(tok + 4, "S") == 0  || strcmp(tok + 4, "SW") == 0 ||
            strcmp(tok + 4, "W") == 0  || strcmp(tok + 4, "NW") == 0) {
            *out_m = (double)v;
            return 1;
        }
        return 0;
    }

    /* Kilometre visibility token (e.g. 5KM, 10KM) */
    if (len >= 3 && len <= 4 && tok[len - 2] == 'K' && tok[len - 1] == 'M') {
        if (e6b_parse_digits(tok, len - 2, &v)) {
            *out_m = ((double)v) * 1000.0;
            return 1;
        }
    }

    return 0;
}

static int e6b_parse_cloud_token(const char *tok, const size_t len, e6b_cloud_layer *layer)
{
    e6b_cloud_cover cov = E6B_CLOUD_NONE;
    size_t hpos = 0;
    int h_hundreds = 0;
    double height_ft = -1.0;
    int is_cb = 0;
    int is_tcu = 0;

    if (strcmp(tok, "SKC") == 0 || strcmp(tok, "CLR") == 0 ||
        strcmp(tok, "NSC") == 0 || strcmp(tok, "NCD") == 0) {
        layer->cover     = E6B_CLOUD_SKC;
        layer->height_ft = -1.0;
        layer->is_cb     = 0;
        layer->is_tcu    = 0;
        return 1;
    }

    if (len >= 5 && tok[0] == 'V' && tok[1] == 'V') {
        cov = E6B_CLOUD_VV;
        hpos = 2;
    } else if (len >= 6) {
        if (tok[0] == 'F' && tok[1] == 'E' && tok[2] == 'W') {
            cov = E6B_CLOUD_FEW;
            hpos = 3;
        } else if (tok[0] == 'S' && tok[1] == 'C' && tok[2] == 'T') {
            cov = E6B_CLOUD_SCT;
            hpos = 3;
        } else if (tok[0] == 'B' && tok[1] == 'K' && tok[2] == 'N') {
            cov = E6B_CLOUD_BKN;
            hpos = 3;
        } else if (tok[0] == 'O' && tok[1] == 'V' && tok[2] == 'C') {
            cov = E6B_CLOUD_OVC;
            hpos = 3;
        } else {
            return 0;
        }
    } else {
        return 0;
    }

    if (hpos + 3 > len) {
        return 0;
    }

    if (tok[hpos] == '/' && tok[hpos + 1] == '/' && tok[hpos + 2] == '/') {
        height_ft = -1.0;
    } else if (e6b_parse_digits(tok + hpos, 3, &h_hundreds)) {
        height_ft = ((double)h_hundreds) * 100.0;
    } else {
        return 0;
    }

    if (hpos + 3 < len) {
        const char *suf = tok + hpos + 3;
        if (strcmp(suf, "CB") == 0) {
            is_cb = 1;
        } else if (strcmp(suf, "TCU") == 0) {
            is_tcu = 1;
        } else if (strcmp(suf, "///") != 0) {
            return 0;
        }
    }

    layer->cover     = cov;
    layer->height_ft = height_ft;
    layer->is_cb     = is_cb;
    layer->is_tcu    = is_tcu;
    return 1;
}

static int e6b_parse_signed_temp2(const char *s, const size_t len, double *out_c)
{
    int neg = 0;
    int val = 0;

    if (len == 3 && s[0] == 'M') {
        neg = 1;
        if (!e6b_parse_digits(s + 1, 2, &val)) {
            return 0;
        }
    } else if (len == 2) {
        if (!e6b_parse_digits(s, 2, &val)) {
            return 0;
        }
    } else {
        return 0;
    }

    *out_c = neg ? -((double)val) : (double)val;
    return 1;
}

static int e6b_parse_temp_dew_token(const char *tok,
                                    const size_t len,
                                    int *has_t,
                                    double *t_c,
                                    int *has_td,
                                    double *td_c)
{
    size_t slash = 0;
    int found = 0;
    size_t i;
    double tv = 0.0;
    double tdv = 0.0;
    size_t right_len;

    if (len < 3 || len > 7) {
        return 0;
    }
    for (i = 0; i < len; i++) {
        if (tok[i] == '/') {
            if (found) {
                return 0;
            }
            found = 1;
            slash = i;
        }
    }
    if (!found || slash < 2 || slash > 3) {
        return 0;
    }
    if (!e6b_parse_signed_temp2(tok, slash, &tv)) {
        return 0;
    }

    right_len = len - (slash + 1);
    if (right_len == 0 ||
        (right_len == 2 && tok[slash + 1] == '/' && tok[slash + 2] == '/') ||
        (right_len == 3 && tok[slash + 1] == '/' && tok[slash + 2] == '/' && tok[slash + 3] == '/')) {
        *has_t  = 1;
        *t_c    = tv;
        *has_td = 0;
        *td_c   = E6B_INVALID_TEMP;
        return 1;
    }

    if (!e6b_parse_signed_temp2(tok + slash + 1, right_len, &tdv)) {
        return 0;
    }

    *has_t  = 1;
    *t_c    = tv;
    *has_td = 1;
    *td_c   = tdv;
    return 1;
}

static int e6b_parse_altimeter_token(const char *tok, const size_t len, double *out_hpa)
{
    int v = 0;

    /* Standard ICAO QNH: Q1012 */
    if (len == 5 && tok[0] == 'Q' && e6b_parse_digits(tok + 1, 4, &v)) {
        if (v >= 800 && v <= 1100) {
            *out_hpa = (double)v;
            return 1;
        }
        return 0;
    }

    /* North American inHg: A2992 */
    if (len == 5 && tok[0] == 'A' && e6b_parse_digits(tok + 1, 4, &v)) {
        if (v >= 2500 && v <= 3300) {
            *out_hpa = E6B_INHG_TO_HPA(((double)v) / 100.0);
            return 1;
        }
        return 0;
    }

    /* Military / TAF QNH formats: QNH2992INS, QNH1013, QNH1013HPA */
    if (len == 10 && tok[0] == 'Q' && tok[1] == 'N' && tok[2] == 'H' &&
        strcmp(tok + 7, "INS") == 0 && e6b_parse_digits(tok + 3, 4, &v)) {
        if (v >= 2500 && v <= 3300) {
            *out_hpa = E6B_INHG_TO_HPA(((double)v) / 100.0);
            return 1;
        }
        return 0;
    }
    if ((len == 7 || (len == 10 && strcmp(tok + 7, "HPA") == 0)) &&
        tok[0] == 'Q' && tok[1] == 'N' && tok[2] == 'H' &&
        e6b_parse_digits(tok + 3, 4, &v)) {
        if (v >= 800 && v <= 1100) {
            *out_hpa = (double)v;
            return 1;
        }
        return 0;
    }

    return 0;
}

static int e6b_parse_rmk_precise_temp(const char *tok,
                                      const size_t len,
                                      double *out_t_c,
                                      int *out_has_td,
                                      double *out_td_c)
{
    int t_tenths = 0;
    int td_tenths = 0;

    if ((len != 5 && len != 9) || tok[0] != 'T') {
        return 0;
    }
    if ((tok[1] != '0' && tok[1] != '1') || !e6b_parse_digits(tok + 2, 3, &t_tenths)) {
        return 0;
    }
    *out_t_c = (tok[1] == '1') ? -(((double)t_tenths) / 10.0) : (((double)t_tenths) / 10.0);

    if (len == 9) {
        if ((tok[5] != '0' && tok[5] != '1') || !e6b_parse_digits(tok + 6, 3, &td_tenths)) {
            return 0;
        }
        *out_has_td = 1;
        *out_td_c = (tok[5] == '1') ? -(((double)td_tenths) / 10.0) : (((double)td_tenths) / 10.0);
    } else {
        *out_has_td = 0;
        *out_td_c = E6B_INVALID_TEMP;
    }
    return 1;
}

static void e6b_init_metar_change(e6b_metar_change *chg)
{
    memset(chg, 0, sizeof(*chg));
    chg->wind_dir_rad    = -1.0;
    chg->wind_speed_kts  = -1.0;
    chg->wind_gust_kts   = 0.0;
    chg->visibility_m    = -1.0;
    chg->ceiling_ft      = -1.0;
    chg->lowest_cloud_ft = -1.0;
}

static void e6b_record_cloud(const e6b_cloud_layer *layer,
                             e6b_cloud_layer *arr,
                             int *count,
                             int *has_ceiling,
                             double *ceiling_ft,
                             double *lowest_cloud_ft)
{
    if (*count < E6B_METAR_MAX_CLOUDS) {
        arr[*count] = *layer;
        (*count)++;
    }
    if (layer->height_ft >= 0.0) {
        if (layer->cover >= E6B_CLOUD_FEW) {
            if (*lowest_cloud_ft < 0.0 || layer->height_ft < *lowest_cloud_ft) {
                *lowest_cloud_ft = layer->height_ft;
            }
        }
        if (layer->cover == E6B_CLOUD_BKN ||
            layer->cover == E6B_CLOUD_OVC ||
            layer->cover == E6B_CLOUD_VV) {
            if (!(*has_ceiling) || layer->height_ft < *ceiling_ft) {
                *ceiling_ft = layer->height_ft;
                *has_ceiling = 1;
            }
        }
    }
}

static int e6b_is_change_keyword(const char *tok, const size_t len)
{
    int dummy;
    if (strcmp(tok, "BECMG") == 0 || strcmp(tok, "TEMPO") == 0 ||
        strcmp(tok, "PROB30") == 0 || strcmp(tok, "PROB40") == 0) {
        return 1;
    }
    if (len == 8 && tok[0] == 'F' && tok[1] == 'M' && e6b_parse_digits(tok + 2, 6, &dummy)) {
        return 1;
    }
    return 0;
}

/**
 * @brief Decode a raw METAR, SPECI, or TAF text buffer into structured aviation values.
 *
 * @param buffer NUL-terminated raw METAR/SPECI/TAF text buffer.
 * @param out    Destination ::e6b_metar structure (must not be @c NULL).
 * @return @c 1 (true) on success, or @c 0 (false) on invalid/unrecognizable input.
 */
int e6b_decode_metar(const char *buffer, e6b_metar *out)
{
    const char *cursor;
    char tok[32];
    size_t len;
    int in_rmk = 0;
    int active_change = -1;
    int pending_vis_whole = -1;
    int decoded_any = 0;

    if (buffer == NULL || out == NULL) {
        return 0;
    }

    memset(out, 0, sizeof(*out));
    out->report_type       = E6B_REPORT_UNKNOWN;
    out->wind_dir_rad      = -1.0;
    out->wind_speed_kts    = -1.0;
    out->wind_gust_kts     = 0.0;
    out->wind_var_from_rad = -1.0;
    out->wind_var_to_rad   = -1.0;
    out->visibility_m      = -1.0;
    out->ceiling_ft        = -1.0;
    out->lowest_cloud_ft   = -1.0;
    out->temperature_c     = E6B_INVALID_TEMP;
    out->dewpoint_c        = E6B_INVALID_TEMP;
    out->altimeter_hpa     = -1.0;

    cursor = buffer;
    while ((len = e6b_next_token(&cursor, tok, sizeof(tok))) > 0) {
        /* Skip optional NOAA header timestamps (YYYY/MM/DD or HH:MM) before station */
        if (out->station[0] == '\0' && active_change < 0) {
            int d1, d2, d3;
            if (len == 10 && tok[4] == '/' && tok[7] == '/' &&
                e6b_parse_digits(tok, 4, &d1) &&
                e6b_parse_digits(tok + 5, 2, &d2) &&
                e6b_parse_digits(tok + 8, 2, &d3)) {
                continue;
            }
            if (len == 5 && tok[2] == ':' &&
                e6b_parse_digits(tok, 2, &d1) && e6b_parse_digits(tok + 3, 2, &d2)) {
                continue;
            }
        }

        /* Remarks section (METAR/SPECI) */
        if (in_rmk) {
            double rt = 0.0;
            double rtd = E6B_INVALID_TEMP;
            int rhas_td = 0;
            if (e6b_parse_rmk_precise_temp(tok, len, &rt, &rhas_td, &rtd)) {
                out->has_temperature = 1;
                out->temperature_c   = rt;
                if (rhas_td) {
                    out->has_dewpoint = 1;
                    out->dewpoint_c   = rtd;
                }
                decoded_any = 1;
            }
            continue;
        }

        if (strcmp(tok, "RMK") == 0) {
            in_rmk = 1;
            pending_vis_whole = -1;
            continue;
        }

        /* Report header keywords */
        if (active_change < 0 && out->station[0] == '\0') {
            if (strcmp(tok, "METAR") == 0) {
                out->report_type = E6B_REPORT_METAR;
                continue;
            }
            if (strcmp(tok, "SPECI") == 0) {
                out->report_type = E6B_REPORT_SPECI;
                continue;
            }
            if (strcmp(tok, "TAF") == 0) {
                out->report_type = E6B_REPORT_TAF;
                continue;
            }
            if (strcmp(tok, "AMD") == 0) {
                out->is_amended = 1;
                continue;
            }
            if (strcmp(tok, "COR") == 0) {
                out->is_corrected = 1;
                continue;
            }
            if (e6b_is_station_icao(tok, len)) {
                memcpy(out->station, tok, 5);
                if (out->report_type == E6B_REPORT_UNKNOWN) {
                    out->report_type = E6B_REPORT_METAR;
                }
                decoded_any = 1;
                continue;
            }
        }

        if (strcmp(tok, "AUTO") == 0) {
            out->is_auto = 1;
            pending_vis_whole = -1;
            continue;
        }
        if (strcmp(tok, "COR") == 0) {
            out->is_corrected = 1;
            pending_vis_whole = -1;
            continue;
        }
        if (strcmp(tok, "AMD") == 0) {
            out->is_amended = 1;
            pending_vis_whole = -1;
            continue;
        }
        if (strcmp(tok, "NOSIG") == 0) {
            pending_vis_whole = -1;
            continue;
        }

        /* TAF / trend change group boundary */
        if (e6b_is_change_keyword(tok, len)) {
            pending_vis_whole = -1;
            /* Merge "PROB30 TEMPO" / "PROB40 TEMPO" into a single change group */
            if (active_change >= 0 &&
                strcmp(tok, "TEMPO") == 0 &&
                (strcmp(out->changes[active_change].type, "PROB30") == 0 ||
                 strcmp(out->changes[active_change].type, "PROB40") == 0) &&
                out->changes[active_change].period[0] == '\0') {
                size_t cur_len = strlen(out->changes[active_change].type);
                if (cur_len + 6 < sizeof(out->changes[active_change].type)) {
                    memcpy(out->changes[active_change].type + cur_len, " TEMPO", 7);
                }
                continue;
            }
            if (out->change_count < E6B_METAR_MAX_CHANGES) {
                active_change = out->change_count++;
                e6b_init_metar_change(&out->changes[active_change]);
                if (len == 8 && tok[0] == 'F' && tok[1] == 'M') {
                    memcpy(out->changes[active_change].type, "FM", 3);
                    memcpy(out->changes[active_change].period, tok + 2, 7);
                } else {
                    size_t copy_n = (len < sizeof(out->changes[active_change].type) - 1)
                                    ? len
                                    : (sizeof(out->changes[active_change].type) - 1);
                    memcpy(out->changes[active_change].type, tok, copy_n);
                    out->changes[active_change].type[copy_n] = '\0';
                }
            } else {
                active_change = E6B_METAR_MAX_CHANGES; /* Overflow sentinel: stop mutating primary */
            }
            continue;
        }

        /* Ignore tokens if change group array is full */
        if (active_change >= E6B_METAR_MAX_CHANGES) {
            continue;
        }

        /* Active TAF change group decoding */
        if (active_change >= 0) {
            e6b_metar_change *chg = &out->changes[active_change];
            int wvar = 0;
            double wdir = -1.0, wspd = -1.0, wgust = 0.0;
            double vis_m = -1.0;
            e6b_cloud_layer cl;

            if (chg->period[0] == '\0' && e6b_is_valid_period(tok, len)) {
                memcpy(chg->period, tok, 10);
                pending_vis_whole = -1;
                continue;
            }
            if (strcmp(tok, "CAVOK") == 0) {
                chg->cavok          = 1;
                chg->has_visibility = 1;
                chg->visibility_m   = 10000.0;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
            if (!chg->has_wind && e6b_parse_wind_token(tok, len, &wvar, &wdir, &wspd, &wgust)) {
                chg->has_wind       = 1;
                chg->wind_variable  = wvar;
                chg->wind_dir_rad   = wdir;
                chg->wind_speed_kts = wspd;
                chg->wind_gust_kts  = wgust;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
            if (!chg->has_visibility &&
                e6b_parse_vis_sm(tok, len, (pending_vis_whole >= 0) ? (double)pending_vis_whole : 0.0, &vis_m)) {
                chg->has_visibility = 1;
                chg->visibility_m   = vis_m;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
            if (!chg->has_visibility && e6b_parse_vis_metric(tok, len, &vis_m)) {
                chg->has_visibility = 1;
                chg->visibility_m   = vis_m;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
            if (e6b_parse_cloud_token(tok, len, &cl)) {
                e6b_record_cloud(&cl, chg->clouds, &chg->cloud_count,
                                 &chg->has_ceiling, &chg->ceiling_ft, &chg->lowest_cloud_ft);
                pending_vis_whole = -1;
                decoded_any       = 1;
                continue;
            }
            /* Check for standalone integer prefix before fractional SM (e.g. "1 1/2SM") */
            if (!chg->has_visibility && len >= 1 && len <= 2 && e6b_parse_digits(tok, len, &pending_vis_whole)) {
                continue;
            }
            pending_vis_whole = -1;
            continue;
        }

        /* Primary METAR / SPECI / TAF body decoding */
        if (out->issue_time[0] == '\0' && e6b_is_issue_time(tok, len)) {
            memcpy(out->issue_time, tok, 8);
            pending_vis_whole = -1;
            continue;
        }

        if (out->valid_period[0] == '\0' && e6b_is_valid_period(tok, len)) {
            memcpy(out->valid_period, tok, 10);
            if (out->report_type == E6B_REPORT_UNKNOWN || out->report_type == E6B_REPORT_METAR) {
                out->report_type = E6B_REPORT_TAF;
            }
            pending_vis_whole = -1;
            continue;
        }

        if (strcmp(tok, "CAVOK") == 0) {
            out->cavok          = 1;
            out->has_visibility = 1;
            out->visibility_m   = 10000.0;
            pending_vis_whole   = -1;
            decoded_any         = 1;
            continue;
        }

        {
            int wvar = 0;
            double wdir = -1.0, wspd = -1.0, wgust = 0.0;
            if (!out->has_wind && e6b_parse_wind_token(tok, len, &wvar, &wdir, &wspd, &wgust)) {
                out->has_wind       = 1;
                out->wind_variable  = wvar;
                out->wind_dir_rad   = wdir;
                out->wind_speed_kts = wspd;
                out->wind_gust_kts  = wgust;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
        }

        {
            double vfrom = -1.0, vto = -1.0;
            if (out->has_wind && !out->has_wind_var_sector &&
                e6b_parse_wind_var_sector(tok, len, &vfrom, &vto)) {
                out->has_wind_var_sector = 1;
                out->wind_var_from_rad   = vfrom;
                out->wind_var_to_rad     = vto;
                pending_vis_whole        = -1;
                continue;
            }
        }

        {
            double vis_m = -1.0;
            if (!out->has_visibility &&
                e6b_parse_vis_sm(tok, len, (pending_vis_whole >= 0) ? (double)pending_vis_whole : 0.0, &vis_m)) {
                out->has_visibility = 1;
                out->visibility_m   = vis_m;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
            if (!out->has_visibility && e6b_parse_vis_metric(tok, len, &vis_m)) {
                out->has_visibility = 1;
                out->visibility_m   = vis_m;
                pending_vis_whole   = -1;
                decoded_any         = 1;
                continue;
            }
        }

        {
            e6b_cloud_layer cl;
            if (e6b_parse_cloud_token(tok, len, &cl)) {
                e6b_record_cloud(&cl, out->clouds, &out->cloud_count,
                                 &out->has_ceiling, &out->ceiling_ft, &out->lowest_cloud_ft);
                pending_vis_whole = -1;
                decoded_any       = 1;
                continue;
            }
        }

        {
            int ht = 0, htd = 0;
            double tc = E6B_INVALID_TEMP, tdc = E6B_INVALID_TEMP;
            if (!out->has_temperature &&
                e6b_parse_temp_dew_token(tok, len, &ht, &tc, &htd, &tdc)) {
                out->has_temperature = ht;
                out->temperature_c   = tc;
                out->has_dewpoint    = htd;
                out->dewpoint_c      = tdc;
                pending_vis_whole    = -1;
                decoded_any          = 1;
                continue;
            }
        }

        {
            double hpa = -1.0;
            if (!out->has_altimeter && e6b_parse_altimeter_token(tok, len, &hpa)) {
                out->has_altimeter = 1;
                out->altimeter_hpa = hpa;
                pending_vis_whole  = -1;
                decoded_any        = 1;
                continue;
            }
        }

        /* Remember whole-mile integer before a fractional SM token (e.g. "1 1/2SM") */
        if (!out->has_visibility && len >= 1 && len <= 2 && e6b_parse_digits(tok, len, &pending_vis_whole)) {
            continue;
        }
        pending_vis_whole = -1;
    }

    return decoded_any;
}

/**
 * @brief Convert 3D Cartesian coordinates (Y-up) to spherical coordinates
 *        (latitude, longitude in degrees, and radius).
 *
 * @param x   Cartesian X coordinate (right / 90 deg E axis; must be finite).
 * @param y   Cartesian Y coordinate (top / North Pole axis; must be finite).
 * @param z   Cartesian Z coordinate (out-of-screen / Prime Meridian axis; must be finite).
 * @param lat Optional out-parameter receiving latitude in degrees `[-90.0, +90.0]`.
 * @param lon Optional out-parameter receiving longitude in degrees `[-180.0, +180.0]`.
 * @param r   Optional out-parameter receiving radial distance `>= 0.0`.
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or all outputs are @c NULL.
 */
int e6b_ctos(const double x,
             const double y,
             const double z,
             double *lat,
             double *lon,
             double *r)
{
    double ax;
    double ay;
    double az;
    double max_abs;
    double sx;
    double sy;
    double sz;
    double radius;
    double out_lat;
    double out_lon;

    if (lat == NULL && lon == NULL && r == NULL) {
        return 0;
    }

    if (!e6b_is_finite(x) || !e6b_is_finite(y) || !e6b_is_finite(z)) {
        return 0;
    }

    ax = fabs(x);
    ay = fabs(y);
    az = fabs(z);

    max_abs = ax;
    if (ay > max_abs) {
        max_abs = ay;
    }
    if (az > max_abs) {
        max_abs = az;
    }

    /* Origin fast path: avoid 0/0 in y/r and C89 atan2(0, 0) domain error */
    if (max_abs == 0.0) {
        if (lat != NULL) { *lat = 0.0; }
        if (lon != NULL) { *lon = 0.0; }
        if (r != NULL)   { *r   = 0.0; }
        return 1;
    }

    /* Overflow/underflow-safe 3D Euclidean norm */
    sx = x / max_abs;
    sy = y / max_abs;
    sz = z / max_abs;
    radius = max_abs * sqrt((sx * sx) + (sy * sy) + (sz * sz));
    if (!e6b_is_pos_finite(radius)) {
        return 0;
    }

    out_lat = 90.0 - (E6B_SAFE_ARCCOS(y / radius) * E6B_DEGREES);
    if (out_lat == 0.0) {
        out_lat = 0.0; /* eliminate -0.0 */
    }

    /* Guard C89 atan2(0, 0) at exact North/South Poles (x == 0 && z == 0) */
    if (x == 0.0 && z == 0.0) {
        out_lon = 0.0;
    } else {
        out_lon = atan2(x, z) * E6B_DEGREES;
        if (out_lon == 0.0) {
            out_lon = 0.0;
        }
    }

    if (lat != NULL) { *lat = out_lat; }
    if (lon != NULL) { *lon = out_lon; }
    if (r != NULL)   { *r   = radius;  }

    return 1;
}

/**
 * @brief Convert spherical coordinates (latitude, longitude in degrees, and
 *        radius) to 3D Cartesian coordinates (Y-up).
 *
 * @param x   Optional out-parameter receiving Cartesian X coordinate.
 * @param y   Optional out-parameter receiving Cartesian Y coordinate.
 * @param z   Optional out-parameter receiving Cartesian Z coordinate.
 * @param lat Latitude in degrees (`[-90.0, +90.0]`, must be finite).
 * @param lon Longitude in degrees (must be finite).
 * @param r   Radial distance (`>= 0.0`, must be finite).
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or all outputs are @c NULL.
 */
int e6b_stoc(double *x,
             double *y,
             double *z,
             const double lat,
             const double lon,
             const double r)
{
    double lat_rad;
    double lon_rad;
    double cos_lat;
    double sin_lat;
    double out_x;
    double out_y;
    double out_z;

    if (x == NULL && y == NULL && z == NULL) {
        return 0;
    }

    if (!e6b_is_finite(lat) || !e6b_is_finite(lon) || !e6b_is_nonneg_finite(r) ||
        lat < -90.0 || lat > 90.0) {
        return 0;
    }

    if (r == 0.0) {
        if (x != NULL) { *x = 0.0; }
        if (y != NULL) { *y = 0.0; }
        if (z != NULL) { *z = 0.0; }
        return 1;
    }

    /* Exact pole fast paths avoid cos(pi/2) ~ 6.12e-17 residual noise */
    if (lat == 90.0) {
        cos_lat = 0.0;
        sin_lat = 1.0;
    } else if (lat == -90.0) {
        cos_lat = 0.0;
        sin_lat = -1.0;
    } else {
        lat_rad = lat * E6B_RADIANS;
        cos_lat = cos(lat_rad);
        sin_lat = sin(lat_rad);
    }

    lon_rad = fmod(lon, 360.0) * E6B_RADIANS;
    out_x   = r * sin(lon_rad) * cos_lat;
    out_y   = r * sin_lat;
    out_z   = r * cos(lon_rad) * cos_lat;

    if (out_x == 0.0) { out_x = 0.0; }
    if (out_y == 0.0) { out_y = 0.0; }
    if (out_z == 0.0) { out_z = 0.0; }

    if (x != NULL) { *x = out_x; }
    if (y != NULL) { *y = out_y; }
    if (z != NULL) { *z = out_z; }

    return 1;
}

/**
 * @brief Convert spherical coordinates (latitude and longitude in degrees) to
 *        unit-sphere (`r = 1.0`) 3D Cartesian coordinates (Y-up).
 *
 * @param x   Optional out-parameter receiving unit-sphere Cartesian X coordinate.
 * @param y   Optional out-parameter receiving unit-sphere Cartesian Y coordinate.
 * @param z   Optional out-parameter receiving unit-sphere Cartesian Z coordinate.
 * @param lat Latitude in degrees (`[-90.0, +90.0]`, must be finite).
 * @param lon Longitude in degrees (must be finite).
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or all outputs are @c NULL.
 */
int e6b_stoce(double *x,
              double *y,
              double *z,
              const double lat,
              const double lon)
{
    double cos_lat;
    double out_y;

    if (x == NULL && y == NULL && z == NULL) {
        return 0;
    }

    if (!e6b_is_finite(lat) || !e6b_is_finite(lon) ||
        lat < -90.0 || lat > 90.0) {
        return 0;
    }

    /* Exact pole fast paths: zero trig calls needed */
    if (lat == 90.0 || lat == -90.0) {
        if (x != NULL) { *x = 0.0; }
        if (y != NULL) { *y = (lat > 0.0) ? 1.0 : -1.0; }
        if (z != NULL) { *z = 0.0; }
        return 1;
    }

    /* Equator fast path avoids sin(0) and cos(0) */
    if (lat == 0.0) {
        cos_lat = 1.0;
        out_y   = 0.0;
    } else {
        double lat_rad = lat * E6B_RADIANS;
        cos_lat = (x != NULL || z != NULL) ? cos(lat_rad) : 0.0;
        out_y   = (y != NULL) ? sin(lat_rad) : 0.0;
    }

    if (y != NULL) {
        *y = (out_y == 0.0) ? 0.0 : out_y;
    }

    if (x != NULL || z != NULL) {
        double lon_deg = (lon < -360.0 || lon > 360.0) ? fmod(lon, 360.0) : lon;
        double lon_rad = lon_deg * E6B_RADIANS;

        if (x != NULL) {
            double ox = sin(lon_rad) * cos_lat;
            *x = (ox == 0.0) ? 0.0 : ox;
        }
        if (z != NULL) {
            double oz = cos(lon_rad) * cos_lat;
            *z = (oz == 0.0) ? 0.0 : oz;
        }
    }

    return 1;
}

/**
 * @brief Interpolate an intermediate waypoint along the great-circle arc
 *        between two geographic coordinates.
 *
 * @param lat1    Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1    Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param lat2    Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2    Destination longitude in degrees (`[-180.0, 180.0]`).
 * @param percent Fraction along the great-circle arc (`[0.0, 1.0]`).
 * @param lat3    Optional out-parameter receiving interpolated latitude in degrees.
 * @param lon3    Optional out-parameter receiving interpolated longitude in degrees.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid inputs or both outputs @c NULL.
 */
int e6b_gcdist_interpolate(const double lat1,
                           const double lon1,
                           const double lat2,
                           const double lon2,
                           const double percent,
                           double *lat3,
                           double *lon3)
{
    double radius;
    double x1, y1, z1;
    double x2, y2, z2;
    double dot;
    double omega;
    double sin_omega;
    double px, py, pz;
    double out_r;

    if (lat3 == NULL && lon3 == NULL) {
        return 0;
    }

    if (!e6b_is_finite(lat1) || !e6b_is_finite(lon1) ||
        !e6b_is_finite(lat2) || !e6b_is_finite(lon2) ||
        !e6b_is_finite(percent) ||
        lat1 < -90.0 || lat1 > 90.0 ||
        lat2 < -90.0 || lat2 > 90.0 ||
        lon1 < -180.0 || lon1 > 180.0 ||
        lon2 < -180.0 || lon2 > 180.0 ||
        percent < 0.0 || percent > 1.0) {
        return 0;
    }

    /* Exact endpoint fast paths avoid floating-point drift at 0.0 and 1.0 */
    if (percent == 0.0) {
        if (lat3 != NULL) { *lat3 = lat1; }
        if (lon3 != NULL) { *lon3 = lon1; }
        return 1;
    }
    if (percent == 1.0) {
        if (lat3 != NULL) { *lat3 = lat2; }
        if (lon3 != NULL) { *lon3 = lon2; }
        return 1;
    }

    radius = (180.0 * E6B_DEGTOMETRES) / E6B_PI;
    if (!e6b_stoc(&x1, &y1, &z1, lat1, lon1, radius) ||
        !e6b_stoc(&x2, &y2, &z2, lat2, lon2, radius)) {
        return 0;
    }

    /* Normalized dot product cos(omega) on sphere of radius `radius` */
    dot = ((x1 * x2) + (y1 * y2) + (z1 * z2)) / (radius * radius);
    omega = E6B_SAFE_ARCCOS(dot);
    sin_omega = sin(omega);

    if (omega < 1.0e-9) {
        /* Near-coincident endpoints: chord lerp is exact to machine precision */
        px = x1 + ((x2 - x1) * percent);
        py = y1 + ((y2 - y1) * percent);
        pz = z1 + ((z2 - z1) * percent);
    } else if (sin_omega < 1.0e-12) {
        /* Antipodal endpoints (omega ~ pi): build deterministic orthogonal great circle */
        double ux, uy, uz;
        double ulen;
        double c_ang = cos(percent * E6B_PI);
        double s_ang = sin(percent * E6B_PI);

        /* Cross P1 with (0,1,0) unless near a pole, else with (1,0,0) */
        if (fabs(y1) < (0.9 * radius)) {
            ux = z1;
            uy = 0.0;
            uz = -x1;
        } else {
            ux = 0.0;
            uy = -z1;
            uz = y1;
        }
        ulen = sqrt((ux * ux) + (uy * uy) + (uz * uz));
        if (ulen <= 0.0) {
            return 0;
        }
        ux = (ux / ulen) * radius;
        uy = (uy / ulen) * radius;
        uz = (uz / ulen) * radius;

        px = (x1 * c_ang) + (ux * s_ang);
        py = (y1 * c_ang) + (uy * s_ang);
        pz = (z1 * c_ang) + (uz * s_ang);
    } else {
        /* Exact Spherical Linear Interpolation (SLERP) along great circle */
        double w1 = sin((1.0 - percent) * omega) / sin_omega;
        double w2 = sin(percent * omega) / sin_omega;
        px = (w1 * x1) + (w2 * x2);
        py = (w1 * y1) + (w2 * y2);
        pz = (w1 * z1) + (w2 * z2);
    }

    return e6b_ctos(px, py, pz, lat3, lon3, &out_r);
}

/**
 * @brief Compute the exact great-circle midpoint between two geographic coordinates.
 *
 * @param slat Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param slon Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param elat Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param elon Destination longitude in degrees (`[-180.0, 180.0]`).
 * @param mlat Optional out-parameter receiving midpoint latitude in degrees.
 * @param mlon Optional out-parameter receiving midpoint longitude in degrees.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid inputs or both outputs @c NULL.
 */
int e6b_midpoint(const double slat,
                 const double slon,
                 const double elat,
                 const double elon,
                 double *mlat,
                 double *mlon)
{
    double bx, by, bz;
    double ex, ey, ez;
    double mx, my, mz;
    double dummy;

    if (mlat == NULL && mlon == NULL) {
        return 0;
    }

    if (!e6b_is_finite(slat) || !e6b_is_finite(slon) ||
        !e6b_is_finite(elat) || !e6b_is_finite(elon) ||
        slat < -90.0 || slat > 90.0 ||
        elat < -90.0 || elat > 90.0 ||
        slon < -180.0 || slon > 180.0 ||
        elon < -180.0 || elon > 180.0) {
        return 0;
    }

    if (!e6b_stoce(&bx, &by, &bz, slat, slon) ||
        !e6b_stoce(&ex, &ey, &ez, elat, elon)) {
        return 0;
    }

    /* Direction of (B + E) equals (B + E) / 2 on the unit sphere */
    mx = bx + ex;
    my = by + ey;
    mz = bz + ez;

    /* Antipodal guard: opposite unit vectors cancel to zero */
    if (((mx * mx) + (my * my) + (mz * mz)) < 1.0e-24) {
        return e6b_gcdist_interpolate(slat, slon, elat, elon, 0.5, mlat, mlon);
    }

    return e6b_ctos(mx, my, mz, mlat, mlon, &dummy);
}

/**
 * @brief Normalize an angle in degrees into `[minval, maxval]` in 360-degree steps.
 *
 * @param value  Angle in degrees (must be finite).
 * @param minval Lower bound in degrees (must be finite).
 * @param maxval Upper bound in degrees (must be finite and >= @p minval).
 * @return Normalized angle in degrees, or @ref E6B_INVALID_ANGLE on invalid inputs.
 */
double e6b_normalize_angle(const double value,
                           const double minval,
                           const double maxval)
{
    double v;

    if (!e6b_is_finite(value) || !e6b_is_finite(minval) ||
        !e6b_is_finite(maxval) || maxval < minval) {
        return E6B_INVALID_ANGLE;
    }

    /* Fast path: already inside [minval, maxval] */
    if (value >= minval && value <= maxval) {
        return (value == 0.0) ? 0.0 : value;
    }

    /* O(1) modular reduction in 360-degree steps relative to minval */
    v = minval + fmod(value - minval, 360.0);
    if (v < minval) {
        v += 360.0;
    }
    if (v > maxval && (v - 360.0) >= minval) {
        v -= 360.0;
    }
    if (v == 0.0) {
        v = 0.0; /* eliminate -0.0 */
    }
    return v;
}

/**
 * @brief Boolean-returning wind triangle solver (all angles in radians).
 *
 * @param tas       True airspeed in knots (must be finite and > 0.0).
 * @param crs       Desired true course in radians (must be finite).
 * @param winddir   True direction wind is blowing FROM, in radians (must be finite).
 * @param windspeed Wind speed in knots (must be finite and >= 0.0).
 * @param wca       Optional out-parameter receiving WCA in radians `[-pi/2, +pi/2]`.
 * @param gs        Optional out-parameter receiving ground speed in knots (`>= 0.0`).
 * @param hdg       Optional out-parameter receiving true heading in radians `[0.0, 2*pi)`.
 * @return @c 1 (true) on success, or @c 0 (false) if invalid or unflyable.
 */
int e6b_get_wind_correction_angle(const double tas,
                                  const double crs,
                                  const double winddir,
                                  const double windspeed,
                                  double *wca,
                                  double *gs,
                                  double *hdg)
{
    double out_hdg = 0.0;
    double out_gs  = 0.0;
    double out_wca;

    out_wca = e6b_wind_correction_angle(crs, tas, winddir, windspeed,
                                        &out_hdg, &out_gs);
    if (out_wca == E6B_INVALID_ANGLE) {
        if (wca != NULL) { *wca = 0.0; }
        if (gs  != NULL) { *gs  = 0.0; }
        if (hdg != NULL) { *hdg = 0.0; }
        return 0;
    }

    if (wca != NULL) { *wca = out_wca; }
    if (gs  != NULL) { *gs  = out_gs;  }
    if (hdg != NULL) { *hdg = out_hdg; }
    return 1;
}

/**
 * @brief Compute the signed angle in radians from the positive X axis to `(dx, dy)`.
 *
 * @param dx X component of the vector (must be finite).
 * @param dy Y component of the vector (must be finite).
 * @return Angle in radians in `(-E6B_PI, +E6B_PI]`, or @ref E6B_INVALID_ANGLE on invalid input.
 */
double e6b_ang(const double dx, const double dy)
{
    double a;

    if (!e6b_is_finite(dx) || !e6b_is_finite(dy)) {
        return E6B_INVALID_ANGLE;
    }

    /* Axis & origin fast paths (also avoids C89 atan2(0, 0) domain error) */
    if (dx == 0.0) {
        if (dy > 0.0) {
            return E6B_HALF_PI;
        }
        if (dy < 0.0) {
            return -E6B_HALF_PI;
        }
        return 0.0;
    }
    if (dy == 0.0) {
        return (dx > 0.0) ? 0.0 : E6B_PI;
    }

    a = atan2(dy, dx);
    return (a == 0.0) ? 0.0 : a;
}

/**
 * @brief Convert 3D Cartesian `(dx, dy, dz)` to polar `(daz, del)` in radians.
 *
 * @param dx  Cartesian X coordinate (must be finite).
 * @param dy  Cartesian Y coordinate (must be finite).
 * @param dz  Cartesian Z coordinate (must be finite).
 * @param daz Optional out-parameter receiving azimuth in radians `[0.0, 2*pi)`.
 * @param del Optional out-parameter receiving elevation in radians `[-pi/2, +pi/2]`.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid inputs or both outputs @c NULL.
 */
int e6b_c2p(const double dx,
            const double dy,
            const double dz,
            double *daz,
            double *del)
{
    double out_el = 0.0;
    double out_az = 0.0;

    if (daz == NULL && del == NULL) {
        return 0;
    }

    if (!e6b_is_finite(dx) || !e6b_is_finite(dy) || !e6b_is_finite(dz)) {
        return 0;
    }

    if (del != NULL) {
        double ax = fabs(dx);
        double ay = fabs(dy);
        double r_xy;

        if (ax == 0.0 && ay == 0.0) {
            r_xy = 0.0;
        } else {
            double hi = (ax >= ay) ? ax : ay;
            double lo = (ax >= ay) ? ay : ax;
            double ratio = lo / hi;
            r_xy = hi * sqrt(1.0 + (ratio * ratio));
            if (!e6b_is_nonneg_finite(r_xy)) {
                return 0;
            }
        }
        out_el = e6b_ang(r_xy, dz);
        if (out_el == E6B_INVALID_ANGLE) {
            return 0;
        }
    }

    if (daz != NULL) {
        if (dx == 0.0 && dy == 0.0) {
            out_az = 0.0;
        } else {
            double a = e6b_ang(-dy, -dx);
            if (a == E6B_INVALID_ANGLE) {
                return 0;
            }
            out_az = e6b_normalize_radians(a);
        }
    }

    if (daz != NULL) { *daz = out_az; }
    if (del != NULL) { *del = out_el; }
    return 1;
}

/**
 * @brief Convert polar `(daz, del)` in radians to unit-sphere Cartesian `(dx, dy, dz)`.
 *
 * @param daz Azimuth angle in radians (must be finite).
 * @param del Elevation angle in radians (must be finite).
 * @param dx  Optional out-parameter receiving Cartesian X coordinate.
 * @param dy  Optional out-parameter receiving Cartesian Y coordinate.
 * @param dz  Optional out-parameter receiving Cartesian Z coordinate.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid inputs or all outputs @c NULL.
 */
int e6b_p2c(const double daz,
            const double del,
            double *dx,
            double *dy,
            double *dz)
{
    if (dx == NULL && dy == NULL && dz == NULL) {
        return 0;
    }

    if (!e6b_is_finite(daz) || !e6b_is_finite(del)) {
        return 0;
    }

    if (dz != NULL) {
        double oz = sin(del);
        *dz = (oz == 0.0) ? 0.0 : oz;
    }

    if (dx != NULL || dy != NULL) {
        double c = -cos(del);
        if (dx != NULL) {
            double ox = c * sin(daz);
            *dx = (ox == 0.0) ? 0.0 : ox;
        }
        if (dy != NULL) {
            double oy = c * cos(daz);
            *dy = (oy == 0.0) ? 0.0 : oy;
        }
    }

    return 1;
}

/**
 * @brief Calculate solar azimuth and elevation (in radians) for a given
 *        location, timezone, and date/time.
 *
 * @param lat       Observer latitude in degrees (`[-90.0, 90.0]`).
 * @param lon       Observer longitude in degrees (`[-180.0, 180.0]`).
 * @param tzn       Timezone offset from UTC in hours (`[-12, +14]`).
 * @param month     Calendar month (`1..12`).
 * @param day       Day of month (`1..31`).
 * @param hour      Local hour (`0..23`).
 * @param min       Local minute (`0..59`).
 * @param azimuth   Optional out-parameter receiving solar azimuth in radians `[0.0, 2*pi)`.
 * @param elevation Optional out-parameter receiving solar elevation in radians `[-pi/2, +pi/2]`.
 * @return @c 1 if the sun is on or above the horizon, @c 0 if below horizon or invalid input.
 */
int e6b_get_sun_data(const double lat,
                     const double lon,
                     const int tzn,
                     const int month,
                     const int day,
                     const int hour,
                     const int min,
                     double *azimuth,
                     double *elevation)
{
    const double w    = E6B_TWO_PI / 365.0;       /* Mean orbital angular speed (rad/day) */
    const double wr   = E6B_PI / 12.0;            /* Earth rotation speed relative to sun (rad/hour) */
    const double tilt = -23.45 * E6B_RADIANS;     /* Reverse axial tilt angle (rad) */
    const double st   = sin(tilt);                /* Sine of reverse tilt */
    const double ct   = cos(tilt);                /* Cosine of reverse tilt */
    const double e2   = 2.0 * 0.0167;             /* Twice Earth's orbital eccentricity */
    const double sn   = 10.0 * w;                 /* ~10 days from Dec solstice to Jan 1 */
    const double sp   = 12.0 * w;                 /* ~12 days from Dec solstice to perihelion */

    double lt, lg, cl;
    int    doy;
    double a, b, c, sl, dc, ld;
    double daz, del, dx, dy, dz;

    if (azimuth == NULL && elevation == NULL) {
        return 0;
    }

    if (!e6b_is_finite(lat) || !e6b_is_finite(lon) ||
        lat < -90.0 || lat > 90.0 ||
        lon < -180.0 || lon > 180.0 ||
        tzn < -12 || tzn > 14 ||
        month < 1 || month > 12 ||
        day < 1 || day > 31 ||
        hour < 0 || hour > 23 ||
        min < 0 || min > 59) {
        if (azimuth != NULL)   { *azimuth   = E6B_INVALID_ANGLE; }
        if (elevation != NULL) { *elevation = E6B_INVALID_ANGLE; }
        return 0;
    }

    lt  = lat * E6B_RADIANS;
    lg  = lon * E6B_RADIANS;
    cl  = E6B_HALF_PI - lt; /* Co-latitude in radians */

    /* Day of year (0 on Jan 1) */
    doy = ((int)floor((30.6 * (double)((month + 9) % 12)) + 58.5 + (double)day)) % 365;

    a  = (w * (double)doy) + sn;                   /* Mean orbit angle since Dec solstice */
    b  = a + (e2 * sin(a - sp));                   /* Eccentricity-corrected orbit angle */

    /* Singularity-free form of atan2(tan(b), ct) avoiding tan(+-pi/2) blow-up */
    c  = (a - atan2(sin(b), cos(b) * ct)) / E6B_PI;
    sl = E6B_PI * (c - floor(c + 0.5));            /* Solar longitude vs. mean position */
    dc = E6B_SAFE_ARCSIN(st * cos(b));             /* Solar declination (rad) */

    /* Local hour angle / longitude difference (rad) */
    ld = (((double)hour - (double)tzn) + ((double)min / 60.0)) * wr + sl + lg;

    /* Transform equatorial -> horizon frame using e6b_p2c / e6b_c2p */
    e6b_p2c(ld, dc, &dx, &dy, &dz);                /* Polar axis */
    e6b_c2p(dy, dz, dx, &daz, &del);               /* Horizontal axis */
    e6b_p2c(daz - cl, del, &dy, &dz, &dx);         /* Rotate by co-latitude */
    e6b_c2p(dx, dy, dz, &daz, &del);               /* Vertical (local horizon) axis */

    if (azimuth != NULL)   { *azimuth   = daz; }
    if (elevation != NULL) { *elevation = del; }

    return (dz < 0.0) ? 0 : 1;
}

/**
 * @brief Compute initial true great-circle bearing in radians from
 *        `[lat1, lon1]` to `[lat2, lon2]`.
 *
 * @param lat1 Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1 Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param lat2 Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2 Destination longitude in degrees (`[-180.0, 180.0]`).
 * @return Initial true bearing in radians `[0.0, E6B_TWO_PI)`, or `-1.0` on invalid input.
 */
double e6b_gcbearing(const double lat1,
                     const double lon1,
                     const double lat2,
                     const double lon2)
{
    double dlon;
    double sin_half_dlon;
    double cos_dlon;
    double lat1_rad;
    double lat2_rad;
    double y;
    double fe;

    if (!e6b_is_finite(lat1) || !e6b_is_finite(lon1) ||
        !e6b_is_finite(lat2) || !e6b_is_finite(lon2) ||
        lat1 < -90.0 || lat1 > 90.0 ||
        lat2 < -90.0 || lat2 > 90.0 ||
        lon1 < -180.0 || lon1 > 180.0 ||
        lon2 < -180.0 || lon2 > 180.0) {
        return -1.0;
    }

    if (lat1 == lat2 && lon1 == lon2) {
        return 0.0;
    }

    dlon          = (lon2 - lon1) * E6B_RADIANS;
    sin_half_dlon = sin(0.5 * dlon);
    cos_dlon      = cos(dlon);
    lat1_rad      = lat1 * E6B_RADIANS;
    lat2_rad      = lat2 * E6B_RADIANS;

    y  = sin(dlon) * cos(lat2_rad);
    /* Cancellation-free form of 0.5 * (sin(l1+l2)*(1-cos(dl)) - sin(l1-l2)*(1+cos(dl))) */
    fe = (sin(lat1_rad + lat2_rad) * (sin_half_dlon * sin_half_dlon)) -
         (0.5 * sin(lat1_rad - lat2_rad) * (1.0 + cos_dlon));

    if (y == 0.0 && fe == 0.0) {
        return 0.0;
    }

    return e6b_normalize_radians(atan2(y, fe));
}

/**
 * @brief Compute the ISA inverse static pressure ratio (`P0 / P = 1 / delta`)
 *        from pressure altitude in metres.
 *
 * @param alt_m Pressure altitude in metres (`[-5000.0, 32000.0]`).
 * @return Pressure correction factor `P0 / P` (`> 0.0`), or `-1.0` on invalid input.
 */
double e6b_pcorr_from_alt(const double alt_m)
{
    double delta;

    if (!e6b_is_finite(alt_m)) {
        return -1.0;
    }

    delta = e6b_isa_pressure_ratio(alt_m);
    if (!e6b_is_pos_finite(delta)) {
        return -1.0;
    }

    return 1.0 / delta;
}

/**
 * @brief Compute Mach number from OAT (deg C) and TAS (knots).
 *
 * @param oat_c   Outside air temperature in degrees Celsius (> `-273.15`).
 * @param tas_kts True airspeed in knots (>= `0.0`).
 * @return Mach number (`>= 0.0`), or `-1.0` on invalid input.
 */
double e6b_mach_from_tas_oat(const double oat_c, const double tas_kts)
{
    const double mps_to_kts = 3600.0 / 1852.0;
    const double gamma_air  = 1.4;
    const double r_air      = 8314.32 / 28.964420;
    double oat_kelvin;
    double a_local_kts;
    double mach;

    if (!e6b_is_finite(oat_c) || !e6b_is_nonneg_finite(tas_kts)) {
        return -1.0;
    }

    oat_kelvin = oat_c + E6B_KELVIN_OFFSET;
    if (!e6b_is_pos_finite(oat_kelvin)) {
        return -1.0;
    }

    if (tas_kts == 0.0) {
        return 0.0;
    }

    a_local_kts = sqrt(gamma_air * r_air * oat_kelvin) * mps_to_kts;
    if (!e6b_is_pos_finite(a_local_kts)) {
        return -1.0;
    }

    mach = tas_kts / a_local_kts;
    return e6b_is_nonneg_finite(mach) ? mach : -1.0;
}

/**
 * @brief Compute TAS (knots) from OAT (deg C) and Mach number.
 *
 * @param oat_c Outside air temperature in degrees Celsius (> `-273.15`).
 * @param mach  Mach number (>= `0.0`).
 * @return True airspeed in knots (`>= 0.0`), or `-1.0` on invalid input.
 */
double e6b_tas_from_mach_oat(const double oat_c, const double mach)
{
    const double mps_to_kts = 3600.0 / 1852.0;
    const double gamma_air  = 1.4;
    const double r_air      = 8314.32 / 28.964420;
    double oat_kelvin;
    double a_local_kts;
    double tas;

    if (!e6b_is_finite(oat_c) || !e6b_is_nonneg_finite(mach)) {
        return -1.0;
    }

    oat_kelvin = oat_c + E6B_KELVIN_OFFSET;
    if (!e6b_is_pos_finite(oat_kelvin)) {
        return -1.0;
    }

    if (mach == 0.0) {
        return 0.0;
    }

    a_local_kts = sqrt(gamma_air * r_air * oat_kelvin) * mps_to_kts;
    if (!e6b_is_pos_finite(a_local_kts)) {
        return -1.0;
    }

    if (a_local_kts > 1.0 && mach > DBL_MAX / a_local_kts) {
        return -1.0;
    }

    tas = mach * a_local_kts;
    return e6b_is_nonneg_finite(tas) ? tas : -1.0;
}

/**
 * @brief Compute IAS/CAS (knots) from pressure altitude (metres) and Mach number.
 *
 * @param alt_m Pressure altitude in metres (`[-5000.0, 32000.0]`).
 * @param mach  Mach number (>= `0.0`).
 * @return Indicated/calibrated airspeed in knots (`>= 0.0`), or `-1.0` on invalid input.
 */
double e6b_ias_from_mach(const double alt_m, const double mach)
{
    const double mps_to_kts = 3600.0 / 1852.0;
    const double gamma_air  = 1.4;
    const double r_air      = 8314.32 / 28.964420;
    const double t0_kelvin  = 288.15;
    double delta;
    double qc_over_p;
    double qc_over_p0;
    double ias_term;
    double a0_kts;
    double ias;

    if (!e6b_is_finite(alt_m) || !e6b_is_nonneg_finite(mach)) {
        return -1.0;
    }

    delta = e6b_isa_pressure_ratio(alt_m);
    if (!e6b_is_pos_finite(delta)) {
        return -1.0;
    }

    if (mach == 0.0) {
        return 0.0;
    }

    if (mach > 1.0e40) {
        return -1.0;
    }

    qc_over_p  = pow(1.0 + (0.2 * mach * mach), 3.5) - 1.0;
    qc_over_p0 = qc_over_p * delta;

    ias_term = pow(qc_over_p0 + 1.0, 2.0 / 7.0) - 1.0;
    if (ias_term < 0.0) {
        ias_term = 0.0;
    }

    a0_kts = sqrt(gamma_air * r_air * t0_kelvin) * mps_to_kts;
    ias    = a0_kts * sqrt(5.0 * ias_term);

    return e6b_is_nonneg_finite(ias) ? ias : -1.0;
}

/**
 * @brief Compute Mach number from pressure altitude (metres) and IAS (knots).
 *
 * @param alt_m   Pressure altitude in metres (`[-5000.0, 32000.0]`).
 * @param ias_kts Indicated/calibrated airspeed in knots (>= `0.0`).
 * @return Mach number (`>= 0.0`), or `-1.0` on invalid input.
 */
double e6b_mach_from_ias(const double alt_m, const double ias_kts)
{
    const double mps_to_kts = 3600.0 / 1852.0;
    const double gamma_air  = 1.4;
    const double r_air      = 8314.32 / 28.964420;
    const double t0_kelvin  = 288.15;
    double delta;
    double a0_kts;
    double vc_ratio;
    double qc_over_p0;
    double qc_over_p;
    double mach_term;
    double mach;

    if (!e6b_is_finite(alt_m) || !e6b_is_nonneg_finite(ias_kts)) {
        return -1.0;
    }

    delta = e6b_isa_pressure_ratio(alt_m);
    if (!e6b_is_pos_finite(delta)) {
        return -1.0;
    }

    if (ias_kts == 0.0) {
        return 0.0;
    }

    a0_kts   = sqrt(gamma_air * r_air * t0_kelvin) * mps_to_kts;
    vc_ratio = ias_kts / a0_kts;
    if (vc_ratio > 1.0e40) {
        return -1.0;
    }

    qc_over_p0 = pow(1.0 + (0.2 * vc_ratio * vc_ratio), 3.5) - 1.0;
    qc_over_p  = qc_over_p0 / delta;

    mach_term = pow(qc_over_p + 1.0, 2.0 / 7.0) - 1.0;
    if (mach_term < 0.0) {
        mach_term = 0.0;
    }

    mach = sqrt(5.0 * mach_term);
    return e6b_is_nonneg_finite(mach) ? mach : -1.0;
}

/**
 * @brief Solve WCA, ground speed, and magnetic heading from TAS, magnetic
 *        variation, true course, and wind (all angles in radians).
 *
 * @param tas_kts        True airspeed in knots (> `0.0`).
 * @param mag_var_rad    Magnetic variation in radians (`+west / -east`).
 * @param course_rad     Desired true course in radians.
 * @param wind_speed_kts Wind speed in knots (>= `0.0`).
 * @param wind_dir_rad   True direction wind blows FROM, in radians.
 * @param wca_rad        Optional out-parameter receiving WCA in radians.
 * @param gs_kts         Optional out-parameter receiving ground speed in knots.
 * @param mag_hdg_rad    Optional out-parameter receiving magnetic heading in radians `[0, 2*pi)`.
 * @return @c 1 (true) if flyable, or @c 0 (false) otherwise.
 */
int e6b_tas_to_gs(const double tas_kts,
                  const double mag_var_rad,
                  const double course_rad,
                  const double wind_speed_kts,
                  const double wind_dir_rad,
                  double *wca_rad,
                  double *gs_kts,
                  double *mag_hdg_rad)
{
    double true_hdg = 0.0;
    double out_gs   = 0.0;
    double out_wca;
    double out_mag;

    if (!e6b_is_finite(mag_var_rad)) {
        if (wca_rad != NULL)     { *wca_rad     = 0.0; }
        if (gs_kts != NULL)      { *gs_kts      = 0.0; }
        if (mag_hdg_rad != NULL) { *mag_hdg_rad = 0.0; }
        return 0;
    }

    out_wca = e6b_wind_correction_angle(course_rad, tas_kts, wind_dir_rad, wind_speed_kts,
                                        &true_hdg, &out_gs);
    if (out_wca == E6B_INVALID_ANGLE) {
        if (wca_rad != NULL)     { *wca_rad     = 0.0; }
        if (gs_kts != NULL)      { *gs_kts      = 0.0; }
        if (mag_hdg_rad != NULL) { *mag_hdg_rad = 0.0; }
        return 0;
    }

    out_mag = e6b_magnetic_and_compass_heading(true_hdg, mag_var_rad, 0.0, NULL);
    if (out_mag < 0.0) {
        if (wca_rad != NULL)     { *wca_rad     = 0.0; }
        if (gs_kts != NULL)      { *gs_kts      = 0.0; }
        if (mag_hdg_rad != NULL) { *mag_hdg_rad = 0.0; }
        return 0;
    }

    if (wca_rad != NULL)     { *wca_rad     = out_wca; }
    if (gs_kts != NULL)      { *gs_kts      = out_gs;  }
    if (mag_hdg_rad != NULL) { *mag_hdg_rad = out_mag; }
    return 1;
}

/* =========================================================================
 * Group 1: Standard Atmosphere, Altitudes, TAT/SAT & QFE/QNH
 * ========================================================================= */

double e6b_isa_temp(const double alt_m)
{
    if (!e6b_is_finite(alt_m) || alt_m < -5000.0 || alt_m > 32000.0) {
        return E6B_INVALID_TEMP;
    }

    if (alt_m <= 11000.0) {
        return 15.0 - (0.0065 * alt_m);
    }
    if (alt_m <= 20000.0) {
        return -56.5;
    }
    return -56.5 + (0.001 * (alt_m - 20000.0));
}

double e6b_isa_deviation(const double alt_m, const double oat_c)
{
    double isa_t;

    if (!e6b_is_finite(oat_c) || (oat_c + E6B_KELVIN_OFFSET) <= 0.0) {
        return E6B_INVALID_TEMP;
    }

    isa_t = e6b_isa_temp(alt_m);
    if (isa_t == E6B_INVALID_TEMP) {
        return E6B_INVALID_TEMP;
    }

    return oat_c - isa_t;
}

double e6b_pressure_altitude(const double field_elev_m, const double qnh_hpa)
{
    const double g0     = 9.80665;
    const double r_air  = 8314.32 / 28.964420;
    const double t0     = 288.15;
    const double l_trop = 0.0065;
    const double p0     = 1013.25;
    double pa;

    if (!e6b_is_finite(field_elev_m) || !e6b_is_pos_finite(qnh_hpa) ||
        qnh_hpa <= 100.0 || qnh_hpa > 1200.0) {
        return E6B_INVALID_ALT;
    }

    pa = field_elev_m + ((t0 / l_trop) * (1.0 - pow(qnh_hpa / p0, (r_air * l_trop) / g0)));
    return e6b_is_finite(pa) ? pa : E6B_INVALID_ALT;
}

double e6b_density_altitude(const double pa_m,
                            const double oat_c,
                            const double dewpoint_c)
{
    const double g0       = 9.80665;
    const double r_air    = 8314.32 / 28.964420;
    const double t0       = 288.15;
    const double l_trop   = 0.0065;
    const double h_trop   = 11000.0;
    const double t_trop   = 216.65;
    const double h_strat1 = 20000.0;
    const double l_strat2 = 0.001;
    const double p0       = 1013.25;

    double delta;
    double p_hpa;
    double t_k;
    double tv_k;
    double sigma;
    double exp_trop;
    double sigma_11;
    double sigma_20;
    double da;

    if (!e6b_is_finite(pa_m) || !e6b_is_finite(oat_c)) {
        return E6B_INVALID_ALT;
    }

    t_k = oat_c + E6B_KELVIN_OFFSET;
    if (!e6b_is_pos_finite(t_k)) {
        return E6B_INVALID_ALT;
    }

    delta = e6b_isa_pressure_ratio(pa_m);
    if (!e6b_is_pos_finite(delta)) {
        return E6B_INVALID_ALT;
    }

    p_hpa = p0 * delta;
    tv_k  = t_k;

    /* Optional humid virtual temperature correction (Alduchov-Eskridge 1996) */
    if (dewpoint_c != E6B_INVALID_TEMP) {
        double e_hpa;
        double e_ratio;
        if (!e6b_is_finite(dewpoint_c) || dewpoint_c > oat_c ||
            dewpoint_c < -200.0 || dewpoint_c > 100.0) {
            return E6B_INVALID_ALT;
        }
        e_hpa   = 6.1094 * exp((17.625 * dewpoint_c) / (243.04 + dewpoint_c));
        e_ratio = e_hpa / p_hpa;
        if (e_ratio >= 0.99) {
            e_ratio = 0.99;
        }
        tv_k = t_k / (1.0 - (0.37803 * e_ratio));
    }

    /* Local air density ratio sigma = rho / rho0 */
    sigma = delta * (t0 / tv_k);
    if (!e6b_is_pos_finite(sigma)) {
        return E6B_INVALID_ALT;
    }

    exp_trop = (g0 / (r_air * l_trop)) - 1.0;
    sigma_11 = pow(t_trop / t0, exp_trop);

    /* Layer 0: Troposphere (<= 11 km) */
    if (sigma >= sigma_11) {
        da = (t0 / l_trop) * (1.0 - pow(sigma, 1.0 / exp_trop));
        return e6b_is_finite(da) ? da : E6B_INVALID_ALT;
    }

    sigma_20 = sigma_11 * exp((-g0 * (h_strat1 - h_trop)) / (r_air * t_trop));

    /* Layer 1: Isothermal lower stratosphere (11..20 km) */
    if (sigma >= sigma_20) {
        da = h_trop - (((r_air * t_trop) / g0) * log(sigma / sigma_11));
        return e6b_is_finite(da) ? da : E6B_INVALID_ALT;
    }

    /* Layer 2: Upper stratosphere (> 20 km) */
    {
        double exp_s2 = (g0 / (r_air * l_strat2)) + 1.0;
        double t_da   = t_trop * pow(sigma_20 / sigma, 1.0 / exp_s2);
        da = h_strat1 + ((t_da - t_trop) / l_strat2);
        return e6b_is_finite(da) ? da : E6B_INVALID_ALT;
    }
}

double e6b_true_altitude(const double ind_alt_m,
                         const double station_elev_m,
                         const double oat_c)
{
    double t_isa_stn;
    double dt;
    double t_true;

    if (!e6b_is_finite(ind_alt_m) || !e6b_is_finite(station_elev_m) ||
        !e6b_is_finite(oat_c) || (oat_c + E6B_KELVIN_OFFSET) <= 0.0 ||
        station_elev_m < -5000.0 || station_elev_m > 11000.0) {
        return E6B_INVALID_ALT;
    }

    t_isa_stn = 15.0 - (0.0065 * station_elev_m);
    dt        = oat_c - t_isa_stn;
    t_true    = ind_alt_m + ((ind_alt_m - station_elev_m) * (dt / (t_isa_stn + E6B_KELVIN_OFFSET)));
    return e6b_is_finite(t_true) ? t_true : E6B_INVALID_ALT;
}

double e6b_cloud_base(const double oat_c, const double dewpoint_c)
{
    double spread;
    double cb;

    if (!e6b_is_finite(oat_c) || !e6b_is_finite(dewpoint_c) || dewpoint_c > oat_c) {
        return -1.0;
    }

    spread = oat_c - dewpoint_c;
    cb     = 125.0 * spread;
    return e6b_is_nonneg_finite(cb) ? cb : -1.0;
}

double e6b_freezing_level(const double alt_m, const double oat_c)
{
    double fl;

    if (!e6b_is_finite(alt_m) || !e6b_is_finite(oat_c) ||
        (oat_c + E6B_KELVIN_OFFSET) <= 0.0) {
        return E6B_INVALID_ALT;
    }

    fl = alt_m + (oat_c / 0.0065);
    return e6b_is_finite(fl) ? fl : E6B_INVALID_ALT;
}

double e6b_tat_from_sat_mach(const double sat_c,
                             const double mach,
                             const double recovery)
{
    double sat_k;
    double tat_c;

    if (!e6b_is_finite(sat_c) || !e6b_is_nonneg_finite(mach) ||
        !e6b_is_nonneg_finite(recovery) || recovery > 1.0) {
        return E6B_INVALID_TEMP;
    }

    sat_k = sat_c + E6B_KELVIN_OFFSET;
    if (!e6b_is_pos_finite(sat_k) || mach > 1.0e100) {
        return E6B_INVALID_TEMP;
    }

    tat_c = (sat_k * (1.0 + (0.2 * recovery * mach * mach))) - E6B_KELVIN_OFFSET;
    return e6b_is_finite(tat_c) ? tat_c : E6B_INVALID_TEMP;
}

double e6b_sat_from_tat_mach(const double tat_c,
                             const double mach,
                             const double recovery)
{
    double tat_k;
    double denom;
    double sat_c;

    if (!e6b_is_finite(tat_c) || !e6b_is_nonneg_finite(mach) ||
        !e6b_is_nonneg_finite(recovery) || recovery > 1.0) {
        return E6B_INVALID_TEMP;
    }

    tat_k = tat_c + E6B_KELVIN_OFFSET;
    if (!e6b_is_pos_finite(tat_k) || mach > 1.0e100) {
        return E6B_INVALID_TEMP;
    }

    denom = 1.0 + (0.2 * recovery * mach * mach);
    sat_c = (tat_k / denom) - E6B_KELVIN_OFFSET;
    return e6b_is_finite(sat_c) ? sat_c : E6B_INVALID_TEMP;
}

double e6b_qfe_from_qnh(const double qnh_hpa,
                        const double field_elev_m,
                        const double oat_c)
{
    const double g0    = 9.80665;
    const double r_air = 8314.32 / 28.964420;
    double t_k;
    double t_mean;
    double qfe;

    if (!e6b_is_pos_finite(qnh_hpa) || !e6b_is_finite(field_elev_m) ||
        !e6b_is_finite(oat_c) || field_elev_m < -5000.0 || field_elev_m > 11000.0) {
        return -1.0;
    }

    t_k    = oat_c + E6B_KELVIN_OFFSET;
    t_mean = t_k + (0.5 * 0.0065 * field_elev_m);
    if (!e6b_is_pos_finite(t_k) || !e6b_is_pos_finite(t_mean)) {
        return -1.0;
    }

    qfe = qnh_hpa * exp((-g0 * field_elev_m) / (r_air * t_mean));
    return e6b_is_pos_finite(qfe) ? qfe : -1.0;
}

double e6b_qnh_from_qfe(const double qfe_hpa,
                        const double field_elev_m,
                        const double oat_c)
{
    const double g0    = 9.80665;
    const double r_air = 8314.32 / 28.964420;
    double t_k;
    double t_mean;
    double qnh;

    if (!e6b_is_pos_finite(qfe_hpa) || !e6b_is_finite(field_elev_m) ||
        !e6b_is_finite(oat_c) || field_elev_m < -5000.0 || field_elev_m > 11000.0) {
        return -1.0;
    }

    t_k    = oat_c + E6B_KELVIN_OFFSET;
    t_mean = t_k + (0.5 * 0.0065 * field_elev_m);
    if (!e6b_is_pos_finite(t_k) || !e6b_is_pos_finite(t_mean)) {
        return -1.0;
    }

    qnh = qfe_hpa * exp((g0 * field_elev_m) / (r_air * t_mean));
    return e6b_is_pos_finite(qnh) ? qnh : -1.0;
}

/* =========================================================================
 * Group 2: Runway Wind Components & Flight Time
 * ========================================================================= */

int e6b_wind_components(const double runway_hdg_rad,
                        const double wind_dir_rad,
                        const double wind_speed_kts,
                        double *headwind_kts,
                        double *crosswind_kts)
{
    double diff;

    if (headwind_kts == NULL && crosswind_kts == NULL) {
        return 0;
    }

    if (!e6b_is_finite(runway_hdg_rad) || !e6b_is_finite(wind_dir_rad) ||
        !e6b_is_nonneg_finite(wind_speed_kts)) {
        return 0;
    }

    diff = fmod(wind_dir_rad, E6B_TWO_PI) - fmod(runway_hdg_rad, E6B_TWO_PI);

    if (headwind_kts != NULL) {
        double hw = wind_speed_kts * cos(diff);
        *headwind_kts = (hw == 0.0) ? 0.0 : hw;
    }
    if (crosswind_kts != NULL) {
        double cw = wind_speed_kts * sin(diff);
        *crosswind_kts = (cw == 0.0) ? 0.0 : cw;
    }
    return 1;
}

double e6b_flight_time(const double distance_in_nm,
                       const double ground_speed_in_kts)
{
    double hours;

    if (!e6b_is_nonneg_finite(distance_in_nm) ||
        !e6b_is_pos_finite(ground_speed_in_kts)) {
        return -1.0;
    }

    if (distance_in_nm == 0.0) {
        return 0.0;
    }

    if (ground_speed_in_kts < 1.0 &&
        distance_in_nm > DBL_MAX * ground_speed_in_kts) {
        return -1.0;
    }

    hours = distance_in_nm / ground_speed_in_kts;
    if (hours > DBL_MAX / E6B_MS_PER_HOUR) {
        return -1.0;
    }

    return hours * E6B_MS_PER_HOUR;
}

/* =========================================================================
 * Group 3: VNAV, Turn Performance & Weight/Balance
 * ========================================================================= */

int e6b_top_of_descent(const double start_alt_m,
                       const double target_alt_m,
                       const double gs_kts,
                       const double descent_angle_rad,
                       double *dist_nm,
                       double *vs_mps,
                       double *time_ms)
{
    double alt_diff_m;
    double tan_ang;
    double d_nm;
    double vs;
    double t_ms;

    if (dist_nm == NULL && vs_mps == NULL && time_ms == NULL) {
        return 0;
    }

    if (!e6b_is_finite(start_alt_m) || !e6b_is_finite(target_alt_m) ||
        !e6b_is_pos_finite(gs_kts) || !e6b_is_pos_finite(descent_angle_rad) ||
        target_alt_m > start_alt_m || descent_angle_rad >= E6B_HALF_PI) {
        return 0;
    }

    alt_diff_m = start_alt_m - target_alt_m;
    tan_ang    = tan(descent_angle_rad);
    if (!e6b_is_pos_finite(tan_ang)) {
        return 0;
    }

    d_nm = E6B_M_TO_NM(alt_diff_m / tan_ang);
    vs   = E6B_KTS_TO_MPS(gs_kts) * tan_ang;
    t_ms = e6b_flight_time(d_nm, gs_kts);

    if (!e6b_is_nonneg_finite(d_nm) || !e6b_is_nonneg_finite(vs) || t_ms < 0.0) {
        return 0;
    }

    if (dist_nm != NULL) { *dist_nm = d_nm; }
    if (vs_mps != NULL)  { *vs_mps  = vs;   }
    if (time_ms != NULL) { *time_ms = t_ms; }
    return 1;
}

double e6b_climb_gradient_to_roc(const double gradient_pct,
                                 const double gs_kts)
{
    double roc;

    if (!e6b_is_nonneg_finite(gradient_pct) || !e6b_is_nonneg_finite(gs_kts)) {
        return -1.0;
    }

    roc = E6B_KTS_TO_MPS(gs_kts) * (gradient_pct / 100.0);
    return e6b_is_nonneg_finite(roc) ? roc : -1.0;
}

int e6b_turn_performance(const double tas_kts,
                         const double bank_rad,
                         double *radius_m,
                         double *rate_rad_s,
                         double *load_factor)
{
    const double g0 = 9.80665;
    double v_mps;
    double c_bank;
    double lf;
    double out_r;
    double out_rate;

    if (radius_m == NULL && rate_rad_s == NULL && load_factor == NULL) {
        return 0;
    }

    if (!e6b_is_pos_finite(tas_kts) || !e6b_is_finite(bank_rad) ||
        fabs(bank_rad) >= E6B_HALF_PI) {
        return 0;
    }

    c_bank = cos(bank_rad);
    if (!e6b_is_pos_finite(c_bank)) {
        return 0;
    }
    lf = 1.0 / c_bank;

    if (bank_rad == 0.0) {
        out_r    = DBL_MAX;
        out_rate = 0.0;
    } else {
        double t_bank = tan(bank_rad);
        v_mps    = E6B_KTS_TO_MPS(tas_kts);
        out_r    = (v_mps * v_mps) / (g0 * fabs(t_bank));
        out_rate = (g0 * t_bank) / v_mps;
        if (!e6b_is_pos_finite(out_r) || !e6b_is_finite(out_rate)) {
            return 0;
        }
    }

    if (radius_m != NULL)    { *radius_m    = out_r;    }
    if (rate_rad_s != NULL)  { *rate_rad_s  = out_rate; }
    if (load_factor != NULL) { *load_factor = lf;       }
    return 1;
}

double e6b_standard_rate_bank(const double tas_kts)
{
    const double g0             = 9.80665;
    const double std_rate_rad_s = 3.0 * E6B_RADIANS; /* 3 deg/sec */

    if (!e6b_is_nonneg_finite(tas_kts)) {
        return E6B_INVALID_ANGLE;
    }

    if (tas_kts == 0.0) {
        return 0.0;
    }

    return atan((E6B_KTS_TO_MPS(tas_kts) * std_rate_rad_s) / g0);
}

int e6b_weight_and_balance(const double *weights,
                           const double *arms,
                           const size_t count,
                           double *total_weight,
                           double *cg_arm)
{
    double sum_w = 0.0;
    double sum_m = 0.0;
    size_t i;

    if ((total_weight == NULL && cg_arm == NULL) ||
        weights == NULL || arms == NULL || count == 0) {
        return 0;
    }

    for (i = 0; i < count; i++) {
        if (!e6b_is_nonneg_finite(weights[i]) || !e6b_is_finite(arms[i])) {
            return 0;
        }
        sum_w += weights[i];
        sum_m += weights[i] * arms[i];
        if (!e6b_is_finite(sum_w) || !e6b_is_finite(sum_m)) {
            return 0;
        }
    }

    if (cg_arm != NULL && sum_w <= 0.0) {
        return 0;
    }

    if (total_weight != NULL) { *total_weight = sum_w; }
    if (cg_arm != NULL)       { *cg_arm = sum_m / sum_w; }
    return 1;
}

/* =========================================================================
 * Group 4: RNAV Cross-Track, Great-Circle Intersection, ETP & PNR
 * ========================================================================= */

int e6b_cross_track_error(const double lat1,
                          const double lon1,
                          const double lat2,
                          const double lon2,
                          const double cur_lat,
                          const double cur_lon,
                          double *xte_m,
                          double *atd_m)
{
    double d13_m;
    double d13;
    double brg12;
    double brg13;
    double d_brg;
    double dxt;
    double dat;
    double cos_dxt;

    if (xte_m == NULL && atd_m == NULL) {
        return 0;
    }

    if (lat1 == lat2 && lon1 == lon2) {
        return 0;
    }

    brg12 = e6b_gcbearing(lat1, lon1, lat2, lon2);
    if (brg12 < 0.0) {
        return 0;
    }

    d13_m = e6b_gcdist(lat1, lon1, cur_lat, cur_lon, NULL);
    if (d13_m < 0.0) {
        return 0;
    }

    if (d13_m == 0.0) {
        if (xte_m != NULL) { *xte_m = 0.0; }
        if (atd_m != NULL) { *atd_m = 0.0; }
        return 1;
    }

    brg13 = e6b_gcbearing(lat1, lon1, cur_lat, cur_lon);
    d13   = d13_m / E6B_EARTH_RADIUS;
    d_brg = brg13 - brg12;

    dxt = E6B_SAFE_ARCSIN(sin(d13) * sin(d_brg));
    if (xte_m != NULL) {
        double x = dxt * E6B_EARTH_RADIUS;
        *xte_m = (x == 0.0) ? 0.0 : x;
    }

    if (atd_m != NULL) {
        cos_dxt = cos(dxt);
        if (cos_dxt <= 1.0e-12) {
            dat = E6B_HALF_PI;
        } else {
            dat = E6B_SAFE_ARCCOS(cos(d13) / cos_dxt);
        }
        if (cos(d_brg) < 0.0) {
            dat = -dat;
        }
        {
            double a = dat * E6B_EARTH_RADIUS;
            *atd_m = (a == 0.0) ? 0.0 : a;
        }
    }

    return 1;
}

static void e6b_cross3(const double ax, const double ay, const double az,
                       const double bx, const double by, const double bz,
                       double *cx, double *cy, double *cz)
{
    *cx = (ay * bz) - (az * by);
    *cy = (az * bx) - (ax * bz);
    *cz = (ax * by) - (ay * bx);
}

static void e6b_gc_tangent_and_normal(const double lat_deg,
                                      const double lon_deg,
                                      const double brg_rad,
                                      double *tx, double *ty, double *tz,
                                      double *nx, double *ny, double *nz)
{
    double lat_r = lat_deg * E6B_RADIANS;
    double lon_r = lon_deg * E6B_RADIANS;
    double slat = sin(lat_r), clat = cos(lat_r);
    double slon = sin(lon_r), clon = cos(lon_r);
    double sbrg = sin(brg_rad), cbrg = cos(brg_rad);

    /* Position P on Y-up unit sphere */
    double px = slon * clat;
    double py = slat;
    double pz = clon * clat;

    /* Local East & North unit tangent vectors */
    double ex = clon,         ey = 0.0,  ez = -slon;
    double nox = -slon * slat, noy = clat, noz = -clon * slat;

    *tx = (nox * cbrg) + (ex * sbrg);
    *ty = (noy * cbrg) + (ey * sbrg);
    *tz = (noz * cbrg) + (ez * sbrg);

    e6b_cross3(px, py, pz, *tx, *ty, *tz, nx, ny, nz);
}

int e6b_gc_intersection(const double lat1,
                        const double lon1,
                        const double brg1_rad,
                        const double lat2,
                        const double lon2,
                        const double brg2_rad,
                        double *ilat,
                        double *ilon)
{
    double t1x, t1y, t1z, n1x, n1y, n1z;
    double t2x, t2y, t2z, n2x, n2y, n2z;
    double ix, iy, iz;
    double ilen;
    double d1, d2;
    double dummy;

    if (ilat == NULL && ilon == NULL) {
        return 0;
    }

    if (!e6b_is_finite(lat1) || !e6b_is_finite(lon1) || !e6b_is_finite(brg1_rad) ||
        !e6b_is_finite(lat2) || !e6b_is_finite(lon2) || !e6b_is_finite(brg2_rad) ||
        lat1 < -90.0 || lat1 > 90.0 || lat2 < -90.0 || lat2 > 90.0 ||
        lon1 < -180.0 || lon1 > 180.0 || lon2 < -180.0 || lon2 > 180.0) {
        return 0;
    }

    e6b_gc_tangent_and_normal(lat1, lon1, brg1_rad, &t1x, &t1y, &t1z, &n1x, &n1y, &n1z);
    e6b_gc_tangent_and_normal(lat2, lon2, brg2_rad, &t2x, &t2y, &t2z, &n2x, &n2y, &n2z);

    e6b_cross3(n1x, n1y, n1z, n2x, n2y, n2z, &ix, &iy, &iz);
    ilen = sqrt((ix * ix) + (iy * iy) + (iz * iz));
    if (ilen < 1.0e-12) {
        return 0; /* Coincident or parallel great circles */
    }

    ix /= ilen;
    iy /= ilen;
    iz /= ilen;

    /* Forward hemisphere check: P(alpha) . T = sin(alpha) > 0 for alpha in (0, pi) */
    d1 = (t1x * ix) + (t1y * iy) + (t1z * iz);
    d2 = (t2x * ix) + (t2y * iy) + (t2z * iz);

    if (d1 >= -1.0e-12 && d2 >= -1.0e-12) {
        /* +I is forward along both radials */
    } else if (d1 <= 1.0e-12 && d2 <= 1.0e-12) {
        ix = -ix;
        iy = -iy;
        iz = -iz;
    } else {
        return 0; /* Radials diverge (no common forward intersection) */
    }

    return e6b_ctos(ix, iy, iz, ilat, ilon, &dummy);
}

int e6b_equal_time_point(const double total_dist_nm,
                         const double gs_out_kts,
                         const double gs_back_kts,
                         double *etp_dist_nm,
                         double *etp_time_ms)
{
    double denom;
    double dist;
    double t_ms;

    if (etp_dist_nm == NULL && etp_time_ms == NULL) {
        return 0;
    }

    if (!e6b_is_nonneg_finite(total_dist_nm) ||
        !e6b_is_pos_finite(gs_out_kts) ||
        !e6b_is_pos_finite(gs_back_kts)) {
        return 0;
    }

    denom = gs_out_kts + gs_back_kts;
    if (!e6b_is_pos_finite(denom)) {
        return 0;
    }

    dist = total_dist_nm * (gs_back_kts / denom);
    t_ms = e6b_flight_time(dist, gs_out_kts);
    if (!e6b_is_nonneg_finite(dist) || t_ms < 0.0) {
        return 0;
    }

    if (etp_dist_nm != NULL) { *etp_dist_nm = dist; }
    if (etp_time_ms != NULL) { *etp_time_ms = t_ms; }
    return 1;
}

int e6b_point_of_no_return(const double endurance_ms,
                           const double gs_out_kts,
                           const double gs_home_kts,
                           double *pnr_dist_nm,
                           double *pnr_time_ms)
{
    double denom;
    double t_ms;
    double dist;

    if (pnr_dist_nm == NULL && pnr_time_ms == NULL) {
        return 0;
    }

    if (!e6b_is_nonneg_finite(endurance_ms) ||
        !e6b_is_pos_finite(gs_out_kts) ||
        !e6b_is_pos_finite(gs_home_kts)) {
        return 0;
    }

    denom = gs_out_kts + gs_home_kts;
    if (!e6b_is_pos_finite(denom)) {
        return 0;
    }

    t_ms = endurance_ms * (gs_home_kts / denom);
    dist = e6b_distance(gs_out_kts, t_ms);
    if (!e6b_is_nonneg_finite(t_ms) || dist < 0.0) {
        return 0;
    }

    if (pnr_dist_nm != NULL) { *pnr_dist_nm = dist; }
    if (pnr_time_ms != NULL) { *pnr_time_ms = t_ms; }
    return 1;
}

/* =========================================================================
 * Group 5: Radio Horizon, DME Slant Range & Sunrise / Sunset / Twilight
 * ========================================================================= */

double e6b_radio_horizon(const double tx_alt_m, const double rx_alt_m)
{
    const double two_r_eff = (8.0 / 3.0) * E6B_EARTH_RADIUS; /* 2 * (4/3 * R_earth) */
    double d1;
    double d2;
    double total;

    if (!e6b_is_nonneg_finite(tx_alt_m) || !e6b_is_nonneg_finite(rx_alt_m)) {
        return -1.0;
    }

    d1    = (tx_alt_m > 0.0) ? sqrt(two_r_eff * tx_alt_m) : 0.0;
    d2    = (rx_alt_m > 0.0) ? sqrt(two_r_eff * rx_alt_m) : 0.0;
    total = d1 + d2;
    return e6b_is_nonneg_finite(total) ? total : -1.0;
}

double e6b_slant_to_ground_dist(const double slant_dist_m,
                                const double alt_diff_m)
{
    double abs_alt;
    double prod;

    if (!e6b_is_nonneg_finite(slant_dist_m) || !e6b_is_finite(alt_diff_m)) {
        return -1.0;
    }

    abs_alt = fabs(alt_diff_m);
    if (slant_dist_m < abs_alt) {
        return -1.0;
    }
    if (slant_dist_m == abs_alt) {
        return 0.0;
    }

    prod = (slant_dist_m - abs_alt) * (slant_dist_m + abs_alt);
    if (!e6b_is_nonneg_finite(prod)) {
        return -1.0;
    }
    return sqrt(prod);
}

static double e6b_wrap_hours24(double h)
{
    h = fmod(h, 24.0);
    if (h < 0.0) {
        h += 24.0;
    }
    if (h >= 24.0 || h == 0.0) {
        h = 0.0;
    }
    return h;
}

int e6b_sunrise_sunset(const double lat,
                       const double lon,
                       const int tzn,
                       const int month,
                       const int day,
                       double *sunrise_hr,
                       double *sunset_hr,
                       double *civil_dawn_hr,
                       double *civil_dusk_hr)
{
    int    doy;
    double gamma;
    double eqtime_min;
    double decl_rad;
    double lat_rad;
    double cos_ha_sun;
    double cos_ha_civ;
    double solar_noon_hr;
    int    status;

    if (sunrise_hr == NULL && sunset_hr == NULL &&
        civil_dawn_hr == NULL && civil_dusk_hr == NULL) {
        return -1;
    }

    if (!e6b_is_finite(lat) || !e6b_is_finite(lon) ||
        lat < -90.0 || lat > 90.0 ||
        lon < -180.0 || lon > 180.0 ||
        tzn < -12 || tzn > 14 ||
        month < 1 || month > 12 ||
        day < 1 || day > 31) {
        if (sunrise_hr != NULL)    { *sunrise_hr    = -1.0; }
        if (sunset_hr != NULL)     { *sunset_hr     = -1.0; }
        if (civil_dawn_hr != NULL) { *civil_dawn_hr = -1.0; }
        if (civil_dusk_hr != NULL) { *civil_dusk_hr = -1.0; }
        return -1;
    }

    /* 1-based day of year (Jan 1 = 1 .. Dec 31 = 365) */
    doy = (((int)floor((30.6 * (double)((month + 9) % 12)) + 58.5 + (double)day)) % 365) + 1;

    /* NOAA fractional year (rad) evaluated at solar noon */
    gamma = (E6B_TWO_PI / 365.0) * ((double)doy - 1.0);

    /* NOAA equation of time (minutes) and solar declination (radians) */
    eqtime_min = 229.18 * (0.000075
                 + (0.001868 * cos(gamma)) - (0.032077 * sin(gamma))
                 - (0.014615 * cos(2.0 * gamma)) - (0.040849 * sin(2.0 * gamma)));
    decl_rad = 0.006918
               - (0.399912 * cos(gamma)) + (0.070257 * sin(gamma))
               - (0.006758 * cos(2.0 * gamma)) + (0.000907 * sin(2.0 * gamma))
               - (0.002697 * cos(3.0 * gamma)) + (0.001480 * sin(3.0 * gamma));

    lat_rad       = lat * E6B_RADIANS;
    solar_noon_hr = (720.0 - (4.0 * lon) - eqtime_min) / 60.0 + (double)tzn;

    /* Zenith 90.833 deg (sunrise/sunset) & 96.0 deg (civil twilight) */
    {
        double denom = cos(lat_rad) * cos(decl_rad);
        double num_s = cos(90.833 * E6B_RADIANS) - (sin(lat_rad) * sin(decl_rad));
        double num_c = cos(96.0   * E6B_RADIANS) - (sin(lat_rad) * sin(decl_rad));

        if (fabs(denom) < 1.0e-12) {
            cos_ha_sun = (num_s > 0.0) ? 2.0 : -2.0;
            cos_ha_civ = (num_c > 0.0) ? 2.0 : -2.0;
        } else {
            cos_ha_sun = num_s / denom;
            cos_ha_civ = num_c / denom;
        }
    }

    if (cos_ha_sun > 1.0) {
        /* Polar night: sun never rises */
        status = 0;
        if (sunrise_hr != NULL) { *sunrise_hr = -1.0; }
        if (sunset_hr != NULL)  { *sunset_hr  = -1.0; }
    } else if (cos_ha_sun < -1.0) {
        /* Polar day: midnight sun */
        status = 2;
        if (sunrise_hr != NULL) { *sunrise_hr = -1.0; }
        if (sunset_hr != NULL)  { *sunset_hr  = -1.0; }
    } else {
        double ha_hr = (E6B_SAFE_ARCCOS(cos_ha_sun) * E6B_DEGREES) / 15.0;
        status = 1;
        if (sunrise_hr != NULL) { *sunrise_hr = e6b_wrap_hours24(solar_noon_hr - ha_hr); }
        if (sunset_hr != NULL)  { *sunset_hr  = e6b_wrap_hours24(solar_noon_hr + ha_hr); }
    }

    if (cos_ha_civ > 1.0 || cos_ha_civ < -1.0) {
        if (civil_dawn_hr != NULL) { *civil_dawn_hr = -1.0; }
        if (civil_dusk_hr != NULL) { *civil_dusk_hr = -1.0; }
    } else {
        double ha_civ_hr = (E6B_SAFE_ARCCOS(cos_ha_civ) * E6B_DEGREES) / 15.0;
        if (civil_dawn_hr != NULL) { *civil_dawn_hr = e6b_wrap_hours24(solar_noon_hr - ha_civ_hr); }
        if (civil_dusk_hr != NULL) { *civil_dusk_hr = e6b_wrap_hours24(solar_noon_hr + ha_civ_hr); }
    }

    return status;
}

/* =========================================================================
 * Group 6: Step-Climb Flight Performance & Range Engine (3-multimap)
 * ========================================================================= */

void e6b_aircraft_init(e6b_aircraft *aircraft)
{
    if (aircraft == NULL) {
        return;
    }
    memset(aircraft, 0, sizeof(*aircraft));
    aircraft->cost_index      = E6B_DEFAULT_COST_INDEX;
    aircraft->contingency_pct = 5.0;
}

int e6b_perf_cost_index_adjust(const double cost_index,
                               const double base_mach,
                               const double max_mach,
                               double *eff_mach,
                               double *ff_scale)
{
    double ci;
    double u;
    double dm;
    double m;
    double scale;

    if ((eff_mach == NULL && ff_scale == NULL) ||
        !e6b_is_finite(cost_index) ||
        !e6b_is_pos_finite(base_mach) ||
        !e6b_is_finite(max_mach)) {
        return 0;
    }

    ci = (cost_index < 0.0) ? E6B_DEFAULT_COST_INDEX : cost_index;
    if (ci > 9999.0) {
        ci = 9999.0;
    }

    u  = log((ci + 25.0) / (E6B_DEFAULT_COST_INDEX + 25.0));
    dm = 0.015 * u;
    if (dm < -0.04) {
        dm = -0.04;
    } else if (dm > 0.035) {
        dm = 0.035;
    }

    m = base_mach + dm;
    if (m < 0.1) {
        m = 0.1;
    }
    if (max_mach > 0.0 && m > max_mach) {
        m = max_mach;
    }

    scale = 1.0 + (0.038 * u) + (0.009 * u * u);
    if (scale < 0.75) {
        scale = 0.75;
    }

    if (eff_mach != NULL) { *eff_mach = m; }
    if (ff_scale != NULL) { *ff_scale = scale; }
    return 1;
}

int e6b_perf_key_cmp(const void *a, const void *b, void *user_ctx)
{
    const e6b_perf_key *ka = (const e6b_perf_key *)a;
    const e6b_perf_key *kb = (const e6b_perf_key *)b;

    (void)user_ctx;
    if (ka->flight_level < kb->flight_level) { return -1; }
    if (ka->flight_level > kb->flight_level) { return  1; }
    if (ka->weight_limit_kg < kb->weight_limit_kg) { return -1; }
    if (ka->weight_limit_kg > kb->weight_limit_kg) { return  1; }
    return 0;
}

multimap *e6b_perf_table_create(void)
{
    return mmap_init(e6b_perf_key_cmp, NULL, NULL);
}

int e6b_perf_table_add(multimap *table,
                       const e6b_perf_key *key,
                       const e6b_perf_point *point)
{
    if (table == NULL || key == NULL || point == NULL) {
        return 0;
    }

    if (!e6b_is_nonneg_finite(key->flight_level) ||
        !e6b_is_finite(key->weight_limit_kg) ||
        !e6b_is_pos_finite(point->gross_weight_kg) ||
        !e6b_is_pos_finite(point->fuel_flow_kgh) ||
        !e6b_is_finite(point->mach) ||
        !e6b_is_finite(point->tas_kts) ||
        !e6b_is_finite(point->gs_kts) ||
        !e6b_is_finite(point->vs_fpm) ||
        !e6b_is_finite(point->isa_dev_c)) {
        return 0;
    }

    return (mmap_insert_copy(table, key, sizeof(*key), point, sizeof(*point)) != NULL) ? 1 : 0;
}

/* Resolve a single performance data point into (tas_kts, gs_kts, ff_kgh, vs_fpm) */
static int e6b_perf_eval_point(const double fl,
                               const e6b_perf_point *pt,
                               const double cruise_mach,
                               const double max_mach,
                               const double cost_index,
                               const double wind_comp_kts,
                               const double isa_dev_c,
                               double *out_tas,
                               double *out_gs,
                               double *out_ff,
                               double *out_vs)
{
    double base_mach = (pt->mach > 0.0) ? pt->mach : cruise_mach;
    double eff_mach  = base_mach;
    double ci_ff     = 1.0;
    double eff_tas;
    double eff_gs;
    double eff_ff;
    double isa_factor;

    if (e6b_is_pos_finite(base_mach)) {
        if (!e6b_perf_cost_index_adjust(cost_index, base_mach, max_mach,
                                        &eff_mach, &ci_ff)) {
            return 0;
        }
    }

    if (pt->tas_kts > 0.0) {
        eff_tas = pt->tas_kts;
        if (e6b_is_pos_finite(base_mach) && eff_mach > 0.0) {
            eff_tas *= (eff_mach / base_mach);
        }
    } else {
        double isa_t = e6b_isa_temp(E6B_FL_TO_M(fl));
        double oat_c;

        if (!e6b_is_pos_finite(eff_mach)) {
            return 0;
        }
        if (isa_t == E6B_INVALID_TEMP) {
            isa_t = -56.5;
        }
        oat_c   = isa_t + isa_dev_c;
        eff_tas = e6b_tas_from_mach_oat(oat_c, eff_mach);
        if (!e6b_is_pos_finite(eff_tas)) {
            return 0;
        }
    }

    eff_gs = (pt->gs_kts > 0.0) ? pt->gs_kts : (eff_tas + wind_comp_kts);

    /* Standard jet ISA deviation fuel-flow sensitivity (~0.3% per deg C delta) */
    isa_factor = 1.0 + (0.003 * (isa_dev_c - pt->isa_dev_c));
    if (isa_factor < 0.5) {
        isa_factor = 0.5;
    }
    eff_ff = pt->fuel_flow_kgh * isa_factor * ci_ff;
    if (!e6b_is_pos_finite(eff_ff)) {
        return 0;
    }

    *out_tas = eff_tas;
    *out_gs  = eff_gs;
    *out_ff  = eff_ff;
    *out_vs  = pt->vs_fpm;
    return 1;
}

/* Linearly interpolate (tas, gs, ff, vs) across a flight-level key's value list */
static int e6b_perf_eval_key(const void *key_ptr,
                             const double gross_weight_kg,
                             const double cruise_mach,
                             const double max_mach,
                             const double cost_index,
                             const double wind_comp_kts,
                             const double isa_dev_c,
                             double *out_tas,
                             double *out_gs,
                             double *out_ff,
                             double *out_vs)
{
    const e6b_perf_key *k = (const e6b_perf_key *)key_ptr;
    const void *v;
    const e6b_perf_point *lo = NULL;
    const e6b_perf_point *hi = NULL;
    const e6b_perf_point *min_pt = NULL;
    const e6b_perf_point *max_pt = NULL;

    for (v = mmap_getfirstchild(key_ptr); v != NULL; v = mmap_getnextchild(v)) {
        const e6b_perf_point *pt = (const e6b_perf_point *)v;
        if (min_pt == NULL || pt->gross_weight_kg < min_pt->gross_weight_kg) {
            min_pt = pt;
        }
        if (max_pt == NULL || pt->gross_weight_kg > max_pt->gross_weight_kg) {
            max_pt = pt;
        }
        if (pt->gross_weight_kg <= gross_weight_kg) {
            if (lo == NULL || pt->gross_weight_kg > lo->gross_weight_kg) {
                lo = pt;
            }
        }
        if (pt->gross_weight_kg >= gross_weight_kg) {
            if (hi == NULL || pt->gross_weight_kg < hi->gross_weight_kg) {
                hi = pt;
            }
        }
    }

    if (min_pt == NULL) {
        return 0;
    }

    /* Clamp cleanly outside tabulated weight bounds */
    if (lo == NULL) {
        return e6b_perf_eval_point(k->flight_level, min_pt, cruise_mach, max_mach,
                                   cost_index, wind_comp_kts, isa_dev_c,
                                   out_tas, out_gs, out_ff, out_vs);
    }
    if (hi == NULL) {
        return e6b_perf_eval_point(k->flight_level, max_pt, cruise_mach, max_mach,
                                   cost_index, wind_comp_kts, isa_dev_c,
                                   out_tas, out_gs, out_ff, out_vs);
    }
    if (lo == hi || hi->gross_weight_kg <= lo->gross_weight_kg) {
        return e6b_perf_eval_point(k->flight_level, lo, cruise_mach, max_mach,
                                   cost_index, wind_comp_kts, isa_dev_c,
                                   out_tas, out_gs, out_ff, out_vs);
    }

    {
        double t1, g1, f1, v1;
        double t2, g2, f2, v2;
        double frac;

        if (!e6b_perf_eval_point(k->flight_level, lo, cruise_mach, max_mach,
                                 cost_index, wind_comp_kts, isa_dev_c,
                                 &t1, &g1, &f1, &v1) ||
            !e6b_perf_eval_point(k->flight_level, hi, cruise_mach, max_mach,
                                 cost_index, wind_comp_kts, isa_dev_c,
                                 &t2, &g2, &f2, &v2)) {
            return 0;
        }

        frac = (gross_weight_kg - lo->gross_weight_kg) /
               (hi->gross_weight_kg - lo->gross_weight_kg);
        *out_tas = t1 + ((t2 - t1) * frac);
        *out_gs  = g1 + ((g2 - g1) * frac);
        *out_ff  = f1 + ((f2 - f1) * frac);
        *out_vs  = v1 + ((v2 - v1) * frac);
        return 1;
    }
}

/* Internal interpolation helper with optional max_mach ceiling */
static int e6b_perf_interp_internal(const multimap *table,
                                    const double flight_level,
                                    const double gross_weight_kg,
                                    const double cruise_mach,
                                    const double max_mach,
                                    const double cost_index,
                                    const double wind_component_kts,
                                    const double isa_dev_c,
                                    double *tas_kts,
                                    double *gs_kts,
                                    double *fuel_flow_kgh,
                                    double *vs_fpm)
{
    const void *k;
    const void *k_lo = NULL;
    const void *k_hi = NULL;
    double out_tas = 0.0;
    double out_gs  = 0.0;
    double out_ff  = 0.0;
    double out_vs  = 0.0;

    if (table == NULL || mmap_is_empty(table) ||
        (tas_kts == NULL && gs_kts == NULL &&
         fuel_flow_kgh == NULL && vs_fpm == NULL)) {
        return 0;
    }

    if (!e6b_is_nonneg_finite(flight_level) || !e6b_is_pos_finite(gross_weight_kg) ||
        !e6b_is_finite(cruise_mach) || !e6b_is_finite(max_mach) ||
        !e6b_is_finite(cost_index) || !e6b_is_finite(wind_component_kts) ||
        !e6b_is_finite(isa_dev_c)) {
        return 0;
    }

    for (k = mmap_getfirst(table); k != NULL; k = mmap_getnext(k)) {
        const e6b_perf_key *pk = (const e6b_perf_key *)k;
        if (pk->flight_level <= flight_level) {
            k_lo = k;
        }
        if (pk->flight_level >= flight_level) {
            k_hi = k;
            break;
        }
    }

    if (k_lo == NULL && k_hi == NULL) {
        return 0;
    }

    if (k_lo == NULL) {
        if (!e6b_perf_eval_key(k_hi, gross_weight_kg, cruise_mach, max_mach,
                               cost_index, wind_component_kts, isa_dev_c,
                               &out_tas, &out_gs, &out_ff, &out_vs)) {
            return 0;
        }
    } else if (k_hi == NULL || k_lo == k_hi) {
        if (!e6b_perf_eval_key(k_lo, gross_weight_kg, cruise_mach, max_mach,
                               cost_index, wind_component_kts, isa_dev_c,
                               &out_tas, &out_gs, &out_ff, &out_vs)) {
            return 0;
        }
    } else {
        const e6b_perf_key *plo = (const e6b_perf_key *)k_lo;
        const e6b_perf_key *phi = (const e6b_perf_key *)k_hi;
        double t1, g1, f1, v1;
        double t2, g2, f2, v2;
        double frac;

        if (!e6b_perf_eval_key(k_lo, gross_weight_kg, cruise_mach, max_mach,
                               cost_index, wind_component_kts, isa_dev_c,
                               &t1, &g1, &f1, &v1) ||
            !e6b_perf_eval_key(k_hi, gross_weight_kg, cruise_mach, max_mach,
                               cost_index, wind_component_kts, isa_dev_c,
                               &t2, &g2, &f2, &v2)) {
            return 0;
        }

        if (phi->flight_level <= plo->flight_level) {
            out_tas = t1;
            out_gs  = g1;
            out_ff  = f1;
            out_vs  = v1;
        } else {
            frac    = (flight_level - plo->flight_level) / (phi->flight_level - plo->flight_level);
            out_tas = t1 + ((t2 - t1) * frac);
            out_gs  = g1 + ((g2 - g1) * frac);
            out_ff  = f1 + ((f2 - f1) * frac);
            out_vs  = v1 + ((v2 - v1) * frac);
        }
    }

    if (tas_kts != NULL)       { *tas_kts       = out_tas; }
    if (gs_kts != NULL)        { *gs_kts        = out_gs;  }
    if (fuel_flow_kgh != NULL) { *fuel_flow_kgh = out_ff;  }
    if (vs_fpm != NULL)        { *vs_fpm        = out_vs;  }
    return 1;
}

int e6b_perf_interpolate(const multimap *table,
                         const double flight_level,
                         const double gross_weight_kg,
                         const double cruise_mach,
                         const double cost_index,
                         const double wind_component_kts,
                         const double isa_dev_c,
                         double *tas_kts,
                         double *gs_kts,
                         double *fuel_flow_kgh,
                         double *vs_fpm)
{
    return e6b_perf_interp_internal(table, flight_level, gross_weight_kg,
                                    cruise_mach, 0.0, cost_index,
                                    wind_component_kts, isa_dev_c,
                                    tas_kts, gs_kts, fuel_flow_kgh, vs_fpm);
}

/* Select the highest flyable flight level at current gross weight, plus next step threshold */
static const void *e6b_perf_select_fl(const multimap *table,
                                      const double current_weight_kg,
                                      double *next_step_weight_kg)
{
    const void *k;
    const void *first_key = NULL;
    const void *best_key  = NULL;
    double next_w = -1.0;

    for (k = mmap_getfirst(table); k != NULL; k = mmap_getnext(k)) {
        const e6b_perf_key *pk = (const e6b_perf_key *)k;
        if (first_key == NULL) {
            first_key = k;
        }
        if (pk->weight_limit_kg <= 0.0 || current_weight_kg <= pk->weight_limit_kg + 1.0e-6) {
            best_key = k;
        } else {
            /* Candidate higher FL that becomes reachable once weight drops to weight_limit_kg */
            if (pk->weight_limit_kg < current_weight_kg && pk->weight_limit_kg > next_w) {
                next_w = pk->weight_limit_kg;
            }
        }
    }

    if (best_key == NULL) {
        best_key = first_key;
    }
    if (next_step_weight_kg != NULL) {
        *next_step_weight_kg = next_w;
    }
    return best_key;
}

/* Integrate a climb or descent segment from start_fl to end_fl in <= 1,000 ft slices */
static int e6b_perf_integrate_vertical(const multimap *table,
                                       const double start_fl,
                                       const double end_fl,
                                       const double start_w,
                                       const double min_w,
                                       const double cruise_mach,
                                       const double wind_kts,
                                       const double isa_dev_c,
                                       double *out_fuel,
                                       double *out_dist_m,
                                       double *out_time_hr,
                                       double *out_tas_hr,
                                       double *out_reached_fl,
                                       int *out_completed)
{
    const double max_dfl = 10.0; /* 1,000 ft per integration slice */
    double fl    = start_fl;
    double w     = start_w;
    double fuel  = 0.0;
    double dist  = 0.0;
    double thr   = 0.0;
    double tashr = 0.0;
    int dir      = (end_fl >= start_fl) ? 1 : -1;
    int done     = 1;

    if (table == NULL || mmap_is_empty(table)) {
        return 0;
    }

    while ((dir > 0 && fl < end_fl - 1.0e-6) ||
           (dir < 0 && fl > end_fl + 1.0e-6)) {
        double rem_fl = fabs(end_fl - fl);
        double dfl    = (rem_fl > max_dfl) ? max_dfl : rem_fl;
        double next_fl = fl + (dir * dfl);
        double mid_fl  = 0.5 * (fl + next_fl);
        double d_alt_ft = dfl * 100.0;
        double tas, gs, ff, vs;
        double vs_mag, dt_hr, dfuel;

        if (!e6b_perf_interp_internal(table, mid_fl, w, cruise_mach, 0.0,
                                      E6B_DEFAULT_COST_INDEX, wind_kts, isa_dev_c,
                                      &tas, &gs, &ff, &vs)) {
            return 0;
        }
        vs_mag = fabs(vs);
        if (!e6b_is_pos_finite(vs_mag) || vs_mag < 1.0 || gs <= 0.0 || ff <= 0.0) {
            return 0;
        }

        dt_hr = (d_alt_ft / vs_mag) / 60.0;
        dfuel = ff * dt_hr;

        /* Midpoint weight refinement for heavy climb slices */
        if (dfuel > 50.0 && (w - (0.5 * dfuel)) > 1.0) {
            double tas2, gs2, ff2, vs2;
            if (e6b_perf_interp_internal(table, mid_fl, w - (0.5 * dfuel),
                                         cruise_mach, 0.0, E6B_DEFAULT_COST_INDEX,
                                         wind_kts, isa_dev_c,
                                         &tas2, &gs2, &ff2, &vs2) &&
                fabs(vs2) >= 1.0 && gs2 > 0.0 && ff2 > 0.0) {
                tas    = tas2;
                gs     = gs2;
                ff     = ff2;
                vs_mag = fabs(vs2);
                dt_hr  = (d_alt_ft / vs_mag) / 60.0;
                dfuel  = ff * dt_hr;
            }
        }

        if (min_w > 0.0 && (w - dfuel) < min_w) {
            double avail = w - min_w;
            if (avail <= 1.0e-6) {
                done = 0;
                break;
            }
            {
                double frac = avail / dfuel;
                dfuel  = avail;
                dt_hr *= frac;
                fl    += dir * dfl * frac;
                fuel  += dfuel;
                dist  += E6B_NM_TO_M(gs * dt_hr);
                thr   += dt_hr;
                tashr += tas * dt_hr;
                w      = min_w;
                done   = 0;
                break;
            }
        }

        fl     = next_fl;
        w     -= dfuel;
        fuel  += dfuel;
        dist  += E6B_NM_TO_M(gs * dt_hr);
        thr   += dt_hr;
        tashr += tas * dt_hr;
    }

    if (out_fuel != NULL)       { *out_fuel       = fuel;  }
    if (out_dist_m != NULL)     { *out_dist_m     = dist;  }
    if (out_time_hr != NULL)    { *out_time_hr    = thr;   }
    if (out_tas_hr != NULL)     { *out_tas_hr     = tashr; }
    if (out_reached_fl != NULL) { *out_reached_fl = fl;    }
    if (out_completed != NULL)  { *out_completed  = done;  }
    return 1;
}

/* Estimate descent fuel from from_fl to to_fl ending at landing_w (2-pass fixed point) */
static int e6b_perf_estimate_descent_fuel(const multimap *descent_table,
                                          const double from_fl,
                                          const double to_fl,
                                          const double landing_w,
                                          const double cruise_mach,
                                          const double wind_kts,
                                          const double isa_dev_c,
                                          double *out_fuel)
{
    double f1 = 0.0;
    double f2 = 0.0;

    if (descent_table == NULL || mmap_is_empty(descent_table) || from_fl <= to_fl) {
        *out_fuel = 0.0;
        return 1;
    }

    if (!e6b_perf_integrate_vertical(descent_table, from_fl, to_fl,
                                     landing_w, 0.0, cruise_mach,
                                     wind_kts, isa_dev_c,
                                     &f1, NULL, NULL, NULL, NULL, NULL)) {
        return 0;
    }
    if (!e6b_perf_integrate_vertical(descent_table, from_fl, to_fl,
                                     landing_w + f1, 0.0, cruise_mach,
                                     wind_kts, isa_dev_c,
                                     &f2, NULL, NULL, NULL, NULL, NULL)) {
        return 0;
    }

    *out_fuel = f2;
    return 1;
}

double e6b_calc_flight_range(const e6b_aircraft *aircraft,
                             const multimap *climb_table,
                             const multimap *cruise_table,
                             const multimap *descent_table,
                             e6b_range_result *out_result)
{
    const double max_slice_kg = 500.0;
    double zfw;
    double loaded_fuel;
    double tow;
    double avail_after_res;
    double pct_cont;
    double cont_fuel;
    double trip_fuel;
    double landing_w;
    double eff_ci;
    double eff_mach;
    double dep_fl;
    double dest_fl;
    double cur_w;
    double cur_fl;
    double total_dist_m = 0.0;
    double total_time_hr = 0.0;
    double total_tas_hr = 0.0;
    double total_fuel_burned = 0.0;
    e6b_range_result res;
    int cur_step_idx = -1;
    double cur_step_tas_hr = 0.0;
    int has_climb;
    int has_descent;

    if (aircraft == NULL || cruise_table == NULL || mmap_is_empty(cruise_table)) {
        return -1.0;
    }

    if (!e6b_is_pos_finite(aircraft->empty_weight_kg) ||
        !e6b_is_pos_finite(aircraft->max_tow_kg) ||
        !e6b_is_pos_finite(aircraft->max_fuel_kg) ||
        !e6b_is_nonneg_finite(aircraft->max_payload_kg) ||
        !e6b_is_nonneg_finite(aircraft->payload_kg) ||
        !e6b_is_nonneg_finite(aircraft->fuel_kg) ||
        !e6b_is_nonneg_finite(aircraft->reserve_fuel_kg) ||
        !e6b_is_nonneg_finite(aircraft->contingency_pct) ||
        !e6b_is_nonneg_finite(aircraft->contingency_fuel_kg) ||
        !e6b_is_pos_finite(aircraft->cruise_mach) ||
        !e6b_is_nonneg_finite(aircraft->max_mach) ||
        !e6b_is_finite(aircraft->cost_index) ||
        !e6b_is_finite(aircraft->dep_elev_m) || aircraft->dep_elev_m < -500.0 ||
        !e6b_is_finite(aircraft->dest_elev_m) || aircraft->dest_elev_m < -500.0 ||
        !e6b_is_nonneg_finite(aircraft->step_climb_fuel_kg) ||
        !e6b_is_nonneg_finite(aircraft->step_climb_dist_m) ||
        !e6b_is_finite(aircraft->wind_component_kts) ||
        !e6b_is_finite(aircraft->isa_dev_c)) {
        return -1.0;
    }

    if (aircraft->payload_kg > aircraft->max_payload_kg + 1.0e-6) {
        return -1.0;
    }

    zfw = aircraft->empty_weight_kg + aircraft->payload_kg;
    if (aircraft->max_zfw_kg > 0.0 && zfw > aircraft->max_zfw_kg + 1.0e-6) {
        return -1.0;
    }
    if (zfw > aircraft->max_tow_kg + 1.0e-6) {
        return -1.0;
    }

    if (aircraft->fuel_kg == 0.0) {
        double max_by_mtow = aircraft->max_tow_kg - zfw;
        loaded_fuel = (aircraft->max_fuel_kg < max_by_mtow) ? aircraft->max_fuel_kg : max_by_mtow;
    } else {
        loaded_fuel = aircraft->fuel_kg;
        if (loaded_fuel > aircraft->max_fuel_kg + 1.0e-6 ||
            (zfw + loaded_fuel) > aircraft->max_tow_kg + 1.0e-6) {
            return -1.0;
        }
    }

    eff_ci = (aircraft->cost_index < 0.0) ? E6B_DEFAULT_COST_INDEX : aircraft->cost_index;
    if (eff_ci > 9999.0) {
        eff_ci = 9999.0;
    }
    if (!e6b_perf_cost_index_adjust(eff_ci, aircraft->cruise_mach, aircraft->max_mach,
                                    &eff_mach, NULL)) {
        return -1.0;
    }

    tow = zfw + loaded_fuel;

    /* Fuel budget: loaded_fuel = trip_fuel + contingency_fuel + reserve_fuel */
    avail_after_res = loaded_fuel - aircraft->reserve_fuel_kg;
    if (avail_after_res <= 0.0) {
        cont_fuel = 0.0;
        trip_fuel = 0.0;
        landing_w = tow;
    } else {
        pct_cont = (aircraft->contingency_pct > 0.0)
                   ? (avail_after_res - (avail_after_res / (1.0 + (aircraft->contingency_pct / 100.0))))
                   : 0.0;
        cont_fuel = (pct_cont > aircraft->contingency_fuel_kg)
                    ? pct_cont
                    : aircraft->contingency_fuel_kg;
        if (cont_fuel > avail_after_res) {
            cont_fuel = avail_after_res;
        }
        trip_fuel = avail_after_res - cont_fuel;
        landing_w = zfw + aircraft->reserve_fuel_kg + cont_fuel;
    }

    memset(&res, 0, sizeof(res));
    res.takeoff_weight_kg    = tow;
    res.landing_weight_kg    = landing_w;
    res.loaded_fuel_kg       = loaded_fuel;
    res.reserve_fuel_kg      = (avail_after_res <= 0.0) ? loaded_fuel : aircraft->reserve_fuel_kg;
    res.contingency_fuel_kg  = cont_fuel;
    res.effective_cost_index = eff_ci;
    res.effective_mach       = eff_mach;

    if (trip_fuel <= 0.0) {
        if (out_result != NULL) {
            *out_result = res;
        }
        return 0.0;
    }

    has_climb   = (climb_table != NULL && !mmap_is_empty(climb_table)) ? 1 : 0;
    has_descent = (descent_table != NULL && !mmap_is_empty(descent_table)) ? 1 : 0;

    dep_fl  = E6B_M_TO_FL(aircraft->dep_elev_m);
    dest_fl = E6B_M_TO_FL(aircraft->dest_elev_m);
    if (dep_fl < 0.0)  { dep_fl  = 0.0; }
    if (dest_fl < 0.0) { dest_fl = 0.0; }

    cur_w  = tow;
    cur_fl = -1.0;

    /* ---------------------------------------------------------------------
     * Phase 1: Initial Climb (when climb_table is provided)
     * --------------------------------------------------------------------- */
    if (has_climb) {
        const void *init_key = e6b_perf_select_fl(cruise_table, cur_w, NULL);
        if (init_key == NULL) {
            return -1.0;
        }
        {
            const e6b_perf_key *ipk = (const e6b_perf_key *)init_key;
            double init_fl = ipk->flight_level;
            double desc_est = 0.0;
            double climb_min_w;

            if (has_descent) {
                if (!e6b_perf_estimate_descent_fuel(descent_table, init_fl, dest_fl,
                                                    landing_w, aircraft->cruise_mach,
                                                    aircraft->wind_component_kts,
                                                    aircraft->isa_dev_c, &desc_est)) {
                    return -1.0;
                }
            }
            climb_min_w = landing_w + desc_est;
            if (climb_min_w > cur_w) {
                climb_min_w = landing_w;
            }

            if (init_fl > dep_fl) {
                double c_fuel = 0.0, c_dist = 0.0, c_hr = 0.0, c_tashr = 0.0;
                double reached_fl = dep_fl;
                int completed = 0;

                if (!e6b_perf_integrate_vertical(climb_table, dep_fl, init_fl,
                                                 cur_w, climb_min_w,
                                                 aircraft->cruise_mach,
                                                 aircraft->wind_component_kts,
                                                 aircraft->isa_dev_c,
                                                 &c_fuel, &c_dist, &c_hr,
                                                 &c_tashr, &reached_fl, &completed)) {
                    return -1.0;
                }

                cur_w             -= c_fuel;
                cur_fl             = reached_fl;
                res.climb_fuel_kg  = c_fuel;
                res.climb_dist_m   = c_dist;
                res.climb_time_ms  = c_hr * E6B_MS_PER_HOUR;
                total_dist_m      += c_dist;
                total_time_hr     += c_hr;
                total_tas_hr      += c_tashr;
                total_fuel_burned += c_fuel;
            }
        }
    }

    /* ---------------------------------------------------------------------
     * Phase 2: Step-Climb Cruise (with climb_table step climbs when provided)
     * --------------------------------------------------------------------- */
    while (cur_w > landing_w + 1.0e-6) {
        double next_step_w = -1.0;
        const void *sel_key = e6b_perf_select_fl(cruise_table, cur_w, &next_step_w);
        const e6b_perf_key *pk;
        double target_fl;
        double desc_req = 0.0;
        double cruise_stop_w;
        double dw;
        double mid_w;
        double tas_mid, gs_mid, ff_mid, vs_mid;
        double dt_hr, dd_m;

        if (sel_key == NULL) {
            return -1.0;
        }
        pk = (const e6b_perf_key *)sel_key;
        target_fl = pk->flight_level;

        if (has_descent) {
            double check_fl = (cur_fl > 0.0) ? cur_fl : target_fl;
            if (!e6b_perf_estimate_descent_fuel(descent_table, check_fl, dest_fl,
                                                landing_w, aircraft->cruise_mach,
                                                aircraft->wind_component_kts,
                                                aircraft->isa_dev_c, &desc_req)) {
                return -1.0;
            }
        }
        cruise_stop_w = landing_w + desc_req;
        if (cur_w <= cruise_stop_w + 1.0e-6) {
            break;
        }

        /* Detect initial cruise entry or enroute step climb */
        if (cur_step_idx < 0 || target_fl != cur_fl) {
            int did_step_climb = 0;

            /* Upward step climb from established cruise FL */
            if (cur_step_idx >= 0 && cur_fl > 0.0 && target_fl > cur_fl) {
                double new_desc_req = desc_req;
                double new_stop_w;

                if (has_descent) {
                    if (!e6b_perf_estimate_descent_fuel(descent_table, target_fl, dest_fl,
                                                        landing_w, aircraft->cruise_mach,
                                                        aircraft->wind_component_kts,
                                                        aircraft->isa_dev_c, &new_desc_req)) {
                        return -1.0;
                    }
                }
                new_stop_w = landing_w + new_desc_req;

                if (has_climb) {
                    double sc_fuel = 0.0, sc_dist = 0.0, sc_hr = 0.0, sc_tashr = 0.0;
                    double sc_fl = cur_fl;
                    int sc_done = 0;

                    if (!e6b_perf_integrate_vertical(climb_table, cur_fl, target_fl,
                                                     cur_w, new_stop_w,
                                                     aircraft->cruise_mach,
                                                     aircraft->wind_component_kts,
                                                     aircraft->isa_dev_c,
                                                     &sc_fuel, &sc_dist, &sc_hr,
                                                     &sc_tashr, &sc_fl, &sc_done)) {
                        return -1.0;
                    }
                    if (sc_done && (cur_w - sc_fuel) > new_stop_w + 1.0e-6) {
                        /* Finalize previous cruise step before applying step climb */
                        if (cur_step_idx >= 0 && cur_step_idx < E6B_PERF_MAX_STEPS) {
                            e6b_perf_step *prev = &res.steps[cur_step_idx];
                            double prev_hr = prev->time_ms / E6B_MS_PER_HOUR;
                            if (prev_hr > 0.0) {
                                prev->avg_tas_kts = cur_step_tas_hr / prev_hr;
                                prev->avg_gs_kts  = E6B_M_TO_NM(prev->distance_m) / prev_hr;
                                prev->avg_ff_kgh  = prev->fuel_burned_kg / prev_hr;
                            }
                        }
                        cur_w                  -= sc_fuel;
                        res.step_climb_count   += 1;
                        res.step_climb_fuel_kg += sc_fuel;
                        res.step_climb_dist_m  += sc_dist;
                        res.step_climb_time_ms += sc_hr * E6B_MS_PER_HOUR;
                        total_dist_m           += sc_dist;
                        total_time_hr          += sc_hr;
                        total_tas_hr           += sc_tashr;
                        total_fuel_burned      += sc_fuel;
                        desc_req                = new_desc_req;
                        cruise_stop_w           = new_stop_w;
                        did_step_climb          = 1;
                    } else {
                        /* Too close to TOD to step climb: remain at cur_fl */
                        target_fl = cur_fl;
                    }
                } else {
                    /* Fallback fixed step-climb fuel & distance penalty */
                    double sc_fuel = aircraft->step_climb_fuel_kg;
                    if (sc_fuel <= 0.0 || (cur_w - sc_fuel) > new_stop_w + 1.0e-6) {
                        if (cur_step_idx >= 0 && cur_step_idx < E6B_PERF_MAX_STEPS) {
                            e6b_perf_step *prev = &res.steps[cur_step_idx];
                            double prev_hr = prev->time_ms / E6B_MS_PER_HOUR;
                            if (prev_hr > 0.0) {
                                prev->avg_tas_kts = cur_step_tas_hr / prev_hr;
                                prev->avg_gs_kts  = E6B_M_TO_NM(prev->distance_m) / prev_hr;
                                prev->avg_ff_kgh  = prev->fuel_burned_kg / prev_hr;
                            }
                        }
                        if (sc_fuel > 0.0) {
                            double c_tas, c_gs, c_ff, c_vs;
                            if (e6b_perf_eval_key(sel_key, cur_w - (0.5 * sc_fuel),
                                                  aircraft->cruise_mach, aircraft->max_mach,
                                                  eff_ci, aircraft->wind_component_kts,
                                                  aircraft->isa_dev_c,
                                                  &c_tas, &c_gs, &c_ff, &c_vs) &&
                                c_gs > 0.0 && c_ff > 0.0) {
                                double c_hr = (aircraft->step_climb_dist_m > 0.0)
                                              ? (E6B_M_TO_NM(aircraft->step_climb_dist_m) / c_gs)
                                              : (sc_fuel / c_ff);
                                res.step_climb_count   += 1;
                                res.step_climb_fuel_kg += sc_fuel;
                                res.step_climb_dist_m  += aircraft->step_climb_dist_m;
                                res.step_climb_time_ms += c_hr * E6B_MS_PER_HOUR;
                                total_dist_m           += aircraft->step_climb_dist_m;
                                total_time_hr          += c_hr;
                                total_tas_hr           += c_tas * c_hr;
                                total_fuel_burned      += sc_fuel;
                            }
                            cur_w -= sc_fuel;
                        } else {
                            res.step_climb_count += 1;
                        }
                        desc_req       = new_desc_req;
                        cruise_stop_w  = new_stop_w;
                        did_step_climb = 1;
                    } else {
                        target_fl = cur_fl;
                    }
                }
            }

            if (cur_step_idx < 0 || did_step_climb || target_fl != cur_fl) {
                if (!did_step_climb && cur_step_idx >= 0 && cur_step_idx < E6B_PERF_MAX_STEPS) {
                    e6b_perf_step *prev = &res.steps[cur_step_idx];
                    double prev_hr = prev->time_ms / E6B_MS_PER_HOUR;
                    if (prev_hr > 0.0) {
                        prev->avg_tas_kts = cur_step_tas_hr / prev_hr;
                        prev->avg_gs_kts  = E6B_M_TO_NM(prev->distance_m) / prev_hr;
                        prev->avg_ff_kgh  = prev->fuel_burned_kg / prev_hr;
                    }
                }
                cur_fl = target_fl;
                cur_step_tas_hr = 0.0;
                if (res.step_count < E6B_PERF_MAX_STEPS) {
                    cur_step_idx = res.step_count++;
                    res.steps[cur_step_idx].flight_level    = cur_fl;
                    res.steps[cur_step_idx].start_weight_kg = cur_w;
                    res.steps[cur_step_idx].end_weight_kg   = cur_w;
                } else {
                    cur_step_idx = E6B_PERF_MAX_STEPS;
                }
            }
        }

        /* Choose cruise fuel slice bounded by max_slice_kg, next step weight, and TOD */
        dw = cur_w - cruise_stop_w;
        if (next_step_w > cruise_stop_w && next_step_w < cur_w &&
            target_fl == pk->flight_level) {
            double to_step = cur_w - next_step_w;
            if (to_step < dw) {
                dw = to_step;
            }
        }
        if (dw > max_slice_kg) {
            dw = max_slice_kg;
        }
        if (dw <= 1.0e-6) {
            break;
        }

        mid_w = cur_w - (0.5 * dw);
        if (!e6b_perf_interp_internal(cruise_table, cur_fl, mid_w,
                                      aircraft->cruise_mach, aircraft->max_mach,
                                      eff_ci, aircraft->wind_component_kts,
                                      aircraft->isa_dev_c,
                                      &tas_mid, &gs_mid, &ff_mid, &vs_mid)) {
            return -1.0;
        }
        if (gs_mid <= 0.0 || ff_mid <= 0.0) {
            return -1.0; /* Unflyable headwind or invalid fuel flow */
        }

        dt_hr = dw / ff_mid;
        dd_m  = E6B_NM_TO_M(gs_mid * dt_hr);

        cur_w              -= dw;
        res.cruise_fuel_kg += dw;
        res.cruise_dist_m  += dd_m;
        res.cruise_time_ms += dt_hr * E6B_MS_PER_HOUR;
        total_dist_m       += dd_m;
        total_time_hr      += dt_hr;
        total_tas_hr       += tas_mid * dt_hr;
        total_fuel_burned  += dw;

        if (cur_step_idx >= 0 && cur_step_idx < E6B_PERF_MAX_STEPS) {
            e6b_perf_step *st = &res.steps[cur_step_idx];
            st->end_weight_kg   = cur_w;
            st->fuel_burned_kg += dw;
            st->distance_m     += dd_m;
            st->time_ms        += dt_hr * E6B_MS_PER_HOUR;
            cur_step_tas_hr    += tas_mid * dt_hr;
        }
    }

    /* Finalize last active cruise step averages */
    if (cur_step_idx >= 0 && cur_step_idx < E6B_PERF_MAX_STEPS) {
        e6b_perf_step *last = &res.steps[cur_step_idx];
        double last_hr = last->time_ms / E6B_MS_PER_HOUR;
        if (last_hr > 0.0) {
            last->avg_tas_kts = cur_step_tas_hr / last_hr;
            last->avg_gs_kts  = E6B_M_TO_NM(last->distance_m) / last_hr;
            last->avg_ff_kgh  = last->fuel_burned_kg / last_hr;
        }
    }

    /* ---------------------------------------------------------------------
     * Phase 3: Descent (when descent_table is provided)
     * --------------------------------------------------------------------- */
    if (has_descent && cur_w > landing_w + 1.0e-6) {
        double tod_fl = cur_fl;
        if (tod_fl < 0.0) {
            const void *fk = e6b_perf_select_fl(cruise_table, cur_w, NULL);
            if (fk != NULL) {
                tod_fl = ((const e6b_perf_key *)fk)->flight_level;
            }
        }
        if (tod_fl > dest_fl) {
            double d_fuel = 0.0, d_dist = 0.0, d_hr = 0.0, d_tashr = 0.0;
            if (!e6b_perf_integrate_vertical(descent_table, tod_fl, dest_fl,
                                             cur_w, landing_w,
                                             aircraft->cruise_mach,
                                             aircraft->wind_component_kts,
                                             aircraft->isa_dev_c,
                                             &d_fuel, &d_dist, &d_hr,
                                             &d_tashr, NULL, NULL)) {
                return -1.0;
            }
            cur_w               -= d_fuel;
            res.descent_fuel_kg  = d_fuel;
            res.descent_dist_m   = d_dist;
            res.descent_time_ms  = d_hr * E6B_MS_PER_HOUR;
            total_dist_m        += d_dist;
            total_time_hr       += d_hr;
            total_tas_hr        += d_tashr;
            total_fuel_burned   += d_fuel;
        }
    }

    res.total_range_m     = total_dist_m;
    res.total_time_ms     = total_time_hr * E6B_MS_PER_HOUR;
    res.landing_weight_kg = cur_w;
    res.usable_fuel_kg    = total_fuel_burned;
    if (total_time_hr > 0.0) {
        res.avg_tas_kts = total_tas_hr / total_time_hr;
        res.avg_gs_kts  = E6B_M_TO_NM(total_dist_m) / total_time_hr;
        res.avg_ff_kgh  = total_fuel_burned / total_time_hr;
    }

    if (out_result != NULL) {
        *out_result = res;
    }
    return total_dist_m;
}

/* =========================================================================
 * Group 7: World Magnetic Model (WMM2005 / WMM2020 / WMM2025) MagVar
 * ========================================================================= */

typedef struct e6b_wmm_coeff {
    double g;
    double h;
    double gt;
    double ht;
} e6b_wmm_coeff;

/*
 * Compact lower-triangular degree-12 WMM Gauss coefficient tables (n=1..12, m=0..n).
 * Index formula: idx = (n * (n + 1)) / 2 - 1 + m  (90 entries total).
 */

/* World Magnetic Model 2005 (epoch 2005.0) */
static const e6b_wmm_coeff e6b_wmm2005_coeffs[90] = {
    { -29556.8,      0.0,    8.0,    0.0 }, /* n= 1, m= 0 */
    {  -1671.7,   5079.8,   10.6,  -20.9 }, /* n= 1, m= 1 */
    {  -2340.6,      0.0,  -15.1,    0.0 }, /* n= 2, m= 0 */
    {   3046.9,  -2594.7,   -7.8,  -23.2 }, /* n= 2, m= 1 */
    {   1657.0,   -516.7,   -0.8,  -14.6 }, /* n= 2, m= 2 */
    {   1335.4,      0.0,    0.4,    0.0 }, /* n= 3, m= 0 */
    {  -2305.1,   -199.9,   -2.6,    5.0 }, /* n= 3, m= 1 */
    {   1246.7,    269.3,   -1.2,   -7.0 }, /* n= 3, m= 2 */
    {    674.0,   -524.2,   -6.5,   -0.6 }, /* n= 3, m= 3 */
    {    919.8,      0.0,   -2.5,    0.0 }, /* n= 4, m= 0 */
    {    798.1,    281.5,    2.8,    2.2 }, /* n= 4, m= 1 */
    {    211.3,   -226.0,   -7.0,    1.6 }, /* n= 4, m= 2 */
    {   -379.4,    145.8,    6.2,    5.8 }, /* n= 4, m= 3 */
    {    100.0,   -304.7,   -3.8,    0.1 }, /* n= 4, m= 4 */
    {   -227.4,      0.0,   -2.8,    0.0 }, /* n= 5, m= 0 */
    {    354.6,     42.4,    0.7,    0.0 }, /* n= 5, m= 1 */
    {    208.7,    179.8,   -3.2,    1.7 }, /* n= 5, m= 2 */
    {   -136.5,   -123.0,   -1.1,    2.1 }, /* n= 5, m= 3 */
    {   -168.3,    -19.5,    0.1,    4.8 }, /* n= 5, m= 4 */
    {    -14.1,    103.6,   -0.8,   -1.1 }, /* n= 5, m= 5 */
    {     73.2,      0.0,   -0.7,    0.0 }, /* n= 6, m= 0 */
    {     69.7,    -20.3,    0.4,   -0.6 }, /* n= 6, m= 1 */
    {     76.7,     54.7,   -0.3,   -1.9 }, /* n= 6, m= 2 */
    {   -151.2,     63.6,    2.3,   -0.4 }, /* n= 6, m= 3 */
    {    -14.9,    -63.4,   -2.1,   -0.5 }, /* n= 6, m= 4 */
    {     14.6,     -0.1,   -0.6,   -0.3 }, /* n= 6, m= 5 */
    {    -86.3,     50.4,    1.4,    0.7 }, /* n= 6, m= 6 */
    {     80.1,      0.0,    0.2,    0.0 }, /* n= 7, m= 0 */
    {    -74.5,    -61.5,   -0.1,    0.6 }, /* n= 7, m= 1 */
    {     -1.4,    -22.4,   -0.3,    0.4 }, /* n= 7, m= 2 */
    {     38.5,      7.2,    1.1,    0.2 }, /* n= 7, m= 3 */
    {     12.4,     25.4,    0.6,    0.3 }, /* n= 7, m= 4 */
    {      9.5,     11.0,    0.5,   -0.8 }, /* n= 7, m= 5 */
    {      5.7,    -26.4,   -0.4,   -0.2 }, /* n= 7, m= 6 */
    {      1.8,     -5.1,    0.6,    0.1 }, /* n= 7, m= 7 */
    {     24.9,      0.0,    0.1,    0.0 }, /* n= 8, m= 0 */
    {      7.7,     11.2,    0.3,   -0.2 }, /* n= 8, m= 1 */
    {    -11.6,    -21.0,   -0.4,    0.1 }, /* n= 8, m= 2 */
    {     -6.9,      9.6,    0.3,    0.3 }, /* n= 8, m= 3 */
    {    -18.2,    -19.8,   -0.3,    0.4 }, /* n= 8, m= 4 */
    {     10.0,     16.1,    0.2,    0.1 }, /* n= 8, m= 5 */
    {      9.2,      7.7,    0.4,   -0.2 }, /* n= 8, m= 6 */
    {    -11.6,    -12.9,   -0.7,    0.4 }, /* n= 8, m= 7 */
    {     -5.2,     -0.2,    0.4,    0.4 }, /* n= 8, m= 8 */
    {      5.6,      0.0,    0.0,    0.0 }, /* n= 9, m= 0 */
    {      9.9,    -20.1,    0.0,    0.0 }, /* n= 9, m= 1 */
    {      3.5,     12.9,    0.0,    0.0 }, /* n= 9, m= 2 */
    {     -7.0,     12.6,    0.0,    0.0 }, /* n= 9, m= 3 */
    {      5.1,     -6.7,    0.0,    0.0 }, /* n= 9, m= 4 */
    {    -10.8,     -8.1,    0.0,    0.0 }, /* n= 9, m= 5 */
    {     -1.3,      8.0,    0.0,    0.0 }, /* n= 9, m= 6 */
    {      8.8,      2.9,    0.0,    0.0 }, /* n= 9, m= 7 */
    {     -6.7,     -7.9,    0.0,    0.0 }, /* n= 9, m= 8 */
    {     -9.1,      6.0,    0.0,    0.0 }, /* n= 9, m= 9 */
    {     -2.3,      0.0,    0.0,    0.0 }, /* n=10, m= 0 */
    {     -6.3,      2.4,    0.0,    0.0 }, /* n=10, m= 1 */
    {      1.6,      0.2,    0.0,    0.0 }, /* n=10, m= 2 */
    {     -2.6,      4.4,    0.0,    0.0 }, /* n=10, m= 3 */
    {      0.0,      4.8,    0.0,    0.0 }, /* n=10, m= 4 */
    {      3.1,     -6.5,    0.0,    0.0 }, /* n=10, m= 5 */
    {      0.4,     -1.1,    0.0,    0.0 }, /* n=10, m= 6 */
    {      2.1,     -3.4,    0.0,    0.0 }, /* n=10, m= 7 */
    {      3.9,     -0.8,    0.0,    0.0 }, /* n=10, m= 8 */
    {     -0.1,     -2.3,    0.0,    0.0 }, /* n=10, m= 9 */
    {     -2.3,     -7.9,    0.0,    0.0 }, /* n=10, m=10 */
    {      2.8,      0.0,    0.0,    0.0 }, /* n=11, m= 0 */
    {     -1.6,      0.3,    0.0,    0.0 }, /* n=11, m= 1 */
    {     -1.7,      1.2,    0.0,    0.0 }, /* n=11, m= 2 */
    {      1.7,     -0.8,    0.0,    0.0 }, /* n=11, m= 3 */
    {     -0.1,     -2.5,    0.0,    0.0 }, /* n=11, m= 4 */
    {      0.1,      0.9,    0.0,    0.0 }, /* n=11, m= 5 */
    {     -0.7,     -0.6,    0.0,    0.0 }, /* n=11, m= 6 */
    {      0.7,     -2.7,    0.0,    0.0 }, /* n=11, m= 7 */
    {      1.8,     -0.9,    0.0,    0.0 }, /* n=11, m= 8 */
    {      0.0,     -1.3,    0.0,    0.0 }, /* n=11, m= 9 */
    {      1.1,     -2.0,    0.0,    0.0 }, /* n=11, m=10 */
    {      4.1,     -1.2,    0.0,    0.0 }, /* n=11, m=11 */
    {     -2.4,      0.0,    0.0,    0.0 }, /* n=12, m= 0 */
    {     -0.4,     -0.4,    0.0,    0.0 }, /* n=12, m= 1 */
    {      0.2,      0.3,    0.0,    0.0 }, /* n=12, m= 2 */
    {      0.8,      2.4,    0.0,    0.0 }, /* n=12, m= 3 */
    {     -0.3,     -2.6,    0.0,    0.0 }, /* n=12, m= 4 */
    {      1.1,      0.6,    0.0,    0.0 }, /* n=12, m= 5 */
    {     -0.5,      0.3,    0.0,    0.0 }, /* n=12, m= 6 */
    {      0.4,      0.0,    0.0,    0.0 }, /* n=12, m= 7 */
    {     -0.3,      0.0,    0.0,    0.0 }, /* n=12, m= 8 */
    {     -0.3,      0.3,    0.0,    0.0 }, /* n=12, m= 9 */
    {     -0.1,     -0.9,    0.0,    0.0 }, /* n=12, m=10 */
    {     -0.3,     -0.4,    0.0,    0.0 }, /* n=12, m=11 */
    {     -0.1,      0.8,    0.0,    0.0 }  /* n=12, m=12 */
};

/* Official NOAA/BGS World Magnetic Model 2020 (epoch 2020.0) */
static const e6b_wmm_coeff e6b_wmm2020_coeffs[90] = {
    { -29404.5,      0.0,    6.7,    0.0 }, /* n= 1, m= 0 */
    {  -1450.7,   4652.9,    7.7,  -25.1 }, /* n= 1, m= 1 */
    {  -2500.0,      0.0,  -11.5,    0.0 }, /* n= 2, m= 0 */
    {   2982.0,  -2991.6,   -7.1,  -30.2 }, /* n= 2, m= 1 */
    {   1676.8,   -734.8,   -2.2,  -23.9 }, /* n= 2, m= 2 */
    {   1363.9,      0.0,    2.8,    0.0 }, /* n= 3, m= 0 */
    {  -2381.0,    -82.2,   -6.2,    5.7 }, /* n= 3, m= 1 */
    {   1236.2,    241.8,    3.4,   -1.0 }, /* n= 3, m= 2 */
    {    525.7,   -542.9,  -12.2,    1.1 }, /* n= 3, m= 3 */
    {    903.1,      0.0,   -1.1,    0.0 }, /* n= 4, m= 0 */
    {    809.4,    282.0,   -1.6,    0.2 }, /* n= 4, m= 1 */
    {     86.2,   -158.4,   -6.0,    6.9 }, /* n= 4, m= 2 */
    {   -309.4,    199.8,    5.4,    3.7 }, /* n= 4, m= 3 */
    {     47.9,   -350.1,   -5.5,   -5.6 }, /* n= 4, m= 4 */
    {   -234.4,      0.0,   -0.3,    0.0 }, /* n= 5, m= 0 */
    {    363.1,     47.7,    0.6,    0.1 }, /* n= 5, m= 1 */
    {    187.8,    208.4,   -0.7,    2.5 }, /* n= 5, m= 2 */
    {   -140.7,   -121.3,    0.1,   -0.9 }, /* n= 5, m= 3 */
    {   -151.2,     32.2,    1.2,    3.0 }, /* n= 5, m= 4 */
    {     13.7,     99.1,    1.0,    0.5 }, /* n= 5, m= 5 */
    {     65.9,      0.0,   -0.6,    0.0 }, /* n= 6, m= 0 */
    {     65.6,    -19.1,   -0.4,    0.1 }, /* n= 6, m= 1 */
    {     73.0,     25.0,    0.5,   -1.8 }, /* n= 6, m= 2 */
    {   -121.5,     52.7,    1.4,   -1.4 }, /* n= 6, m= 3 */
    {    -36.2,    -64.4,   -1.4,    0.9 }, /* n= 6, m= 4 */
    {     13.5,      9.0,    0.0,    0.1 }, /* n= 6, m= 5 */
    {    -64.7,     68.1,    0.8,    1.0 }, /* n= 6, m= 6 */
    {     80.6,      0.0,   -0.1,    0.0 }, /* n= 7, m= 0 */
    {    -76.8,    -51.4,   -0.3,    0.5 }, /* n= 7, m= 1 */
    {     -8.3,    -16.8,   -0.1,    0.6 }, /* n= 7, m= 2 */
    {     56.5,      2.3,    0.7,   -0.7 }, /* n= 7, m= 3 */
    {     15.8,     23.5,    0.2,   -0.2 }, /* n= 7, m= 4 */
    {      6.4,     -2.2,   -0.5,   -1.2 }, /* n= 7, m= 5 */
    {     -7.2,    -27.2,   -0.8,    0.2 }, /* n= 7, m= 6 */
    {      9.8,     -1.9,    1.0,    0.3 }, /* n= 7, m= 7 */
    {     23.6,      0.0,   -0.1,    0.0 }, /* n= 8, m= 0 */
    {      9.8,      8.4,    0.1,   -0.3 }, /* n= 8, m= 1 */
    {    -17.5,    -15.3,   -0.1,    0.7 }, /* n= 8, m= 2 */
    {     -0.4,     12.8,    0.5,   -0.2 }, /* n= 8, m= 3 */
    {    -21.1,    -11.8,   -0.1,    0.5 }, /* n= 8, m= 4 */
    {     15.3,     14.9,    0.4,   -0.3 }, /* n= 8, m= 5 */
    {     13.7,      3.6,    0.5,   -0.5 }, /* n= 8, m= 6 */
    {    -16.5,     -6.9,    0.0,    0.4 }, /* n= 8, m= 7 */
    {     -0.3,      2.8,    0.4,    0.1 }, /* n= 8, m= 8 */
    {      5.0,      0.0,   -0.1,    0.0 }, /* n= 9, m= 0 */
    {      8.2,    -23.3,   -0.2,   -0.3 }, /* n= 9, m= 1 */
    {      2.9,     11.1,    0.0,    0.2 }, /* n= 9, m= 2 */
    {     -1.4,      9.8,    0.4,   -0.4 }, /* n= 9, m= 3 */
    {     -1.1,     -5.1,   -0.3,    0.4 }, /* n= 9, m= 4 */
    {    -13.3,     -6.2,    0.0,    0.1 }, /* n= 9, m= 5 */
    {      1.1,      7.8,    0.3,    0.0 }, /* n= 9, m= 6 */
    {      8.9,      0.4,    0.0,   -0.2 }, /* n= 9, m= 7 */
    {     -9.3,     -1.5,    0.0,    0.5 }, /* n= 9, m= 8 */
    {    -11.9,      9.7,   -0.4,    0.2 }, /* n= 9, m= 9 */
    {     -1.9,      0.0,    0.0,    0.0 }, /* n=10, m= 0 */
    {     -6.2,      3.4,    0.0,    0.0 }, /* n=10, m= 1 */
    {     -0.1,     -0.2,    0.0,    0.1 }, /* n=10, m= 2 */
    {      1.7,      3.5,    0.2,   -0.3 }, /* n=10, m= 3 */
    {     -0.9,      4.8,   -0.1,    0.1 }, /* n=10, m= 4 */
    {      0.6,     -8.6,   -0.2,   -0.2 }, /* n=10, m= 5 */
    {     -0.9,     -0.1,    0.0,    0.1 }, /* n=10, m= 6 */
    {      1.9,     -4.2,   -0.1,    0.0 }, /* n=10, m= 7 */
    {      1.4,     -3.4,   -0.2,   -0.1 }, /* n=10, m= 8 */
    {     -2.4,     -0.1,   -0.1,    0.2 }, /* n=10, m= 9 */
    {     -3.9,     -8.8,    0.0,    0.0 }, /* n=10, m=10 */
    {      3.0,      0.0,    0.0,    0.0 }, /* n=11, m= 0 */
    {     -1.4,      0.0,   -0.1,    0.0 }, /* n=11, m= 1 */
    {     -2.5,      2.6,    0.0,    0.1 }, /* n=11, m= 2 */
    {      2.4,     -0.5,    0.0,    0.0 }, /* n=11, m= 3 */
    {     -0.9,     -0.4,    0.0,    0.2 }, /* n=11, m= 4 */
    {      0.3,      0.6,   -0.1,    0.0 }, /* n=11, m= 5 */
    {     -0.7,     -0.2,    0.0,    0.0 }, /* n=11, m= 6 */
    {     -0.1,     -1.7,    0.0,    0.1 }, /* n=11, m= 7 */
    {      1.4,     -1.6,   -0.1,    0.0 }, /* n=11, m= 8 */
    {     -0.6,     -3.0,   -0.1,   -0.1 }, /* n=11, m= 9 */
    {      0.2,     -2.0,   -0.1,    0.0 }, /* n=11, m=10 */
    {      3.1,     -2.6,   -0.1,    0.0 }, /* n=11, m=11 */
    {     -2.0,      0.0,    0.0,    0.0 }, /* n=12, m= 0 */
    {     -0.1,     -1.2,    0.0,    0.0 }, /* n=12, m= 1 */
    {      0.5,      0.5,    0.0,    0.0 }, /* n=12, m= 2 */
    {      1.3,      1.3,    0.0,   -0.1 }, /* n=12, m= 3 */
    {     -1.2,     -1.8,    0.0,    0.1 }, /* n=12, m= 4 */
    {      0.7,      0.1,    0.0,    0.0 }, /* n=12, m= 5 */
    {      0.3,      0.7,    0.0,    0.0 }, /* n=12, m= 6 */
    {      0.5,     -0.1,    0.0,    0.0 }, /* n=12, m= 7 */
    {     -0.2,      0.6,    0.0,    0.1 }, /* n=12, m= 8 */
    {     -0.5,      0.2,    0.0,    0.0 }, /* n=12, m= 9 */
    {      0.1,     -0.9,    0.0,    0.0 }, /* n=12, m=10 */
    {     -1.1,      0.0,    0.0,    0.0 }, /* n=12, m=11 */
    {     -0.3,      0.5,   -0.1,   -0.1 }  /* n=12, m=12 */
};

/* Official NOAA/BGS World Magnetic Model 2025 (epoch 2025.0, valid 2025-2030) */
static const e6b_wmm_coeff e6b_wmm2025_coeffs[90] = {
    { -29351.8,      0.0,   12.0,    0.0 }, /* n= 1, m= 0 */
    {  -1410.8,   4545.4,    9.7,  -21.5 }, /* n= 1, m= 1 */
    {  -2556.6,      0.0,  -11.6,    0.0 }, /* n= 2, m= 0 */
    {   2951.1,  -3133.6,   -5.2,  -27.7 }, /* n= 2, m= 1 */
    {   1649.3,   -815.1,   -8.0,  -12.1 }, /* n= 2, m= 2 */
    {   1361.0,      0.0,   -1.3,    0.0 }, /* n= 3, m= 0 */
    {  -2404.1,    -56.6,   -4.2,    4.0 }, /* n= 3, m= 1 */
    {   1243.8,    237.5,    0.4,   -0.3 }, /* n= 3, m= 2 */
    {    453.6,   -549.5,  -15.6,   -4.1 }, /* n= 3, m= 3 */
    {    895.0,      0.0,   -1.6,    0.0 }, /* n= 4, m= 0 */
    {    799.5,    278.6,   -2.4,   -1.1 }, /* n= 4, m= 1 */
    {     55.7,   -133.9,   -6.0,    4.1 }, /* n= 4, m= 2 */
    {   -281.1,    212.0,    5.6,    1.6 }, /* n= 4, m= 3 */
    {     12.1,   -375.6,   -7.0,   -4.4 }, /* n= 4, m= 4 */
    {   -233.2,      0.0,    0.6,    0.0 }, /* n= 5, m= 0 */
    {    368.9,     45.4,    1.4,   -0.5 }, /* n= 5, m= 1 */
    {    187.2,    220.2,    0.0,    2.2 }, /* n= 5, m= 2 */
    {   -138.7,   -122.9,    0.6,    0.4 }, /* n= 5, m= 3 */
    {   -142.0,     43.0,    2.2,    1.7 }, /* n= 5, m= 4 */
    {     20.9,    106.1,    0.9,    1.9 }, /* n= 5, m= 5 */
    {     64.4,      0.0,   -0.2,    0.0 }, /* n= 6, m= 0 */
    {     63.8,    -18.4,   -0.4,    0.3 }, /* n= 6, m= 1 */
    {     76.9,     16.8,    0.9,   -1.6 }, /* n= 6, m= 2 */
    {   -115.7,     48.8,    1.2,   -0.4 }, /* n= 6, m= 3 */
    {    -40.9,    -59.8,   -0.9,    0.9 }, /* n= 6, m= 4 */
    {     14.9,     10.9,    0.3,    0.7 }, /* n= 6, m= 5 */
    {    -60.7,     72.7,    0.9,    0.9 }, /* n= 6, m= 6 */
    {     79.5,      0.0,    0.0,    0.0 }, /* n= 7, m= 0 */
    {    -77.0,    -48.9,   -0.1,    0.6 }, /* n= 7, m= 1 */
    {     -8.8,    -14.4,   -0.1,    0.5 }, /* n= 7, m= 2 */
    {     59.3,     -1.0,    0.5,   -0.8 }, /* n= 7, m= 3 */
    {     15.8,     23.4,   -0.1,    0.0 }, /* n= 7, m= 4 */
    {      2.5,     -7.4,   -0.8,   -1.0 }, /* n= 7, m= 5 */
    {    -11.1,    -25.1,   -0.8,    0.6 }, /* n= 7, m= 6 */
    {     14.2,     -2.3,    0.8,   -0.2 }, /* n= 7, m= 7 */
    {     23.2,      0.0,   -0.1,    0.0 }, /* n= 8, m= 0 */
    {     10.8,      7.1,    0.2,   -0.2 }, /* n= 8, m= 1 */
    {    -17.5,    -12.6,    0.0,    0.5 }, /* n= 8, m= 2 */
    {      2.0,     11.4,    0.5,   -0.4 }, /* n= 8, m= 3 */
    {    -21.7,     -9.7,   -0.1,    0.4 }, /* n= 8, m= 4 */
    {     16.9,     12.7,    0.3,   -0.5 }, /* n= 8, m= 5 */
    {     15.0,      0.7,    0.2,   -0.6 }, /* n= 8, m= 6 */
    {    -16.8,     -5.2,    0.0,    0.3 }, /* n= 8, m= 7 */
    {      0.9,      3.9,    0.2,    0.2 }, /* n= 8, m= 8 */
    {      4.6,      0.0,    0.0,    0.0 }, /* n= 9, m= 0 */
    {      7.8,    -24.8,   -0.1,   -0.3 }, /* n= 9, m= 1 */
    {      3.0,     12.2,    0.1,    0.3 }, /* n= 9, m= 2 */
    {     -0.2,      8.3,    0.3,   -0.3 }, /* n= 9, m= 3 */
    {     -2.5,     -3.3,   -0.3,    0.3 }, /* n= 9, m= 4 */
    {    -13.1,     -5.2,    0.0,    0.2 }, /* n= 9, m= 5 */
    {      2.4,      7.2,    0.3,   -0.1 }, /* n= 9, m= 6 */
    {      8.6,     -0.6,   -0.1,   -0.2 }, /* n= 9, m= 7 */
    {     -8.7,      0.8,    0.1,    0.4 }, /* n= 9, m= 8 */
    {    -12.9,     10.0,   -0.1,    0.1 }, /* n= 9, m= 9 */
    {     -1.3,      0.0,    0.1,    0.0 }, /* n=10, m= 0 */
    {     -6.4,      3.3,    0.0,    0.0 }, /* n=10, m= 1 */
    {      0.2,      0.0,    0.1,    0.0 }, /* n=10, m= 2 */
    {      2.0,      2.4,    0.1,   -0.2 }, /* n=10, m= 3 */
    {     -1.0,      5.3,    0.0,    0.1 }, /* n=10, m= 4 */
    {     -0.6,     -9.1,   -0.3,   -0.1 }, /* n=10, m= 5 */
    {     -0.9,      0.4,    0.0,    0.1 }, /* n=10, m= 6 */
    {      1.5,     -4.2,   -0.1,    0.0 }, /* n=10, m= 7 */
    {      0.9,     -3.8,   -0.1,   -0.1 }, /* n=10, m= 8 */
    {     -2.7,      0.9,    0.0,    0.2 }, /* n=10, m= 9 */
    {     -3.9,     -9.1,    0.0,    0.0 }, /* n=10, m=10 */
    {      2.9,      0.0,    0.0,    0.0 }, /* n=11, m= 0 */
    {     -1.5,      0.0,    0.0,    0.0 }, /* n=11, m= 1 */
    {     -2.5,      2.9,    0.0,    0.1 }, /* n=11, m= 2 */
    {      2.4,     -0.6,    0.0,    0.0 }, /* n=11, m= 3 */
    {     -0.6,      0.2,    0.0,    0.1 }, /* n=11, m= 4 */
    {     -0.1,      0.5,   -0.1,    0.0 }, /* n=11, m= 5 */
    {     -0.6,     -0.3,    0.0,    0.0 }, /* n=11, m= 6 */
    {     -0.1,     -1.2,    0.0,    0.1 }, /* n=11, m= 7 */
    {      1.1,     -1.7,   -0.1,    0.0 }, /* n=11, m= 8 */
    {     -1.0,     -2.9,   -0.1,    0.0 }, /* n=11, m= 9 */
    {     -0.2,     -1.8,   -0.1,    0.0 }, /* n=11, m=10 */
    {      2.6,     -2.3,   -0.1,    0.0 }, /* n=11, m=11 */
    {     -2.0,      0.0,    0.0,    0.0 }, /* n=12, m= 0 */
    {     -0.2,     -1.3,    0.0,    0.0 }, /* n=12, m= 1 */
    {      0.3,      0.7,    0.0,    0.0 }, /* n=12, m= 2 */
    {      1.2,      1.0,    0.0,   -0.1 }, /* n=12, m= 3 */
    {     -1.3,     -1.4,    0.0,    0.1 }, /* n=12, m= 4 */
    {      0.6,      0.0,    0.0,    0.0 }, /* n=12, m= 5 */
    {      0.6,      0.6,    0.1,    0.0 }, /* n=12, m= 6 */
    {      0.5,     -0.1,    0.0,    0.0 }, /* n=12, m= 7 */
    {     -0.1,      0.8,    0.0,    0.0 }, /* n=12, m= 8 */
    {     -0.4,      0.1,    0.0,    0.0 }, /* n=12, m= 9 */
    {     -0.2,     -1.0,   -0.1,    0.0 }, /* n=12, m=10 */
    {     -1.3,      0.1,    0.0,    0.0 }, /* n=12, m=11 */
    {     -0.7,      0.2,   -0.1,   -0.1 }  /* n=12, m=12 */
};

static int e6b_wmm_is_leap(const int y)
{
    return ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0)) ? 1 : 0;
}

static int e6b_wmm_normalize_year(const int year)
{
    if (year >= 0 && year <= 99) {
        return (year < 50) ? (2000 + year) : (1900 + year);
    }
    return year;
}

static int e6b_wmm_days_in_month(const int y, const int m)
{
    static const int dim[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m < 1 || m > 12) {
        return 0;
    }
    if (m == 2 && e6b_wmm_is_leap(y)) {
        return 29;
    }
    return dim[m - 1];
}

unsigned long e6b_ymd_to_julian_day(const int year, const int month, const int day)
{
    int y = e6b_wmm_normalize_year(year);
    int max_d;
    long a, jd;

    if (y < 1900 || y > 2199 || month < 1 || month > 12) {
        return 0UL;
    }
    max_d = e6b_wmm_days_in_month(y, month);
    if (day < 1 || day > max_d) {
        return 0UL;
    }

    /* Fliegel & Van Flandern Gregorian calendar to Julian Day Number */
    a = (month - 14L) / 12L;
    jd = (1461L * (y + 4800L + a)) / 4L
       + (367L * (month - 2L - 12L * a)) / 12L
       - (3L * ((y + 4900L + a) / 100L)) / 4L
       + (long)day - 32075L;
    return (jd > 0L) ? (unsigned long)jd : 0UL;
}

static void e6b_julian_day_to_ymd(const unsigned long jd, int *y, int *m, int *d)
{
    long l = (long)jd + 68569L;
    long n = (4L * l) / 146097L;
    long i, j;

    l = l - (146097L * n + 3L) / 4L;
    i = (4000L * (l + 1L)) / 1461001L;
    l = l - (1461L * i) / 4L + 31L;
    j = (80L * l) / 2447L;
    *d = (int)(l - (2447L * j) / 80L);
    l = j / 11L;
    *m = (int)(j + 2L - 12L * l);
    *y = (int)(100L * (n - 49L) + i + l);
}

int e6b_calc_magvar(const double lat_deg,
                    const double lon_deg,
                    const double alt_m,
                    const double decimal_year,
                    const e6b_wmm_model model,
                    e6b_magvar_result *out_result)
{
    const double a_km   = 6378.137;      /* WGS-84 semi-major axis (km) */
    const double b_km   = 6356.7523142;  /* WGS-84 semi-minor axis (km) */
    const double r0_km  = 6371.2;        /* WMM geomagnetic reference radius (km) */
    const int    nmax   = 12;

    const e6b_wmm_coeff *coeffs;
    e6b_wmm_model used_model;
    double epoch;
    double yearfrac;
    double lat_rad, lon_rad, h_km;
    double sinlat, coslat, a2, b2, sr, theta, r, c, s, inv_s;
    double P[13][13];
    double DP[13][13];
    double sm[13];
    double cm[13];
    double B_r = 0.0, B_theta = 0.0, B_phi = 0.0;
    double fn_0, fn;
    double psi, sinpsi, cospsi;
    double X, Y, Z, H, F;
    double decl_east_rad;
    int n, m;

    if (out_result == NULL) {
        return 0;
    }
    if (!e6b_is_finite(lat_deg) || lat_deg < -90.0 || lat_deg > 90.0 ||
        !e6b_is_finite(lon_deg) || lon_deg < -180.0 || lon_deg > 360.0 ||
        !e6b_is_finite(alt_m)   || alt_m < -10000.0 || alt_m > 1000000.0 ||
        !e6b_is_finite(decimal_year) || decimal_year < 1900.0 || decimal_year > 2200.0) {
        return 0;
    }

    switch (model) {
        case E6B_WMM_AUTO:
            if (decimal_year >= 2025.0) {
                used_model = E6B_WMM_2025;
            } else if (decimal_year >= 2012.5) {
                used_model = E6B_WMM_2020;
            } else {
                used_model = E6B_WMM_2005;
            }
            break;
        case E6B_WMM_2005:
        case E6B_WMM_2020:
        case E6B_WMM_2025:
            used_model = model;
            break;
        default:
            return 0;
    }

    if (used_model == E6B_WMM_2025) {
        coeffs = e6b_wmm2025_coeffs;
        epoch  = 2025.0;
    } else if (used_model == E6B_WMM_2020) {
        coeffs = e6b_wmm2020_coeffs;
        epoch  = 2020.0;
    } else {
        coeffs = e6b_wmm2005_coeffs;
        epoch  = 2005.0;
    }

    lat_rad  = lat_deg * E6B_RADIANS;
    lon_rad  = lon_deg * E6B_RADIANS;
    h_km     = alt_m * 0.001;
    yearfrac = decimal_year - epoch;

    sinlat = sin(lat_rad);
    coslat = cos(lat_rad);
    a2     = a_km * a_km;
    b2     = b_km * b_km;

    /* Geodetic (WGS-84) to geocentric spherical coordinates */
    sr    = sqrt((a2 * coslat * coslat) + (b2 * sinlat * sinlat));
    theta = atan2(coslat * ((h_km * sr) + a2),
                  sinlat * ((h_km * sr) + b2));
    r     = sqrt((h_km * h_km) + (2.0 * h_km * sr) +
                 (((a2 * a2) - (((a2 * a2) - (b2 * b2)) * sinlat * sinlat)) /
                  (a2 - ((a2 - b2) * sinlat * sinlat))));

    c = cos(theta);
    s = sin(theta);
    if (fabs(s) < 1.0e-10) {
        s = (s < 0.0) ? -1.0e-10 : 1.0e-10;
    }
    inv_s = 1.0 / s;

    /* Schmidt semi-normalized associated Legendre functions P[n][m] and dP/dtheta */
    memset(P, 0, sizeof(P));
    memset(DP, 0, sizeof(DP));

    P[0][0]  = 1.0;
    P[1][0]  = c;
    P[1][1]  = s;
    DP[0][0] = 0.0;
    DP[1][0] = -s;
    DP[1][1] = c;

    for (n = 2; n <= nmax; n++) {
        double r_diag = sqrt((2.0 * (double)n - 1.0) / (2.0 * (double)n));
        P[n][n]  = P[n - 1][n - 1] * s * r_diag;
        DP[n][n] = ((DP[n - 1][n - 1] * s) + (P[n - 1][n - 1] * c)) * r_diag;
    }

    for (m = 0; m <= nmax; m++) {
        double mm = (double)(m * m);
        int n_start = (m + 1 > 2) ? (m + 1) : 2;
        for (n = n_start; n <= nmax; n++) {
            double r0 = sqrt((double)((n - 1) * (n - 1)) - mm);
            double r1 = 1.0 / sqrt((double)(n * n) - mm);
            double two_n_m1 = (2.0 * (double)n) - 1.0;

            P[n][m]  = ((P[n - 1][m] * c * two_n_m1) - (P[n - 2][m] * r0)) * r1;
            DP[n][m] = ((((DP[n - 1][m] * c) - (P[n - 1][m] * s)) * two_n_m1) -
                        (DP[n - 2][m] * r0)) * r1;
        }
    }

    /* Trigonometric recurrence for sin(m * lon) and cos(m * lon) */
    sm[0] = 0.0;
    cm[0] = 1.0;
    sm[1] = sin(lon_rad);
    cm[1] = cos(lon_rad);
    for (m = 2; m <= nmax; m++) {
        sm[m] = (sm[m - 1] * cm[1]) + (cm[m - 1] * sm[1]);
        cm[m] = (cm[m - 1] * cm[1]) - (sm[m - 1] * sm[1]);
    }

    /* Spherical harmonic synthesis */
    fn_0 = r0_km / r;
    fn   = fn_0 * fn_0;

    for (n = 1; n <= nmax; n++) {
        double c1_n = 0.0;
        double c2_n = 0.0;
        double c3_n = 0.0;
        int row_base = ((n * (n + 1)) / 2) - 1;

        for (m = 0; m <= n; m++) {
            const e6b_wmm_coeff *cf = &coeffs[row_base + m];
            double g = cf->g + (yearfrac * cf->gt);
            double h = cf->h + (yearfrac * cf->ht);
            double tmp = (g * cm[m]) + (h * sm[m]);

            c1_n += tmp * P[n][m];
            c2_n += tmp * DP[n][m];
            c3_n += ((double)m) * ((g * sm[m]) - (h * cm[m])) * P[n][m];
        }
        fn      *= fn_0;
        B_r     += ((double)(n + 1)) * c1_n * fn;
        B_theta -= c2_n * fn;
        B_phi   += c3_n * fn * inv_s;
    }

    /* Rotate geocentric (B_r, B_theta, B_phi) into geodetic (X=N, Y=E, Z=Down) */
    psi    = theta - (E6B_HALF_PI - lat_rad);
    sinpsi = sin(psi);
    cospsi = cos(psi);

    X = (-B_theta * cospsi) - (B_r * sinpsi);
    Y = B_phi;
    Z = (B_theta * sinpsi) - (B_r * cospsi);

    H = sqrt((X * X) + (Y * Y));
    F = sqrt((H * H) + (Z * Z));

    /* Geomagnetic declination (East +) -> aviation variation (West +, East -) */
    decl_east_rad = (X != 0.0 || Y != 0.0) ? atan2(Y, X) : 0.0;

    out_result->magvar_rad    = -decl_east_rad;
    out_result->mag_dip_rad   = (H != 0.0 || Z != 0.0) ? atan2(Z, H) : 0.0;
    out_result->field[0]      = B_r;
    out_result->field[1]      = B_theta;
    out_result->field[2]      = B_phi;
    out_result->field[3]      = X;
    out_result->field[4]      = Y;
    out_result->field[5]      = Z;
    out_result->horizontal_nt = H;
    out_result->total_nt      = F;
    out_result->decimal_year  = decimal_year;
    out_result->model_used    = used_model;
    return 1;
}

int e6b_calc_magvar_ymd(const double lat_deg,
                        const double lon_deg,
                        const double alt_m,
                        const int year,
                        const int month,
                        const int day,
                        const e6b_wmm_model model,
                        e6b_magvar_result *out_result)
{
    int y = e6b_wmm_normalize_year(year);
    int max_d, m, doy = 0;
    double days_in_year;
    double dec_year;

    if (y < 1900 || y > 2199 || month < 1 || month > 12) {
        return 0;
    }
    max_d = e6b_wmm_days_in_month(y, month);
    if (day < 1 || day > max_d) {
        return 0;
    }

    for (m = 1; m < month; m++) {
        doy += e6b_wmm_days_in_month(y, m);
    }
    doy += (day - 1);
    days_in_year = e6b_wmm_is_leap(y) ? 366.0 : 365.0;
    dec_year = (double)y + ((double)doy / days_in_year);

    return e6b_calc_magvar(lat_deg, lon_deg, alt_m, dec_year, model, out_result);
}

int e6b_calc_magvar_jd(const double lat_deg,
                       const double lon_deg,
                       const double alt_m,
                       const unsigned long julian_day,
                       const e6b_wmm_model model,
                       e6b_magvar_result *out_result)
{
    int y = 0, m = 0, d = 0;

    /* Valid Gregorian range ~1900-01-01 (JD 2415021) to ~2199-12-31 (JD 2524593) */
    if (julian_day < 2415021UL || julian_day > 2524593UL) {
        return 0;
    }
    e6b_julian_day_to_ymd(julian_day, &y, &m, &d);
    return e6b_calc_magvar_ymd(lat_deg, lon_deg, alt_m, y, m, d, model, out_result);
}

double e6b_get_magvar(const double lat_deg,
                      const double lon_deg,
                      const double alt_m,
                      const int year,
                      const int month,
                      const int day,
                      const e6b_wmm_model model)
{
    e6b_magvar_result res;
    if (!e6b_calc_magvar_ymd(lat_deg, lon_deg, alt_m, year, month, day, model, &res)) {
        return E6B_INVALID_ANGLE;
    }
    return res.magvar_rad;
}

double e6b_get_magvar_now(const double lat_deg,
                          const double lon_deg,
                          const double alt_m,
                          const e6b_wmm_model model)
{
    time_t now;
    struct tm *utc;

    now = time(NULL);
    if (now == (time_t)-1) {
        return E6B_INVALID_ANGLE;
    }
    utc = gmtime(&now);
    if (utc == NULL) {
        return E6B_INVALID_ANGLE;
    }
    return e6b_get_magvar(lat_deg, lon_deg, alt_m,
                          utc->tm_year + 1900, utc->tm_mon + 1, utc->tm_mday,
                          model);
}