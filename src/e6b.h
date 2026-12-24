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
 * @file e6b.h
 * @brief Strict ANSI C89 E6B aviation flight computer, weather decoder,
 *        step-climb performance engine, World Magnetic Model, and unit
 *        conversion toolkit (dual library & standalone build).
 *
 * Provides high-precision, reentrant, overflow-safe aeronautical engineering
 * calculations built into @c libdglib (and also compilable standalone without
 * the rest of the library, alongside a 1:1 zero-DLL native Delphi / Free Pascal
 * translation in @c wrappers/dg.math.e6b.pas):
 *
 *  - **Atmosphere & Airspeed**: 3-layer ICAO Doc 7488 ISA atmosphere
 *    (@c -5 km to @c 32 km), ISA deviation, pressure altitude, dry and humid
 *    density altitude, true altitude, freezing level, cloud base, Magnus-Tetens
 *    dew point & relative humidity, compressible Saint-Venant TAS/IAS/Mach
 *    conversions, TAT/SAT ram-rise recovery, and QFE/QNH altimetry.
 *  - **Navigation, Geodesy & Solar**: Great-circle distance, initial/final
 *    bearing & destination offset, 3D Cartesian/spherical/polar transforms
 *    (e6b_ctos(), e6b_stoc(), e6b_stoce(), e6b_c2p(), e6b_p2c()), exact SLERP
 *    great-circle interpolation & midpoint, RNAV cross-track & along-track
 *    error (XTE/ATD), 2-radial GC intersection, ETP & PNR, wind triangle &
 *    runway headwind/crosswind components, VHF radio horizon, DME slant-to-ground
 *    distance, solar azimuth/elevation, and NOAA sunrise/sunset/civil twilight.
 *  - **VNAV, Turns, Weight & Balance & Time**: Top-of-descent (TOD), climb
 *    gradient to ROC, coordinated turn radius/rate/load factor, standard-rate
 *    bank angle, multi-station weight & balance CG solver, and elapsed-time
 *    Gregorian decomposition compatible with @c dg_datetime / 64-bit millisecond
 *    spans.
 *  - **Weather Decoding**: Zero-allocation **METAR / SPECI / TAF** parser
 *    (e6b_decode_metar()) supporting winds/gusts/variable sectors, metric &
 *    fractional SM visibility, ceilings/clouds/CB/TCU, `RMK Tsnnnsnnn`
 *    precise temperatures, `Q`/`A` altimeters, and `BECMG`/`TEMPO`/`FM`/`PROB`
 *    forecast change groups.
 *  - **3-Table Step-Climb Flight Performance Engine**: Multi-phase climb,
 *    step-climb cruise, and descent mission range/fuel/time integrator
 *    (e6b_calc_flight_range()) backed by @c mmap.h performance multimaps,
 *    ICAO reserve & contingency fuel budgeting, and FMS Cost Index (@c CI)
 *    speed/fuel-flow optimization.
 *  - **World Magnetic Model (`WMM2005` / `WMM2020` / `WMM2025`)**: Reentrant,
 *    zero-global-state degree-12 spherical harmonic geomagnetic variation &
 *    dip model (e6b_calc_magvar(), e6b_get_magvar_now()) verified against all
 *    12 official NOAA/BGS WMM2025 test vectors, with automatic epoch selection
 *    (@ref E6B_WMM_AUTO) and aviation sign convention (**West = `+`, East = `-`**,
 *    in radians).
 *  - **282 Exact Unit Conversion Macros**: Temperature, distance & flight
 *    levels, area, mass & fuel density, pressure, volume, speed/vertical speed,
 *    reciprocal heading, angle normalization, and safe inverse trigonometry.
 *
 * @par Unit Conventions
 * All angles (except latitude/longitude in degrees) are in **radians**,
 * temperatures in **degrees Celsius**, altitudes and distances in **metres**,
 * pressures in **hPa**, speeds in **knots**, and magnetic variation follows
 * **West = `+`, East = `-`**.
 *
 * @note When linking @c libdglib statically (@c libdglib_static.a /
 *       @c libdglib_static.lib), remember to call dg_alloc_init() once at
 *       startup and link the platform math/system libraries (@c -lm @c -lws2_32
 *       on MinGW, @c ws2_32.lib on MSVC, or @c -lm @c -lpthread on POSIX).
 */

#ifndef E6B_H
#define E6B_H

#include <math.h>
#include <float.h>
#include <limits.h>
#include <stddef.h>
#include "mmap.h"

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
#  include <stdint.h>
#endif

/** @cond */
#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif
/** @endcond */

/** @name Portable 64-Bit Integer Types (dg_datetime / __int64 Compatible)
 *  @{
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 199901L
typedef int64_t  e6b_i64; /**< Portable signed 64-bit integer (compatible with @c __int64 and @c dg_dt_i64). */
typedef uint64_t e6b_u64; /**< Portable unsigned 64-bit integer (compatible with @c dg_dt_u64). */
#elif defined(_MSC_VER) && _MSC_VER >= 1300
typedef signed   __int64 e6b_i64; /**< Portable signed 64-bit integer (MSVC @c __int64). */
typedef unsigned __int64 e6b_u64; /**< Portable unsigned 64-bit integer (MSVC @c unsigned @c __int64). */
#elif defined(ULONG_MAX) && (ULONG_MAX > 0xFFFFFFFFUL)
typedef long          e6b_i64; /**< Portable signed 64-bit integer (LP64). */
typedef unsigned long e6b_u64; /**< Portable unsigned 64-bit integer (LP64). */
#elif defined(__GNUC__)
__extension__ typedef long long          e6b_i64; /**< Portable signed 64-bit integer (GCC). */
__extension__ typedef unsigned long long e6b_u64; /**< Portable unsigned 64-bit integer (GCC). */
#else
typedef long          e6b_i64; /**< Fallback signed integer type. */
typedef unsigned long e6b_u64; /**< Fallback unsigned integer type. */
#endif
/** @} */

/**
 * @defgroup e6b_constants E6B Mathematical & Aviation Conversion Constants
 * @brief Core pi/angle constants, millisecond intervals, and invalid-input sentinels for @c e6b.h.
 * @{
 */

/** @brief Mathematical constant pi. */
#define E6B_PI            3.1415926535897932384626433832795

/** @brief Half pi (pi / 2, 90 degrees in radians). */
#define E6B_HALF_PI       1.5707963267948966192313216916398

/** @brief Full circle in radians (2 * pi). */
#define E6B_TWO_PI        6.2831853071795864769252867665590

/** @brief Conversion factor: radians per degree (pi / 180). */
#define E6B_RADIANS       0.017453292519943295769236907684886

/** @brief Conversion factor: degrees per radian (180 / pi). */
#define E6B_DEGREES       57.295779513082320876798154814105

/** @brief Milliseconds per second. */
#define E6B_MS_PER_SECOND 1000.0

/** @brief Milliseconds per minute. */
#define E6B_MS_PER_MINUTE 60000.0

/** @brief Milliseconds per hour. */
#define E6B_MS_PER_HOUR   3600000.0

/** @brief Milliseconds per 24-hour day (matches @c DG_DT_MS_PER_DAY). */
#define E6B_MS_PER_DAY    86400000.0

/** @brief Sentinel returned by temperature routines on invalid/out-of-range input. */
#define E6B_INVALID_TEMP  (-DBL_MAX)

/** @brief Sentinel returned by signed-angle routines on invalid/unflyable input. */
#define E6B_INVALID_ANGLE (-DBL_MAX)

/** @brief Sentinel returned by altitude routines on invalid/out-of-range input. */
#define E6B_INVALID_ALT   (-DBL_MAX)

/** @} */

/** @name Temperature Scale Conversion Constants & Macros
 *  @{
 */

/** @brief Offset between Celsius and Kelvin (0 deg C in K). */
#define E6B_KELVIN_OFFSET   273.15

/** @brief Offset between Fahrenheit and Rankine (0 deg F in deg R). */
#define E6B_RANKINE_OFFSET  459.67

/** @brief Freezing point of water in Rankine (32 deg F = 491.67 deg R). */
#define E6B_RANKINE_FREEZE  491.67

/* From Celsius */
#define E6B_C_TO_F(c)  (((((double)(c)) * 9.0) / 5.0) + 32.0)                  /**< Convert degrees Celsius to degrees Fahrenheit */
#define E6B_C_TO_K(c)  (((double)(c)) + E6B_KELVIN_OFFSET)                     /**< Convert degrees Celsius to Kelvin */
#define E6B_C_TO_R(c)  (((((double)(c)) + E6B_KELVIN_OFFSET) * 9.0) / 5.0)     /**< Convert degrees Celsius to degrees Rankine */

/* From Fahrenheit */
#define E6B_F_TO_C(f)  (((((double)(f)) - 32.0) * 5.0) / 9.0)                  /**< Convert degrees Fahrenheit to degrees Celsius */
#define E6B_F_TO_K(f)  (((((double)(f)) + E6B_RANKINE_OFFSET) * 5.0) / 9.0)    /**< Convert degrees Fahrenheit to Kelvin */
#define E6B_F_TO_R(f)  (((double)(f)) + E6B_RANKINE_OFFSET)                    /**< Convert degrees Fahrenheit to degrees Rankine */

/* From Kelvin */
#define E6B_K_TO_C(k)  (((double)(k)) - E6B_KELVIN_OFFSET)                     /**< Convert Kelvin to degrees Celsius */
#define E6B_K_TO_F(k)  (((((double)(k)) * 9.0) / 5.0) - E6B_RANKINE_OFFSET)    /**< Convert Kelvin to degrees Fahrenheit */
#define E6B_K_TO_R(k)  ((((double)(k)) * 9.0) / 5.0)                           /**< Convert Kelvin to degrees Rankine */

/* From Rankine */
#define E6B_R_TO_C(r)  (((((double)(r)) - E6B_RANKINE_FREEZE) * 5.0) / 9.0)    /**< Convert degrees Rankine to degrees Celsius */
#define E6B_R_TO_F(r)  (((double)(r)) - E6B_RANKINE_OFFSET)                    /**< Convert degrees Rankine to degrees Fahrenheit */
#define E6B_R_TO_K(r)  ((((double)(r)) * 5.0) / 9.0)                           /**< Convert degrees Rankine to Kelvin */

/** @} */

/** @name Distance Conversion Base Constants
 *  Exact ICAO and 1959 International Yard and Pound Agreement definitions.
 *  @{
 */
#define E6B_M_PER_NM   1852.0      /**< Exact ICAO metres per nautical mile */
#define E6B_MM_PER_NM  1852000.0   /**< Exact ICAO millimetres per nautical mile */
#define E6B_M_PER_SM   1609.344    /**< Exact international metres per statute mile */
#define E6B_M_PER_KM   1000.0      /**< Exact metres per kilometre */
#define E6B_M_PER_YD   0.9144      /**< Exact international metres per yard */
#define E6B_M_PER_FT   0.3048      /**< Exact international metres per foot */
#define E6B_M_PER_IN   0.0254      /**< Exact international metres per inch */
#define E6B_FT_PER_SM  5280.0      /**< Exact feet per statute mile */
#define E6B_YD_PER_SM  1760.0      /**< Exact yards per statute mile */
#define E6B_IN_PER_SM  63360.0     /**< Exact inches per statute mile */
#define E6B_FT_PER_YD  3.0         /**< Exact feet per yard */
#define E6B_IN_PER_YD  36.0        /**< Exact inches per yard */
#define E6B_IN_PER_FT  12.0        /**< Exact inches per foot */
#define E6B_FT_PER_FL  100.0       /**< Exact feet per ICAO flight level (e.g. 37000 ft = FL370) */
#define E6B_M_PER_FL   30.48       /**< Exact metres per ICAO flight level (100 * 0.3048 m) */
/** @} */

/** @name Distance Conversions: From Nautical Miles (NM)
 *  @{
 */
#define E6B_NM_TO_SM(x)  (((double)(x)) * (E6B_M_PER_NM / E6B_M_PER_SM)) /**< Convert nautical miles to statute miles */
#define E6B_NM_TO_FT(x)  (((double)(x)) * (E6B_M_PER_NM / E6B_M_PER_FT)) /**< Convert nautical miles to feet */
#define E6B_NM_TO_FL(x)  (((double)(x)) * (E6B_M_PER_NM / E6B_M_PER_FL)) /**< Convert nautical miles to flight levels */
#define E6B_NM_TO_YD(x)  (((double)(x)) * (E6B_M_PER_NM / E6B_M_PER_YD)) /**< Convert nautical miles to yards */
#define E6B_NM_TO_IN(x)  (((double)(x)) * (E6B_M_PER_NM / E6B_M_PER_IN)) /**< Convert nautical miles to inches */
#define E6B_NM_TO_KM(x)  (((double)(x)) * 1.852)                         /**< Convert nautical miles to kilometres */
#define E6B_NM_TO_M(x)   (((double)(x)) * E6B_M_PER_NM)                  /**< Convert nautical miles to metres */
#define E6B_NM_TO_CM(x)  (((double)(x)) * 185200.0)                      /**< Convert nautical miles to centimetres */
#define E6B_NM_TO_MM(x)  (((double)(x)) * E6B_MM_PER_NM)                 /**< Convert nautical miles to millimetres */
/** @} */

/** @name Distance Conversions: From Statute Miles (SM)
 *  @{
 */
#define E6B_SM_TO_NM(x)  (((double)(x)) * (E6B_M_PER_SM / E6B_M_PER_NM)) /**< Convert statute miles to nautical miles */
#define E6B_SM_TO_FT(x)  (((double)(x)) * E6B_FT_PER_SM)                 /**< Convert statute miles to feet */
#define E6B_SM_TO_FL(x)  (((double)(x)) * (E6B_FT_PER_SM / E6B_FT_PER_FL)) /**< Convert statute miles to flight levels */
#define E6B_SM_TO_YD(x)  (((double)(x)) * E6B_YD_PER_SM)                 /**< Convert statute miles to yards */
#define E6B_SM_TO_IN(x)  (((double)(x)) * E6B_IN_PER_SM)                 /**< Convert statute miles to inches */
#define E6B_SM_TO_KM(x)  (((double)(x)) * 1.609344)                      /**< Convert statute miles to kilometres */
#define E6B_SM_TO_M(x)   (((double)(x)) * E6B_M_PER_SM)                  /**< Convert statute miles to metres */
#define E6B_SM_TO_CM(x)  (((double)(x)) * 160934.4)                      /**< Convert statute miles to centimetres */
#define E6B_SM_TO_MM(x)  (((double)(x)) * 1609344.0)                     /**< Convert statute miles to millimetres */
/** @} */

/** @name Distance Conversions: From Feet (FT)
 *  @{
 */
#define E6B_FT_TO_NM(x)  (((double)(x)) * (E6B_M_PER_FT / E6B_M_PER_NM)) /**< Convert feet to nautical miles */
#define E6B_FT_TO_SM(x)  (((double)(x)) / E6B_FT_PER_SM)                 /**< Convert feet to statute miles */
#define E6B_FT_TO_FL(x)  (((double)(x)) / E6B_FT_PER_FL)                 /**< Convert feet to flight levels (e.g. 37000 ft -> 370) */
#define E6B_FT_TO_YD(x)  (((double)(x)) / E6B_FT_PER_YD)                 /**< Convert feet to yards */
#define E6B_FT_TO_IN(x)  (((double)(x)) * E6B_IN_PER_FT)                 /**< Convert feet to inches */
#define E6B_FT_TO_KM(x)  (((double)(x)) * 0.0003048)                     /**< Convert feet to kilometres */
#define E6B_FT_TO_M(x)   (((double)(x)) * E6B_M_PER_FT)                  /**< Convert feet to metres */
#define E6B_FT_TO_CM(x)  (((double)(x)) * 30.48)                         /**< Convert feet to centimetres */
#define E6B_FT_TO_MM(x)  (((double)(x)) * 304.8)                         /**< Convert feet to millimetres */
/** @} */

/** @name Distance Conversions: From Flight Levels (FL)
 *  One ICAO flight level equals 100 feet (30.48 metres); e.g. FL370 = 37,000 ft.
 *  @{
 */
#define E6B_FL_TO_NM(x)  (((double)(x)) * (E6B_M_PER_FL / E6B_M_PER_NM)) /**< Convert flight levels to nautical miles */
#define E6B_FL_TO_SM(x)  (((double)(x)) * (E6B_FT_PER_FL / E6B_FT_PER_SM)) /**< Convert flight levels to statute miles */
#define E6B_FL_TO_FT(x)  (((double)(x)) * E6B_FT_PER_FL)                 /**< Convert flight levels to feet (e.g. 370 -> 37000 ft) */
#define E6B_FL_TO_YD(x)  (((double)(x)) * (E6B_FT_PER_FL / E6B_FT_PER_YD)) /**< Convert flight levels to yards */
#define E6B_FL_TO_IN(x)  (((double)(x)) * (E6B_FT_PER_FL * E6B_IN_PER_FT)) /**< Convert flight levels to inches */
#define E6B_FL_TO_KM(x)  (((double)(x)) * 0.03048)                       /**< Convert flight levels to kilometres */
#define E6B_FL_TO_M(x)   (((double)(x)) * E6B_M_PER_FL)                  /**< Convert flight levels to metres */
#define E6B_FL_TO_CM(x)  (((double)(x)) * 3048.0)                        /**< Convert flight levels to centimetres */
#define E6B_FL_TO_MM(x)  (((double)(x)) * 30480.0)                       /**< Convert flight levels to millimetres */
/** @} */

/** @name Distance Conversions: From Yards (YD)
 *  @{
 */
#define E6B_YD_TO_NM(x)  (((double)(x)) * (E6B_M_PER_YD / E6B_M_PER_NM)) /**< Convert yards to nautical miles */
#define E6B_YD_TO_SM(x)  (((double)(x)) / E6B_YD_PER_SM)                 /**< Convert yards to statute miles */
#define E6B_YD_TO_FT(x)  (((double)(x)) * E6B_FT_PER_YD)                 /**< Convert yards to feet */
#define E6B_YD_TO_FL(x)  (((double)(x)) * (E6B_FT_PER_YD / E6B_FT_PER_FL)) /**< Convert yards to flight levels */
#define E6B_YD_TO_IN(x)  (((double)(x)) * E6B_IN_PER_YD)                 /**< Convert yards to inches */
#define E6B_YD_TO_KM(x)  (((double)(x)) * 0.0009144)                     /**< Convert yards to kilometres */
#define E6B_YD_TO_M(x)   (((double)(x)) * E6B_M_PER_YD)                  /**< Convert yards to metres */
#define E6B_YD_TO_CM(x)  (((double)(x)) * 91.44)                         /**< Convert yards to centimetres */
#define E6B_YD_TO_MM(x)  (((double)(x)) * 914.4)                         /**< Convert yards to millimetres */
/** @} */

/** @name Distance Conversions: From Inches (IN)
 *  @{
 */
#define E6B_IN_TO_NM(x)  (((double)(x)) * (E6B_M_PER_IN / E6B_M_PER_NM)) /**< Convert inches to nautical miles */
#define E6B_IN_TO_SM(x)  (((double)(x)) / E6B_IN_PER_SM)                 /**< Convert inches to statute miles */
#define E6B_IN_TO_FT(x)  (((double)(x)) / E6B_IN_PER_FT)                 /**< Convert inches to feet */
#define E6B_IN_TO_FL(x)  (((double)(x)) / (E6B_IN_PER_FT * E6B_FT_PER_FL)) /**< Convert inches to flight levels */
#define E6B_IN_TO_YD(x)  (((double)(x)) / E6B_IN_PER_YD)                 /**< Convert inches to yards */
#define E6B_IN_TO_KM(x)  (((double)(x)) * 0.0000254)                     /**< Convert inches to kilometres */
#define E6B_IN_TO_M(x)   (((double)(x)) * E6B_M_PER_IN)                  /**< Convert inches to metres */
#define E6B_IN_TO_CM(x)  (((double)(x)) * 2.54)                          /**< Convert inches to centimetres */
#define E6B_IN_TO_MM(x)  (((double)(x)) * 25.4)                          /**< Convert inches to millimetres */
/** @} */

/** @name Distance Conversions: From Kilometres (KM)
 *  @{
 */
#define E6B_KM_TO_NM(x)  (((double)(x)) / 1.852)                         /**< Convert kilometres to nautical miles */
#define E6B_KM_TO_SM(x)  (((double)(x)) / 1.609344)                      /**< Convert kilometres to statute miles */
#define E6B_KM_TO_FT(x)  (((double)(x)) / 0.0003048)                     /**< Convert kilometres to feet */
#define E6B_KM_TO_FL(x)  (((double)(x)) / 0.03048)                       /**< Convert kilometres to flight levels */
#define E6B_KM_TO_YD(x)  (((double)(x)) / 0.0009144)                     /**< Convert kilometres to yards */
#define E6B_KM_TO_IN(x)  (((double)(x)) / 0.0000254)                     /**< Convert kilometres to inches */
#define E6B_KM_TO_M(x)   (((double)(x)) * 1000.0)                        /**< Convert kilometres to metres */
#define E6B_KM_TO_CM(x)  (((double)(x)) * 100000.0)                      /**< Convert kilometres to centimetres */
#define E6B_KM_TO_MM(x)  (((double)(x)) * 1000000.0)                     /**< Convert kilometres to millimetres */
/** @} */

/** @name Distance Conversions: From Metres (M)
 *  @{
 */
#define E6B_M_TO_NM(x)   (((double)(x)) / E6B_M_PER_NM)                  /**< Convert metres to nautical miles */
#define E6B_M_TO_SM(x)   (((double)(x)) / E6B_M_PER_SM)                  /**< Convert metres to statute miles */
#define E6B_M_TO_FT(x)   (((double)(x)) / E6B_M_PER_FT)                  /**< Convert metres to feet */
#define E6B_M_TO_FL(x)   (((double)(x)) / E6B_M_PER_FL)                  /**< Convert metres to flight levels */
#define E6B_M_TO_YD(x)   (((double)(x)) / E6B_M_PER_YD)                  /**< Convert metres to yards */
#define E6B_M_TO_IN(x)   (((double)(x)) / E6B_M_PER_IN)                  /**< Convert metres to inches */
#define E6B_M_TO_KM(x)   (((double)(x)) / E6B_M_PER_KM)                  /**< Convert metres to kilometres */
#define E6B_M_TO_CM(x)   (((double)(x)) * 100.0)                         /**< Convert metres to centimetres */
#define E6B_M_TO_MM(x)   (((double)(x)) * 1000.0)                        /**< Convert metres to millimetres */
/** @} */

/** @name Distance Conversions: From Centimetres (CM)
 *  @{
 */
#define E6B_CM_TO_NM(x)  (((double)(x)) / 185200.0)                      /**< Convert centimetres to nautical miles */
#define E6B_CM_TO_SM(x)  (((double)(x)) / 160934.4)                      /**< Convert centimetres to statute miles */
#define E6B_CM_TO_FT(x)  (((double)(x)) / 30.48)                         /**< Convert centimetres to feet */
#define E6B_CM_TO_FL(x)  (((double)(x)) / 3048.0)                        /**< Convert centimetres to flight levels */
#define E6B_CM_TO_YD(x)  (((double)(x)) / 91.44)                         /**< Convert centimetres to yards */
#define E6B_CM_TO_IN(x)  (((double)(x)) / 2.54)                          /**< Convert centimetres to inches */
#define E6B_CM_TO_KM(x)  (((double)(x)) / 100000.0)                      /**< Convert centimetres to kilometres */
#define E6B_CM_TO_M(x)   (((double)(x)) / 100.0)                         /**< Convert centimetres to metres */
#define E6B_CM_TO_MM(x)  (((double)(x)) * 10.0)                          /**< Convert centimetres to millimetres */
/** @} */

/** @name Distance Conversions: From Millimetres (MM)
 *  @{
 */
#define E6B_MM_TO_NM(x)  (((double)(x)) / E6B_MM_PER_NM)                 /**< Convert millimetres to nautical miles */
#define E6B_MM_TO_SM(x)  (((double)(x)) / 1609344.0)                     /**< Convert millimetres to statute miles */
#define E6B_MM_TO_FT(x)  (((double)(x)) / 304.8)                         /**< Convert millimetres to feet */
#define E6B_MM_TO_FL(x)  (((double)(x)) / 30480.0)                       /**< Convert millimetres to flight levels */
#define E6B_MM_TO_YD(x)  (((double)(x)) / 914.4)                         /**< Convert millimetres to yards */
#define E6B_MM_TO_IN(x)  (((double)(x)) / 25.4)                          /**< Convert millimetres to inches */
#define E6B_MM_TO_KM(x)  (((double)(x)) / 1000000.0)                     /**< Convert millimetres to kilometres */
#define E6B_MM_TO_M(x)   (((double)(x)) / 1000.0)                        /**< Convert millimetres to metres */
#define E6B_MM_TO_CM(x)  (((double)(x)) / 10.0)                          /**< Convert millimetres to centimetres */
/** @} */

/** @name Geodesy Constants & Safe Inverse Trigonometry Macros
 *  @{
 */

/** @brief Mean meridional Earth circumference in metres. */
#define E6B_EARTH_CIRCUMFERENCE  40007000.0

/** @brief Mean meridional metres per degree of arc (`10001750.0 / 90.0`). */
#define E6B_DEGTOMETRES          (10001750.0 / 90.0)

/** @brief Mean Earth radius in metres derived from E6B_EARTH_CIRCUMFERENCE. */
#define E6B_EARTH_RADIUS         (0.5 * E6B_EARTH_CIRCUMFERENCE / E6B_PI)

/**
 * @brief Compute arcsine with input clamped to `[-1.0, 1.0]` to avoid domain errors.
 * @param x Sine value to clamp and invert.
 * @return Arcsine in radians in `[-pi/2, +pi/2]`.
 * @note Evaluates @p x more than once; do not pass expressions with side effects
 *       or expensive function calls.
 */
#define E6B_SAFE_ARCSIN(x) \
    (asin((((double)(x)) < -1.0) ? -1.0 : ((((double)(x)) > 1.0) ? 1.0 : ((double)(x)))))

/**
 * @brief Compute arccosine with input clamped to `[-1.0, 1.0]` to avoid domain errors.
 * @param x Cosine value to clamp and invert.
 * @return Arccosine in radians in `[0.0, pi]`.
 * @note Evaluates @p x more than once; do not pass expressions with side effects
 *       or expensive function calls.
 */
#define E6B_SAFE_ARCCOS(x) \
    (acos((((double)(x)) < -1.0) ? -1.0 : ((((double)(x)) > 1.0) ? 1.0 : ((double)(x)))))

/** @} */

/** @name Area Conversion Base Constants
 *  Exact SI and 1959 International Yard and Pound Agreement definitions.
 *  @{
 */
#define E6B_SQM_PER_SQMI   2589988.110336  /**< Exact international square metres per square statute mile */
#define E6B_SQM_PER_ACRE   4046.8564224    /**< Exact international square metres per acre */
#define E6B_SQM_PER_SQFT   0.09290304      /**< Exact international square metres per square foot */
#define E6B_SQM_PER_SQIN   0.00064516      /**< Exact international square metres per square inch */
#define E6B_SQM_PER_SQKM   1000000.0       /**< Exact square metres per square kilometre */
#define E6B_SQM_PER_HA     10000.0         /**< Exact square metres per hectare */
#define E6B_SQCM_PER_SQM   10000.0         /**< Exact square centimetres per square metre */
#define E6B_SQMM_PER_SQM   1000000.0       /**< Exact square millimetres per square metre */
#define E6B_ACRE_PER_SQMI  640.0           /**< Exact acres per square statute mile */
#define E6B_SQFT_PER_SQMI  27878400.0      /**< Exact square feet per square statute mile */
#define E6B_SQIN_PER_SQMI  4014489600.0    /**< Exact square inches per square statute mile */
#define E6B_SQFT_PER_ACRE  43560.0         /**< Exact square feet per acre */
#define E6B_SQIN_PER_ACRE  6272640.0       /**< Exact square inches per acre */
#define E6B_SQIN_PER_SQFT  144.0           /**< Exact square inches per square foot */
/** @} */

/** @name Area Conversions: From Square Miles (SQMI)
 *  @{
 */
#define E6B_SQMI_TO_SQFT(x) (((double)(x)) * E6B_SQFT_PER_SQMI)                         /**< Convert square miles to square feet */
#define E6B_SQMI_TO_SQIN(x) (((double)(x)) * E6B_SQIN_PER_SQMI)                         /**< Convert square miles to square inches */
#define E6B_SQMI_TO_SQKM(x) (((double)(x)) * (E6B_SQM_PER_SQMI / E6B_SQM_PER_SQKM))     /**< Convert square miles to square kilometres */
#define E6B_SQMI_TO_SQM(x)  (((double)(x)) * E6B_SQM_PER_SQMI)                          /**< Convert square miles to square metres */
#define E6B_SQMI_TO_SQCM(x) (((double)(x)) * (E6B_SQM_PER_SQMI * E6B_SQCM_PER_SQM))     /**< Convert square miles to square centimetres */
#define E6B_SQMI_TO_SQMM(x) (((double)(x)) * (E6B_SQM_PER_SQMI * E6B_SQMM_PER_SQM))     /**< Convert square miles to square millimetres */
#define E6B_SQMI_TO_ACRE(x) (((double)(x)) * E6B_ACRE_PER_SQMI)                         /**< Convert square miles to acres */
#define E6B_SQMI_TO_HA(x)   (((double)(x)) * (E6B_SQM_PER_SQMI / E6B_SQM_PER_HA))       /**< Convert square miles to hectares */
/** @} */

/** @name Area Conversions: From Square Feet (SQFT)
 *  @{
 */
#define E6B_SQFT_TO_SQMI(x) (((double)(x)) / E6B_SQFT_PER_SQMI)                         /**< Convert square feet to square miles */
#define E6B_SQFT_TO_SQIN(x) (((double)(x)) * E6B_SQIN_PER_SQFT)                         /**< Convert square feet to square inches */
#define E6B_SQFT_TO_SQKM(x) (((double)(x)) * (E6B_SQM_PER_SQFT / E6B_SQM_PER_SQKM))     /**< Convert square feet to square kilometres */
#define E6B_SQFT_TO_SQM(x)  (((double)(x)) * E6B_SQM_PER_SQFT)                          /**< Convert square feet to square metres */
#define E6B_SQFT_TO_SQCM(x) (((double)(x)) * 929.0304)                                  /**< Convert square feet to square centimetres */
#define E6B_SQFT_TO_SQMM(x) (((double)(x)) * 92903.04)                                  /**< Convert square feet to square millimetres */
#define E6B_SQFT_TO_ACRE(x) (((double)(x)) / E6B_SQFT_PER_ACRE)                         /**< Convert square feet to acres */
#define E6B_SQFT_TO_HA(x)   (((double)(x)) * (E6B_SQM_PER_SQFT / E6B_SQM_PER_HA))       /**< Convert square feet to hectares */
/** @} */

/** @name Area Conversions: From Square Inches (SQIN)
 *  @{
 */
#define E6B_SQIN_TO_SQMI(x) (((double)(x)) / E6B_SQIN_PER_SQMI)                         /**< Convert square inches to square miles */
#define E6B_SQIN_TO_SQFT(x) (((double)(x)) / E6B_SQIN_PER_SQFT)                         /**< Convert square inches to square feet */
#define E6B_SQIN_TO_SQKM(x) (((double)(x)) * (E6B_SQM_PER_SQIN / E6B_SQM_PER_SQKM))     /**< Convert square inches to square kilometres */
#define E6B_SQIN_TO_SQM(x)  (((double)(x)) * E6B_SQM_PER_SQIN)                          /**< Convert square inches to square metres */
#define E6B_SQIN_TO_SQCM(x) (((double)(x)) * 6.4516)                                    /**< Convert square inches to square centimetres */
#define E6B_SQIN_TO_SQMM(x) (((double)(x)) * 645.16)                                    /**< Convert square inches to square millimetres */
#define E6B_SQIN_TO_ACRE(x) (((double)(x)) / E6B_SQIN_PER_ACRE)                         /**< Convert square inches to acres */
#define E6B_SQIN_TO_HA(x)   (((double)(x)) * (E6B_SQM_PER_SQIN / E6B_SQM_PER_HA))       /**< Convert square inches to hectares */
/** @} */

/** @name Area Conversions: From Square Kilometres (SQKM)
 *  @{
 */
#define E6B_SQKM_TO_SQMI(x) (((double)(x)) * (E6B_SQM_PER_SQKM / E6B_SQM_PER_SQMI))     /**< Convert square kilometres to square miles */
#define E6B_SQKM_TO_SQFT(x) (((double)(x)) * (E6B_SQM_PER_SQKM / E6B_SQM_PER_SQFT))     /**< Convert square kilometres to square feet */
#define E6B_SQKM_TO_SQIN(x) (((double)(x)) * (E6B_SQM_PER_SQKM / E6B_SQM_PER_SQIN))     /**< Convert square kilometres to square inches */
#define E6B_SQKM_TO_SQM(x)  (((double)(x)) * E6B_SQM_PER_SQKM)                          /**< Convert square kilometres to square metres */
#define E6B_SQKM_TO_SQCM(x) (((double)(x)) * 1.0e10)                                    /**< Convert square kilometres to square centimetres */
#define E6B_SQKM_TO_SQMM(x) (((double)(x)) * 1.0e12)                                    /**< Convert square kilometres to square millimetres */
#define E6B_SQKM_TO_ACRE(x) (((double)(x)) * (E6B_SQM_PER_SQKM / E6B_SQM_PER_ACRE))     /**< Convert square kilometres to acres */
#define E6B_SQKM_TO_HA(x)   (((double)(x)) * 100.0)                                     /**< Convert square kilometres to hectares */
/** @} */

/** @name Area Conversions: From Square Metres (SQM)
 *  @{
 */
#define E6B_SQM_TO_SQMI(x)  (((double)(x)) / E6B_SQM_PER_SQMI)                          /**< Convert square metres to square miles */
#define E6B_SQM_TO_SQFT(x)  (((double)(x)) / E6B_SQM_PER_SQFT)                          /**< Convert square metres to square feet */
#define E6B_SQM_TO_SQIN(x)  (((double)(x)) / E6B_SQM_PER_SQIN)                          /**< Convert square metres to square inches */
#define E6B_SQM_TO_SQKM(x)  (((double)(x)) / E6B_SQM_PER_SQKM)                          /**< Convert square metres to square kilometres */
#define E6B_SQM_TO_SQCM(x)  (((double)(x)) * E6B_SQCM_PER_SQM)                          /**< Convert square metres to square centimetres */
#define E6B_SQM_TO_SQMM(x)  (((double)(x)) * E6B_SQMM_PER_SQM)                          /**< Convert square metres to square millimetres */
#define E6B_SQM_TO_ACRE(x)  (((double)(x)) / E6B_SQM_PER_ACRE)                          /**< Convert square metres to acres */
#define E6B_SQM_TO_HA(x)    (((double)(x)) / E6B_SQM_PER_HA)                            /**< Convert square metres to hectares */
/** @} */

/** @name Area Conversions: From Square Centimetres (SQCM)
 *  @{
 */
#define E6B_SQCM_TO_SQMI(x) (((double)(x)) / (E6B_SQM_PER_SQMI * E6B_SQCM_PER_SQM))     /**< Convert square centimetres to square miles */
#define E6B_SQCM_TO_SQFT(x) (((double)(x)) / 929.0304)                                  /**< Convert square centimetres to square feet */
#define E6B_SQCM_TO_SQIN(x) (((double)(x)) / 6.4516)                                    /**< Convert square centimetres to square inches */
#define E6B_SQCM_TO_SQKM(x) (((double)(x)) / 1.0e10)                                    /**< Convert square centimetres to square kilometres */
#define E6B_SQCM_TO_SQM(x)  (((double)(x)) / E6B_SQCM_PER_SQM)                          /**< Convert square centimetres to square metres */
#define E6B_SQCM_TO_SQMM(x) (((double)(x)) * 100.0)                                     /**< Convert square centimetres to square millimetres */
#define E6B_SQCM_TO_ACRE(x) (((double)(x)) / (E6B_SQM_PER_ACRE * E6B_SQCM_PER_SQM))     /**< Convert square centimetres to acres */
#define E6B_SQCM_TO_HA(x)   (((double)(x)) / 1.0e8)                                     /**< Convert square centimetres to hectares */
/** @} */

/** @name Area Conversions: From Square Millimetres (SQMM)
 *  @{
 */
#define E6B_SQMM_TO_SQMI(x) (((double)(x)) / (E6B_SQM_PER_SQMI * E6B_SQMM_PER_SQM))     /**< Convert square millimetres to square miles */
#define E6B_SQMM_TO_SQFT(x) (((double)(x)) / 92903.04)                                  /**< Convert square millimetres to square feet */
#define E6B_SQMM_TO_SQIN(x) (((double)(x)) / 645.16)                                    /**< Convert square millimetres to square inches */
#define E6B_SQMM_TO_SQKM(x) (((double)(x)) / 1.0e12)                                    /**< Convert square millimetres to square kilometres */
#define E6B_SQMM_TO_SQM(x)  (((double)(x)) / E6B_SQMM_PER_SQM)                          /**< Convert square millimetres to square metres */
#define E6B_SQMM_TO_SQCM(x) (((double)(x)) / 100.0)                                     /**< Convert square millimetres to square centimetres */
#define E6B_SQMM_TO_ACRE(x) (((double)(x)) / (E6B_SQM_PER_ACRE * E6B_SQMM_PER_SQM))     /**< Convert square millimetres to acres */
#define E6B_SQMM_TO_HA(x)   (((double)(x)) / 1.0e10)                                    /**< Convert square millimetres to hectares */
/** @} */

/** @name Area Conversions: From Acres (ACRE)
 *  @{
 */
#define E6B_ACRE_TO_SQMI(x) (((double)(x)) / E6B_ACRE_PER_SQMI)                         /**< Convert acres to square miles */
#define E6B_ACRE_TO_SQFT(x) (((double)(x)) * E6B_SQFT_PER_ACRE)                         /**< Convert acres to square feet */
#define E6B_ACRE_TO_SQIN(x) (((double)(x)) * E6B_SQIN_PER_ACRE)                         /**< Convert acres to square inches */
#define E6B_ACRE_TO_SQKM(x) (((double)(x)) * (E6B_SQM_PER_ACRE / E6B_SQM_PER_SQKM))     /**< Convert acres to square kilometres */
#define E6B_ACRE_TO_SQM(x)  (((double)(x)) * E6B_SQM_PER_ACRE)                          /**< Convert acres to square metres */
#define E6B_ACRE_TO_SQCM(x) (((double)(x)) * (E6B_SQM_PER_ACRE * E6B_SQCM_PER_SQM))     /**< Convert acres to square centimetres */
#define E6B_ACRE_TO_SQMM(x) (((double)(x)) * (E6B_SQM_PER_ACRE * E6B_SQMM_PER_SQM))     /**< Convert acres to square millimetres */
#define E6B_ACRE_TO_HA(x)   (((double)(x)) * (E6B_SQM_PER_ACRE / E6B_SQM_PER_HA))       /**< Convert acres to hectares */
/** @} */

/** @name Area Conversions: From Hectares (HA)
 *  @{
 */
#define E6B_HA_TO_SQMI(x)   (((double)(x)) * (E6B_SQM_PER_HA / E6B_SQM_PER_SQMI))       /**< Convert hectares to square miles */
#define E6B_HA_TO_SQFT(x)   (((double)(x)) * (E6B_SQM_PER_HA / E6B_SQM_PER_SQFT))       /**< Convert hectares to square feet */
#define E6B_HA_TO_SQIN(x)   (((double)(x)) * (E6B_SQM_PER_HA / E6B_SQM_PER_SQIN))       /**< Convert hectares to square inches */
#define E6B_HA_TO_SQKM(x)   (((double)(x)) / 100.0)                                     /**< Convert hectares to square kilometres */
#define E6B_HA_TO_SQM(x)    (((double)(x)) * E6B_SQM_PER_HA)                            /**< Convert hectares to square metres */
#define E6B_HA_TO_SQCM(x)   (((double)(x)) * 1.0e8)                                     /**< Convert hectares to square centimetres */
#define E6B_HA_TO_SQMM(x)   (((double)(x)) * 1.0e10)                                    /**< Convert hectares to square millimetres */
#define E6B_HA_TO_ACRE(x)   (((double)(x)) * (E6B_SQM_PER_HA / E6B_SQM_PER_ACRE))       /**< Convert hectares to acres */
/** @} */

/** @name Fuel Density & Mass Conversion Constants
 *  Standard ISA (15 deg C) aviation fuel densities and exact SI / International
 *  Yard & Pound (1959) definitions. (Volume base constants @c E6B_L_PER_USGAL
 *  and @c E6B_L_PER_IMPGAL are defined in the Volume Conversion Base Constants
 *  group below.)
 *  @{
 */
#define E6B_FUEL_DENSITY_AVGAS  6.0          /**< Standard AvGas (100LL) density in lb per US gallon */
#define E6B_FUEL_DENSITY_JETA1  6.7          /**< Standard Jet-A / Jet-A1 density in lb per US gallon */
#define E6B_FUEL_DENSITY_JETB   6.5          /**< Standard Jet-B / JP-4 density in lb per US gallon */

#define E6B_KG_PER_LB           0.45359237   /**< Exact international kilograms per avoirdupois pound */
#define E6B_KG_PER_MT           1000.0       /**< Exact kilograms per metric ton (tonne) */
/** @} */

/** @name Fuel Mass Conversions (Density-Independent)
 *  @{
 */
#define E6B_LB_TO_KG(x)         (((double)(x)) * E6B_KG_PER_LB)                           /**< Convert pounds to kilograms */
#define E6B_LB_TO_MT(x)         (((double)(x)) * (E6B_KG_PER_LB / E6B_KG_PER_MT))         /**< Convert pounds to metric tons */
#define E6B_KG_TO_LB(x)         (((double)(x)) / E6B_KG_PER_LB)                           /**< Convert kilograms to pounds */
#define E6B_KG_TO_MT(x)         (((double)(x)) / E6B_KG_PER_MT)                           /**< Convert kilograms to metric tons */
#define E6B_MT_TO_LB(x)         (((double)(x)) * (E6B_KG_PER_MT / E6B_KG_PER_LB))         /**< Convert metric tons to pounds */
#define E6B_MT_TO_KG(x)         (((double)(x)) * E6B_KG_PER_MT)                           /**< Convert metric tons to kilograms */
/** @} */

/** @name Fuel Mass-to-Volume Conversions (Built Around e6b_fuel_weight)
 *  Argument @c d is fuel density in lb/US gal (e.g., E6B_FUEL_DENSITY_JETA1).
 *  Returns a negative value if inputs are invalid or overflow.
 *  @{
 */
#define E6B_LB_TO_L(x, d)       (e6b_fuel_weight((double)(x), (double)(d)))                               /**< Convert fuel pounds to litres at density @c d */
#define E6B_LB_TO_USGAL(x, d)   (E6B_L_TO_USGAL(e6b_fuel_weight((double)(x), (double)(d))))               /**< Convert fuel pounds to US gallons at density @c d */
#define E6B_LB_TO_IMPGAL(x, d)  (E6B_L_TO_IMPGAL(e6b_fuel_weight((double)(x), (double)(d))))              /**< Convert fuel pounds to Imperial gallons at density @c d */
#define E6B_KG_TO_L(x, d)       (e6b_fuel_weight(E6B_KG_TO_LB(x), (double)(d)))                           /**< Convert fuel kilograms to litres at density @c d */
#define E6B_KG_TO_USGAL(x, d)   (E6B_L_TO_USGAL(e6b_fuel_weight(E6B_KG_TO_LB(x), (double)(d))))           /**< Convert fuel kilograms to US gallons at density @c d */
#define E6B_KG_TO_IMPGAL(x, d)  (E6B_L_TO_IMPGAL(e6b_fuel_weight(E6B_KG_TO_LB(x), (double)(d))))          /**< Convert fuel kilograms to Imperial gallons at density @c d */
#define E6B_MT_TO_L(x, d)       (e6b_fuel_weight(E6B_MT_TO_LB(x), (double)(d)))                           /**< Convert fuel metric tons to litres at density @c d */
#define E6B_MT_TO_USGAL(x, d)   (E6B_L_TO_USGAL(e6b_fuel_weight(E6B_MT_TO_LB(x), (double)(d))))           /**< Convert fuel metric tons to US gallons at density @c d */
#define E6B_MT_TO_IMPGAL(x, d)  (E6B_L_TO_IMPGAL(e6b_fuel_weight(E6B_MT_TO_LB(x), (double)(d))))          /**< Convert fuel metric tons to Imperial gallons at density @c d */
/** @} */

/** @name Fuel Volume-to-Mass Conversions
 *  Argument @c d is fuel density in lb/US gal (e.g., E6B_FUEL_DENSITY_JETA1).
 *  @{
 */
#define E6B_USGAL_TO_LB(x, d)   (((double)(x)) * ((double)(d)))                                           /**< Convert fuel US gallons to pounds at density @c d */
#define E6B_USGAL_TO_KG(x, d)   (E6B_LB_TO_KG(((double)(x)) * ((double)(d))))                             /**< Convert fuel US gallons to kilograms at density @c d */
#define E6B_USGAL_TO_MT(x, d)   (E6B_LB_TO_MT(((double)(x)) * ((double)(d))))                             /**< Convert fuel US gallons to metric tons at density @c d */
#define E6B_L_TO_LB(x, d)       (E6B_L_TO_USGAL(x) * ((double)(d)))                                       /**< Convert fuel litres to pounds at density @c d */
#define E6B_L_TO_KG(x, d)       (E6B_LB_TO_KG(E6B_L_TO_USGAL(x) * ((double)(d))))                         /**< Convert fuel litres to kilograms at density @c d */
#define E6B_L_TO_MT(x, d)       (E6B_LB_TO_MT(E6B_L_TO_USGAL(x) * ((double)(d))))                         /**< Convert fuel litres to metric tons at density @c d */
#define E6B_IMPGAL_TO_LB(x, d)  (E6B_IMPGAL_TO_USGAL(x) * ((double)(d)))                                  /**< Convert fuel Imperial gallons to pounds at density @c d */
#define E6B_IMPGAL_TO_KG(x, d)  (E6B_LB_TO_KG(E6B_IMPGAL_TO_USGAL(x) * ((double)(d))))                    /**< Convert fuel Imperial gallons to kilograms at density @c d */
#define E6B_IMPGAL_TO_MT(x, d)  (E6B_LB_TO_MT(E6B_IMPGAL_TO_USGAL(x) * ((double)(d))))                    /**< Convert fuel Imperial gallons to metric tons at density @c d */
/** @} */

/** @name Reciprocal Heading Macros
 *  @{
 */

/**
 * @brief Compute reciprocal heading in degrees `[0.0, 360.0)` with bounds checking.
 *
 * Accepts headings in `[0.0, 360.0]` and returns `h - 180.0` when `h >= 180.0`
 * or `h + 180.0` when `h < 180.0` (e.g., `250` -> `70.0`, `70` -> `250.0`,
 * `360` -> `180.0`, `180` -> `0.0`). Rejects out-of-range values, NaN, and
 * +/-Inf by returning `-1.0`.
 *
 * @param h Heading in degrees (`[0.0, 360.0]`).
 * @return Reciprocal heading in degrees `[0.0, 360.0)`, or `-1.0` if out of range.
 * @note Evaluates @p h multiple times; do not pass expressions with side effects
 *       or expensive function calls.
 */
#define E6B_RECIPROCAL_DEG(h) \
    ((((double)(h)) >= 0.0 && ((double)(h)) <= 360.0) \
        ? ((((double)(h)) >= 180.0) ? (((double)(h)) - 180.0) : (((double)(h)) + 180.0)) \
        : -1.0)

/**
 * @brief Compute reciprocal heading in radians `[0.0, 2*pi)` with bounds checking.
 *
 * Accepts headings in `[0.0, E6B_TWO_PI]` and returns `r - E6B_PI` when
 * `r >= E6B_PI` or `r + E6B_PI` when `r < E6B_PI`. Rejects out-of-range
 * values, NaN, and +/-Inf by returning `-1.0`.
 *
 * @param r Heading in radians (`[0.0, E6B_TWO_PI]`).
 * @return Reciprocal heading in radians `[0.0, E6B_TWO_PI)`, or `-1.0` if out of range.
 * @note Evaluates @p r multiple times; do not pass expressions with side effects
 *       or expensive function calls.
 */
#define E6B_RECIPROCAL_RAD(r) \
    ((((double)(r)) >= 0.0 && ((double)(r)) <= E6B_TWO_PI) \
        ? ((((double)(r)) >= E6B_PI) ? (((double)(r)) - E6B_PI) : (((double)(r)) + E6B_PI)) \
        : -1.0)

/**
 * @brief Wrap a course/heading angle in radians into the range `(0.0, E6B_TWO_PI]`.
 *
 * Equivalent to Euclidean `2*pi - ((2*pi - crs) mod 2*pi)`, mapping `0.0` and
 * multiples of `2*pi` to `E6B_TWO_PI` (`360 deg`) and handling negative,
 * zero, and `> 2*pi` inputs cleanly under C's signed `fmod()`.
 *
 * @param crs Course/heading angle in radians.
 * @return Normalized course in radians in `(0.0, E6B_TWO_PI]`.
 * @note Evaluates @p crs more than once; do not pass expressions with side effects
 *       or expensive function calls.
 */
#define E6B_MODCRS(crs) \
    ((fmod((double)(crs), E6B_TWO_PI) <= 0.0) \
        ? (fmod((double)(crs), E6B_TWO_PI) + E6B_TWO_PI) \
        : fmod((double)(crs), E6B_TWO_PI))

/** @} */

/** @name Pressure Conversion Base Constants
 *  Exact SI, ICAO Standard Atmosphere (1 atm = 101325 Pa), conventional
 *  mercury column at 0 deg C (13595.1 kg/m^3 * 9.80665 m/s^2), and 1959
 *  International Yard & Pound (lbf/in^2) definitions.
 *  @{
 */
#define E6B_PA_PER_HPA     100.0                   /**< Exact Pascals per hectopascal (1 hPa = 1 mbar) */
#define E6B_PA_PER_ATM     101325.0                /**< Exact Pascals per standard atmosphere (ISA) */
#define E6B_PA_PER_MMHG    133.322387415           /**< Exact Pascals per conventional millimetre of mercury (0 deg C) */
#define E6B_PA_PER_INHG    3386.388640341          /**< Exact Pascals per conventional inch of mercury (0 deg C) */
#define E6B_PA_PER_PSI     6894.7572931683613367   /**< Pascals per pound-force per square inch (lbf/in^2) */
#define E6B_MMHG_PER_INHG  25.4                    /**< Exact millimetres of mercury per inch of mercury */
/** @} */

/** @name Pressure Conversions: From Inches of Mercury (inHg)
 *  @{
 */
#define E6B_INHG_TO_HPA(x)  (((double)(x)) * (E6B_PA_PER_INHG / E6B_PA_PER_HPA))   /**< Convert inches of mercury to hectopascals */
#define E6B_INHG_TO_MMHG(x) (((double)(x)) * E6B_MMHG_PER_INHG)                    /**< Convert inches of mercury to millimetres of mercury */
#define E6B_INHG_TO_PA(x)   (((double)(x)) * E6B_PA_PER_INHG)                      /**< Convert inches of mercury to Pascals */
#define E6B_INHG_TO_ATM(x)  (((double)(x)) * (E6B_PA_PER_INHG / E6B_PA_PER_ATM))   /**< Convert inches of mercury to standard atmospheres */
#define E6B_INHG_TO_PSI(x)  (((double)(x)) * (E6B_PA_PER_INHG / E6B_PA_PER_PSI))   /**< Convert inches of mercury to pounds per square inch */
/** @} */

/** @name Pressure Conversions: From Hectopascals (hPa / mbar)
 *  @{
 */
#define E6B_HPA_TO_INHG(x)  (((double)(x)) * (E6B_PA_PER_HPA / E6B_PA_PER_INHG))   /**< Convert hectopascals to inches of mercury */
#define E6B_HPA_TO_MMHG(x)  (((double)(x)) * (E6B_PA_PER_HPA / E6B_PA_PER_MMHG))   /**< Convert hectopascals to millimetres of mercury */
#define E6B_HPA_TO_PA(x)    (((double)(x)) * E6B_PA_PER_HPA)                       /**< Convert hectopascals to Pascals */
#define E6B_HPA_TO_ATM(x)   (((double)(x)) * (E6B_PA_PER_HPA / E6B_PA_PER_ATM))    /**< Convert hectopascals to standard atmospheres */
#define E6B_HPA_TO_PSI(x)   (((double)(x)) * (E6B_PA_PER_HPA / E6B_PA_PER_PSI))    /**< Convert hectopascals to pounds per square inch */
/** @} */

/** @name Pressure Conversions: From Millimetres of Mercury (mmHg)
 *  @{
 */
#define E6B_MMHG_TO_INHG(x) (((double)(x)) / E6B_MMHG_PER_INHG)                    /**< Convert millimetres of mercury to inches of mercury */
#define E6B_MMHG_TO_HPA(x)  (((double)(x)) * (E6B_PA_PER_MMHG / E6B_PA_PER_HPA))   /**< Convert millimetres of mercury to hectopascals */
#define E6B_MMHG_TO_PA(x)   (((double)(x)) * E6B_PA_PER_MMHG)                      /**< Convert millimetres of mercury to Pascals */
#define E6B_MMHG_TO_ATM(x)  (((double)(x)) * (E6B_PA_PER_MMHG / E6B_PA_PER_ATM))   /**< Convert millimetres of mercury to standard atmospheres */
#define E6B_MMHG_TO_PSI(x)  (((double)(x)) * (E6B_PA_PER_MMHG / E6B_PA_PER_PSI))   /**< Convert millimetres of mercury to pounds per square inch */
/** @} */

/** @name Pressure Conversions: From Pascals (Pa)
 *  @{
 */
#define E6B_PA_TO_INHG(x)   (((double)(x)) / E6B_PA_PER_INHG)                      /**< Convert Pascals to inches of mercury */
#define E6B_PA_TO_HPA(x)    (((double)(x)) / E6B_PA_PER_HPA)                       /**< Convert Pascals to hectopascals */
#define E6B_PA_TO_MMHG(x)   (((double)(x)) / E6B_PA_PER_MMHG)                      /**< Convert Pascals to millimetres of mercury */
#define E6B_PA_TO_ATM(x)    (((double)(x)) / E6B_PA_PER_ATM)                       /**< Convert Pascals to standard atmospheres */
#define E6B_PA_TO_PSI(x)    (((double)(x)) / E6B_PA_PER_PSI)                       /**< Convert Pascals to pounds per square inch */
/** @} */

/** @name Pressure Conversions: From Standard Atmospheres (atm)
 *  @{
 */
#define E6B_ATM_TO_INHG(x)  (((double)(x)) * (E6B_PA_PER_ATM / E6B_PA_PER_INHG))   /**< Convert standard atmospheres to inches of mercury */
#define E6B_ATM_TO_HPA(x)   (((double)(x)) * (E6B_PA_PER_ATM / E6B_PA_PER_HPA))    /**< Convert standard atmospheres to hectopascals */
#define E6B_ATM_TO_MMHG(x)  (((double)(x)) * (E6B_PA_PER_ATM / E6B_PA_PER_MMHG))   /**< Convert standard atmospheres to millimetres of mercury */
#define E6B_ATM_TO_PA(x)    (((double)(x)) * E6B_PA_PER_ATM)                       /**< Convert standard atmospheres to Pascals */
#define E6B_ATM_TO_PSI(x)   (((double)(x)) * (E6B_PA_PER_ATM / E6B_PA_PER_PSI))    /**< Convert standard atmospheres to pounds per square inch */
/** @} */

/** @name Pressure Conversions: From Pounds per Square Inch (psi)
 *  @{
 */
#define E6B_PSI_TO_INHG(x)  (((double)(x)) * (E6B_PA_PER_PSI / E6B_PA_PER_INHG))   /**< Convert pounds per square inch to inches of mercury */
#define E6B_PSI_TO_HPA(x)   (((double)(x)) * (E6B_PA_PER_PSI / E6B_PA_PER_HPA))    /**< Convert pounds per square inch to hectopascals */
#define E6B_PSI_TO_MMHG(x)  (((double)(x)) * (E6B_PA_PER_PSI / E6B_PA_PER_MMHG))   /**< Convert pounds per square inch to millimetres of mercury */
#define E6B_PSI_TO_PA(x)    (((double)(x)) * E6B_PA_PER_PSI)                       /**< Convert pounds per square inch to Pascals */
#define E6B_PSI_TO_ATM(x)   (((double)(x)) * (E6B_PA_PER_PSI / E6B_PA_PER_ATM))    /**< Convert pounds per square inch to standard atmospheres */
/** @} */

/** @name Volume Conversion Base Constants
 *  Exact SI, US liquid measure (1 US gal = 231 in^3), and UK Weights &
 *  Measures Act (1985) definitions.
 *  @{
 */
#define E6B_ML_PER_L      1000.0        /**< Exact millilitres per litre */
#define E6B_L_PER_USGAL   3.785411784   /**< Exact litres per US liquid gallon */
#define E6B_L_PER_IMPGAL  4.54609       /**< Exact litres per Imperial gallon */
#define E6B_L_PER_USQT    0.946352946   /**< Exact litres per US liquid quart */
#define E6B_L_PER_IMPQT   1.1365225     /**< Exact litres per Imperial quart */
#define E6B_QT_PER_GAL    4.0           /**< Exact quarts per gallon (both US and Imperial) */
/** @} */

/** @name Volume Conversions: From Litres (L)
 *  @{
 */
#define E6B_L_TO_ML(x)      (((double)(x)) * E6B_ML_PER_L)                         /**< Convert litres to millilitres */
#define E6B_L_TO_USGAL(x)   (((double)(x)) / E6B_L_PER_USGAL)                      /**< Convert litres to US gallons */
#define E6B_L_TO_IMPGAL(x)  (((double)(x)) / E6B_L_PER_IMPGAL)                     /**< Convert litres to Imperial gallons */
#define E6B_L_TO_USQT(x)    (((double)(x)) / E6B_L_PER_USQT)                       /**< Convert litres to US quarts */
#define E6B_L_TO_IMPQT(x)   (((double)(x)) / E6B_L_PER_IMPQT)                      /**< Convert litres to Imperial quarts */
/** @} */

/** @name Volume Conversions: From Millilitres (mL)
 *  @{
 */
#define E6B_ML_TO_L(x)      (((double)(x)) / E6B_ML_PER_L)                         /**< Convert millilitres to litres */
#define E6B_ML_TO_USGAL(x)  (((double)(x)) / (E6B_L_PER_USGAL * E6B_ML_PER_L))     /**< Convert millilitres to US gallons */
#define E6B_ML_TO_IMPGAL(x) (((double)(x)) / (E6B_L_PER_IMPGAL * E6B_ML_PER_L))    /**< Convert millilitres to Imperial gallons */
#define E6B_ML_TO_USQT(x)   (((double)(x)) / (E6B_L_PER_USQT * E6B_ML_PER_L))      /**< Convert millilitres to US quarts */
#define E6B_ML_TO_IMPQT(x)  (((double)(x)) / (E6B_L_PER_IMPQT * E6B_ML_PER_L))     /**< Convert millilitres to Imperial quarts */
/** @} */

/** @name Volume Conversions: From US Liquid Gallons (US gal)
 *  @{
 */
#define E6B_USGAL_TO_L(x)      (((double)(x)) * E6B_L_PER_USGAL)                       /**< Convert US gallons to litres */
#define E6B_USGAL_TO_ML(x)     (((double)(x)) * (E6B_L_PER_USGAL * E6B_ML_PER_L))      /**< Convert US gallons to millilitres */
#define E6B_USGAL_TO_IMPGAL(x) (((double)(x)) * (E6B_L_PER_USGAL / E6B_L_PER_IMPGAL))  /**< Convert US gallons to Imperial gallons */
#define E6B_USGAL_TO_USQT(x)   (((double)(x)) * E6B_QT_PER_GAL)                        /**< Convert US gallons to US quarts */
#define E6B_USGAL_TO_IMPQT(x)  (((double)(x)) * (E6B_L_PER_USGAL / E6B_L_PER_IMPQT))   /**< Convert US gallons to Imperial quarts */
/** @} */

/** @name Volume Conversions: From Imperial Gallons (imp gal)
 *  @{
 */
#define E6B_IMPGAL_TO_L(x)     (((double)(x)) * E6B_L_PER_IMPGAL)                      /**< Convert Imperial gallons to litres */
#define E6B_IMPGAL_TO_ML(x)    (((double)(x)) * (E6B_L_PER_IMPGAL * E6B_ML_PER_L))     /**< Convert Imperial gallons to millilitres */
#define E6B_IMPGAL_TO_USGAL(x) (((double)(x)) * (E6B_L_PER_IMPGAL / E6B_L_PER_USGAL))  /**< Convert Imperial gallons to US gallons */
#define E6B_IMPGAL_TO_USQT(x)  (((double)(x)) * (E6B_L_PER_IMPGAL / E6B_L_PER_USQT))   /**< Convert Imperial gallons to US quarts */
#define E6B_IMPGAL_TO_IMPQT(x) (((double)(x)) * E6B_QT_PER_GAL)                        /**< Convert Imperial gallons to Imperial quarts */
/** @} */

/** @name Volume Conversions: From US Liquid Quarts (US qt)
 *  @{
 */
#define E6B_USQT_TO_L(x)       (((double)(x)) * E6B_L_PER_USQT)                        /**< Convert US quarts to litres */
#define E6B_USQT_TO_ML(x)      (((double)(x)) * (E6B_L_PER_USQT * E6B_ML_PER_L))       /**< Convert US quarts to millilitres */
#define E6B_USQT_TO_USGAL(x)   (((double)(x)) / E6B_QT_PER_GAL)                        /**< Convert US quarts to US gallons */
#define E6B_USQT_TO_IMPGAL(x)  (((double)(x)) * (E6B_L_PER_USQT / E6B_L_PER_IMPGAL))   /**< Convert US quarts to Imperial gallons */
#define E6B_USQT_TO_IMPQT(x)   (((double)(x)) * (E6B_L_PER_USQT / E6B_L_PER_IMPQT))    /**< Convert US quarts to Imperial quarts */
/** @} */

/** @name Volume Conversions: From Imperial Quarts (imp qt)
 *  @{
 */
#define E6B_IMPQT_TO_L(x)      (((double)(x)) * E6B_L_PER_IMPQT)                       /**< Convert Imperial quarts to litres */
#define E6B_IMPQT_TO_ML(x)     (((double)(x)) * (E6B_L_PER_IMPQT * E6B_ML_PER_L))      /**< Convert Imperial quarts to millilitres */
#define E6B_IMPQT_TO_USGAL(x)  (((double)(x)) * (E6B_L_PER_IMPQT / E6B_L_PER_USGAL))   /**< Convert Imperial quarts to US gallons */
#define E6B_IMPQT_TO_IMPGAL(x) (((double)(x)) / E6B_QT_PER_GAL)                        /**< Convert Imperial quarts to Imperial gallons */
#define E6B_IMPQT_TO_USQT(x)   (((double)(x)) * (E6B_L_PER_IMPQT / E6B_L_PER_USQT))    /**< Convert Imperial quarts to US quarts */
/** @} */

/** @name Speed & Vertical Speed Conversion Base Constants
 *  Exact ICAO and international definitions relative to metres per second (m/s).
 *  @{
 */
#define E6B_MPS_PER_KTS   (1852.0 / 3600.0)     /**< Exact m/s per knot (1852 m / 3600 s) */
#define E6B_MPS_PER_MPH   (1609.344 / 3600.0)   /**< Exact m/s per statute mile per hour */
#define E6B_MPS_PER_KMH   (1000.0 / 3600.0)     /**< Exact m/s per kilometre per hour */
#define E6B_MPS_PER_FPM   (0.3048 / 60.0)       /**< Exact m/s per foot per minute */
/** @} */

/** @name Speed Conversions: From Knots (KTS)
 *  @{
 */
#define E6B_KTS_TO_MPH(x) (((double)(x)) * (E6B_M_PER_NM / E6B_M_PER_SM))   /**< Convert knots to statute miles per hour */
#define E6B_KTS_TO_KMH(x) (((double)(x)) * 1.852)                           /**< Convert knots to kilometres per hour */
#define E6B_KTS_TO_MPS(x) (((double)(x)) * E6B_MPS_PER_KTS)                 /**< Convert knots to metres per second */
#define E6B_KTS_TO_FPM(x) (((double)(x)) * (E6B_MPS_PER_KTS / E6B_MPS_PER_FPM)) /**< Convert knots to feet per minute */
/** @} */

/** @name Speed Conversions: From Statute Miles per Hour (MPH)
 *  @{
 */
#define E6B_MPH_TO_KTS(x) (((double)(x)) * (E6B_M_PER_SM / E6B_M_PER_NM))   /**< Convert statute miles per hour to knots */
#define E6B_MPH_TO_KMH(x) (((double)(x)) * 1.609344)                        /**< Convert statute miles per hour to kilometres per hour */
#define E6B_MPH_TO_MPS(x) (((double)(x)) * E6B_MPS_PER_MPH)                 /**< Convert statute miles per hour to metres per second */
#define E6B_MPH_TO_FPM(x) (((double)(x)) * (E6B_FT_PER_SM / 60.0))          /**< Convert statute miles per hour to feet per minute */
/** @} */

/** @name Speed Conversions: From Kilometres per Hour (KMH)
 *  @{
 */
#define E6B_KMH_TO_KTS(x) (((double)(x)) / 1.852)                           /**< Convert kilometres per hour to knots */
#define E6B_KMH_TO_MPH(x) (((double)(x)) / 1.609344)                        /**< Convert kilometres per hour to statute miles per hour */
#define E6B_KMH_TO_MPS(x) (((double)(x)) * E6B_MPS_PER_KMH)                 /**< Convert kilometres per hour to metres per second */
#define E6B_KMH_TO_FPM(x) (((double)(x)) * (E6B_MPS_PER_KMH / E6B_MPS_PER_FPM)) /**< Convert kilometres per hour to feet per minute */
/** @} */

/** @name Speed Conversions: From Metres per Second (MPS)
 *  @{
 */
#define E6B_MPS_TO_KTS(x) (((double)(x)) / E6B_MPS_PER_KTS)                 /**< Convert metres per second to knots */
#define E6B_MPS_TO_MPH(x) (((double)(x)) / E6B_MPS_PER_MPH)                 /**< Convert metres per second to statute miles per hour */
#define E6B_MPS_TO_KMH(x) (((double)(x)) * 3.6)                             /**< Convert metres per second to kilometres per hour */
#define E6B_MPS_TO_FPM(x) (((double)(x)) / E6B_MPS_PER_FPM)                 /**< Convert metres per second to feet per minute */
/** @} */

/** @name Speed Conversions: From Feet per Minute (FPM)
 *  @{
 */
#define E6B_FPM_TO_KTS(x) (((double)(x)) * (E6B_MPS_PER_FPM / E6B_MPS_PER_KTS)) /**< Convert feet per minute to knots */
#define E6B_FPM_TO_MPH(x) (((double)(x)) * (60.0 / E6B_FT_PER_SM))          /**< Convert feet per minute to statute miles per hour */
#define E6B_FPM_TO_KMH(x) (((double)(x)) * (E6B_MPS_PER_FPM / E6B_MPS_PER_KMH)) /**< Convert feet per minute to kilometres per hour */
#define E6B_FPM_TO_MPS(x) (((double)(x)) * E6B_MPS_PER_FPM)                 /**< Convert feet per minute to metres per second */
/** @} */


#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Compute ground speed in knots from distance and flight time.
 *
 * Evaluates `(distance_in_nm * E6B_MS_PER_HOUR) / flight_time_in_ms`. Guards
 * against division by zero, negative inputs, IEEE-754 NaN/infinity, and
 * intermediate or final floating-point overflow.
 *
 * @param distance_in_nm    Distance flown in nautical miles (must be finite and >= 0.0).
 * @param flight_time_in_ms Elapsed flight time in milliseconds (must be finite and > 0.0).
 * @return Ground speed in knots (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_ground_speed(const double distance_in_nm,
                               const double flight_time_in_ms);

/**
 * @brief Compute distance flown in nautical miles from ground speed and flight time.
 *
 * Evaluates `(speed_in_kts * flight_time_in_ms) / E6B_MS_PER_HOUR`. Guards
 * against negative inputs, IEEE-754 NaN/infinity, and overflow.
 *
 * @param speed_in_kts      Ground speed in knots (must be finite and >= 0.0).
 * @param flight_time_in_ms Elapsed flight time in milliseconds (must be finite and >= 0.0).
 * @return Distance in nautical miles (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_distance(const double speed_in_kts,
                           const double flight_time_in_ms);

/**
 * @brief Compute endurance and range from fuel on board, fuel flow, and ground speed.
 *
 * Evaluates `endurance_hours = fuel_on_board_in_pounds / fuel_flow_in_pounds_per_hour`,
 * `endurance_ms = endurance_hours * E6B_MS_PER_HOUR`, and
 * `range = endurance_hours * ground_speed_in_kts`. Guards against division by
 * zero, negative inputs, IEEE-754 NaN/infinity, and overflow.
 *
 * @param fuel_on_board_in_pounds      Usable fuel on board in pounds (must be finite and >= 0.0).
 * @param fuel_flow_in_pounds_per_hour Fuel burn rate in pounds per hour (must be finite and > 0.0).
 * @param ground_speed_in_kts          Ground speed in knots (must be finite and >= 0.0).
 * @param endurance_in_ms              Optional out-parameter receiving flight endurance in
 *                                     milliseconds (may be NULL; set to `-1.0` on error).
 * @return Maximum range in nautical miles (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_endurance_and_range(const double fuel_on_board_in_pounds,
                                      const double fuel_flow_in_pounds_per_hour,
                                      const double ground_speed_in_kts,
                                      double *endurance_in_ms);

/**
 * @brief Compute fuel required in pounds from flight time and fuel flow.
 *
 * Evaluates `(flight_time_in_ms * fuel_flow_in_pph) / E6B_MS_PER_HOUR`. Guards
 * against negative inputs, IEEE-754 NaN/infinity, and overflow.
 *
 * @param flight_time_in_ms Flight duration in milliseconds (must be finite and >= 0.0).
 * @param fuel_flow_in_pph  Fuel burn rate in pounds per hour (must be finite and >= 0.0).
 * @return Required fuel in pounds (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_fuel_consumption(const double flight_time_in_ms,
                                   const double fuel_flow_in_pph);

/**
 * @brief Compute magnetic heading and optional compass heading in radians.
 *
 * Applies magnetic variation (`+west, -east`) to @p true_heading_in_radians to
 * obtain magnetic heading, and when @p compass_heading_in_radians is non-NULL
 * applies compass deviation (`+west, -east`) to obtain compass heading. Results
 * are normalized to `[0.0, 2*pi)`. Guards against IEEE-754 NaN/infinity and
 * addition overflow on extreme finite inputs.
 *
 * @param true_heading_in_radians    True heading in radians (must be finite).
 * @param variation_in_radians       Magnetic variation in radians, +west / -east (must be finite).
 * @param deviation_in_radians       Compass deviation in radians, +west / -east
 *                                   (validated as finite only when @p compass_heading_in_radians != NULL).
 * @param compass_heading_in_radians Optional out-parameter receiving compass heading in `[0.0, 2*pi)`
 *                                   (may be NULL; set to `-1.0` on error).
 * @return Magnetic heading in radians in `[0.0, 2*pi)`, or `-1.0` if inputs are invalid.
 */
double EXPORT e6b_magnetic_and_compass_heading(const double true_heading_in_radians,
                                               const double variation_in_radians,
                                               const double deviation_in_radians,
                                               double *compass_heading_in_radians);
                                               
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
double EXPORT e6b_true_airspeed(const double pressure_altitude_ft,
                         const double outside_air_temp_degc,
                         const double indicated_airspeed);
                         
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
double EXPORT e6b_indicated_airspeed(const double pressure_altitude_ft,
                                     const double outside_air_temp_degc,
                                     const double true_airspeed);
																		 
																    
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
double EXPORT e6b_dewpoint(const double air_temp,
                    const int is_celsius,
                    const double relative_humidity_pct);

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
double EXPORT e6b_relative_humidity(const double air_temp,
                             const int is_celsius,
                             const double dewpoint);
                             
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
double EXPORT e6b_gcdist(const double lat1,
                  const double lon1,
                  const double lat2,
                  const double lon2,
                  double *bearing);

/**
 * @brief Compute destination latitude and longitude from an origin, initial true bearing, and distance.
 *
 * Spherical great-circle direct problem (exact inverse of e6b_gcdist()) on a
 * sphere of radius @ref E6B_EARTH_RADIUS. Coordinates and bearing are in
 * decimal degrees (North/East positive, bearing clockwise from true North);
 * distance is in metres. Guards against NULL output pointers, IEEE-754
 * NaN/infinity, out-of-range coordinates, and negative distances.
 *
 * @param lat2    Out-parameter receiving destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2    Out-parameter receiving destination longitude in degrees (`[-180.0, 180.0]`).
 * @param lat1    Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1    Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param heading Initial true bearing in degrees (clockwise from true North, must be finite).
 * @param dist    Great-circle distance in metres (must be finite and >= 0.0).
 * @return `0` on success, or `-1` if inputs or output pointers are invalid.
 */
int EXPORT e6b_gcoffset(double *lat2,
                        double *lon2,
                        const double lat1,
                        const double lon1,
                        const double heading,
                        const double dist);                             

/**
 * @brief Convert fuel weight in pounds to fuel volume in litres using fuel density.
 *
 * Evaluates `(val_in_pounds / density) * E6B_L_PER_USGAL`. Guards against
 * division by zero, negative inputs, IEEE-754 NaN/infinity, and intermediate
 * or final floating-point overflow.
 *
 * @param val_in_pounds Fuel weight in pounds (must be finite and >= 0.0).
 * @param density       Fuel density in pounds per US gallon (must be finite and > 0.0;
 *                      e.g., @ref E6B_FUEL_DENSITY_AVGAS, @ref E6B_FUEL_DENSITY_JETA1,
 *                      or @ref E6B_FUEL_DENSITY_JETB).
 * @return Fuel volume in litres (>= 0.0), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_fuel_weight(const double val_in_pounds, const double density);

/**
 * @brief Compute wind correction angle (WCA), true heading, and ground speed.
 *
 * Solves the aviation wind triangle from desired true course, true airspeed,
 * and wind vector (meteorological convention: @p wind_direction_radians is the
 * true direction the wind blows *from*):
 * - `sin(wca) = (wind_speed_knots / true_air_speed_knots) * sin(wind_direction - true_course)`
 * - `heading  = (true_course + wca) mod 2*pi`
 * - `gs       = true_air_speed_knots * cos(wca) - wind_speed_knots * cos(wind_direction - true_course)`
 *
 * Guards against IEEE-754 NaN/infinity, non-positive TAS, negative wind speed,
 * unflyable wind states (crosswind exceeding TAS or headwind preventing
 * forward progress along course), and floating-point overflow.
 *
 * @param true_course_radians    Desired true course in radians (must be finite).
 * @param true_air_speed_knots   True airspeed in knots (must be finite and > 0.0).
 * @param wind_direction_radians True direction wind is blowing FROM, in radians (must be finite).
 * @param wind_speed_knots       Wind speed in knots (must be finite and >= 0.0).
 * @param heading_radians        Optional out-parameter receiving true heading in
 *                               radians `[0.0, 2*pi)` (may be NULL; set to `-1.0` on error).
 * @param ground_speed_knots     Optional out-parameter receiving ground speed in
 *                               knots (>= 0.0) (may be NULL; set to `-1.0` on error).
 * @return Signed wind correction angle in radians in `[-pi/2, +pi/2]`
 *         (`+` = crab right, `-` = crab left), or @ref E6B_INVALID_ANGLE
 *         (`-DBL_MAX`) if inputs are invalid or the course cannot be held.
 */
double EXPORT e6b_wind_correction_angle(const double true_course_radians,
                                        const double true_air_speed_knots,
                                        const double wind_direction_radians,
                                        const double wind_speed_knots,
                                        double *heading_radians,
                                        double *ground_speed_knots);
                                        
/**
 * @brief Compute true wind direction (FROM) in radians and optional wind speed in knots.
 *
 * Solves the inverse aviation wind triangle from true heading, true course
 * (track), true airspeed, and ground speed using vector subtraction
 * (`V_wind_from = V_air - V_gnd`). Guards against IEEE-754 NaN/infinity,
 * negative speeds, intermediate square overflow, and C89 `atan2(0, 0)`
 * domain errors on calm winds.
 *
 * @param heading_radians     True heading in radians (must be finite).
 * @param course_radians      True course / ground track in radians (must be finite).
 * @param true_airspeed_knots True airspeed in knots (must be finite and >= 0.0).
 * @param ground_speed_knots  Ground speed in knots (must be finite and >= 0.0).
 * @param wind_speed_knots    Optional out-parameter receiving wind speed in knots
 *                            (>= 0.0; may be NULL; set to `-1.0` on error).
 * @return True wind direction (blowing FROM) in radians in `[0.0, 2*pi)`
 *         (`0.0` when wind speed is zero), or `-1.0` if inputs are invalid or
 *         result overflows.
 */
double EXPORT e6b_wind_direction(const double heading_radians,
                                 const double course_radians,
                                 const double true_airspeed_knots,
                                 const double ground_speed_knots,
                                 double *wind_speed_knots);

/**
 * @brief Decompose an elapsed duration in milliseconds (@c double, compatible
 *        with @c dg_datetime / @c dg_dt_ms_span) into calendar & clock units.
 *
 * Accepts a non-negative finite duration in milliseconds (such as values
 * returned by e6b_endurance_and_range() or @c dg_dt_ms_span() / @c dg_datetime
 * day differences scaled by @ref E6B_MS_PER_DAY) and decomposes it into
 * centuries, years, months, days, hours, minutes, seconds, and milliseconds
 * using exact proleptic Gregorian calendar arithmetic (no fractional-day
 * leakage into hours/minutes/seconds).
 *
 * Any subset of the eight output pointers may be @c NULL:
 *  - If **all** output pointers are @c NULL, returns @c 0 (false).
 *  - Unrequested larger units automatically roll down into the next requested
 *    smaller unit (for example, passing @c NULL for @p centuries through
 *    @p days converts 2 days 5 hours into @c *hours = 53).
 *  - Unrequested smaller trailing units are simply omitted.
 *
 * @param elapsed_time_milliseconds Non-negative finite elapsed time in milliseconds.
 * @param centuries                 Optional output receiving whole centuries (100 Gregorian years).
 * @param years                     Optional output receiving years (`0..99` when @p centuries != NULL).
 * @param months                    Optional output receiving months (`0..11` when @p years != NULL).
 * @param days                      Optional output receiving days (`0..30` when @p months != NULL).
 * @param hours                     Optional output receiving hours (`0..23` when @p days != NULL).
 * @param minutes                   Optional output receiving minutes (`0..59` when @p hours != NULL).
 * @param seconds                   Optional output receiving seconds (`0..59` when @p minutes != NULL).
 * @param milliseconds              Optional output receiving milliseconds (`0..999` when @p seconds != NULL).
 * @return @c 1 (true) on success, or @c 0 (false) if all output pointers are @c NULL,
 *         @p elapsed_time_milliseconds is negative/NaN/infinite, or a requested output
 *         component overflows its integer range.
 */
int EXPORT e6b_format_elapsed_time(const double elapsed_time_milliseconds,
                                   e6b_i64 *centuries,
                                   int *years,
                                   int *months,
                                   int *days,
                                   int *hours,
                                   int *minutes,
                                   int *seconds,
                                   int *milliseconds);

/**
 * @brief Decompose an unsigned 64-bit elapsed duration in milliseconds into
 *        calendar & clock units.
 *
 * Unsigned 64-bit integer counterpart to e6b_format_elapsed_time(), suitable
 * for generic @c uint64_t / @c dg_dt_u64 millisecond counters (e.g.,
 * @c dg_dt_tick_count64() deltas).
 *
 * Any subset of the eight output pointers may be @c NULL; if **all** output
 * pointers are @c NULL, returns @c 0 (false). Unrequested larger units roll
 * down into the next requested smaller unit.
 *
 * @param elapsed_time_milliseconds Elapsed duration in milliseconds (@c e6b_u64).
 * @param centuries                 Optional output receiving whole centuries (100 Gregorian years).
 * @param years                     Optional output receiving years (`0..99` when @p centuries != NULL).
 * @param months                    Optional output receiving months (`0..11` when @p years != NULL).
 * @param days                      Optional output receiving days (`0..30` when @p months != NULL).
 * @param hours                     Optional output receiving hours (`0..23` when @p days != NULL).
 * @param minutes                   Optional output receiving minutes (`0..59` when @p hours != NULL).
 * @param seconds                   Optional output receiving seconds (`0..59` when @p minutes != NULL).
 * @param milliseconds              Optional output receiving milliseconds (`0..999` when @p seconds != NULL).
 * @return @c 1 (true) on success, or @c 0 (false) if all output pointers are @c NULL
 *         or a requested output component overflows its integer range.
 */
int EXPORT e6b_format_elapsed_time_u64(const e6b_u64 elapsed_time_milliseconds,
                                       e6b_i64 *centuries,
                                       int *years,
                                       int *months,
                                       int *days,
                                       int *hours,
                                       int *minutes,
                                       int *seconds,
                                       int *milliseconds);

/**
 * @defgroup e6b_metar E6B METAR / SPECI / TAF Weather Decoder Types
 * @brief Constants, enums, and output structs for zero-allocation aviation weather parsing.
 * @{
 */

/** @brief Maximum number of cloud layers stored per report or change group. */
#define E6B_METAR_MAX_CLOUDS   8

/** @brief Maximum number of TAF / trend change groups (BECMG, TEMPO, FM, PROB). */
#define E6B_METAR_MAX_CHANGES 16

/**
 * @brief Aviation weather bulletin type identified by e6b_decode_metar().
 */
typedef enum e6b_metar_report_type {
    E6B_REPORT_UNKNOWN = 0, /**< Unrecognized or unspecified bulletin type. */
    E6B_REPORT_METAR   = 1, /**< Routine aviation weather report (METAR). */
    E6B_REPORT_SPECI   = 2, /**< Special aviation weather report (SPECI). */
    E6B_REPORT_TAF     = 3  /**< Terminal Aerodrome Forecast (TAF). */
} e6b_metar_report_type;

/**
 * @brief Decoded ICAO cloud coverage / sky condition category.
 */
typedef enum e6b_cloud_cover {
    E6B_CLOUD_NONE = 0, /**< No cloud layer recorded. */
    E6B_CLOUD_SKC  = 1, /**< Clear / no significant cloud (SKC, CLR, NSC, NCD). */
    E6B_CLOUD_FEW  = 2, /**< Few clouds (1-2 oktas). */
    E6B_CLOUD_SCT  = 3, /**< Scattered clouds (3-4 oktas). */
    E6B_CLOUD_BKN  = 4, /**< Broken clouds (5-7 oktas; qualifies as ceiling). */
    E6B_CLOUD_OVC  = 5, /**< Overcast sky (8 oktas; qualifies as ceiling). */
    E6B_CLOUD_VV   = 6  /**< Vertical visibility into obscured sky (qualifies as ceiling). */
} e6b_cloud_cover;

/**
 * @brief Single decoded cloud layer from a METAR or TAF report.
 */
typedef struct e6b_cloud_layer {
    e6b_cloud_cover cover;     /**< Cloud coverage category (::e6b_cloud_cover). */
    double          height_ft; /**< Cloud base height in feet AGL, or `-1.0` if clear/unknown. */
    int             is_cb;     /**< Non-zero if Cumulonimbus (`CB`) convective tag is present. */
    int             is_tcu;    /**< Non-zero if Towering Cumulus (`TCU`) convective tag is present. */
} e6b_cloud_layer;

/**
 * @brief Decoded TAF / trend change group (`BECMG`, `TEMPO`, `FM`, `PROB30`, `PROB40`).
 */
typedef struct e6b_metar_change {
    char            type[12];                       /**< Change keyword (e.g. `"BECMG"`, `"TEMPO"`, `"FM"`, `"PROB30"`). */
    char            period[12];                     /**< Validity period token (e.g. `"1714/1716"` or `"180600"`). */
    int             has_wind;                       /**< Non-zero if a wind group was decoded in this change block. */
    int             wind_variable;                  /**< Non-zero if wind direction is variable (`VRB`). */
    double          wind_dir_rad;                   /**< Wind direction (FROM) in radians `[0, 2*pi)`, or `-1.0` if absent/VRB. */
    double          wind_speed_kts;                 /**< Sustained wind speed in knots, or `-1.0` if absent. */
    double          wind_gust_kts;                  /**< Wind gust speed in knots (`0.0` if no gust reported). */
    int             has_visibility;                 /**< Non-zero if visibility was decoded in this change block. */
    double          visibility_m;                   /**< Prevailing visibility in metres, or `-1.0` if absent. */
    int             cavok;                          /**< Non-zero if `CAVOK` was present in this change block. */
    int             has_ceiling;                    /**< Non-zero if a ceiling (`BKN`/`OVC`/`VV`) was decoded. */
    double          ceiling_ft;                     /**< Lowest ceiling (`BKN`/`OVC`/`VV`) in feet AGL, or `-1.0` if none. */
    double          lowest_cloud_ft;                /**< Lowest cloud layer base (including `FEW`/`SCT`) in feet AGL, or `-1.0` if none. */
    int             cloud_count;                    /**< Number of cloud layers in @c clouds. */
    e6b_cloud_layer clouds[E6B_METAR_MAX_CLOUDS];   /**< Decoded cloud layers for this change block. */
} e6b_metar_change;

/**
 * @brief Decoded METAR, SPECI, or TAF aviation weather bulletin.
 *
 * Units follow standard E6B / SI conventions:
 *  - Wind direction in **radians** `[0, 2*pi)` (clockwise from true North, blowing FROM).
 *  - Wind speed and gusts in **knots** (`MPS` and `KMH` groups are automatically converted).
 *  - Visibility in **metres** (`SM` statute-mile groups are automatically converted).
 *  - Ceiling and cloud bases in **feet AGL** (`ceiling_ft` is `-1.0` when no `BKN`/`OVC`/`VV` layer exists).
 *  - Temperature and dew point in **degrees Celsius** (`E6B_INVALID_TEMP` if absent).
 *  - Altimeter / QNH in **hectopascals (hPa)** (`A2992` inHg groups are automatically converted).
 */
typedef struct e6b_metar {
    e6b_metar_report_type report_type;               /**< Bulletin type (`METAR`, `SPECI`, `TAF`, or `UNKNOWN`). */
    char                  station[8];                /**< 4-character ICAO station identifier (e.g. `"VTBS"`). */
    char                  issue_time[10];            /**< Report issue time token (e.g. `"170500Z"`). */
    char                  valid_period[12];          /**< TAF validity period (e.g. `"1706/1812"`), empty for METAR. */
    int                   is_auto;                   /**< Non-zero if `AUTO` automated-station marker is present. */
    int                   is_amended;                /**< Non-zero if `AMD` amended forecast marker is present. */
    int                   is_corrected;              /**< Non-zero if `COR` corrected report marker is present. */
    int                   cavok;                     /**< Non-zero if `CAVOK` (Ceiling And Visibility OK) is present. */

    int                   has_wind;                  /**< Non-zero if a primary wind group was decoded. */
    int                   wind_variable;             /**< Non-zero if wind direction is variable (`VRB`). */
    double                wind_dir_rad;              /**< Wind direction (FROM) in radians `[0, 2*pi)`, or `-1.0` if absent/VRB. */
    double                wind_speed_kts;            /**< Sustained wind speed in knots, or `-1.0` if absent. */
    double                wind_gust_kts;             /**< Wind gust speed in knots (`0.0` if no gust reported). */
    int                   has_wind_var_sector;       /**< Non-zero if a variable wind sector (`dddVddd`) was decoded. */
    double                wind_var_from_rad;         /**< Variable wind sector start in radians, or `-1.0` if absent. */
    double                wind_var_to_rad;           /**< Variable wind sector end in radians, or `-1.0` if absent. */

    int                   has_visibility;            /**< Non-zero if prevailing visibility was decoded. */
    double                visibility_m;              /**< Prevailing visibility in metres, or `-1.0` if absent. */

    int                   has_ceiling;               /**< Non-zero if a ceiling (`BKN`/`OVC`/`VV`) is present. */
    double                ceiling_ft;                /**< Ceiling height in feet AGL (lowest `BKN`/`OVC`/`VV`), or `-1.0` if none. */
    double                lowest_cloud_ft;           /**< Lowest cloud layer base (including `FEW`/`SCT`) in feet AGL, or `-1.0` if none. */
    int                   cloud_count;               /**< Number of decoded cloud layers in @c clouds. */
    e6b_cloud_layer       clouds[E6B_METAR_MAX_CLOUDS]; /**< Primary cloud layers. */

    int                   has_temperature;           /**< Non-zero if ambient air temperature was decoded. */
    double                temperature_c;             /**< Ambient air temperature in degrees Celsius, or @ref E6B_INVALID_TEMP. */
    int                   has_dewpoint;              /**< Non-zero if dew point temperature was decoded. */
    double                dewpoint_c;                /**< Dew point temperature in degrees Celsius, or @ref E6B_INVALID_TEMP. */

    int                   has_altimeter;             /**< Non-zero if altimeter / QNH setting was decoded. */
    double                altimeter_hpa;             /**< Altimeter / QNH pressure in hPa, or `-1.0` if absent. */

    int                   change_count;              /**< Number of decoded TAF/trend change groups in @c changes. */
    e6b_metar_change      changes[E6B_METAR_MAX_CHANGES]; /**< Decoded `BECMG` / `TEMPO` / `FM` / `PROB` change groups. */
} e6b_metar;

/** @} */

/**
 * @brief Decode a raw METAR, SPECI, or TAF text buffer into structured aviation values.
 *
 * Parses single-line or multi-line ICAO/US METAR, SPECI, and TAF bulletins
 * (including trailing `BECMG`, `TEMPO`, `FM`, and `PROB` forecast change groups,
 * as well as `RMK` high-precision `Tsnnnsnnn` temperatures) without heap
 * allocation.
 *
 * All fields of @p out are initialized to clean defaults (`-1.0` or
 * @ref E6B_INVALID_TEMP for absent numeric measurements, `0` for flags/counts)
 * before parsing begins.
 *
 * @param buffer NUL-terminated raw METAR/SPECI/TAF text buffer.
 * @param out    Destination ::e6b_metar structure (must not be @c NULL).
 * @return @c 1 (true) if at least a station identifier or weather measurement
 *         was decoded; @c 0 (false) if @p buffer or @p out is @c NULL or no
 *         recognizable METAR/TAF data was found.
 */
int EXPORT e6b_decode_metar(const char *buffer, e6b_metar *out);

/**
 * @brief Convert 3D Cartesian coordinates (Y-up) to spherical coordinates
 *        (latitude, longitude in degrees, and radius).
 *
 * Uses the right-handed Y-up globe frame (`x` = right / 90 deg E, `y` = top /
 * North Pole, `z` = out-of-screen / Prime Meridian):
 * - `r   = sqrt(x*x + y*y + z*z)` (computed via overflow/underflow-safe scaling)
 * - `lon = atan2(x, z) * E6B_DEGREES` in `[-180.0, +180.0]`
 * - `lat = 90.0 - (E6B_SAFE_ARCCOS(y / r) * E6B_DEGREES)` in `[-90.0, +90.0]`
 *
 * At the origin `(0, 0, 0)`, sets `lat = 0.0`, `lon = 0.0`, `r = 0.0` cleanly
 * without division by zero or C89 `atan2(0, 0)` domain errors. Any subset of
 * @p lat, @p lon, and @p r may be @c NULL (returns @c 0 if all three are @c NULL).
 *
 * @param x   Cartesian X coordinate (right / 90 deg E axis; must be finite).
 * @param y   Cartesian Y coordinate (top / North Pole axis; must be finite).
 * @param z   Cartesian Z coordinate (out-of-screen / Prime Meridian axis; must be finite).
 * @param lat Optional out-parameter receiving latitude in degrees `[-90.0, +90.0]`.
 * @param lon Optional out-parameter receiving longitude in degrees `[-180.0, +180.0]`.
 * @param r   Optional out-parameter receiving radial distance `>= 0.0`.
 * @return @c 1 (true) on success, or @c 0 (false) if any input is non-finite,
 *         all output pointers are @c NULL, or the computed radius overflows.
 */
int EXPORT e6b_ctos(const double x,
                    const double y,
                    const double z,
                    double *lat,
                    double *lon,
                    double *r);

/**
 * @brief Convert spherical coordinates (latitude, longitude in degrees, and
 *        radius) to 3D Cartesian coordinates (Y-up).
 *
 * Exact inverse of e6b_ctos() in the right-handed Y-up globe frame
 * (`x` = right / 90 deg E, `y` = top / North Pole, `z` = out-of-screen /
 * Prime Meridian):
 * - `x = r * sin(lon * E6B_RADIANS) * cos(lat * E6B_RADIANS)`
 * - `y = r * sin(lat * E6B_RADIANS)`
 * - `z = r * cos(lon * E6B_RADIANS) * cos(lat * E6B_RADIANS)`
 *
 * Clamps exact poles (`lat == +-90.0`) cleanly to `(0, +-r, 0)` without
 * `cos(pi/2)` floating-point residual noise. Any subset of @p x, @p y, and
 * @p z may be @c NULL (returns @c 0 if all three are @c NULL).
 *
 * @param x   Optional out-parameter receiving Cartesian X coordinate (right / 90 deg E).
 * @param y   Optional out-parameter receiving Cartesian Y coordinate (top / North Pole).
 * @param z   Optional out-parameter receiving Cartesian Z coordinate (out-of-screen / Prime Meridian).
 * @param lat Latitude in degrees (`[-90.0, +90.0]`, must be finite).
 * @param lon Longitude in degrees (typically `[-180.0, +180.0]`, must be finite).
 * @param r   Radial distance (`>= 0.0`, must be finite).
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid/out of
 *         range or all output pointers are @c NULL.
 */
int EXPORT e6b_stoc(double *x,
                    double *y,
                    double *z,
                    const double lat,
                    const double lon,
                    const double r);

/**
 * @brief Convert spherical coordinates (latitude and longitude in degrees) to
 *        unit-sphere (`r = 1.0`) 3D Cartesian coordinates (Y-up).
 *
 * Optimized unit-radius specialization of e6b_stoc() in the right-handed Y-up
 * globe frame (`x` = right / 90 deg E, `y` = top / North Pole, `z` = out-of-screen /
 * Prime Meridian):
 * - `x = sin(lon * E6B_RADIANS) * cos(lat * E6B_RADIANS)`
 * - `y = sin(lat * E6B_RADIANS)`
 * - `z = cos(lon * E6B_RADIANS) * cos(lat * E6B_RADIANS)`
 *
 * Uses exact pole (`lat == +-90.0`) and equator (`lat == 0.0`) fast paths,
 * avoids unnecessary `fmod()` calls when @p lon is already within `[-360, 360]`,
 * and skips trigonometric evaluations for any @c NULL output pointers.
 *
 * @param x   Optional out-parameter receiving unit-sphere Cartesian X coordinate.
 * @param y   Optional out-parameter receiving unit-sphere Cartesian Y coordinate.
 * @param z   Optional out-parameter receiving unit-sphere Cartesian Z coordinate.
 * @param lat Latitude in degrees (`[-90.0, +90.0]`, must be finite).
 * @param lon Longitude in degrees (typically `[-180.0, +180.0]`, must be finite).
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid/out of
 *         range or all output pointers are @c NULL.
 */
int EXPORT e6b_stoce(double *x,
                     double *y,
                     double *z,
                     const double lat,
                     const double lon);

/**
 * @brief Interpolate an intermediate waypoint along the great-circle arc
 *        between two geographic coordinates.
 *
 * Uses e6b_stoc() and e6b_ctos() on the sphere of radius
 * `180.0 * E6B_DEGTOMETRES / E6B_PI` with exact Spherical Linear Interpolation
 * (SLERP) so every interpolated point lies strictly on the great circle at
 * exact arc-length fraction @p percent in `[0.0, 1.0]` (falling back smoothly
 * to chord interpolation for near-coincident points and choosing a valid
 * meridian great circle for antipodal endpoints).
 *
 * @param lat1    Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1    Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param lat2    Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2    Destination longitude in degrees (`[-180.0, 180.0]`).
 * @param percent Fraction along the great-circle arc (`[0.0, 1.0]`: `0.0` = origin,
 *                `0.5` = midpoint, `1.0` = destination).
 * @param lat3    Optional out-parameter receiving interpolated latitude in degrees `[-90.0, 90.0]`.
 * @param lon3    Optional out-parameter receiving interpolated longitude in degrees `[-180.0, 180.0]`.
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid/out of
 *         range or both @p lat3 and @p lon3 are @c NULL.
 */
int EXPORT e6b_gcdist_interpolate(const double lat1,
                                  const double lon1,
                                  const double lat2,
                                  const double lon2,
                                  const double percent,
                                  double *lat3,
                                  double *lon3);

/**
 * @brief Compute the exact great-circle midpoint between two geographic coordinates.
 *
 * Converts both endpoints onto the unit sphere via e6b_stoce(), sums the two
 * unit vectors (exact great-circle bisector without dividing by 2), and maps
 * back via e6b_ctos(). Automatically falls back to e6b_gcdist_interpolate()
 * at `percent = 0.5` for antipodal endpoints so the vector sum never collapses
 * to the origin.
 *
 * @param slat Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param slon Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param elat Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param elon Destination longitude in degrees (`[-180.0, 180.0]`).
 * @param mlat Optional out-parameter receiving midpoint latitude in degrees `[-90.0, 90.0]`.
 * @param mlon Optional out-parameter receiving midpoint longitude in degrees `[-180.0, 180.0]`.
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid/out of
 *         range or both @p mlat and @p mlon are @c NULL.
 */
int EXPORT e6b_midpoint(const double slat,
                        const double slon,
                        const double elat,
                        const double elon,
                        double *mlat,
                        double *mlon);

/**
 * @brief Normalize an angle in degrees into the inclusive range `[minval, maxval]`
 *        by adding or subtracting multiples of `360.0` degrees in O(1) time.
 *
 * Typically used with `[0.0, 360.0]` for headings/bearings or `[-180.0, 180.0]`
 * for signed longitudes/relative bearings. Uses O(1) modular reduction instead
 * of repeated loops so extreme finite values never hang.
 *
 * @param value  Angle in degrees to normalize (must be finite).
 * @param minval Lower bound of target range in degrees (must be finite).
 * @param maxval Upper bound of target range in degrees (must be finite and >= @p minval).
 * @return Normalized angle in degrees, or @ref E6B_INVALID_ANGLE if any input
 *         is non-finite or `maxval < minval`.
 */
double EXPORT e6b_normalize_angle(const double value,
                                  const double minval,
                                  const double maxval);

/**
 * @brief Boolean-returning wind triangle solver (all angles in radians).
 *
 * Convenience wrapper around e6b_wind_correction_angle() matching the classic
 * `GetWindCorrectionAngle(tas, crs, winddir, windspeed, wca, gs, hdg)` call
 * pattern with all angles in **radians** and in-place `[0.0, 2*pi)` heading
 * normalization (removing the redundant second pass and double-WCA bug of
 * legacy two-pass implementations).
 *
 * On failure (non-positive @p tas, negative @p windspeed, non-finite inputs,
 * or unflyable wind), any non-NULL output pointers are zeroed (`0.0`) and
 * `0` (false) is returned.
 *
 * @param tas       True airspeed in knots (must be finite and > 0.0).
 * @param crs       Desired true course in radians (must be finite).
 * @param winddir   True direction wind is blowing FROM, in radians (must be finite).
 * @param windspeed Wind speed in knots (must be finite and >= 0.0).
 * @param wca       Optional out-parameter receiving signed wind correction angle
 *                  in radians `[-pi/2, +pi/2]` (`+` = crab right, `-` = crab left).
 * @param gs        Optional out-parameter receiving ground speed in knots (`>= 0.0`).
 * @param hdg       Optional out-parameter receiving true heading in radians `[0.0, 2*pi)`.
 * @return @c 1 (true) if the course is flyable, or @c 0 (false) otherwise.
 */
int EXPORT e6b_get_wind_correction_angle(const double tas,
                                         const double crs,
                                         const double winddir,
                                         const double windspeed,
                                         double *wca,
                                         double *gs,
                                         double *hdg);

/**
 * @brief Compute the signed angle in radians from the positive X axis to the
 *        2D vector `(dx, dy)`.
 *
 * Returns the exact four-quadrant angle in `(-pi, +pi]` (`0` along `+X`,
 * `+E6B_HALF_PI` along `+Y`, `+E6B_PI` along `-X`, `-E6B_HALF_PI` along `-Y`).
 * Uses zero-trig axis fast paths and guards `(0.0, 0.0)` cleanly to `0.0`
 * without triggering a C89 `atan2(0, 0)` domain error.
 *
 * @param dx X component of the vector (must be finite).
 * @param dy Y component of the vector (must be finite).
 * @return Angle in radians in `(-E6B_PI, +E6B_PI]`, or @ref E6B_INVALID_ANGLE
 *         if @p dx or @p dy is non-finite (NaN / Inf).
 */
double EXPORT e6b_ang(const double dx, const double dy);

/**
 * @brief Convert 3D Cartesian coordinates `(dx, dy, dz)` to polar
 *        azimuth/elevation angles `(daz, del)` in radians.
 *
 * Exact inverse of e6b_p2c() in the Z-up horizon frame (`-Y` = AZ 0, `-X` = AZ pi/2,
 * `+Z` = zenith):
 * - `del = e6b_ang(hypot(dx, dy), dz)` in `[-E6B_HALF_PI, +E6B_HALF_PI]`
 * - `daz = normalize_2pi(e6b_ang(-dy, -dx))` in `[0.0, E6B_TWO_PI)`
 *
 * Uses overflow/underflow-safe 2D hypotenuse scaling and handles the zenith,
 * nadir, and origin (`dx == 0 && dy == 0`) cleanly with `daz = 0.0`. Either
 * @p daz or @p del may be @c NULL (returns @c 0 if both are @c NULL).
 *
 * @param dx  Cartesian X coordinate (must be finite).
 * @param dy  Cartesian Y coordinate (must be finite).
 * @param dz  Cartesian Z coordinate (must be finite).
 * @param daz Optional out-parameter receiving azimuth in radians `[0.0, E6B_TWO_PI)`.
 * @param del Optional out-parameter receiving elevation in radians `[-E6B_HALF_PI, +E6B_HALF_PI]`.
 * @return @c 1 (true) on success, or @c 0 (false) if any input is non-finite,
 *         both output pointers are @c NULL, or intermediate radius overflows.
 */
int EXPORT e6b_c2p(const double dx,
                   const double dy,
                   const double dz,
                   double *daz,
                   double *del);

/**
 * @brief Convert polar azimuth/elevation angles `(daz, del)` in radians to
 *        unit-sphere 3D Cartesian coordinates `(dx, dy, dz)`.
 *
 * Exact inverse of e6b_c2p() in the Z-up horizon frame:
 * - `dz = sin(del)`
 * - `c  = -cos(del)`
 * - `dx = c * sin(daz)`
 * - `dy = c * cos(daz)`
 *
 * Skips unused trigonometric evaluations when any of @p dx, @p dy, or @p dz
 * is @c NULL (returns @c 0 if all three are @c NULL).
 *
 * @param daz Azimuth angle in radians (must be finite).
 * @param del Elevation angle in radians (must be finite).
 * @param dx  Optional out-parameter receiving Cartesian X coordinate.
 * @param dy  Optional out-parameter receiving Cartesian Y coordinate.
 * @param dz  Optional out-parameter receiving Cartesian Z coordinate.
 * @return @c 1 (true) on success, or @c 0 (false) if any input is non-finite
 *         or all output pointers are @c NULL.
 */
int EXPORT e6b_p2c(const double daz,
                   const double del,
                   double *dx,
                   double *dy,
                   double *dz);

/**
 * @brief Calculate solar azimuth and elevation (in radians) for a given
 *        geographic location, timezone, and civil date/time.
 *
 * Computes the Earth's orbital position with first-order eccentricity and
 * axial-tilt (23.45 deg) corrections, transforms through equatorial and
 * local horizon frames via e6b_p2c() / e6b_c2p(), and returns solar azimuth
 * and elevation in **radians** (while @p lat and @p lon are in **degrees**).
 *
 * Either @p azimuth or @p elevation may be @c NULL. On invalid inputs (out-of-range
 * coordinates/date/time or both output pointers @c NULL), any non-NULL output is
 * set to @ref E6B_INVALID_ANGLE and @c 0 is returned.
 *
 * @param lat       Observer latitude in degrees (`[-90.0, 90.0]`, North positive).
 * @param lon       Observer longitude in degrees (`[-180.0, 180.0]`, East positive).
 * @param tzn       Local timezone offset from UTC in whole hours (`[-12, +14]`, e.g. `+7` for ICT).
 * @param month     Calendar month (`1..12`).
 * @param day       Day of month (`1..31`).
 * @param hour      Local hour (`0..23`).
 * @param min       Local minute (`0..59`).
 * @param azimuth   Optional out-parameter receiving solar azimuth in radians `[0.0, E6B_TWO_PI)`
 *                  (clockwise from true North; set to @ref E6B_INVALID_ANGLE on invalid input).
 * @param elevation Optional out-parameter receiving solar elevation in radians
 *                  `[-E6B_HALF_PI, +E6B_HALF_PI]` (positive above horizon; set to
 *                  @ref E6B_INVALID_ANGLE on invalid input).
 * @return @c 1 (true) if the sun is on or above the horizon (`elevation >= 0`),
 *         or @c 0 (false) if the sun is below the horizon or inputs are invalid.
 */
int EXPORT e6b_get_sun_data(const double lat,
                            const double lon,
                            const int tzn,
                            const int month,
                            const int day,
                            const int hour,
                            const int min,
                            double *azimuth,
                            double *elevation);

/**
 * @brief Compute initial true great-circle bearing in radians from
 *        `[lat1, lon1]` to `[lat2, lon2]`.
 *
 * Input coordinates are in decimal **degrees** (`lat` in `[-90, 90]`, `lon` in
 * `[-180, 180]`); the returned initial bearing is in **radians** `[0.0, E6B_TWO_PI)`
 * (clockwise from true North). Uses the cancellation-resistant half-angle
 * formulation (`sin(lat1+lat2) * sin^2(dlon/2) - 0.5 * sin(lat1-lat2) * (1 + cos(dlon))`)
 * for high accuracy on short legs and guards coincident endpoints cleanly
 * against C89 `atan2(0, 0)` domain errors.
 *
 * @param lat1 Origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1 Origin longitude in degrees (`[-180.0, 180.0]`).
 * @param lat2 Destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2 Destination longitude in degrees (`[-180.0, 180.0]`).
 * @return Initial true bearing in radians in `[0.0, E6B_TWO_PI)` (`0.0` for
 *         coincident points), or `-1.0` if inputs are invalid or out of range.
 */
double EXPORT e6b_gcbearing(const double lat1,
                            const double lon1,
                            const double lat2,
                            const double lon2);

/**
 * @brief Compute the ISA inverse static pressure ratio (`P0 / P = 1 / delta`)
 *        from pressure altitude in metres.
 *
 * Uses the 3-layer ICAO Doc 7488 Standard Atmosphere (`[-5000.0, 32000.0]` m,
 * i.e. `-16,404 ft` to `+104,986 ft`). Use `E6B_FT_TO_M()` / `E6B_FL_TO_M()`
 * when starting from feet or flight levels.
 *
 * @param alt_m Pressure altitude in metres (`[-5000.0, 32000.0]`, must be finite).
 * @return Pressure correction factor `P0 / P` (`> 0.0`; `1.0` at sea level),
 *         or `-1.0` if @p alt_m is invalid or outside the atmospheric envelope.
 */
double EXPORT e6b_pcorr_from_alt(const double alt_m);

/**
 * @brief Compute Mach number from outside air temperature (deg C) and true airspeed (knots).
 *
 * Exact inverse of e6b_tas_from_mach_oat() using the ICAO dry-air speed of
 * sound (`a = sqrt(gamma * R * (oat_c + 273.15)) * 3600 / 1852` knots).
 *
 * @param oat_c   Outside (static) air temperature in degrees Celsius (must be finite and > `-273.15`).
 * @param tas_kts True airspeed in knots (must be finite and >= `0.0`).
 * @return Mach number (`>= 0.0`), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_mach_from_tas_oat(const double oat_c, const double tas_kts);

/**
 * @brief Compute true airspeed (knots) from outside air temperature (deg C) and Mach number.
 *
 * Exact inverse of e6b_mach_from_tas_oat() using the ICAO dry-air speed of sound.
 *
 * @param oat_c Outside (static) air temperature in degrees Celsius (must be finite and > `-273.15`).
 * @param mach  Mach number (must be finite and >= `0.0`).
 * @return True airspeed in knots (`>= 0.0`), or `-1.0` if inputs are invalid or result overflows.
 */
double EXPORT e6b_tas_from_mach_oat(const double oat_c, const double mach);

/**
 * @brief Compute indicated/calibrated airspeed (knots) from pressure altitude
 *        (metres) and Mach number.
 *
 * Exact subsonic compressible isentropic (Saint-Venant) inverse of
 * e6b_mach_from_ias() using the 3-layer ICAO Doc 7488 Standard Atmosphere.
 * Use `E6B_FT_TO_M()` / `E6B_FL_TO_M()` to convert altitudes from feet or FL.
 *
 * @param alt_m Pressure altitude in metres (`[-5000.0, 32000.0]`, must be finite).
 * @param mach  Mach number (must be finite and >= `0.0`).
 * @return Indicated/calibrated airspeed in knots (`>= 0.0`), or `-1.0` if inputs
 *         are invalid, out of range, or overflow.
 */
double EXPORT e6b_ias_from_mach(const double alt_m, const double mach);

/**
 * @brief Compute Mach number from pressure altitude (metres) and indicated
 *        airspeed (knots).
 *
 * Exact subsonic compressible isentropic (Saint-Venant) inverse of
 * e6b_ias_from_mach() using the 3-layer ICAO Doc 7488 Standard Atmosphere.
 *
 * @param alt_m   Pressure altitude in metres (`[-5000.0, 32000.0]`, must be finite).
 * @param ias_kts Indicated/calibrated airspeed in knots (must be finite and >= `0.0`).
 * @return Mach number (`>= 0.0`), or `-1.0` if inputs are invalid, out of range,
 *         or overflow.
 */
double EXPORT e6b_mach_from_ias(const double alt_m, const double ias_kts);

/**
 * @brief Solve wind correction angle, ground speed, and magnetic heading from
 *        TAS, magnetic variation, true course, and wind (all angles in radians).
 *
 * Single-pass wind-triangle solver combining e6b_wind_correction_angle() and
 * e6b_magnetic_and_compass_heading(). Uses the aviation variation convention
 * **`+west / -east`** ("East is least, West is best": `mag_hdg = true_hdg + mag_var`),
 * consistent with e6b_magnetic_and_compass_heading().
 *
 * On failure (invalid inputs or unflyable wind), any non-NULL output pointers
 * are set to `0.0` and `0` (false) is returned.
 *
 * @param tas_kts        True airspeed in knots (must be finite and > `0.0`).
 * @param mag_var_rad    Magnetic variation in radians, `+west / -east` (must be finite).
 * @param course_rad     Desired true course in radians (must be finite).
 * @param wind_speed_kts Wind speed in knots (must be finite and >= `0.0`).
 * @param wind_dir_rad   True direction wind is blowing FROM, in radians (must be finite).
 * @param wca_rad        Optional out-parameter receiving signed WCA in radians `[-pi/2, +pi/2]`.
 * @param gs_kts         Optional out-parameter receiving ground speed in knots (`>= 0.0`).
 * @param mag_hdg_rad    Optional out-parameter receiving magnetic heading in radians `[0.0, E6B_TWO_PI)`.
 * @return @c 1 (true) if the course is flyable, or @c 0 (false) otherwise.
 */
int EXPORT e6b_tas_to_gs(const double tas_kts,
                         const double mag_var_rad,
                         const double course_rad,
                         const double wind_speed_kts,
                         const double wind_dir_rad,
                         double *wca_rad,
                         double *gs_kts,
                         double *mag_hdg_rad);

/* =========================================================================
 * Group 1: Standard Atmosphere, Altitudes, TAT/SAT & QFE/QNH
 * ========================================================================= */

/**
 * @brief Compute ICAO Doc 7488 ISA standard temperature in degrees Celsius at @p alt_m.
 *
 * Covers the 3-layer ISA profile (`[-5000.0, 32000.0]` m): troposphere
 * (`15 - 0.0065*h`), isothermal lower stratosphere (`-56.5 C` from 11 to 20 km),
 * and upper stratosphere (`+0.001 C/m` from 20 to 32 km).
 *
 * @param alt_m Pressure altitude in metres (`[-5000.0, 32000.0]`).
 * @return ISA temperature in degrees Celsius, or @ref E6B_INVALID_TEMP on invalid input.
 */
double EXPORT e6b_isa_temp(const double alt_m);

/**
 * @brief Compute ISA temperature deviation (`oat_c - e6b_isa_temp(alt_m)`) in degrees Celsius.
 *
 * @param alt_m Pressure altitude in metres (`[-5000.0, 32000.0]`).
 * @param oat_c Actual outside air temperature in degrees Celsius (`> -273.15`).
 * @return Signed ISA deviation in deg C (`+` warmer than ISA, `-` colder), or @ref E6B_INVALID_TEMP.
 */
double EXPORT e6b_isa_deviation(const double alt_m, const double oat_c);

/**
 * @brief Compute pressure altitude in metres from indicated altitude/elevation and QNH (hPa).
 *
 * Uses the exact ICAO barometric formula relative to standard sea-level pressure (`1013.25` hPa).
 *
 * @param field_elev_m Indicated altitude or aerodrome elevation in metres (must be finite).
 * @param qnh_hpa      Altimeter setting (QNH) in hPa (`(100.0, 1200.0]`, must be finite).
 * @return Pressure altitude in metres, or @ref E6B_INVALID_ALT on invalid input.
 */
double EXPORT e6b_pressure_altitude(const double field_elev_m, const double qnh_hpa);

/**
 * @brief Compute density altitude in metres from pressure altitude, OAT, and optional dew point.
 *
 * Incorporates humid virtual-temperature correction when @p dewpoint_c is not
 * @ref E6B_INVALID_TEMP; pass @ref E6B_INVALID_TEMP for @p dewpoint_c to compute
 * dry-air density altitude. Inverts the exact 3-layer ICAO ISA density profile.
 *
 * @param pa_m       Pressure altitude in metres (`[-5000.0, 32000.0]`).
 * @param oat_c      Outside air temperature in degrees Celsius (`> -273.15`).
 * @param dewpoint_c Dew point in degrees Celsius (`<= oat_c`), or @ref E6B_INVALID_TEMP for dry air.
 * @return Density altitude in metres, or @ref E6B_INVALID_ALT on invalid/out-of-range input.
 */
double EXPORT e6b_density_altitude(const double pa_m,
                                   const double oat_c,
                                   const double dewpoint_c);

/**
 * @brief Compute ICAO cold/hot-weather corrected true altitude in metres.
 *
 * Applies the ICAO Doc 8168 temperature error correction relative to the
 * reporting station elevation and OAT.
 *
 * @param ind_alt_m      Indicated altitude in metres (must be finite).
 * @param station_elev_m Reporting aerodrome/station elevation in metres (`[-5000.0, 11000.0]`).
 * @param oat_c          Station outside air temperature in degrees Celsius (`> -273.15`).
 * @return Corrected true altitude in metres, or @ref E6B_INVALID_ALT on invalid input.
 */
double EXPORT e6b_true_altitude(const double ind_alt_m,
                                const double station_elev_m,
                                const double oat_c);

/**
 * @brief Estimate convective cloud base (Lifted Condensation Level) height in metres AGL.
 *
 * Uses Espy's convective formula (`125.0 * (oat_c - dewpoint_c)` metres AGL).
 *
 * @param oat_c      Surface air temperature in degrees Celsius (must be finite).
 * @param dewpoint_c Surface dew point in degrees Celsius (`<= oat_c`, must be finite).
 * @return Estimated cloud base height in metres AGL (`>= 0.0`), or `-1.0` on invalid input.
 */
double EXPORT e6b_cloud_base(const double oat_c, const double dewpoint_c);

/**
 * @brief Estimate the 0 deg C freezing level altitude in metres MSL using the ISA lapse rate.
 *
 * @param alt_m Reference altitude in metres (must be finite).
 * @param oat_c Air temperature at @p alt_m in degrees Celsius (`> -273.15`).
 * @return Estimated freezing level in metres MSL, or @ref E6B_INVALID_ALT on invalid input.
 */
double EXPORT e6b_freezing_level(const double alt_m, const double oat_c);

/**
 * @brief Compute Total Air Temperature (TAT, deg C) from Static Air Temperature (SAT/OAT) and Mach.
 *
 * Evaluates `(sat_c + 273.15) * (1 + 0.2 * recovery * mach^2) - 273.15`.
 *
 * @param sat_c    Static / outside air temperature in degrees Celsius (`> -273.15`).
 * @param mach     Mach number (`>= 0.0`).
 * @param recovery Probe recovery factor (`[0.0, 1.0]`; typically `0.95` to `1.0`).
 * @return Total air temperature in degrees Celsius, or @ref E6B_INVALID_TEMP on invalid input.
 */
double EXPORT e6b_tat_from_sat_mach(const double sat_c,
                                    const double mach,
                                    const double recovery);

/**
 * @brief Compute Static Air Temperature (SAT/OAT, deg C) from Total Air Temperature (TAT) and Mach.
 *
 * Exact inverse of e6b_tat_from_sat_mach().
 *
 * @param tat_c    Total air temperature in degrees Celsius (`> -273.15`).
 * @param mach     Mach number (`>= 0.0`).
 * @param recovery Probe recovery factor (`[0.0, 1.0]`; typically `0.95` to `1.0`).
 * @return Static air temperature in degrees Celsius, or @ref E6B_INVALID_TEMP on invalid input.
 */
double EXPORT e6b_sat_from_tat_mach(const double tat_c,
                                    const double mach,
                                    const double recovery);

/**
 * @brief Convert sea-level QNH (hPa) to aerodrome station pressure QFE (hPa).
 *
 * Uses the hypsometric barometric formula at the mean column temperature.
 *
 * @param qnh_hpa      Sea-level pressure setting QNH in hPa (`> 0.0`).
 * @param field_elev_m Aerodrome elevation in metres (`[-5000.0, 11000.0]`).
 * @param oat_c        Station air temperature in degrees Celsius (`> -273.15`).
 * @return Station pressure QFE in hPa (`> 0.0`), or `-1.0` on invalid input.
 */
double EXPORT e6b_qfe_from_qnh(const double qnh_hpa,
                               const double field_elev_m,
                               const double oat_c);

/**
 * @brief Convert aerodrome station pressure QFE (hPa) to sea-level QNH (hPa).
 *
 * Exact inverse of e6b_qfe_from_qnh().
 *
 * @param qfe_hpa      Station pressure QFE in hPa (`> 0.0`).
 * @param field_elev_m Aerodrome elevation in metres (`[-5000.0, 11000.0]`).
 * @param oat_c        Station air temperature in degrees Celsius (`> -273.15`).
 * @return Sea-level pressure QNH in hPa (`> 0.0`), or `-1.0` on invalid input.
 */
double EXPORT e6b_qnh_from_qfe(const double qfe_hpa,
                               const double field_elev_m,
                               const double oat_c);

/* =========================================================================
 * Group 2: Runway Wind Components & Flight Time
 * ========================================================================= */

/**
 * @brief Decompose wind into runway headwind/tailwind and crosswind components (knots).
 *
 * @param runway_hdg_rad Runway heading in radians (must be finite).
 * @param wind_dir_rad   Direction wind is blowing FROM, in radians (must be finite).
 * @param wind_speed_kts Wind speed in knots (`>= 0.0`, must be finite).
 * @param headwind_kts   Optional out-parameter (`+` = headwind, `-` = tailwind, knots).
 * @param crosswind_kts  Optional out-parameter (`+` = wind from right, `-` = from left, knots).
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or both outputs are @c NULL.
 */
int EXPORT e6b_wind_components(const double runway_hdg_rad,
                               const double wind_dir_rad,
                               const double wind_speed_kts,
                               double *headwind_kts,
                               double *crosswind_kts);

/**
 * @brief Compute elapsed flight time in milliseconds from distance (NM) and ground speed (knots).
 *
 * Completes the speed-distance-time trio alongside e6b_ground_speed() and e6b_distance().
 *
 * @param distance_in_nm      Distance in nautical miles (`>= 0.0`, must be finite).
 * @param ground_speed_in_kts Ground speed in knots (`> 0.0`, must be finite).
 * @return Flight time in milliseconds (`>= 0.0`), or `-1.0` on invalid input or overflow.
 */
double EXPORT e6b_flight_time(const double distance_in_nm,
                              const double ground_speed_in_kts);

/* =========================================================================
 * Group 3: VNAV, Turn Performance & Weight/Balance
 * ========================================================================= */

/**
 * @brief Compute Top of Descent (TOD) distance, required descent rate, and descent time.
 *
 * @param start_alt_m       Initial cruise altitude in metres (must be finite).
 * @param target_alt_m      Target level-off altitude in metres (`<= start_alt_m`).
 * @param gs_kts            Ground speed during descent in knots (`> 0.0`).
 * @param descent_angle_rad Descent path angle in radians (`(0.0, E6B_HALF_PI)`, e.g. `3.0 * E6B_RADIANS`).
 * @param dist_nm           Optional out-parameter receiving horizontal TOD distance in nautical miles.
 * @param vs_mps            Optional out-parameter receiving required vertical speed magnitude in m/s
 *                          (convert via `E6B_MPS_TO_FPM()` for ft/min).
 * @param time_ms           Optional out-parameter receiving descent duration in milliseconds.
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or all outputs are @c NULL.
 */
int EXPORT e6b_top_of_descent(const double start_alt_m,
                              const double target_alt_m,
                              const double gs_kts,
                              const double descent_angle_rad,
                              double *dist_nm,
                              double *vs_mps,
                              double *time_ms);

/**
 * @brief Convert a required climb gradient (%) and ground speed (knots) into rate of climb (m/s).
 *
 * @param gradient_pct Climb gradient in percent (`>= 0.0`; e.g. `3.3` for standard 3.3% SID gradient).
 * @param gs_kts       Ground speed in knots (`>= 0.0`).
 * @return Required rate of climb in m/s (`>= 0.0`; convert with `E6B_MPS_TO_FPM()`), or `-1.0` on error.
 */
double EXPORT e6b_climb_gradient_to_roc(const double gradient_pct,
                                        const double gs_kts);

/**
 * @brief Compute level coordinated turn radius (m), turn rate (rad/s), and load factor (G).
 *
 * @param tas_kts     True airspeed in knots (`> 0.0`).
 * @param bank_rad    Bank angle in radians (`(-E6B_HALF_PI, +E6B_HALF_PI)`; `+` right, `-` left).
 * @param radius_m    Optional out-parameter receiving turn radius in metres (`DBL_MAX` when `bank_rad == 0`).
 * @param rate_rad_s  Optional out-parameter receiving signed turn rate in rad/s (`0.0` when `bank_rad == 0`).
 * @param load_factor Optional out-parameter receiving load factor `1 / cos(bank_rad)` (`>= 1.0`).
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or all outputs are @c NULL.
 */
int EXPORT e6b_turn_performance(const double tas_kts,
                                const double bank_rad,
                                double *radius_m,
                                double *rate_rad_s,
                                double *load_factor);

/**
 * @brief Compute the bank angle in radians required for a 3 deg/s standard-rate turn.
 *
 * @param tas_kts True airspeed in knots (`>= 0.0`, must be finite).
 * @return Bank angle in radians `[0.0, E6B_HALF_PI)`, or @ref E6B_INVALID_ANGLE on invalid input.
 */
double EXPORT e6b_standard_rate_bank(const double tas_kts);

/**
 * @brief Compute total aircraft weight and Center of Gravity (CG) arm across stations.
 *
 * Evaluates `total_weight = sum(weights[i])` and `cg_arm = sum(weights[i] * arms[i]) / total_weight`.
 * Units are self-consistent (any consistent weight & arm units, e.g. lb/in or kg/m).
 *
 * @param weights      Array of station weights (`>= 0.0`, finite, length @p count).
 * @param arms         Array of station moment arms (finite, length @p count).
 * @param count        Number of loading stations (`> 0`).
 * @param total_weight Optional out-parameter receiving total weight.
 * @param cg_arm       Optional out-parameter receiving CG arm (requires `total_weight > 0`).
 * @return @c 1 (true) on success, or @c 0 (false) on invalid input, zero total weight, or overflow.
 */
int EXPORT e6b_weight_and_balance(const double *weights,
                                  const double *arms,
                                  const size_t count,
                                  double *total_weight,
                                  double *cg_arm);

/* =========================================================================
 * Group 4: RNAV Cross-Track, Great-Circle Intersection, ETP & PNR
 * ========================================================================= */

/**
 * @brief Compute signed Cross-Track Error (XTE) and Along-Track Distance (ATD) in metres.
 *
 * Measures the position `(cur_lat, cur_lon)` relative to the great-circle leg
 * from `(lat1, lon1)` to `(lat2, lon2)`:
 *  - Positive `xte_m` = right of desired track; negative `xte_m` = left of track.
 *  - Positive `atd_m` = distance ahead of origin along track; negative = behind origin.
 *
 * @param lat1    Leg origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1    Leg origin longitude in degrees (`[-180.0, 180.0]`).
 * @param lat2    Leg destination latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2    Leg destination longitude in degrees (`[-180.0, 180.0]`).
 * @param cur_lat Current aircraft latitude in degrees (`[-90.0, 90.0]`).
 * @param cur_lon Current aircraft longitude in degrees (`[-180.0, 180.0]`).
 * @param xte_m   Optional out-parameter receiving signed cross-track error in metres.
 * @param atd_m   Optional out-parameter receiving signed along-track distance in metres.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid/coincident leg endpoints or both outputs @c NULL.
 */
int EXPORT e6b_cross_track_error(const double lat1,
                                 const double lon1,
                                 const double lat2,
                                 const double lon2,
                                 const double cur_lat,
                                 const double cur_lon,
                                 double *xte_m,
                                 double *atd_m);

/**
 * @brief Compute the forward spherical intersection of two great-circle radials.
 *
 * Solves the two-radial / two-VOR fix via singularity-free 3D plane-normal
 * cross products on the unit sphere. Succeeds only when the intersection lies
 * forward (`(0, pi)`) along both radials.
 *
 * @param lat1     First origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon1     First origin longitude in degrees (`[-180.0, 180.0]`).
 * @param brg1_rad Initial true bearing from first origin, in radians.
 * @param lat2     Second origin latitude in degrees (`[-90.0, 90.0]`).
 * @param lon2     Second origin longitude in degrees (`[-180.0, 180.0]`).
 * @param brg2_rad Initial true bearing from second origin, in radians.
 * @param ilat     Optional out-parameter receiving intersection latitude in degrees.
 * @param ilon     Optional out-parameter receiving intersection longitude in degrees.
 * @return @c 1 (true) if a unique forward intersection exists, or @c 0 (false)
 *         if radials are parallel/coincident, diverge, or inputs are invalid.
 */
int EXPORT e6b_gc_intersection(const double lat1,
                               const double lon1,
                               const double brg1_rad,
                               const double lat2,
                               const double lon2,
                               const double brg2_rad,
                               double *ilat,
                               double *ilon);

/**
 * @brief Compute Equal Time Point (ETP / Critical Point) distance and outbound time.
 *
 * @param total_dist_nm Total leg distance between departure and alternate/destination in NM (`>= 0.0`).
 * @param gs_out_kts    Ground speed continuing onward in knots (`> 0.0`).
 * @param gs_back_kts   Ground speed returning to origin in knots (`> 0.0`).
 * @param etp_dist_nm   Optional out-parameter receiving distance from origin to ETP in NM.
 * @param etp_time_ms   Optional out-parameter receiving outbound time to ETP in milliseconds.
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or both outputs are @c NULL.
 */
int EXPORT e6b_equal_time_point(const double total_dist_nm,
                                const double gs_out_kts,
                                const double gs_back_kts,
                                double *etp_dist_nm,
                                double *etp_time_ms);

/**
 * @brief Compute Point of No Return (PNR / Point of Safe Return) distance and outbound time.
 *
 * @param endurance_ms Safe usable fuel endurance in milliseconds (`>= 0.0`).
 * @param gs_out_kts   Outbound ground speed in knots (`> 0.0`).
 * @param gs_home_kts  Homebound (return) ground speed in knots (`> 0.0`).
 * @param pnr_dist_nm  Optional out-parameter receiving distance from origin to PNR in NM.
 * @param pnr_time_ms  Optional out-parameter receiving outbound time to PNR in milliseconds.
 * @return @c 1 (true) on success, or @c 0 (false) if inputs are invalid or both outputs are @c NULL.
 */
int EXPORT e6b_point_of_no_return(const double endurance_ms,
                                  const double gs_out_kts,
                                  const double gs_home_kts,
                                  double *pnr_dist_nm,
                                  double *pnr_time_ms);

/* =========================================================================
 * Group 5: Radio Horizon, DME Slant Range & Sunrise / Sunset / Twilight
 * ========================================================================= */

/**
 * @brief Compute VHF/VOR/DME radio line-of-sight horizon range in metres (4/3 Earth refraction).
 *
 * @param tx_alt_m Transmitter height above terrain/MSL in metres (`>= 0.0`).
 * @param rx_alt_m Receiver (aircraft) height above terrain/MSL in metres (`>= 0.0`).
 * @return Radio horizon distance in metres (`>= 0.0`), or `-1.0` on invalid input.
 */
double EXPORT e6b_radio_horizon(const double tx_alt_m, const double rx_alt_m);

/**
 * @brief Convert DME slant range and altitude difference (metres) to horizontal ground distance (metres).
 *
 * Uses cancellation-free `sqrt((slant - |alt|) * (slant + |alt|))`.
 *
 * @param slant_dist_m Slant range in metres (`>= fabs(alt_diff_m)`).
 * @param alt_diff_m   Signed altitude difference between aircraft and station in metres.
 * @return Horizontal ground distance in metres (`>= 0.0`), or `-1.0` if invalid or `slant < |alt|`.
 */
double EXPORT e6b_slant_to_ground_dist(const double slant_dist_m,
                                       const double alt_diff_m);

/**
 * @brief Compute local sunrise, sunset, civil dawn, and civil dusk times (decimal hours).
 *
 * Uses standard NOAA/USNO solar declination, equation of time, solar zenith
 * `90.833 deg` (sunrise/sunset with refraction & semi-diameter), and `96.0 deg`
 * (civil twilight, 6 deg below horizon).
 *
 * Output values are local civil time in decimal hours `[0.0, 24.0)` (e.g., `6.5` = 06:30),
 * or `-1.0` if the specific event does not occur on that date (polar day/night).
 *
 * @param lat           Observer latitude in degrees (`[-90.0, 90.0]`).
 * @param lon           Observer longitude in degrees (`[-180.0, 180.0]`, East positive).
 * @param tzn           Local timezone offset from UTC in hours (`[-12, +14]`).
 * @param month         Calendar month (`1..12`).
 * @param day           Day of month (`1..31`).
 * @param sunrise_hr    Optional out-parameter receiving sunrise local hour `[0.0, 24.0)`.
 * @param sunset_hr     Optional out-parameter receiving sunset local hour `[0.0, 24.0)`.
 * @param civil_dawn_hr Optional out-parameter receiving civil dawn local hour `[0.0, 24.0)`.
 * @param civil_dusk_hr Optional out-parameter receiving civil dusk local hour `[0.0, 24.0)`.
 * @return @c 1 on normal sunrise/sunset, @c 2 for polar day (midnight sun),
 *         @c 0 for polar night (sun stays below horizon), or @c -1 on invalid input.
 */
int EXPORT e6b_sunrise_sunset(const double lat,
                              const double lon,
                              const int tzn,
                              const int month,
                              const int day,
                              double *sunrise_hr,
                              double *sunset_hr,
                              double *civil_dawn_hr,
                              double *civil_dusk_hr);

/* =========================================================================
 * Group 6: Step-Climb Flight Performance & Range Engine (3-multimap)
 * ========================================================================= */

/**
 * @defgroup e6b_perf E6B Step-Climb Flight Performance & Range Types
 * @brief Three-multimap (climb, step-climb cruise, descent) flight performance
 *        interpolation and mission range structures with Cost Index, reserve,
 *        and contingency fuel planning.
 * @{
 */

/** @brief Maximum number of cruise flight-level segments recorded in ::e6b_range_result. */
#define E6B_PERF_MAX_STEPS 16

/** @brief Default Boeing/Airbus Cost Index (`80.0`, Econ cruise baseline). */
#define E6B_DEFAULT_COST_INDEX 80.0

/** @brief Sentinel value telling e6b_perf_interpolate() / e6b_calc_flight_range() to use ::E6B_DEFAULT_COST_INDEX. */
#define E6B_COST_INDEX_DEFAULT (-1.0)

/**
 * @brief Multimap key identifying a flight level and its gross-weight ceiling.
 *
 * Keys are sorted ascending by @c flight_level (then @c weight_limit_kg) via
 * e6b_perf_key_cmp(). In the cruise table, a flight level becomes flyable once
 * the aircraft's current gross weight drops to or below @c weight_limit_kg
 * (set @c weight_limit_kg <= 0.0 for no weight ceiling, which is typical for
 * climb and descent tables).
 */
typedef struct e6b_perf_key {
    double flight_level;    /**< Flight level (e.g. `0.0`, `100.0`, `310.0`, `350.0`, `390.0`). */
    double weight_limit_kg; /**< Maximum gross weight (kg) allowed to climb/cruise at this FL (`<= 0.0` = uncapped). */
} e6b_perf_key;

/**
 * @brief Multimap value entry representing one performance data point at a flight level.
 *
 * Multiple ::e6b_perf_point entries are stored in the doubly-linked value list
 * under each ::e6b_perf_key (spanning heavy to light gross weights) for
 * piecewise-linear interpolation. Used uniformly across the climb, cruise, and
 * descent multimaps.
 */
typedef struct e6b_perf_point {
    double gross_weight_kg; /**< Aircraft gross weight (kg) for this table entry (`> 0.0`). */
    double mach;            /**< Reference Mach number for this entry (`<= 0.0` = use aircraft cruise Mach). */
    double tas_kts;         /**< True airspeed in knots (`<= 0.0` = auto-compute from Mach & ISA+dev). */
    double fuel_flow_kgh;   /**< Total fuel flow in kg/hour (`> 0.0`). */
    double gs_kts;          /**< Optional ground speed in knots (`<= 0.0` = auto-compute `tas_kts + wind`). */
    double vs_fpm;          /**< Vertical speed in ft/min (`> 0` climb, `< 0` or magnitude for descent, `0` cruise). */
    double isa_dev_c;       /**< ISA temperature deviation (deg C) at which this entry was tabulated (`0.0` = ISA). */
} e6b_perf_point;

/**
 * @brief Aircraft weight limits, fuel policy (reserve & contingency), Cost Index,
 *        and operating parameters.
 *
 * Call e6b_aircraft_init() to initialize sensible defaults (`cost_index = 80.0`,
 * `contingency_pct = 5.0`), or zero-initialize and populate desired fields
 * (note: `cost_index = 0.0` selects Maximum Range Cruise; pass
 * @ref E6B_COST_INDEX_DEFAULT (`-1.0`) or `80.0` for the default Cost Index).
 */
typedef struct e6b_aircraft {
    char   icao_type[16];       /**< ICAO aircraft type code (e.g. `"B77W"`). */
    double empty_weight_kg;     /**< Operating Empty Weight (OEW) in kg (`> 0.0`). */
    double max_tow_kg;          /**< Maximum Takeoff Weight (MTOW) in kg (`>= empty_weight_kg`). */
    double max_zfw_kg;          /**< Maximum Zero Fuel Weight (MZFW) in kg (`<= 0.0` = uncapped). */
    double max_fuel_kg;         /**< Maximum usable fuel capacity in kg (`> 0.0`). */
    double max_payload_kg;      /**< Maximum structural payload in kg (`>= 0.0`). */
    double payload_kg;          /**< Mission payload in kg (`[0.0, max_payload_kg]`). */
    double fuel_kg;             /**< Loaded usable fuel in kg (`0.0` = auto-load up to `min(max_fuel_kg, MTOW - ZFW)`). */
    double reserve_fuel_kg;     /**< Final reserve + alternate + holding fuel not burned on nominal flight (kg, `>= 0.0`). */
    double contingency_pct;     /**< Contingency fuel percentage of trip fuel (e.g. `5.0` for ICAO 5%, `0.0` = none). */
    double contingency_fuel_kg; /**< Minimum/fixed contingency fuel floor in kg (`>= 0.0`; effective = `max(fixed, pct)`). */
    double cruise_mach;         /**< Baseline cruise Mach at @ref E6B_DEFAULT_COST_INDEX (`> 0.0`, e.g. `0.84` for B77W). */
    double max_mach;            /**< Optional MMO Mach ceiling (`<= 0.0` = uncapped, e.g. `0.89` for B77W). */
    double cost_index;          /**< FMS Cost Index (`0.0` = MRC, `80.0` = default Econ baseline, `< 0.0` = use `80.0`). */
    double dep_elev_m;          /**< Departure airfield elevation in metres (`>= -500.0`, default `0.0`). */
    double dest_elev_m;         /**< Destination airfield elevation in metres (`>= -500.0`, default `0.0`). */
    double step_climb_fuel_kg;  /**< Fallback step-climb fuel penalty in kg when @p climb_table is @c NULL (`>= 0.0`). */
    double step_climb_dist_m;   /**< Fallback step-climb horizontal distance in metres when @p climb_table is @c NULL (`>= 0.0`). */
    double wind_component_kts;  /**< Average enroute wind component in knots (`+` tailwind, `-` headwind). */
    double isa_dev_c;           /**< Average enroute ISA temperature deviation in deg C (`0.0` = ISA). */
} e6b_aircraft;

/**
 * @brief Per-flight-level cruise segment summary produced by e6b_calc_flight_range().
 */
typedef struct e6b_perf_step {
    double flight_level;     /**< Cruise flight level flown in this segment. */
    double start_weight_kg;  /**< Gross weight at start of this cruise segment (kg). */
    double end_weight_kg;    /**< Gross weight at end of this cruise segment (kg). */
    double fuel_burned_kg;   /**< Cruise fuel burned during this segment (kg). */
    double avg_tas_kts;      /**< Time-weighted average TAS in this segment (knots). */
    double avg_gs_kts;       /**< Average ground speed in this segment (knots). */
    double avg_ff_kgh;       /**< Average fuel flow in this segment (kg/hour). */
    double distance_m;       /**< Ground distance covered during this segment (metres). */
    double time_ms;          /**< Duration of this segment (milliseconds). */
} e6b_perf_step;

/**
 * @brief Complete 3-phase (climb, step-climb cruise, descent) range calculation result.
 */
typedef struct e6b_range_result {
    double        total_range_m;              /**< Total mission range in metres (climb + cruise + step climbs + descent). */
    double        total_time_ms;              /**< Total airborne flight time in milliseconds. */
    double        takeoff_weight_kg;          /**< Effective takeoff gross weight (kg). */
    double        landing_weight_kg;          /**< Planned landing gross weight (`ZFW + reserve + contingency`, kg). */
    double        loaded_fuel_kg;             /**< Total usable fuel loaded at takeoff (kg). */
    double        reserve_fuel_kg;            /**< Protected reserve + alternate fuel remaining at landing (kg). */
    double        contingency_fuel_kg;        /**< Protected contingency fuel remaining at nominal landing (kg). */
    double        usable_fuel_kg;             /**< Total trip fuel burned (climb + cruise + step climbs + descent, kg). */
    double        effective_cost_index;       /**< Effective Cost Index applied (default `80.0` if input `< 0`). */
    double        effective_mach;             /**< Effective CI-adjusted cruise Mach number. */
    double        climb_dist_m;               /**< Initial climb ground distance in metres. */
    double        climb_fuel_kg;              /**< Initial climb fuel burned in kg. */
    double        climb_time_ms;              /**< Initial climb duration in milliseconds. */
    double        cruise_dist_m;              /**< Level cruise ground distance across all FL steps in metres. */
    double        cruise_fuel_kg;             /**< Level cruise fuel burned across all FL steps in kg. */
    double        cruise_time_ms;             /**< Level cruise duration across all FL steps in milliseconds. */
    int           step_climb_count;           /**< Number of enroute step climbs performed. */
    double        step_climb_dist_m;          /**< Total ground distance covered during step climbs in metres. */
    double        step_climb_fuel_kg;         /**< Total fuel burned during step climbs in kg. */
    double        step_climb_time_ms;         /**< Total time spent in step climbs in milliseconds. */
    double        descent_dist_m;             /**< Descent ground distance in metres. */
    double        descent_fuel_kg;            /**< Descent fuel burned in kg. */
    double        descent_time_ms;            /**< Descent duration in milliseconds. */
    double        avg_tas_kts;                /**< Overall time-weighted average TAS across full flight (knots). */
    double        avg_gs_kts;                 /**< Overall average ground speed across full flight (knots). */
    double        avg_ff_kgh;                 /**< Overall average fuel flow across full flight (kg/hour). */
    int           step_count;                 /**< Number of cruise flight-level segments in @c steps. */
    e6b_perf_step steps[E6B_PERF_MAX_STEPS];  /**< Detailed per-FL cruise step breakdown. */
} e6b_range_result;

/** @} */

/**
 * @brief Initialize an ::e6b_aircraft structure with standard operational defaults.
 *
 * Zeroes the structure and sets `cost_index = E6B_DEFAULT_COST_INDEX` (`80.0`)
 * and `contingency_pct = 5.0` (standard ICAO 5% contingency fuel).
 *
 * @param aircraft Pointer to ::e6b_aircraft to initialize (no-op if @c NULL).
 */
void EXPORT e6b_aircraft_init(e6b_aircraft *aircraft);

/**
 * @brief Compute effective cruise Mach and fuel-flow scaling factor for a Cost Index.
 *
 * Anchored at @ref E6B_DEFAULT_COST_INDEX (`80.0`, where `eff_mach == base_mach`
 * and `ff_scale == 1.0`). Lower values down to `0.0` (Maximum Range Cruise, MRC)
 * reduce cruise Mach and fuel flow for maximum specific range; higher values
 * increase cruise Mach (clamped to @p max_mach when `> 0.0`) at a nonlinearly
 * rising transonic drag fuel-flow penalty.
 *
 * @param cost_index FMS Cost Index (`0.0` = MRC, `< 0.0` = use default `80.0`).
 * @param base_mach  Baseline cruise Mach at CI 80 (`> 0.0`).
 * @param max_mach   Optional MMO ceiling (`<= 0.0` = uncapped).
 * @param eff_mach   Optional out-parameter receiving CI-adjusted cruise Mach.
 * @param ff_scale   Optional out-parameter receiving fuel-flow multiplier (`1.0` at CI 80).
 * @return @c 1 (true) on success, or @c 0 (false) on invalid inputs or both outputs @c NULL.
 */
int EXPORT e6b_perf_cost_index_adjust(const double cost_index,
                                      const double base_mach,
                                      const double max_mach,
                                      double *eff_mach,
                                      double *ff_scale);

/**
 * @brief Three-way ::multimap key comparator for ::e6b_perf_key structures.
 *
 * Orders keys ascending by @c flight_level, tie-breaking by @c weight_limit_kg.
 * Compatible with mmap_init().
 *
 * @param a        First ::e6b_perf_key pointer.
 * @param b        Second ::e6b_perf_key pointer.
 * @param user_ctx Unused caller context pointer.
 * @return `-1` if @p a < @p b, `0` if equal, `+1` if @p a > @p b.
 */
int EXPORT e6b_perf_key_cmp(const void *a, const void *b, void *user_ctx);

/**
 * @brief Allocate an empty performance table ::multimap configured with e6b_perf_key_cmp().
 *
 * Use to create any of the three performance tables (climb, cruise, or descent).
 * Release each table with mmap_kill().
 *
 * @return Newly initialized ::multimap pointer, or @c NULL on out-of-memory.
 */
multimap EXPORT *e6b_perf_table_create(void);

/**
 * @brief Validate and insert a copied `(key, point)` entry into a performance ::multimap.
 *
 * @param table Target ::multimap created via e6b_perf_table_create() or mmap_init().
 * @param key   Flight-level / weight-limit key (must have `flight_level >= 0.0`).
 * @param point Performance data point (must have `gross_weight_kg > 0` and `fuel_flow_kgh > 0`).
 * @return @c 1 (true) on success, or @c 0 (false) on invalid arguments or OOM.
 */
int EXPORT e6b_perf_table_add(multimap *table,
                              const e6b_perf_key *key,
                              const e6b_perf_point *point);

/**
 * @brief Interpolate TAS, ground speed, fuel flow, and vertical speed at a given
 *        flight level, gross weight, and Cost Index.
 *
 * Performs linear interpolation along each flight level's ::e6b_perf_point value
 * list by @p gross_weight_kg, and bilinear interpolation across bracketing
 * flight levels if @p flight_level falls between two tabulated keys. Applies
 * Cost Index adjustments via e6b_perf_cost_index_adjust(), computes TAS via
 * e6b_tas_from_mach_oat() when tabulated `tas_kts <= 0.0`, computes GS as
 * `tas_kts + wind_component_kts` when tabulated `gs_kts <= 0.0`, and applies
 * a `+0.3% / deg C` ISA deviation fuel-flow sensitivity adjustment.
 *
 * @param table              Performance ::multimap (climb, cruise, or descent).
 * @param flight_level       Target flight level (`>= 0.0`, e.g. `350.0`).
 * @param gross_weight_kg    Instantaneous aircraft gross weight in kg (`> 0.0`).
 * @param cruise_mach        Fallback Mach number (`> 0.0`) when entry `mach`/`tas_kts` is `0`.
 * @param cost_index         Cost Index (`0.0` = MRC, `80.0` = baseline, `< 0.0` = default `80.0`).
 * @param wind_component_kts Enroute wind component in knots (`+` tailwind, `-` headwind).
 * @param isa_dev_c          Enroute ISA temperature deviation in deg C (`0.0` = ISA).
 * @param tas_kts            Optional out-parameter receiving interpolated TAS (knots).
 * @param gs_kts             Optional out-parameter receiving interpolated ground speed (knots).
 * @param fuel_flow_kgh      Optional out-parameter receiving interpolated fuel flow (kg/hour).
 * @param vs_fpm             Optional out-parameter receiving interpolated vertical speed (ft/min).
 * @return @c 1 (true) on success, or @c 0 (false) if the table is empty or inputs are invalid.
 */
int EXPORT e6b_perf_interpolate(const multimap *table,
                                const double flight_level,
                                const double gross_weight_kg,
                                const double cruise_mach,
                                const double cost_index,
                                const double wind_component_kts,
                                const double isa_dev_c,
                                double *tas_kts,
                                double *gs_kts,
                                double *fuel_flow_kgh,
                                double *vs_fpm);

/**
 * @brief Calculate full 3-phase mission range in metres using climb, step-climb
 *        cruise, and descent multimaps with Cost Index, reserve, and contingency fuel.
 *
 * Fuel allocation reserves @c reserve_fuel_kg plus contingency fuel
 * (`max(contingency_fuel_kg, contingency_pct% of trip fuel)`), ensuring the
 * aircraft lands at `ZFW + reserve_fuel_kg + contingency_fuel_kg` with protected
 * fuel untouched:
 * 1. **Initial Climb** (when @p climb_table is non-NULL): integrates altitude
 *    slices (`<= 1,000 ft`) from `dep_elev_m` up to the initial flyable cruise FL.
 * 2. **Step-Climb Cruise** (required @p cruise_table): integrates cruise fuel
 *    burn in `<= 500 kg` midpoint slices with Cost Index adjustment. Whenever
 *    weight drops to a higher FL's `weight_limit_kg`, performs a step climb
 *    (integrated through @p climb_table when provided, or falling back to
 *    `step_climb_fuel_kg` / `step_climb_dist_m`). Stops at Top of Descent (TOD)
 *    with exact fuel remaining for descent.
 * 3. **Descent** (when @p descent_table is non-NULL): integrates downward in
 *    `<= 1,000 ft` slices from final cruise FL to `dest_elev_m`.
 *
 * @param aircraft      Aircraft weight limits, reserve/contingency fuel, Cost Index, and wind/ISA.
 * @param climb_table   Optional climb performance ::multimap (used for initial climb and step climbs; may be @c NULL).
 * @param cruise_table  Required cruise performance ::multimap (with FL weight limits for step climbs).
 * @param descent_table Optional descent performance ::multimap (may be @c NULL).
 * @param out_result    Optional out-parameter receiving full 3-phase breakdown, fuel budget,
 *                      and per-FL step-climb metrics (may be @c NULL).
 * @return Total mission range in **metres** (`>= 0.0`; convert via `E6B_M_TO_NM()`),
 *         or `-1.0` if inputs are invalid, weight limits are exceeded, or ground speed <= 0.
 */
double EXPORT e6b_calc_flight_range(const e6b_aircraft *aircraft,
                                    const multimap *climb_table,
                                    const multimap *cruise_table,
                                    const multimap *descent_table,
                                    e6b_range_result *out_result);

/* =========================================================================
 * Group 7: World Magnetic Model (WMM2005 / WMM2020 / WMM2025) MagVar
 * ========================================================================= */

/**
 * @defgroup e6b_wmm E6B World Magnetic Model (WMM2005 / WMM2020 / WMM2025) Types
 * @brief Reentrant, zero-global-state degree-12 spherical harmonic geomagnetic
 *        variation (declination) and dip (inclination) dataset selectors and
 *        output structures supporting NOAA/BGS WMM2005, WMM2020, and WMM2025.
 * @{
 */

/**
 * @brief Selectable World Magnetic Model (WMM) epoch dataset.
 */
typedef enum e6b_wmm_model {
    E6B_WMM_AUTO = 0, /**< Auto-select closest built-in epoch (`WMM2005` < 2012.5, `WMM2020` < 2025.0, `WMM2025` >= 2025.0). */
    E6B_WMM_2005 = 1, /**< NOAA/BGS World Magnetic Model 2005 (epoch `2005.0`, valid 2005–2010). */
    E6B_WMM_2020 = 2, /**< NOAA/BGS World Magnetic Model 2020 (epoch `2020.0`, valid 2020–2025). */
    E6B_WMM_2025 = 3  /**< NOAA/BGS World Magnetic Model 2025 (epoch `2025.0`, valid 2025–2030). */
} e6b_wmm_model;

/**
 * @brief Reentrant output structure populated by e6b_calc_magvar() and variants.
 *
 * Aviation sign convention for @c magvar_rad: **West = `+` (positive), East = `-` (negative)**
 * ("East is least, West is best": `mag_hdg = true_hdg + magvar_rad`), matching
 * e6b_magnetic_and_compass_heading() and e6b_tas_to_gs().
 */
typedef struct e6b_magvar_result {
    double        magvar_rad;    /**< Magnetic variation in **radians** (**West = `+`, East = `-`**). */
    double        mag_dip_rad;   /**< Magnetic dip / inclination in **radians** (`+` downward). */
    double        field[6];      /**< Field components in nT: `[0]=B_r, [1]=B_theta, [2]=B_phi, [3]=X (N), [4]=Y (E), [5]=Z (Down)`. */
    double        horizontal_nt; /**< Horizontal magnetic field intensity `H = sqrt(X^2 + Y^2)` in nT. */
    double        total_nt;      /**< Total magnetic field intensity `F = sqrt(H^2 + Z^2)` in nT. */
    double        decimal_year;  /**< Decimal year evaluated (e.g. `2025.0`, `2026.96`). */
    e6b_wmm_model model_used;    /**< Concrete built-in WMM model applied. */
} e6b_magvar_result;

/** @} */

/**
 * @brief Convert a calendar date `(year, month, day)` to an astronomical Julian Day Number.
 *
 * Accepts either a full 4-digit year (`1900..2199`) or a 2-digit year (`0..99`,
 * mapped `0..49 -> 2000..2049` and `50..99 -> 1950..1999`).
 *
 * @param year  Calendar year (`0..99` or `1900..2199`).
 * @param month Calendar month (`1..12`).
 * @param day   Day of month (`1..31`).
 * @return Julian Day Number (`> 0`), or `0UL` if the date is invalid.
 */
unsigned long EXPORT e6b_ymd_to_julian_day(const int year,
                                           const int month,
                                           const int day);

/**
 * @brief Compute magnetic variation (radians, West `+` / East `-`), dip, and
 *        geomagnetic field vector for a decimal year using the selected WMM model.
 *
 * Fully reentrant with no mutable global state. Performs WGS-84 geodetic-to-geocentric
 * coordinate transformation and degree-12 Schmidt semi-normalized spherical harmonic
 * synthesis with linear secular variation.
 *
 * @param lat_deg      Geodetic latitude in decimal degrees (`[-90.0, 90.0]`, North positive).
 * @param lon_deg      Geodetic longitude in decimal degrees (`[-180.0, 360.0]`, East positive).
 * @param alt_m        Height above the WGS-84 ellipsoid in **metres** (`[-10000.0, 1000000.0]`).
 * @param decimal_year Decimal year (e.g. `2025.0`, `2027.5`, must be finite in `[1900.0, 2200.0]`).
 * @param model        WMM dataset selector (@ref E6B_WMM_AUTO, @ref E6B_WMM_2005, @ref E6B_WMM_2020, @ref E6B_WMM_2025).
 * @param out_result   Required output structure receiving magvar (radians, West `+` / East `-`), dip, and field vector.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid arguments.
 */
int EXPORT e6b_calc_magvar(const double lat_deg,
                           const double lon_deg,
                           const double alt_m,
                           const double decimal_year,
                           const e6b_wmm_model model,
                           e6b_magvar_result *out_result);

/**
 * @brief Compute magnetic variation, dip, and field vector for a calendar date `(year, month, day)`.
 *
 * Converts `(year, month, day)` to exact decimal year (`year + day_of_year / days_in_year`)
 * and calls e6b_calc_magvar(). Output @c out_result->magvar_rad is in **radians**
 * with **West = `+`, East = `-`**.
 *
 * @param lat_deg    Geodetic latitude in degrees (`[-90.0, 90.0]`).
 * @param lon_deg    Geodetic longitude in degrees (`[-180.0, 360.0]`).
 * @param alt_m      Altitude above WGS-84 ellipsoid in metres.
 * @param year       Calendar year (`0..99` or `1900..2199`).
 * @param month      Calendar month (`1..12`).
 * @param day        Day of month (`1..31`).
 * @param model      WMM dataset selector (@ref e6b_wmm_model).
 * @param out_result Required output structure receiving results.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid arguments.
 */
int EXPORT e6b_calc_magvar_ymd(const double lat_deg,
                               const double lon_deg,
                               const double alt_m,
                               const int year,
                               const int month,
                               const int day,
                               const e6b_wmm_model model,
                               e6b_magvar_result *out_result);

/**
 * @brief Compute magnetic variation, dip, and field vector from a Julian Day Number.
 *
 * Reentrant C counterpart to `TMagVar.Update(lon, lat, alt_m, jd)`. Output
 * @c out_result->magvar_rad is in **radians** with **West = `+`, East = `-`**.
 *
 * @param lat_deg    Geodetic latitude in degrees (`[-90.0, 90.0]`).
 * @param lon_deg    Geodetic longitude in degrees (`[-180.0, 360.0]`).
 * @param alt_m      Altitude above WGS-84 ellipsoid in metres.
 * @param julian_day Julian Day Number (e.g. from e6b_ymd_to_julian_day()).
 * @param model      WMM dataset selector (@ref e6b_wmm_model).
 * @param out_result Required output structure receiving results.
 * @return @c 1 (true) on success, or @c 0 (false) on invalid arguments.
 */
int EXPORT e6b_calc_magvar_jd(const double lat_deg,
                              const double lon_deg,
                              const double alt_m,
                              const unsigned long julian_day,
                              const e6b_wmm_model model,
                              e6b_magvar_result *out_result);

/**
 * @brief Return magnetic variation in **radians** (**West = `+`, East = `-`**) for a calendar date.
 *
 * Convenience wrapper around e6b_calc_magvar_ymd().
 *
 * @param lat_deg Geodetic latitude in degrees (`[-90.0, 90.0]`).
 * @param lon_deg Geodetic longitude in degrees (`[-180.0, 360.0]`).
 * @param alt_m   Altitude above WGS-84 ellipsoid in metres.
 * @param year    Calendar year (`0..99` or `1900..2199`).
 * @param month   Calendar month (`1..12`).
 * @param day     Day of month (`1..31`).
 * @param model   WMM dataset selector (@ref e6b_wmm_model).
 * @return Magnetic variation in radians (**West = `+`, East = `-`**),
 *         or @ref E6B_INVALID_ANGLE on invalid input.
 */
double EXPORT e6b_get_magvar(const double lat_deg,
                             const double lon_deg,
                             const double alt_m,
                             const int year,
                             const int month,
                             const int day,
                             const e6b_wmm_model model);

/**
 * @brief Return magnetic variation in **radians** (**West = `+`, East = `-`**) for the current UTC date.
 *
 * Reentrant C counterpart to `TMagVar.Get(lat, lon, alt)`.
 *
 * @param lat_deg Geodetic latitude in degrees (`[-90.0, 90.0]`).
 * @param lon_deg Geodetic longitude in degrees (`[-180.0, 360.0]`).
 * @param alt_m   Altitude above WGS-84 ellipsoid in metres.
 * @param model   WMM dataset selector (@ref e6b_wmm_model, e.g. @ref E6B_WMM_AUTO or @ref E6B_WMM_2025).
 * @return Magnetic variation in radians (**West = `+`, East = `-`**),
 *         or @ref E6B_INVALID_ANGLE on invalid input.
 */
double EXPORT e6b_get_magvar_now(const double lat_deg,
                                 const double lon_deg,
                                 const double alt_m,
                                 const e6b_wmm_model model);
#ifdef __cplusplus
}
#endif

/**
 * @example teste6b.c
 * Standalone test suite and CLI conversion-macro verifier for the @c e6b module.
 */
#endif /* E6B_H */