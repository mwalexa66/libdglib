{******************************************************************************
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
 ******************************************************************************}

{**
 * Standalone native Delphi / Free Pascal translation of the libdglib E6B
 * aviation flight computer module (zero DLL / external library dependencies).
 *
 * All routines and unit conversion helpers are exposed as class methods on TE6B:
 *  - All 280+ exact ICAO/SI unit conversion helpers (inline class functions)
 *  - Core E6B speed/distance/time/fuel/heading/TAS/IAS/dewpoint/RH/wind solvers
 *  - Elapsed-time Gregorian calendar & clock decomposition
 *  - Zero-dependency METAR / SPECI / TAF decoder
 *  - Geodesy, 3D Cartesian/spherical/polar transforms, solar azimuth/elevation
 *  - Compressible Mach / IAS / TAS / pressure correction solvers
 *  - Group 1: ICAO Doc 7488 ISA atmosphere, PA, DA, true alt, TAT/SAT, QFE/QNH
 *  - Group 2: Runway wind components & flight time
 *  - Group 3: VNAV TOD, climb gradient, coordinated turns, weight & balance
 *  - Group 4: RNAV XTE/ATD, 2-radial GC intersection, ETP & PNR
 *  - Group 5: Radio horizon, DME slant range, NOAA sunrise/sunset/twilight
 *  - Group 6: 3-table (climb/cruise/descent) step-climb flight performance engine
 *             with Cost Index, reserve, and contingency fuel planning
 *  - Group 7: Reentrant World Magnetic Model (WMM2005 / WMM2020 / WMM2025)
 *
 * Units convention:
 *  - Latitudes & longitudes: decimal degrees (N+, E+)
 *  - All other angles (bearings, headings, WCA, magvar, dip, sun): radians
 *  - Magnetic variation: West = + (positive), East = - (negative)
 *  - Altitudes, distances & performance ranges: metres (except NM-specific E6B)
 *  - Temperatures: degrees Celsius; Pressures: hPa; Airspeeds/winds: knots
 *}
unit dg.math.e6b;

{$IFDEF FPC}
  {$MODE OBJFPC}{$H+}
{$ENDIF}
{$POINTERMATH OFF}

interface

uses
  SysUtils, Math, DateUtils;

const
  { Mathematical & time constants }
  E6B_DBL_MAX           = 1.7976931348623157e+308;
  E6B_PI                = 3.1415926535897932384626433832795;
  E6B_HALF_PI           = 1.5707963267948966192313216916398;
  E6B_TWO_PI            = 6.2831853071795864769252867665590;
  E6B_RADIANS           = 0.017453292519943295769236907684886;
  E6B_DEGREES           = 57.295779513082320876798154814105;

  E6B_MS_PER_SECOND     = 1000.0;
  E6B_MS_PER_MINUTE     = 60000.0;
  E6B_MS_PER_HOUR       = 3600000.0;
  E6B_MS_PER_DAY        = 86400000.0;

  E6B_INVALID_TEMP      = -E6B_DBL_MAX;
  E6B_INVALID_ANGLE     = -E6B_DBL_MAX;
  E6B_INVALID_ALT       = -E6B_DBL_MAX;

  { Temperature constants }
  E6B_KELVIN_OFFSET     = 273.15;
  E6B_RANKINE_OFFSET    = 459.67;
  E6B_RANKINE_FREEZE    = 491.67;

  { Distance base constants (exact ICAO & 1959 International Yard/Pound) }
  E6B_M_PER_NM          = 1852.0;
  E6B_MM_PER_NM         = 1852000.0;
  E6B_M_PER_SM          = 1609.344;
  E6B_M_PER_KM          = 1000.0;
  E6B_M_PER_YD          = 0.9144;
  E6B_M_PER_FT          = 0.3048;
  E6B_M_PER_IN          = 0.0254;
  E6B_FT_PER_SM         = 5280.0;
  E6B_YD_PER_SM         = 1760.0;
  E6B_IN_PER_SM         = 63360.0;
  E6B_FT_PER_YD         = 3.0;
  E6B_IN_PER_YD         = 36.0;
  E6B_IN_PER_FT         = 12.0;
  E6B_FT_PER_FL         = 100.0;
  E6B_M_PER_FL          = 30.48;

  { Geodesy constants }
  E6B_EARTH_CIRCUMFERENCE = 40007000.0;
  E6B_DEGTOMETRES         = 10001750.0 / 90.0;
  E6B_EARTH_RADIUS        = 0.5 * E6B_EARTH_CIRCUMFERENCE / E6B_PI;

  { Area base constants }
  E6B_SQM_PER_SQMI      = 2589988.110336;
  E6B_SQM_PER_ACRE      = 4046.8564224;
  E6B_SQM_PER_SQFT      = 0.09290304;
  E6B_SQM_PER_SQIN      = 0.00064516;
  E6B_SQM_PER_SQKM      = 1000000.0;
  E6B_SQM_PER_HA        = 10000.0;
  E6B_SQCM_PER_SQM      = 10000.0;
  E6B_SQMM_PER_SQM      = 1000000.0;
  E6B_ACRE_PER_SQMI     = 640.0;
  E6B_SQFT_PER_SQMI     = 27878400.0;
  E6B_SQIN_PER_SQMI     = 4014489600.0;
  E6B_SQFT_PER_ACRE     = 43560.0;
  E6B_SQIN_PER_ACRE     = 6272640.0;
  E6B_SQIN_PER_SQFT     = 144.0;

  { Fuel density & mass constants }
  E6B_FUEL_DENSITY_AVGAS = 6.0;
  E6B_FUEL_DENSITY_JETA1 = 6.7;
  E6B_FUEL_DENSITY_JETB  = 6.5;
  E6B_KG_PER_LB          = 0.45359237;
  E6B_KG_PER_MT          = 1000.0;

  { Pressure base constants }
  E6B_PA_PER_HPA        = 100.0;
  E6B_PA_PER_ATM        = 101325.0;
  E6B_PA_PER_MMHG       = 133.322387415;
  E6B_PA_PER_INHG       = 3386.388640341;
  E6B_PA_PER_PSI        = 6894.7572931683613367;
  E6B_MMHG_PER_INHG     = 25.4;

  { Volume base constants }
  E6B_ML_PER_L          = 1000.0;
  E6B_L_PER_USGAL       = 3.785411784;
  E6B_L_PER_IMPGAL      = 4.54609;
  E6B_L_PER_USQT        = 0.946352946;
  E6B_L_PER_IMPQT       = 1.1365225;
  E6B_QT_PER_GAL        = 4.0;

  { Speed base constants }
  E6B_MPS_PER_KTS       = 1852.0 / 3600.0;
  E6B_MPS_PER_MPH       = 1609.344 / 3600.0;
  E6B_MPS_PER_KMH       = 1000.0 / 3600.0;
  E6B_MPS_PER_FPM       = 0.3048 / 60.0;

  { METAR / TAF & Flight Performance limits }
  E6B_METAR_MAX_CLOUDS    = 8;
  E6B_METAR_MAX_CHANGES   = 16;
  E6B_PERF_MAX_STEPS      = 16;
  E6B_DEFAULT_COST_INDEX  = 80.0;
  E6B_COST_INDEX_DEFAULT  = -1.0;

type
  { =========================================================================
    METAR / SPECI / TAF Types
    ========================================================================= }
  TE6BMetarReportType = (
    rtUnknown = 0,
    rtMetar   = 1,
    rtSpeci   = 2,
    rtTaf     = 3
  );

  TE6BCloudCover = (
    ccNone = 0,
    ccSkc  = 1,
    ccFew  = 2,
    ccSct  = 3,
    ccBkn  = 4,
    ccOvc  = 5,
    ccVv   = 6
  );

  TE6BCloudLayer = record
    Cover: TE6BCloudCover;
    HeightFt: Double;
    IsCb: Boolean;
    IsTcu: Boolean;
  end;

  TE6BMetarChange = record
    ChangeType: string;
    Period: string;
    HasWind: Boolean;
    WindVariable: Boolean;
    WindDirRad: Double;
    WindSpeedKts: Double;
    WindGustKts: Double;
    HasVisibility: Boolean;
    VisibilityM: Double;
    Cavok: Boolean;
    HasCeiling: Boolean;
    CeilingFt: Double;
    LowestCloudFt: Double;
    CloudCount: Integer;
    Clouds: array[0..E6B_METAR_MAX_CLOUDS - 1] of TE6BCloudLayer;
  end;

  TE6BMetar = record
    ReportType: TE6BMetarReportType;
    Station: string;
    IssueTime: string;
    ValidPeriod: string;
    IsAuto: Boolean;
    IsAmended: Boolean;
    IsCorrected: Boolean;
    Cavok: Boolean;

    HasWind: Boolean;
    WindVariable: Boolean;
    WindDirRad: Double;
    WindSpeedKts: Double;
    WindGustKts: Double;
    HasWindVarSector: Boolean;
    WindVarFromRad: Double;
    WindVarToRad: Double;

    HasVisibility: Boolean;
    VisibilityM: Double;

    HasCeiling: Boolean;
    CeilingFt: Double;
    LowestCloudFt: Double;
    CloudCount: Integer;
    Clouds: array[0..E6B_METAR_MAX_CLOUDS - 1] of TE6BCloudLayer;

    HasTemperature: Boolean;
    TemperatureC: Double;
    HasDewpoint: Boolean;
    DewpointC: Double;

    HasAltimeter: Boolean;
    AltimeterHpa: Double;

    ChangeCount: Integer;
    Changes: array[0..E6B_METAR_MAX_CHANGES - 1] of TE6BMetarChange;
  end;

  { =========================================================================
    Group 6: Step-Climb Flight Performance Engine Types (Native Pascal)
    ========================================================================= }
  TE6BPerfKey = record
    FlightLevel: Double;
    WeightLimitKg: Double;
  end;

  TE6BPerfPoint = record
    GrossWeightKg: Double;
    Mach: Double;
    TasKts: Double;
    FuelFlowKgh: Double;
    GsKts: Double;
    VsFpm: Double;
    IsaDevC: Double;
  end;

  TE6BPerfPointArray = array of TE6BPerfPoint;

  TE6BPerfBucket = record
    Key: TE6BPerfKey;
    Points: TE6BPerfPointArray;
  end;

  { Native sorted multimap equivalent (managed dynamic arrays, zero manual free) }
  TE6BPerfTable = record
    Buckets: array of TE6BPerfBucket;
  end;

  TE6BAircraft = record
    IcaoType: string;
    EmptyWeightKg: Double;
    MaxTowKg: Double;
    MaxZfwKg: Double;
    MaxFuelKg: Double;
    MaxPayloadKg: Double;
    PayloadKg: Double;
    FuelKg: Double;
    ReserveFuelKg: Double;
    ContingencyPct: Double;
    ContingencyFuelKg: Double;
    CruiseMach: Double;
    MaxMach: Double;
    CostIndex: Double;
    DepElevM: Double;
    DestElevM: Double;
    StepClimbFuelKg: Double;
    StepClimbDistM: Double;
    WindComponentKts: Double;
    IsaDevC: Double;
  end;

  TE6BPerfStep = record
    FlightLevel: Double;
    StartWeightKg: Double;
    EndWeightKg: Double;
    FuelBurnedKg: Double;
    AvgTasKts: Double;
    AvgGsKts: Double;
    AvgFfKgh: Double;
    DistanceM: Double;
    TimeMs: Double;
  end;

  TE6BRangeResult = record
    TotalRangeM: Double;
    TotalTimeMs: Double;
    TakeoffWeightKg: Double;
    LandingWeightKg: Double;
    LoadedFuelKg: Double;
    ReserveFuelKg: Double;
    ContingencyFuelKg: Double;
    UsableFuelKg: Double;
    EffectiveCostIndex: Double;
    EffectiveMach: Double;
    ClimbDistM: Double;
    ClimbFuelKg: Double;
    ClimbTimeMs: Double;
    CruiseDistM: Double;
    CruiseFuelKg: Double;
    CruiseTimeMs: Double;
    StepClimbCount: Integer;
    StepClimbDistM: Double;
    StepClimbFuelKg: Double;
    StepClimbTimeMs: Double;
    DescentDistM: Double;
    DescentFuelKg: Double;
    DescentTimeMs: Double;
    AvgTasKts: Double;
    AvgGsKts: Double;
    AvgFfKgh: Double;
    StepCount: Integer;
    Steps: array[0..E6B_PERF_MAX_STEPS - 1] of TE6BPerfStep;
  end;

  { =========================================================================
    Group 7: World Magnetic Model (WMM2005 / WMM2020 / WMM2025) Types
    ========================================================================= }
  TE6BWmmModel = (
    wmmAuto = 0,
    wmm2005 = 1,
    wmm2020 = 2,
    wmm2025 = 3
  );

  TE6BMagVarResult = record
    MagVarRad: Double;      { Aviation convention: West = +, East = - }
    MagDipRad: Double;      { Inclination in radians (+ downward) }
    Field: array[0..5] of Double; { [0]=Br, [1]=Btheta, [2]=Bphi, [3]=X, [4]=Y, [5]=Z (nT) }
    HorizontalNt: Double;
    TotalNt: Double;
    DecimalYear: Double;
    ModelUsed: TE6BWmmModel;
  end;

  { =========================================================================
    TE6B: All E6B Flight Computer & Unit Conversion Class Methods
    ========================================================================= }
  TE6B = class
  public
    { --- Safe Inverse Trig & Heading Helpers (inline) --- }
    class function SafeArcSin(const X: Double): Double; inline;
    class function SafeArcCos(const X: Double): Double; inline;
    class function ReciprocalDeg(const H: Double): Double; inline;
    class function ReciprocalRad(const R: Double): Double; inline;
    class function ModCrs(const Crs: Double): Double; inline;

    { --- Temperature Conversions (inline) --- }
    class function CToF(const C: Double): Double; inline;
    class function CToK(const C: Double): Double; inline;
    class function CToR(const C: Double): Double; inline;
    class function FToC(const F: Double): Double; inline;
    class function FToK(const F: Double): Double; inline;
    class function FToR(const F: Double): Double; inline;
    class function KToC(const K: Double): Double; inline;
    class function KToF(const K: Double): Double; inline;
    class function KToR(const K: Double): Double; inline;
    class function RToC(const R: Double): Double; inline;
    class function RToF(const R: Double): Double; inline;
    class function RToK(const R: Double): Double; inline;

    { --- Distance & Flight Level Conversions (inline) --- }
    class function NmToSm(const X: Double): Double; inline;
    class function NmToFt(const X: Double): Double; inline;
    class function NmToFl(const X: Double): Double; inline;
    class function NmToYd(const X: Double): Double; inline;
    class function NmToIn(const X: Double): Double; inline;
    class function NmToKm(const X: Double): Double; inline;
    class function NmToM(const X: Double): Double; inline;
    class function NmToCm(const X: Double): Double; inline;
    class function NmToMm(const X: Double): Double; inline;

    class function SmToNm(const X: Double): Double; inline;
    class function SmToFt(const X: Double): Double; inline;
    class function SmToFl(const X: Double): Double; inline;
    class function SmToYd(const X: Double): Double; inline;
    class function SmToIn(const X: Double): Double; inline;
    class function SmToKm(const X: Double): Double; inline;
    class function SmToM(const X: Double): Double; inline;
    class function SmToCm(const X: Double): Double; inline;
    class function SmToMm(const X: Double): Double; inline;

    class function FtToNm(const X: Double): Double; inline;
    class function FtToSm(const X: Double): Double; inline;
    class function FtToFl(const X: Double): Double; inline;
    class function FtToYd(const X: Double): Double; inline;
    class function FtToIn(const X: Double): Double; inline;
    class function FtToKm(const X: Double): Double; inline;
    class function FtToM(const X: Double): Double; inline;
    class function FtToCm(const X: Double): Double; inline;
    class function FtToMm(const X: Double): Double; inline;

    class function FlToNm(const X: Double): Double; inline;
    class function FlToSm(const X: Double): Double; inline;
    class function FlToFt(const X: Double): Double; inline;
    class function FlToYd(const X: Double): Double; inline;
    class function FlToIn(const X: Double): Double; inline;
    class function FlToKm(const X: Double): Double; inline;
    class function FlToM(const X: Double): Double; inline;
    class function FlToCm(const X: Double): Double; inline;
    class function FlToMm(const X: Double): Double; inline;

    class function YdToNm(const X: Double): Double; inline;
    class function YdToSm(const X: Double): Double; inline;
    class function YdToFt(const X: Double): Double; inline;
    class function YdToFl(const X: Double): Double; inline;
    class function YdToIn(const X: Double): Double; inline;
    class function YdToKm(const X: Double): Double; inline;
    class function YdToM(const X: Double): Double; inline;
    class function YdToCm(const X: Double): Double; inline;
    class function YdToMm(const X: Double): Double; inline;

    class function InToNm(const X: Double): Double; inline;
    class function InToSm(const X: Double): Double; inline;
    class function InToFt(const X: Double): Double; inline;
    class function InToFl(const X: Double): Double; inline;
    class function InToYd(const X: Double): Double; inline;
    class function InToKm(const X: Double): Double; inline;
    class function InToM(const X: Double): Double; inline;
    class function InToCm(const X: Double): Double; inline;
    class function InToMm(const X: Double): Double; inline;

    class function KmToNm(const X: Double): Double; inline;
    class function KmToSm(const X: Double): Double; inline;
    class function KmToFt(const X: Double): Double; inline;
    class function KmToFl(const X: Double): Double; inline;
    class function KmToYd(const X: Double): Double; inline;
    class function KmToIn(const X: Double): Double; inline;
    class function KmToM(const X: Double): Double; inline;
    class function KmToCm(const X: Double): Double; inline;
    class function KmToMm(const X: Double): Double; inline;

    class function MToNm(const X: Double): Double; inline;
    class function MToSm(const X: Double): Double; inline;
    class function MToFt(const X: Double): Double; inline;
    class function MToFl(const X: Double): Double; inline;
    class function MToYd(const X: Double): Double; inline;
    class function MToIn(const X: Double): Double; inline;
    class function MToKm(const X: Double): Double; inline;
    class function MToCm(const X: Double): Double; inline;
    class function MToMm(const X: Double): Double; inline;

    class function CmToNm(const X: Double): Double; inline;
    class function CmToSm(const X: Double): Double; inline;
    class function CmToFt(const X: Double): Double; inline;
    class function CmToFl(const X: Double): Double; inline;
    class function CmToYd(const X: Double): Double; inline;
    class function CmToIn(const X: Double): Double; inline;
    class function CmToKm(const X: Double): Double; inline;
    class function CmToM(const X: Double): Double; inline;
    class function CmToMm(const X: Double): Double; inline;

    class function MmToNm(const X: Double): Double; inline;
    class function MmToSm(const X: Double): Double; inline;
    class function MmToFt(const X: Double): Double; inline;
    class function MmToFl(const X: Double): Double; inline;
    class function MmToYd(const X: Double): Double; inline;
    class function MmToIn(const X: Double): Double; inline;
    class function MmToKm(const X: Double): Double; inline;
    class function MmToM(const X: Double): Double; inline;
    class function MmToCm(const X: Double): Double; inline;

    { --- Area Conversions (inline) --- }
    class function SqMiToSqFt(const X: Double): Double; inline;
    class function SqMiToSqIn(const X: Double): Double; inline;
    class function SqMiToSqKm(const X: Double): Double; inline;
    class function SqMiToSqM(const X: Double): Double; inline;
    class function SqMiToSqCm(const X: Double): Double; inline;
    class function SqMiToSqMm(const X: Double): Double; inline;
    class function SqMiToAcre(const X: Double): Double; inline;
    class function SqMiToHa(const X: Double): Double; inline;

    class function SqFtToSqMi(const X: Double): Double; inline;
    class function SqFtToSqIn(const X: Double): Double; inline;
    class function SqFtToSqKm(const X: Double): Double; inline;
    class function SqFtToSqM(const X: Double): Double; inline;
    class function SqFtToSqCm(const X: Double): Double; inline;
    class function SqFtToSqMm(const X: Double): Double; inline;
    class function SqFtToAcre(const X: Double): Double; inline;
    class function SqFtToHa(const X: Double): Double; inline;

    class function SqInToSqMi(const X: Double): Double; inline;
    class function SqInToSqFt(const X: Double): Double; inline;
    class function SqInToSqKm(const X: Double): Double; inline;
    class function SqInToSqM(const X: Double): Double; inline;
    class function SqInToSqCm(const X: Double): Double; inline;
    class function SqInToSqMm(const X: Double): Double; inline;
    class function SqInToAcre(const X: Double): Double; inline;
    class function SqInToHa(const X: Double): Double; inline;

    class function SqKmToSqMi(const X: Double): Double; inline;
    class function SqKmToSqFt(const X: Double): Double; inline;
    class function SqKmToSqIn(const X: Double): Double; inline;
    class function SqKmToSqM(const X: Double): Double; inline;
    class function SqKmToSqCm(const X: Double): Double; inline;
    class function SqKmToSqMm(const X: Double): Double; inline;
    class function SqKmToAcre(const X: Double): Double; inline;
    class function SqKmToHa(const X: Double): Double; inline;

    class function SqMToSqMi(const X: Double): Double; inline;
    class function SqMToSqFt(const X: Double): Double; inline;
    class function SqMToSqIn(const X: Double): Double; inline;
    class function SqMToSqKm(const X: Double): Double; inline;
    class function SqMToSqCm(const X: Double): Double; inline;
    class function SqMToSqMm(const X: Double): Double; inline;
    class function SqMToAcre(const X: Double): Double; inline;
    class function SqMToHa(const X: Double): Double; inline;

    class function SqCmToSqMi(const X: Double): Double; inline;
    class function SqCmToSqFt(const X: Double): Double; inline;
    class function SqCmToSqIn(const X: Double): Double; inline;
    class function SqCmToSqKm(const X: Double): Double; inline;
    class function SqCmToSqM(const X: Double): Double; inline;
    class function SqCmToSqMm(const X: Double): Double; inline;
    class function SqCmToAcre(const X: Double): Double; inline;
    class function SqCmToHa(const X: Double): Double; inline;

    class function SqMmToSqMi(const X: Double): Double; inline;
    class function SqMmToSqFt(const X: Double): Double; inline;
    class function SqMmToSqIn(const X: Double): Double; inline;
    class function SqMmToSqKm(const X: Double): Double; inline;
    class function SqMmToSqM(const X: Double): Double; inline;
    class function SqMmToSqCm(const X: Double): Double; inline;
    class function SqMmToAcre(const X: Double): Double; inline;
    class function SqMmToHa(const X: Double): Double; inline;

    class function AcreToSqMi(const X: Double): Double; inline;
    class function AcreToSqFt(const X: Double): Double; inline;
    class function AcreToSqIn(const X: Double): Double; inline;
    class function AcreToSqKm(const X: Double): Double; inline;
    class function AcreToSqM(const X: Double): Double; inline;
    class function AcreToSqCm(const X: Double): Double; inline;
    class function AcreToSqMm(const X: Double): Double; inline;
    class function AcreToHa(const X: Double): Double; inline;

    class function HaToSqMi(const X: Double): Double; inline;
    class function HaToSqFt(const X: Double): Double; inline;
    class function HaToSqIn(const X: Double): Double; inline;
    class function HaToSqKm(const X: Double): Double; inline;
    class function HaToSqM(const X: Double): Double; inline;
    class function HaToSqCm(const X: Double): Double; inline;
    class function HaToSqMm(const X: Double): Double; inline;
    class function HaToAcre(const X: Double): Double; inline;

    { --- Mass & Fuel Conversions (inline) --- }
    class function LbToKg(const X: Double): Double; inline;
    class function LbToMt(const X: Double): Double; inline;
    class function KgToLb(const X: Double): Double; inline;
    class function KgToMt(const X: Double): Double; inline;
    class function MtToLb(const X: Double): Double; inline;
    class function MtToKg(const X: Double): Double; inline;

    class function LbToL(const X, Density: Double): Double; inline;
    class function LbToUsGal(const X, Density: Double): Double; inline;
    class function LbToImpGal(const X, Density: Double): Double; inline;
    class function KgToL(const X, Density: Double): Double; inline;
    class function KgToUsGal(const X, Density: Double): Double; inline;
    class function KgToImpGal(const X, Density: Double): Double; inline;
    class function MtToL(const X, Density: Double): Double; inline;
    class function MtToUsGal(const X, Density: Double): Double; inline;
    class function MtToImpGal(const X, Density: Double): Double; inline;

    class function UsGalToLb(const X, Density: Double): Double; inline;
    class function UsGalToKg(const X, Density: Double): Double; inline;
    class function UsGalToMt(const X, Density: Double): Double; inline;
    class function LToLb(const X, Density: Double): Double; inline;
    class function LToKg(const X, Density: Double): Double; inline;
    class function LToMt(const X, Density: Double): Double; inline;
    class function ImpGalToLb(const X, Density: Double): Double; inline;
    class function ImpGalToKg(const X, Density: Double): Double; inline;
    class function ImpGalToMt(const X, Density: Double): Double; inline;

    { --- Pressure Conversions (inline) --- }
    class function InHgToHpa(const X: Double): Double; inline;
    class function InHgToMmHg(const X: Double): Double; inline;
    class function InHgToPa(const X: Double): Double; inline;
    class function InHgToAtm(const X: Double): Double; inline;
    class function InHgToPsi(const X: Double): Double; inline;

    class function HpaToInHg(const X: Double): Double; inline;
    class function HpaToMmHg(const X: Double): Double; inline;
    class function HpaToPa(const X: Double): Double; inline;
    class function HpaToAtm(const X: Double): Double; inline;
    class function HpaToPsi(const X: Double): Double; inline;

    class function MmHgToInHg(const X: Double): Double; inline;
    class function MmHgToHpa(const X: Double): Double; inline;
    class function MmHgToPa(const X: Double): Double; inline;
    class function MmHgToAtm(const X: Double): Double; inline;
    class function MmHgToPsi(const X: Double): Double; inline;

    class function PaToInHg(const X: Double): Double; inline;
    class function PaToHpa(const X: Double): Double; inline;
    class function PaToMmHg(const X: Double): Double; inline;
    class function PaToAtm(const X: Double): Double; inline;
    class function PaToPsi(const X: Double): Double; inline;

    class function AtmToInHg(const X: Double): Double; inline;
    class function AtmToHpa(const X: Double): Double; inline;
    class function AtmToMmHg(const X: Double): Double; inline;
    class function AtmToPa(const X: Double): Double; inline;
    class function AtmToPsi(const X: Double): Double; inline;

    class function PsiToInHg(const X: Double): Double; inline;
    class function PsiToHpa(const X: Double): Double; inline;
    class function PsiToMmHg(const X: Double): Double; inline;
    class function PsiToPa(const X: Double): Double; inline;
    class function PsiToAtm(const X: Double): Double; inline;

    { --- Volume Conversions (inline) --- }
    class function LToMl(const X: Double): Double; inline;
    class function LToUsGal(const X: Double): Double; inline;
    class function LToImpGal(const X: Double): Double; inline;
    class function LToUsQt(const X: Double): Double; inline;
    class function LToImpQt(const X: Double): Double; inline;

    class function MlToL(const X: Double): Double; inline;
    class function MlToUsGal(const X: Double): Double; inline;
    class function MlToImpGal(const X: Double): Double; inline;
    class function MlToUsQt(const X: Double): Double; inline;
    class function MlToImpQt(const X: Double): Double; inline;

    class function UsGalToL(const X: Double): Double; inline;
    class function UsGalToMl(const X: Double): Double; inline;
    class function UsGalToImpGal(const X: Double): Double; inline;
    class function UsGalToUsQt(const X: Double): Double; inline;
    class function UsGalToImpQt(const X: Double): Double; inline;

    class function ImpGalToL(const X: Double): Double; inline;
    class function ImpGalToMl(const X: Double): Double; inline;
    class function ImpGalToUsGal(const X: Double): Double; inline;
    class function ImpGalToUsQt(const X: Double): Double; inline;
    class function ImpGalToImpQt(const X: Double): Double; inline;

    class function UsQtToL(const X: Double): Double; inline;
    class function UsQtToMl(const X: Double): Double; inline;
    class function UsQtToUsGal(const X: Double): Double; inline;
    class function UsQtToImpGal(const X: Double): Double; inline;
    class function UsQtToImpQt(const X: Double): Double; inline;

    class function ImpQtToL(const X: Double): Double; inline;
    class function ImpQtToMl(const X: Double): Double; inline;
    class function ImpQtToUsGal(const X: Double): Double; inline;
    class function ImpQtToImpGal(const X: Double): Double; inline;
    class function ImpQtToUsQt(const X: Double): Double; inline;

    { --- Speed & Vertical Speed Conversions (inline) --- }
    class function KtsToMph(const X: Double): Double; inline;
    class function KtsToKmh(const X: Double): Double; inline;
    class function KtsToMps(const X: Double): Double; inline;
    class function KtsToFpm(const X: Double): Double; inline;

    class function MphToKts(const X: Double): Double; inline;
    class function MphToKmh(const X: Double): Double; inline;
    class function MphToMps(const X: Double): Double; inline;
    class function MphToFpm(const X: Double): Double; inline;

    class function KmhToKts(const X: Double): Double; inline;
    class function KmhToMph(const X: Double): Double; inline;
    class function KmhToMps(const X: Double): Double; inline;
    class function KmhToFpm(const X: Double): Double; inline;

    class function MpsToKts(const X: Double): Double; inline;
    class function MpsToMph(const X: Double): Double; inline;
    class function MpsToKmh(const X: Double): Double; inline;
    class function MpsToFpm(const X: Double): Double; inline;

    class function FpmToKts(const X: Double): Double; inline;
    class function FpmToMph(const X: Double): Double; inline;
    class function FpmToKmh(const X: Double): Double; inline;
    class function FpmToMps(const X: Double): Double; inline;

    { --- Core E6B Flight Computer --- }
    class function GroundSpeed(const DistanceInNm, FlightTimeInMs: Double): Double;
    class function Distance(const SpeedInKts, FlightTimeInMs: Double): Double;
    class function FlightTime(const DistanceInNm, GroundSpeedInKts: Double): Double;
    class function EnduranceAndRange(const FuelOnBoardLb, FuelFlowPph, GroundSpeedKts: Double;
      out EnduranceInMs: Double): Double; overload;
    class function EnduranceAndRange(const FuelOnBoardLb, FuelFlowPph,
      GroundSpeedKts: Double): Double; overload;
    class function FuelConsumption(const FlightTimeInMs, FuelFlowPph: Double): Double;
    class function FuelWeight(const ValInPounds, Density: Double): Double;
    class function MagneticAndCompassHeading(const TrueHeadingRad, VariationRad,
      DeviationRad: Double; out CompassHeadingRad: Double): Double; overload;
    class function MagneticAndCompassHeading(const TrueHeadingRad,
      VariationRad: Double): Double; overload;
    class function TrueAirspeed(const PressureAltitudeFt, OutsideAirTempDegC,
      IndicatedAirspeed: Double): Double;
    class function IndicatedAirspeed(const PressureAltitudeFt, OutsideAirTempDegC,
      TrueAirspeed: Double): Double;
    class function DewPoint(const AirTemp: Double; const IsCelsius: Boolean;
      const RelativeHumidityPct: Double): Double;
    class function RelativeHumidity(const AirTemp: Double; const IsCelsius: Boolean;
      const DewPointTemp: Double): Double;
    class function WindCorrectionAngle(const TrueCourseRad, TrueAirspeedKts,
      WindDirectionRad, WindSpeedKts: Double; out HeadingRad, GroundSpeedKts: Double): Double;
    class function GetWindCorrectionAngle(const Tas, Crs, WindDir, WindSpeed: Double;
      out Wca, Gs, Hdg: Double): Boolean;
    class function WindDirection(const HeadingRad, CourseRad, TrueAirspeedKts,
      GroundSpeedKts: Double; out WindSpeedKts: Double): Double;
    class function TasToGs(const TasKts, MagVarRad, CourseRad, WindSpeedKts,
      WindDirRad: Double; out WcaRad, GsKts, MagHdgRad: Double): Boolean;

    { --- Elapsed Time Decomposition --- }
    class function FormatElapsedTime(const ElapsedTimeMs: Double;
      out Centuries: Int64; out Years, Months, Days, Hours, Minutes, Seconds,
      Milliseconds: Integer): Boolean; overload;
    class function FormatElapsedTime(const ElapsedTimeMs: Double;
      out Hours, Minutes, Seconds: Integer): Boolean; overload;
    class function FormatElapsedTimeU64(const ElapsedTimeMs: UInt64;
      out Centuries: Int64; out Years, Months, Days, Hours, Minutes, Seconds,
      Milliseconds: Integer): Boolean; overload;
    class function FormatElapsedTimeU64(const ElapsedTimeMs: UInt64;
      out Hours, Minutes, Seconds: Integer): Boolean; overload;

    { --- METAR / SPECI / TAF Decoder --- }
    class function DecodeMetar(const Buffer: string; out Metar: TE6BMetar): Boolean;

    { --- Geodesy, 3D Transforms & Solar Position --- }
    class function GcDist(const Lat1, Lon1, Lat2, Lon2: Double;
      out BearingDeg: Double): Double; overload;
    class function GcDist(const Lat1, Lon1, Lat2, Lon2: Double): Double; overload;
    class function GcOffset(out Lat2, Lon2: Double; const Lat1, Lon1, HeadingDeg,
      DistM: Double): Boolean;
    class function GcBearing(const Lat1, Lon1, Lat2, Lon2: Double): Double;
    class function CtoS(const X, Y, Z: Double; out Lat, Lon, R: Double): Boolean;
    class function StoC(out X, Y, Z: Double; const Lat, Lon, R: Double): Boolean;
    class function StoCe(out X, Y, Z: Double; const Lat, Lon: Double): Boolean;
    class function GcDistInterpolate(const Lat1, Lon1, Lat2, Lon2, Percent: Double;
      out Lat3, Lon3: Double): Boolean;
    class function MidPoint(const SLat, SLon, ELat, ELon: Double;
      out MLat, MLon: Double): Boolean;
    class function NormalizeAngle(const Value, MinVal, MaxVal: Double): Double;
    class function Ang(const DX, DY: Double): Double;
    class function C2P(const DX, DY, DZ: Double; out DAz, DEl: Double): Boolean;
    class function P2C(const DAz, DEl: Double; out DX, DY, DZ: Double): Boolean;
    class function GetSunData(const Lat, Lon: Double; const Tzn, Month, Day, Hour,
      Min: Integer; out AzimuthRad, ElevationRad: Double): Boolean;

    { --- Compressible Mach / IAS / TAS / Pressure Correction --- }
    class function PCorrFromAlt(const AltM: Double): Double;
    class function MachFromTasOat(const OatC, TasKts: Double): Double;
    class function TasFromMachOat(const OatC, Mach: Double): Double;
    class function IasFromMach(const AltM, Mach: Double): Double;
    class function MachFromIas(const AltM, IasKts: Double): Double;

    { --- Group 1: Standard Atmosphere, Altitudes, TAT/SAT & QFE/QNH --- }
    class function IsaTemp(const AltM: Double): Double;
    class function IsaDeviation(const AltM, OatC: Double): Double;
    class function PressureAltitude(const FieldElevM, QnhHpa: Double): Double;
    class function DensityAltitude(const PaM, OatC: Double;
      const DewPointC: Double = E6B_INVALID_TEMP): Double;
    class function TrueAltitude(const IndAltM, StationElevM, OatC: Double): Double;
    class function CloudBase(const OatC, DewPointC: Double): Double;
    class function FreezingLevel(const AltM, OatC: Double): Double;
    class function TatFromSatMach(const SatC, Mach, Recovery: Double): Double;
    class function SatFromTatMach(const TatC, Mach, Recovery: Double): Double;
    class function QfeFromQnh(const QnhHpa, FieldElevM, OatC: Double): Double;
    class function QnhFromQfe(const QfeHpa, FieldElevM, OatC: Double): Double;

    { --- Group 2: Runway Wind Components --- }
    class function WindComponents(const RunwayHdgRad, WindDirRad, WindSpeedKts: Double;
      out HeadwindKts, CrosswindKts: Double): Boolean;

    { --- Group 3: VNAV, Turn Performance & Weight/Balance --- }
    class function TopOfDescent(const StartAltM, TargetAltM, GsKts,
      DescentAngleRad: Double; out DistNm, VsMps, TimeMs: Double): Boolean;
    class function ClimbGradientToRoc(const GradientPct, GsKts: Double): Double;
    class function TurnPerformance(const TasKts, BankRad: Double;
      out RadiusM, RateRadS, LoadFactor: Double): Boolean;
    class function StandardRateBank(const TasKts: Double): Double;
    class function WeightAndBalance(const Weights, Arms: array of Double;
      out TotalWeight, CgArm: Double): Boolean;

    { --- Group 4: RNAV XTE, GC Intersection, ETP & PNR --- }
    class function CrossTrackError(const Lat1, Lon1, Lat2, Lon2, CurLat,
      CurLon: Double; out XteM, AtdM: Double): Boolean;
    class function GcIntersection(const Lat1, Lon1, Brg1Rad, Lat2, Lon2,
      Brg2Rad: Double; out ILat, ILon: Double): Boolean;
    class function EqualTimePoint(const TotalDistNm, GsOutKts, GsBackKts: Double;
      out EtpDistNm, EtpTimeMs: Double): Boolean;
    class function PointOfNoReturn(const EnduranceMs, GsOutKts, GsHomeKts: Double;
      out PnrDistNm, PnrTimeMs: Double): Boolean;

    { --- Group 5: Radio Horizon, DME Slant Range & Sunrise / Sunset --- }
    class function RadioHorizon(const TxAltM, RxAltM: Double): Double;
    class function SlantToGroundDist(const SlantDistM, AltDiffM: Double): Double;
    class function SunriseSunset(const Lat, Lon: Double; const Tzn, Month, Day: Integer;
      out SunriseHr, SunsetHr, CivilDawnHr, CivilDuskHr: Double): Integer;

    { --- Group 6: 3-Table Step-Climb Flight Performance Engine --- }
    class procedure AircraftInit(out Aircraft: TE6BAircraft);
    class function PerfCostIndexAdjust(const CostIndex, BaseMach, MaxMach: Double;
      out EffMach, FfScale: Double): Boolean;
    class procedure PerfTableInit(out Table: TE6BPerfTable);
    class function PerfTableAdd(var Table: TE6BPerfTable; const Key: TE6BPerfKey;
      const Point: TE6BPerfPoint): Boolean;
    class function PerfInterpolate(const Table: TE6BPerfTable;
      const FlightLevel, GrossWeightKg, CruiseMach, CostIndex,
      WindComponentKts, IsaDevC: Double;
      out TasKts, GsKts, FuelFlowKgh, VsFpm: Double): Boolean;
    class function CalcFlightRange(const Aircraft: TE6BAircraft;
      const ClimbTable, CruiseTable, DescentTable: TE6BPerfTable;
      out RangeResult: TE6BRangeResult): Double; overload;
    class function CalcFlightRange(const Aircraft: TE6BAircraft;
      const ClimbTable, CruiseTable, DescentTable: TE6BPerfTable): Double; overload;

    { --- Group 7: World Magnetic Model (WMM2005 / WMM2020 / WMM2025) --- }
    class function YmdToJulianDay(const Year, Month, Day: Integer): LongWord;
    class function CalcMagVar(const LatDeg, LonDeg, AltM, DecimalYear: Double;
      const Model: TE6BWmmModel; out MagResult: TE6BMagVarResult): Boolean;
    class function CalcMagVarYmd(const LatDeg, LonDeg, AltM: Double;
      const Year, Month, Day: Integer; const Model: TE6BWmmModel;
      out MagResult: TE6BMagVarResult): Boolean;
    class function CalcMagVarJd(const LatDeg, LonDeg, AltM: Double;
      const JulianDay: LongWord; const Model: TE6BWmmModel;
      out MagResult: TE6BMagVarResult): Boolean;
    class function GetMagVar(const LatDeg, LonDeg, AltM: Double;
      const Year, Month, Day: Integer;
      const Model: TE6BWmmModel = wmmAuto): Double;
    class function GetMagVarNow(const LatDeg, LonDeg, AltM: Double;
      const Model: TE6BWmmModel = wmmAuto): Double;
  end;

implementation

{ ===========================================================================
  Internal Portable Helpers (zero global mutable state)
  =========================================================================== }

function IsFiniteDbl(const X: Double): Boolean; inline;
begin
  Result := (not IsNan(X)) and (not IsInfinite(X));
end;

function IsNonNegFinite(const X: Double): Boolean; inline;
begin
  Result := (not IsNan(X)) and (not IsInfinite(X)) and (X >= 0.0);
end;

function IsPosFinite(const X: Double): Boolean; inline;
begin
  Result := (not IsNan(X)) and (not IsInfinite(X)) and (X > 0.0);
end;

function E6BFMod(const X, Y: Double): Double; inline;
begin
  Result := X - Int(X / Y) * Y;
end;

function NormalizeRadians(const Angle: Double): Double; inline;
var
  A: Double;
begin
  A := E6BFMod(Angle, E6B_TWO_PI);
  if A < 0.0 then
    A := A + E6B_TWO_PI;
  if (A >= E6B_TWO_PI) or (A = 0.0) then
    A := 0.0;
  Result := A;
end;

function IsaPressureRatio(const AltM: Double): Double;
const
  G0       = 9.80665;
  RAir     = 8314.32 / 28.964420;
  T0       = 288.15;
  LTrop    = 0.0065;
  HTrop    = 11000.0;
  TTrop    = 216.65;
  HStrat1  = 20000.0;
  LStrat2  = 0.001;
  HStrat2  = 32000.0;
var
  ExpTrop, DeltaTrop, Delta20, TIsa: Double;
begin
  if (AltM < -5000.0) or (AltM > HStrat2) then
  begin
    Result := -1.0;
    Exit;
  end;
  ExpTrop := G0 / (RAir * LTrop);
  if AltM <= HTrop then
  begin
    TIsa := T0 - (LTrop * AltM);
    Result := Power(TIsa / T0, ExpTrop);
    Exit;
  end;
  DeltaTrop := Power(TTrop / T0, ExpTrop);
  if AltM <= HStrat1 then
  begin
    Result := DeltaTrop * Exp((-G0 * (AltM - HTrop)) / (RAir * TTrop));
    Exit;
  end;
  Delta20 := DeltaTrop * Exp((-G0 * (HStrat1 - HTrop)) / (RAir * TTrop));
  TIsa := TTrop + (LStrat2 * (AltM - HStrat1));
  Result := Delta20 * Power(TTrop / TIsa, G0 / (RAir * LStrat2));
end;

{ ===========================================================================
  Inline Conversion Class Functions (all e6b.h macros)
  =========================================================================== }

class function TE6B.SafeArcSin(const X: Double): Double;
begin
  if X < -1.0 then Result := ArcSin(-1.0)
  else if X > 1.0 then Result := ArcSin(1.0)
  else Result := ArcSin(X);
end;

class function TE6B.SafeArcCos(const X: Double): Double;
begin
  if X < -1.0 then Result := ArcCos(-1.0)
  else if X > 1.0 then Result := ArcCos(1.0)
  else Result := ArcCos(X);
end;

class function TE6B.ReciprocalDeg(const H: Double): Double;
begin
  if IsFiniteDbl(H) and (H >= 0.0) and (H <= 360.0) then
  begin
    if H >= 180.0 then Result := H - 180.0
    else Result := H + 180.0;
  end
  else
    Result := -1.0;
end;

class function TE6B.ReciprocalRad(const R: Double): Double;
begin
  if IsFiniteDbl(R) and (R >= 0.0) and (R <= E6B_TWO_PI) then
  begin
    if R >= E6B_PI then Result := R - E6B_PI
    else Result := R + E6B_PI;
  end
  else
    Result := -1.0;
end;

class function TE6B.ModCrs(const Crs: Double): Double;
var
  M: Double;
begin
  M := E6BFMod(Crs, E6B_TWO_PI);
  if M <= 0.0 then
    Result := M + E6B_TWO_PI
  else
    Result := M;
end;

{ Temperature }
class function TE6B.CToF(const C: Double): Double; begin Result := ((C * 9.0) / 5.0) + 32.0; end;
class function TE6B.CToK(const C: Double): Double; begin Result := C + E6B_KELVIN_OFFSET; end;
class function TE6B.CToR(const C: Double): Double; begin Result := ((C + E6B_KELVIN_OFFSET) * 9.0) / 5.0; end;
class function TE6B.FToC(const F: Double): Double; begin Result := ((F - 32.0) * 5.0) / 9.0; end;
class function TE6B.FToK(const F: Double): Double; begin Result := ((F + E6B_RANKINE_OFFSET) * 5.0) / 9.0; end;
class function TE6B.FToR(const F: Double): Double; begin Result := F + E6B_RANKINE_OFFSET; end;
class function TE6B.KToC(const K: Double): Double; begin Result := K - E6B_KELVIN_OFFSET; end;
class function TE6B.KToF(const K: Double): Double; begin Result := ((K * 9.0) / 5.0) - E6B_RANKINE_OFFSET; end;
class function TE6B.KToR(const K: Double): Double; begin Result := (K * 9.0) / 5.0; end;
class function TE6B.RToC(const R: Double): Double; begin Result := ((R - E6B_RANKINE_FREEZE) * 5.0) / 9.0; end;
class function TE6B.RToF(const R: Double): Double; begin Result := R - E6B_RANKINE_OFFSET; end;
class function TE6B.RToK(const R: Double): Double; begin Result := (R * 5.0) / 9.0; end;

{ Distance: NM }
class function TE6B.NmToSm(const X: Double): Double; begin Result := X * (E6B_M_PER_NM / E6B_M_PER_SM); end;
class function TE6B.NmToFt(const X: Double): Double; begin Result := X * (E6B_M_PER_NM / E6B_M_PER_FT); end;
class function TE6B.NmToFl(const X: Double): Double; begin Result := X * (E6B_M_PER_NM / E6B_M_PER_FL); end;
class function TE6B.NmToYd(const X: Double): Double; begin Result := X * (E6B_M_PER_NM / E6B_M_PER_YD); end;
class function TE6B.NmToIn(const X: Double): Double; begin Result := X * (E6B_M_PER_NM / E6B_M_PER_IN); end;
class function TE6B.NmToKm(const X: Double): Double; begin Result := X * 1.852; end;
class function TE6B.NmToM(const X: Double): Double;  begin Result := X * E6B_M_PER_NM; end;
class function TE6B.NmToCm(const X: Double): Double; begin Result := X * 185200.0; end;
class function TE6B.NmToMm(const X: Double): Double; begin Result := X * E6B_MM_PER_NM; end;

{ Distance: SM }
class function TE6B.SmToNm(const X: Double): Double; begin Result := X * (E6B_M_PER_SM / E6B_M_PER_NM); end;
class function TE6B.SmToFt(const X: Double): Double; begin Result := X * E6B_FT_PER_SM; end;
class function TE6B.SmToFl(const X: Double): Double; begin Result := X * (E6B_FT_PER_SM / E6B_FT_PER_FL); end;
class function TE6B.SmToYd(const X: Double): Double; begin Result := X * E6B_YD_PER_SM; end;
class function TE6B.SmToIn(const X: Double): Double; begin Result := X * E6B_IN_PER_SM; end;
class function TE6B.SmToKm(const X: Double): Double; begin Result := X * 1.609344; end;
class function TE6B.SmToM(const X: Double): Double;  begin Result := X * E6B_M_PER_SM; end;
class function TE6B.SmToCm(const X: Double): Double; begin Result := X * 160934.4; end;
class function TE6B.SmToMm(const X: Double): Double; begin Result := X * 1609344.0; end;

{ Distance: FT }
class function TE6B.FtToNm(const X: Double): Double; begin Result := X * (E6B_M_PER_FT / E6B_M_PER_NM); end;
class function TE6B.FtToSm(const X: Double): Double; begin Result := X / E6B_FT_PER_SM; end;
class function TE6B.FtToFl(const X: Double): Double; begin Result := X / E6B_FT_PER_FL; end;
class function TE6B.FtToYd(const X: Double): Double; begin Result := X / E6B_FT_PER_YD; end;
class function TE6B.FtToIn(const X: Double): Double; begin Result := X * E6B_IN_PER_FT; end;
class function TE6B.FtToKm(const X: Double): Double; begin Result := X * 0.0003048; end;
class function TE6B.FtToM(const X: Double): Double;  begin Result := X * E6B_M_PER_FT; end;
class function TE6B.FtToCm(const X: Double): Double; begin Result := X * 30.48; end;
class function TE6B.FtToMm(const X: Double): Double; begin Result := X * 304.8; end;

{ Distance: FL }
class function TE6B.FlToNm(const X: Double): Double; begin Result := X * (E6B_M_PER_FL / E6B_M_PER_NM); end;
class function TE6B.FlToSm(const X: Double): Double; begin Result := X * (E6B_FT_PER_FL / E6B_FT_PER_SM); end;
class function TE6B.FlToFt(const X: Double): Double; begin Result := X * E6B_FT_PER_FL; end;
class function TE6B.FlToYd(const X: Double): Double; begin Result := X * (E6B_FT_PER_FL / E6B_FT_PER_YD); end;
class function TE6B.FlToIn(const X: Double): Double; begin Result := X * (E6B_FT_PER_FL * E6B_IN_PER_FT); end;
class function TE6B.FlToKm(const X: Double): Double; begin Result := X * 0.03048; end;
class function TE6B.FlToM(const X: Double): Double;  begin Result := X * E6B_M_PER_FL; end;
class function TE6B.FlToCm(const X: Double): Double; begin Result := X * 3048.0; end;
class function TE6B.FlToMm(const X: Double): Double; begin Result := X * 30480.0; end;

{ Distance: YD }
class function TE6B.YdToNm(const X: Double): Double; begin Result := X * (E6B_M_PER_YD / E6B_M_PER_NM); end;
class function TE6B.YdToSm(const X: Double): Double; begin Result := X / E6B_YD_PER_SM; end;
class function TE6B.YdToFt(const X: Double): Double; begin Result := X * E6B_FT_PER_YD; end;
class function TE6B.YdToFl(const X: Double): Double; begin Result := X * (E6B_FT_PER_YD / E6B_FT_PER_FL); end;
class function TE6B.YdToIn(const X: Double): Double; begin Result := X * E6B_IN_PER_YD; end;
class function TE6B.YdToKm(const X: Double): Double; begin Result := X * 0.0009144; end;
class function TE6B.YdToM(const X: Double): Double;  begin Result := X * E6B_M_PER_YD; end;
class function TE6B.YdToCm(const X: Double): Double; begin Result := X * 91.44; end;
class function TE6B.YdToMm(const X: Double): Double; begin Result := X * 914.4; end;

{ Distance: IN }
class function TE6B.InToNm(const X: Double): Double; begin Result := X * (E6B_M_PER_IN / E6B_M_PER_NM); end;
class function TE6B.InToSm(const X: Double): Double; begin Result := X / E6B_IN_PER_SM; end;
class function TE6B.InToFt(const X: Double): Double; begin Result := X / E6B_IN_PER_FT; end;
class function TE6B.InToFl(const X: Double): Double; begin Result := X / (E6B_IN_PER_FT * E6B_FT_PER_FL); end;
class function TE6B.InToYd(const X: Double): Double; begin Result := X / E6B_IN_PER_YD; end;
class function TE6B.InToKm(const X: Double): Double; begin Result := X * 0.0000254; end;
class function TE6B.InToM(const X: Double): Double;  begin Result := X * E6B_M_PER_IN; end;
class function TE6B.InToCm(const X: Double): Double; begin Result := X * 2.54; end;
class function TE6B.InToMm(const X: Double): Double; begin Result := X * 25.4; end;

{ Distance: KM }
class function TE6B.KmToNm(const X: Double): Double; begin Result := X / 1.852; end;
class function TE6B.KmToSm(const X: Double): Double; begin Result := X / 1.609344; end;
class function TE6B.KmToFt(const X: Double): Double; begin Result := X / 0.0003048; end;
class function TE6B.KmToFl(const X: Double): Double; begin Result := X / 0.03048; end;
class function TE6B.KmToYd(const X: Double): Double; begin Result := X / 0.0009144; end;
class function TE6B.KmToIn(const X: Double): Double; begin Result := X / 0.0000254; end;
class function TE6B.KmToM(const X: Double): Double;  begin Result := X * 1000.0; end;
class function TE6B.KmToCm(const X: Double): Double; begin Result := X * 100000.0; end;
class function TE6B.KmToMm(const X: Double): Double; begin Result := X * 1000000.0; end;

{ Distance: M }
class function TE6B.MToNm(const X: Double): Double;  begin Result := X / E6B_M_PER_NM; end;
class function TE6B.MToSm(const X: Double): Double;  begin Result := X / E6B_M_PER_SM; end;
class function TE6B.MToFt(const X: Double): Double;  begin Result := X / E6B_M_PER_FT; end;
class function TE6B.MToFl(const X: Double): Double;  begin Result := X / E6B_M_PER_FL; end;
class function TE6B.MToYd(const X: Double): Double;  begin Result := X / E6B_M_PER_YD; end;
class function TE6B.MToIn(const X: Double): Double;  begin Result := X / E6B_M_PER_IN; end;
class function TE6B.MToKm(const X: Double): Double;  begin Result := X / E6B_M_PER_KM; end;
class function TE6B.MToCm(const X: Double): Double;  begin Result := X * 100.0; end;
class function TE6B.MToMm(const X: Double): Double;  begin Result := X * 1000.0; end;

{ Distance: CM }
class function TE6B.CmToNm(const X: Double): Double; begin Result := X / 185200.0; end;
class function TE6B.CmToSm(const X: Double): Double; begin Result := X / 160934.4; end;
class function TE6B.CmToFt(const X: Double): Double; begin Result := X / 30.48; end;
class function TE6B.CmToFl(const X: Double): Double; begin Result := X / 3048.0; end;
class function TE6B.CmToYd(const X: Double): Double; begin Result := X / 91.44; end;
class function TE6B.CmToIn(const X: Double): Double; begin Result := X / 2.54; end;
class function TE6B.CmToKm(const X: Double): Double; begin Result := X / 100000.0; end;
class function TE6B.CmToM(const X: Double): Double;  begin Result := X / 100.0; end;
class function TE6B.CmToMm(const X: Double): Double; begin Result := X * 10.0; end;

{ Distance: MM }
class function TE6B.MmToNm(const X: Double): Double; begin Result := X / E6B_MM_PER_NM; end;
class function TE6B.MmToSm(const X: Double): Double; begin Result := X / 1609344.0; end;
class function TE6B.MmToFt(const X: Double): Double; begin Result := X / 304.8; end;
class function TE6B.MmToFl(const X: Double): Double; begin Result := X / 30480.0; end;
class function TE6B.MmToYd(const X: Double): Double; begin Result := X / 914.4; end;
class function TE6B.MmToIn(const X: Double): Double; begin Result := X / 25.4; end;
class function TE6B.MmToKm(const X: Double): Double; begin Result := X / 1000000.0; end;
class function TE6B.MmToM(const X: Double): Double;  begin Result := X / 1000.0; end;
class function TE6B.MmToCm(const X: Double): Double; begin Result := X / 10.0; end;

{ Area }
class function TE6B.SqMiToSqFt(const X: Double): Double; begin Result := X * E6B_SQFT_PER_SQMI; end;
class function TE6B.SqMiToSqIn(const X: Double): Double; begin Result := X * E6B_SQIN_PER_SQMI; end;
class function TE6B.SqMiToSqKm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQMI / E6B_SQM_PER_SQKM); end;
class function TE6B.SqMiToSqM(const X: Double): Double;  begin Result := X * E6B_SQM_PER_SQMI; end;
class function TE6B.SqMiToSqCm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQMI * E6B_SQCM_PER_SQM); end;
class function TE6B.SqMiToSqMm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQMI * E6B_SQMM_PER_SQM); end;
class function TE6B.SqMiToAcre(const X: Double): Double; begin Result := X * E6B_ACRE_PER_SQMI; end;
class function TE6B.SqMiToHa(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_SQMI / E6B_SQM_PER_HA); end;

class function TE6B.SqFtToSqMi(const X: Double): Double; begin Result := X / E6B_SQFT_PER_SQMI; end;
class function TE6B.SqFtToSqIn(const X: Double): Double; begin Result := X * E6B_SQIN_PER_SQFT; end;
class function TE6B.SqFtToSqKm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQFT / E6B_SQM_PER_SQKM); end;
class function TE6B.SqFtToSqM(const X: Double): Double;  begin Result := X * E6B_SQM_PER_SQFT; end;
class function TE6B.SqFtToSqCm(const X: Double): Double; begin Result := X * 929.0304; end;
class function TE6B.SqFtToSqMm(const X: Double): Double; begin Result := X * 92903.04; end;
class function TE6B.SqFtToAcre(const X: Double): Double; begin Result := X / E6B_SQFT_PER_ACRE; end;
class function TE6B.SqFtToHa(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_SQFT / E6B_SQM_PER_HA); end;

class function TE6B.SqInToSqMi(const X: Double): Double; begin Result := X / E6B_SQIN_PER_SQMI; end;
class function TE6B.SqInToSqFt(const X: Double): Double; begin Result := X / E6B_SQIN_PER_SQFT; end;
class function TE6B.SqInToSqKm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQIN / E6B_SQM_PER_SQKM); end;
class function TE6B.SqInToSqM(const X: Double): Double;  begin Result := X * E6B_SQM_PER_SQIN; end;
class function TE6B.SqInToSqCm(const X: Double): Double; begin Result := X * 6.4516; end;
class function TE6B.SqInToSqMm(const X: Double): Double; begin Result := X * 645.16; end;
class function TE6B.SqInToAcre(const X: Double): Double; begin Result := X / E6B_SQIN_PER_ACRE; end;
class function TE6B.SqInToHa(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_SQIN / E6B_SQM_PER_HA); end;

class function TE6B.SqKmToSqMi(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQKM / E6B_SQM_PER_SQMI); end;
class function TE6B.SqKmToSqFt(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQKM / E6B_SQM_PER_SQFT); end;
class function TE6B.SqKmToSqIn(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQKM / E6B_SQM_PER_SQIN); end;
class function TE6B.SqKmToSqM(const X: Double): Double;  begin Result := X * E6B_SQM_PER_SQKM; end;
class function TE6B.SqKmToSqCm(const X: Double): Double; begin Result := X * 1.0e10; end;
class function TE6B.SqKmToSqMm(const X: Double): Double; begin Result := X * 1.0e12; end;
class function TE6B.SqKmToAcre(const X: Double): Double; begin Result := X * (E6B_SQM_PER_SQKM / E6B_SQM_PER_ACRE); end;
class function TE6B.SqKmToHa(const X: Double): Double;   begin Result := X * 100.0; end;

class function TE6B.SqMToSqMi(const X: Double): Double;  begin Result := X / E6B_SQM_PER_SQMI; end;
class function TE6B.SqMToSqFt(const X: Double): Double;  begin Result := X / E6B_SQM_PER_SQFT; end;
class function TE6B.SqMToSqIn(const X: Double): Double;  begin Result := X / E6B_SQM_PER_SQIN; end;
class function TE6B.SqMToSqKm(const X: Double): Double;  begin Result := X / E6B_SQM_PER_SQKM; end;
class function TE6B.SqMToSqCm(const X: Double): Double;  begin Result := X * E6B_SQCM_PER_SQM; end;
class function TE6B.SqMToSqMm(const X: Double): Double;  begin Result := X * E6B_SQMM_PER_SQM; end;
class function TE6B.SqMToAcre(const X: Double): Double;  begin Result := X / E6B_SQM_PER_ACRE; end;
class function TE6B.SqMToHa(const X: Double): Double;    begin Result := X / E6B_SQM_PER_HA; end;

class function TE6B.SqCmToSqMi(const X: Double): Double; begin Result := X / (E6B_SQM_PER_SQMI * E6B_SQCM_PER_SQM); end;
class function TE6B.SqCmToSqFt(const X: Double): Double; begin Result := X / 929.0304; end;
class function TE6B.SqCmToSqIn(const X: Double): Double; begin Result := X / 6.4516; end;
class function TE6B.SqCmToSqKm(const X: Double): Double; begin Result := X / 1.0e10; end;
class function TE6B.SqCmToSqM(const X: Double): Double;  begin Result := X / E6B_SQCM_PER_SQM; end;
class function TE6B.SqCmToSqMm(const X: Double): Double; begin Result := X * 100.0; end;
class function TE6B.SqCmToAcre(const X: Double): Double; begin Result := X / (E6B_SQM_PER_ACRE * E6B_SQCM_PER_SQM); end;
class function TE6B.SqCmToHa(const X: Double): Double;   begin Result := X / 1.0e8; end;

class function TE6B.SqMmToSqMi(const X: Double): Double; begin Result := X / (E6B_SQM_PER_SQMI * E6B_SQMM_PER_SQM); end;
class function TE6B.SqMmToSqFt(const X: Double): Double; begin Result := X / 92903.04; end;
class function TE6B.SqMmToSqIn(const X: Double): Double; begin Result := X / 645.16; end;
class function TE6B.SqMmToSqKm(const X: Double): Double; begin Result := X / 1.0e12; end;
class function TE6B.SqMmToSqM(const X: Double): Double;  begin Result := X / E6B_SQMM_PER_SQM; end;
class function TE6B.SqMmToSqCm(const X: Double): Double; begin Result := X / 100.0; end;
class function TE6B.SqMmToAcre(const X: Double): Double; begin Result := X / (E6B_SQM_PER_ACRE * E6B_SQMM_PER_SQM); end;
class function TE6B.SqMmToHa(const X: Double): Double;   begin Result := X / 1.0e10; end;

class function TE6B.AcreToSqMi(const X: Double): Double; begin Result := X / E6B_ACRE_PER_SQMI; end;
class function TE6B.AcreToSqFt(const X: Double): Double; begin Result := X * E6B_SQFT_PER_ACRE; end;
class function TE6B.AcreToSqIn(const X: Double): Double; begin Result := X * E6B_SQIN_PER_ACRE; end;
class function TE6B.AcreToSqKm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_ACRE / E6B_SQM_PER_SQKM); end;
class function TE6B.AcreToSqM(const X: Double): Double;  begin Result := X * E6B_SQM_PER_ACRE; end;
class function TE6B.AcreToSqCm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_ACRE * E6B_SQCM_PER_SQM); end;
class function TE6B.AcreToSqMm(const X: Double): Double; begin Result := X * (E6B_SQM_PER_ACRE * E6B_SQMM_PER_SQM); end;
class function TE6B.AcreToHa(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_ACRE / E6B_SQM_PER_HA); end;

class function TE6B.HaToSqMi(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_HA / E6B_SQM_PER_SQMI); end;
class function TE6B.HaToSqFt(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_HA / E6B_SQM_PER_SQFT); end;
class function TE6B.HaToSqIn(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_HA / E6B_SQM_PER_SQIN); end;
class function TE6B.HaToSqKm(const X: Double): Double;   begin Result := X / 100.0; end;
class function TE6B.HaToSqM(const X: Double): Double;    begin Result := X * E6B_SQM_PER_HA; end;
class function TE6B.HaToSqCm(const X: Double): Double;   begin Result := X * 1.0e8; end;
class function TE6B.HaToSqMm(const X: Double): Double;   begin Result := X * 1.0e10; end;
class function TE6B.HaToAcre(const X: Double): Double;   begin Result := X * (E6B_SQM_PER_HA / E6B_SQM_PER_ACRE); end;

{ Volume (defined before fuel helpers that inline them) }
class function TE6B.LToMl(const X: Double): Double;      begin Result := X * E6B_ML_PER_L; end;
class function TE6B.LToUsGal(const X: Double): Double;   begin Result := X / E6B_L_PER_USGAL; end;
class function TE6B.LToImpGal(const X: Double): Double;  begin Result := X / E6B_L_PER_IMPGAL; end;
class function TE6B.LToUsQt(const X: Double): Double;    begin Result := X / E6B_L_PER_USQT; end;
class function TE6B.LToImpQt(const X: Double): Double;   begin Result := X / E6B_L_PER_IMPQT; end;

class function TE6B.MlToL(const X: Double): Double;      begin Result := X / E6B_ML_PER_L; end;
class function TE6B.MlToUsGal(const X: Double): Double;  begin Result := X / (E6B_L_PER_USGAL * E6B_ML_PER_L); end;
class function TE6B.MlToImpGal(const X: Double): Double; begin Result := X / (E6B_L_PER_IMPGAL * E6B_ML_PER_L); end;
class function TE6B.MlToUsQt(const X: Double): Double;   begin Result := X / (E6B_L_PER_USQT * E6B_ML_PER_L); end;
class function TE6B.MlToImpQt(const X: Double): Double;  begin Result := X / (E6B_L_PER_IMPQT * E6B_ML_PER_L); end;

class function TE6B.UsGalToL(const X: Double): Double;      begin Result := X * E6B_L_PER_USGAL; end;
class function TE6B.UsGalToMl(const X: Double): Double;     begin Result := X * (E6B_L_PER_USGAL * E6B_ML_PER_L); end;
class function TE6B.UsGalToImpGal(const X: Double): Double; begin Result := X * (E6B_L_PER_USGAL / E6B_L_PER_IMPGAL); end;
class function TE6B.UsGalToUsQt(const X: Double): Double;   begin Result := X * E6B_QT_PER_GAL; end;
class function TE6B.UsGalToImpQt(const X: Double): Double;  begin Result := X * (E6B_L_PER_USGAL / E6B_L_PER_IMPQT); end;

class function TE6B.ImpGalToL(const X: Double): Double;     begin Result := X * E6B_L_PER_IMPGAL; end;
class function TE6B.ImpGalToMl(const X: Double): Double;    begin Result := X * (E6B_L_PER_IMPGAL * E6B_ML_PER_L); end;
class function TE6B.ImpGalToUsGal(const X: Double): Double; begin Result := X * (E6B_L_PER_IMPGAL / E6B_L_PER_USGAL); end;
class function TE6B.ImpGalToUsQt(const X: Double): Double;  begin Result := X * (E6B_L_PER_IMPGAL / E6B_L_PER_USQT); end;
class function TE6B.ImpGalToImpQt(const X: Double): Double; begin Result := X * E6B_QT_PER_GAL; end;

class function TE6B.UsQtToL(const X: Double): Double;       begin Result := X * E6B_L_PER_USQT; end;
class function TE6B.UsQtToMl(const X: Double): Double;      begin Result := X * (E6B_L_PER_USQT * E6B_ML_PER_L); end;
class function TE6B.UsQtToUsGal(const X: Double): Double;   begin Result := X / E6B_QT_PER_GAL; end;
class function TE6B.UsQtToImpGal(const X: Double): Double;  begin Result := X * (E6B_L_PER_USQT / E6B_L_PER_IMPGAL); end;
class function TE6B.UsQtToImpQt(const X: Double): Double;   begin Result := X * (E6B_L_PER_USQT / E6B_L_PER_IMPQT); end;

class function TE6B.ImpQtToL(const X: Double): Double;      begin Result := X * E6B_L_PER_IMPQT; end;
class function TE6B.ImpQtToMl(const X: Double): Double;     begin Result := X * (E6B_L_PER_IMPQT * E6B_ML_PER_L); end;
class function TE6B.ImpQtToUsGal(const X: Double): Double;  begin Result := X * (E6B_L_PER_IMPQT / E6B_L_PER_USGAL); end;
class function TE6B.ImpQtToImpGal(const X: Double): Double; begin Result := X / E6B_QT_PER_GAL; end;
class function TE6B.ImpQtToUsQt(const X: Double): Double;   begin Result := X * (E6B_L_PER_IMPQT / E6B_L_PER_USQT); end;

{ Mass & Fuel }
class function TE6B.LbToKg(const X: Double): Double; begin Result := X * E6B_KG_PER_LB; end;
class function TE6B.LbToMt(const X: Double): Double; begin Result := X * (E6B_KG_PER_LB / E6B_KG_PER_MT); end;
class function TE6B.KgToLb(const X: Double): Double; begin Result := X / E6B_KG_PER_LB; end;
class function TE6B.KgToMt(const X: Double): Double; begin Result := X / E6B_KG_PER_MT; end;
class function TE6B.MtToLb(const X: Double): Double; begin Result := X * (E6B_KG_PER_MT / E6B_KG_PER_LB); end;
class function TE6B.MtToKg(const X: Double): Double; begin Result := X * E6B_KG_PER_MT; end;

class function TE6B.FuelWeight(const ValInPounds, Density: Double): Double;
var
  Gallons, Litres: Double;
begin
  if (not IsNonNegFinite(ValInPounds)) or (not IsPosFinite(Density)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if ValInPounds = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  Gallons := ValInPounds / Density;
  if (not IsNonNegFinite(Gallons)) or (Gallons > E6B_DBL_MAX / E6B_L_PER_USGAL) then
  begin
    Result := -1.0;
    Exit;
  end;
  Litres := Gallons * E6B_L_PER_USGAL;
  if IsNonNegFinite(Litres) then Result := Litres else Result := -1.0;
end;

class function TE6B.LbToL(const X, Density: Double): Double;      begin Result := FuelWeight(X, Density); end;
class function TE6B.LbToUsGal(const X, Density: Double): Double;  begin Result := LToUsGal(FuelWeight(X, Density)); end;
class function TE6B.LbToImpGal(const X, Density: Double): Double; begin Result := LToImpGal(FuelWeight(X, Density)); end;
class function TE6B.KgToL(const X, Density: Double): Double;      begin Result := FuelWeight(KgToLb(X), Density); end;
class function TE6B.KgToUsGal(const X, Density: Double): Double;  begin Result := LToUsGal(FuelWeight(KgToLb(X), Density)); end;
class function TE6B.KgToImpGal(const X, Density: Double): Double; begin Result := LToImpGal(FuelWeight(KgToLb(X), Density)); end;
class function TE6B.MtToL(const X, Density: Double): Double;      begin Result := FuelWeight(MtToLb(X), Density); end;
class function TE6B.MtToUsGal(const X, Density: Double): Double;  begin Result := LToUsGal(FuelWeight(MtToLb(X), Density)); end;
class function TE6B.MtToImpGal(const X, Density: Double): Double; begin Result := LToImpGal(FuelWeight(MtToLb(X), Density)); end;

class function TE6B.UsGalToLb(const X, Density: Double): Double;  begin Result := X * Density; end;
class function TE6B.UsGalToKg(const X, Density: Double): Double;  begin Result := LbToKg(X * Density); end;
class function TE6B.UsGalToMt(const X, Density: Double): Double;  begin Result := LbToMt(X * Density); end;
class function TE6B.LToLb(const X, Density: Double): Double;      begin Result := LToUsGal(X) * Density; end;
class function TE6B.LToKg(const X, Density: Double): Double;      begin Result := LbToKg(LToUsGal(X) * Density); end;
class function TE6B.LToMt(const X, Density: Double): Double;      begin Result := LbToMt(LToUsGal(X) * Density); end;
class function TE6B.ImpGalToLb(const X, Density: Double): Double; begin Result := ImpGalToUsGal(X) * Density; end;
class function TE6B.ImpGalToKg(const X, Density: Double): Double; begin Result := LbToKg(ImpGalToUsGal(X) * Density); end;
class function TE6B.ImpGalToMt(const X, Density: Double): Double; begin Result := LbToMt(ImpGalToUsGal(X) * Density); end;

{ Pressure }
class function TE6B.InHgToHpa(const X: Double): Double;  begin Result := X * (E6B_PA_PER_INHG / E6B_PA_PER_HPA); end;
class function TE6B.InHgToMmHg(const X: Double): Double; begin Result := X * E6B_MMHG_PER_INHG; end;
class function TE6B.InHgToPa(const X: Double): Double;   begin Result := X * E6B_PA_PER_INHG; end;
class function TE6B.InHgToAtm(const X: Double): Double;  begin Result := X * (E6B_PA_PER_INHG / E6B_PA_PER_ATM); end;
class function TE6B.InHgToPsi(const X: Double): Double;  begin Result := X * (E6B_PA_PER_INHG / E6B_PA_PER_PSI); end;

class function TE6B.HpaToInHg(const X: Double): Double;  begin Result := X * (E6B_PA_PER_HPA / E6B_PA_PER_INHG); end;
class function TE6B.HpaToMmHg(const X: Double): Double;  begin Result := X * (E6B_PA_PER_HPA / E6B_PA_PER_MMHG); end;
class function TE6B.HpaToPa(const X: Double): Double;    begin Result := X * E6B_PA_PER_HPA; end;
class function TE6B.HpaToAtm(const X: Double): Double;   begin Result := X * (E6B_PA_PER_HPA / E6B_PA_PER_ATM); end;
class function TE6B.HpaToPsi(const X: Double): Double;   begin Result := X * (E6B_PA_PER_HPA / E6B_PA_PER_PSI); end;

class function TE6B.MmHgToInHg(const X: Double): Double; begin Result := X / E6B_MMHG_PER_INHG; end;
class function TE6B.MmHgToHpa(const X: Double): Double;  begin Result := X * (E6B_PA_PER_MMHG / E6B_PA_PER_HPA); end;
class function TE6B.MmHgToPa(const X: Double): Double;   begin Result := X * E6B_PA_PER_MMHG; end;
class function TE6B.MmHgToAtm(const X: Double): Double;  begin Result := X * (E6B_PA_PER_MMHG / E6B_PA_PER_ATM); end;
class function TE6B.MmHgToPsi(const X: Double): Double;  begin Result := X * (E6B_PA_PER_MMHG / E6B_PA_PER_PSI); end;

class function TE6B.PaToInHg(const X: Double): Double;   begin Result := X / E6B_PA_PER_INHG; end;
class function TE6B.PaToHpa(const X: Double): Double;    begin Result := X / E6B_PA_PER_HPA; end;
class function TE6B.PaToMmHg(const X: Double): Double;   begin Result := X / E6B_PA_PER_MMHG; end;
class function TE6B.PaToAtm(const X: Double): Double;    begin Result := X / E6B_PA_PER_ATM; end;
class function TE6B.PaToPsi(const X: Double): Double;    begin Result := X / E6B_PA_PER_PSI; end;

class function TE6B.AtmToInHg(const X: Double): Double;  begin Result := X * (E6B_PA_PER_ATM / E6B_PA_PER_INHG); end;
class function TE6B.AtmToHpa(const X: Double): Double;   begin Result := X * (E6B_PA_PER_ATM / E6B_PA_PER_HPA); end;
class function TE6B.AtmToMmHg(const X: Double): Double;  begin Result := X * (E6B_PA_PER_ATM / E6B_PA_PER_MMHG); end;
class function TE6B.AtmToPa(const X: Double): Double;    begin Result := X * E6B_PA_PER_ATM; end;
class function TE6B.AtmToPsi(const X: Double): Double;   begin Result := X * (E6B_PA_PER_ATM / E6B_PA_PER_PSI); end;

class function TE6B.PsiToInHg(const X: Double): Double;  begin Result := X * (E6B_PA_PER_PSI / E6B_PA_PER_INHG); end;
class function TE6B.PsiToHpa(const X: Double): Double;   begin Result := X * (E6B_PA_PER_PSI / E6B_PA_PER_HPA); end;
class function TE6B.PsiToMmHg(const X: Double): Double;  begin Result := X * (E6B_PA_PER_PSI / E6B_PA_PER_MMHG); end;
class function TE6B.PsiToPa(const X: Double): Double;    begin Result := X * E6B_PA_PER_PSI; end;
class function TE6B.PsiToAtm(const X: Double): Double;   begin Result := X * (E6B_PA_PER_PSI / E6B_PA_PER_ATM); end;

{ Speed }
class function TE6B.KtsToMph(const X: Double): Double; begin Result := X * (E6B_M_PER_NM / E6B_M_PER_SM); end;
class function TE6B.KtsToKmh(const X: Double): Double; begin Result := X * 1.852; end;
class function TE6B.KtsToMps(const X: Double): Double; begin Result := X * E6B_MPS_PER_KTS; end;
class function TE6B.KtsToFpm(const X: Double): Double; begin Result := X * (E6B_MPS_PER_KTS / E6B_MPS_PER_FPM); end;

class function TE6B.MphToKts(const X: Double): Double; begin Result := X * (E6B_M_PER_SM / E6B_M_PER_NM); end;
class function TE6B.MphToKmh(const X: Double): Double; begin Result := X * 1.609344; end;
class function TE6B.MphToMps(const X: Double): Double; begin Result := X * E6B_MPS_PER_MPH; end;
class function TE6B.MphToFpm(const X: Double): Double; begin Result := X * (E6B_FT_PER_SM / 60.0); end;

class function TE6B.KmhToKts(const X: Double): Double; begin Result := X / 1.852; end;
class function TE6B.KmhToMph(const X: Double): Double; begin Result := X / 1.609344; end;
class function TE6B.KmhToMps(const X: Double): Double; begin Result := X * E6B_MPS_PER_KMH; end;
class function TE6B.KmhToFpm(const X: Double): Double; begin Result := X * (E6B_MPS_PER_KMH / E6B_MPS_PER_FPM); end;

class function TE6B.MpsToKts(const X: Double): Double; begin Result := X / E6B_MPS_PER_KTS; end;
class function TE6B.MpsToMph(const X: Double): Double; begin Result := X / E6B_MPS_PER_MPH; end;
class function TE6B.MpsToKmh(const X: Double): Double; begin Result := X * 3.6; end;
class function TE6B.MpsToFpm(const X: Double): Double; begin Result := X / E6B_MPS_PER_FPM; end;

class function TE6B.FpmToKts(const X: Double): Double; begin Result := X * (E6B_MPS_PER_FPM / E6B_MPS_PER_KTS); end;
class function TE6B.FpmToMph(const X: Double): Double; begin Result := X * (60.0 / E6B_FT_PER_SM); end;
class function TE6B.FpmToKmh(const X: Double): Double; begin Result := X * (E6B_MPS_PER_FPM / E6B_MPS_PER_KMH); end;
class function TE6B.FpmToMps(const X: Double): Double; begin Result := X * E6B_MPS_PER_FPM; end;

{ ===========================================================================
  Core E6B Flight Computer Implementation
  =========================================================================== }

class function TE6B.GroundSpeed(const DistanceInNm, FlightTimeInMs: Double): Double;
var
  Hours, Gs: Double;
begin
  if (not IsNonNegFinite(DistanceInNm)) or (not IsPosFinite(FlightTimeInMs)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if DistanceInNm = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  Hours := FlightTimeInMs / E6B_MS_PER_HOUR;
  if (not IsPosFinite(Hours)) or ((Hours < 1.0) and (DistanceInNm > E6B_DBL_MAX * Hours)) then
  begin
    Result := -1.0;
    Exit;
  end;
  Gs := DistanceInNm / Hours;
  if IsNonNegFinite(Gs) then Result := Gs else Result := -1.0;
end;

class function TE6B.Distance(const SpeedInKts, FlightTimeInMs: Double): Double;
var
  Hours, Dist: Double;
begin
  if (not IsNonNegFinite(SpeedInKts)) or (not IsNonNegFinite(FlightTimeInMs)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if (SpeedInKts = 0.0) or (FlightTimeInMs = 0.0) then
  begin
    Result := 0.0;
    Exit;
  end;
  Hours := FlightTimeInMs / E6B_MS_PER_HOUR;
  if (Hours > 1.0) and (SpeedInKts > E6B_DBL_MAX / Hours) then
  begin
    Result := -1.0;
    Exit;
  end;
  Dist := SpeedInKts * Hours;
  if IsNonNegFinite(Dist) then Result := Dist else Result := -1.0;
end;

class function TE6B.FlightTime(const DistanceInNm, GroundSpeedInKts: Double): Double;
var
  Hours: Double;
begin
  if (not IsNonNegFinite(DistanceInNm)) or (not IsPosFinite(GroundSpeedInKts)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if DistanceInNm = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  if (GroundSpeedInKts < 1.0) and (DistanceInNm > E6B_DBL_MAX * GroundSpeedInKts) then
  begin
    Result := -1.0;
    Exit;
  end;
  Hours := DistanceInNm / GroundSpeedInKts;
  if Hours > E6B_DBL_MAX / E6B_MS_PER_HOUR then
  begin
    Result := -1.0;
    Exit;
  end;
  Result := Hours * E6B_MS_PER_HOUR;
end;

class function TE6B.EnduranceAndRange(const FuelOnBoardLb, FuelFlowPph,
  GroundSpeedKts: Double; out EnduranceInMs: Double): Double;
var
  EndHours, EndMs, RangeNm: Double;
begin
  EnduranceInMs := -1.0;
  if (not IsNonNegFinite(FuelOnBoardLb)) or (not IsPosFinite(FuelFlowPph)) or
     (not IsNonNegFinite(GroundSpeedKts)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if FuelOnBoardLb = 0.0 then
  begin
    EnduranceInMs := 0.0;
    Result := 0.0;
    Exit;
  end;
  EndHours := FuelOnBoardLb / FuelFlowPph;
  if (not IsNonNegFinite(EndHours)) or (EndHours > E6B_DBL_MAX / E6B_MS_PER_HOUR) then
  begin
    Result := -1.0;
    Exit;
  end;
  EndMs := EndHours * E6B_MS_PER_HOUR;
  if (GroundSpeedKts > 1.0) and (EndHours > E6B_DBL_MAX / GroundSpeedKts) then
  begin
    Result := -1.0;
    Exit;
  end;
  RangeNm := EndHours * GroundSpeedKts;
  if (not IsNonNegFinite(EndMs)) or (not IsNonNegFinite(RangeNm)) then
  begin
    Result := -1.0;
    Exit;
  end;
  EnduranceInMs := EndMs;
  Result := RangeNm;
end;

class function TE6B.EnduranceAndRange(const FuelOnBoardLb, FuelFlowPph,
  GroundSpeedKts: Double): Double;
var
  DummyMs: Double;
begin
  Result := EnduranceAndRange(FuelOnBoardLb, FuelFlowPph, GroundSpeedKts, DummyMs);
end;

class function TE6B.FuelConsumption(const FlightTimeInMs, FuelFlowPph: Double): Double;
var
  Hours, Fuel: Double;
begin
  if (not IsNonNegFinite(FlightTimeInMs)) or (not IsNonNegFinite(FuelFlowPph)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if (FlightTimeInMs = 0.0) or (FuelFlowPph = 0.0) then
  begin
    Result := 0.0;
    Exit;
  end;
  Hours := FlightTimeInMs / E6B_MS_PER_HOUR;
  if (Hours > 1.0) and (FuelFlowPph > E6B_DBL_MAX / Hours) then
  begin
    Result := -1.0;
    Exit;
  end;
  Fuel := Hours * FuelFlowPph;
  if IsNonNegFinite(Fuel) then Result := Fuel else Result := -1.0;
end;

class function TE6B.MagneticAndCompassHeading(const TrueHeadingRad, VariationRad,
  DeviationRad: Double; out CompassHeadingRad: Double): Double;
var
  MagHdg, CompHdg: Double;
begin
  CompassHeadingRad := -1.0;
  if (not IsFiniteDbl(TrueHeadingRad)) or (not IsFiniteDbl(VariationRad)) or
     (not IsFiniteDbl(DeviationRad)) then
  begin
    Result := -1.0;
    Exit;
  end;
  MagHdg := NormalizeRadians(E6BFMod(TrueHeadingRad, E6B_TWO_PI) +
                             E6BFMod(VariationRad, E6B_TWO_PI));
  CompHdg := NormalizeRadians(MagHdg + E6BFMod(DeviationRad, E6B_TWO_PI));
  CompassHeadingRad := CompHdg;
  Result := MagHdg;
end;

class function TE6B.MagneticAndCompassHeading(const TrueHeadingRad,
  VariationRad: Double): Double;
var
  Dummy: Double;
begin
  Result := MagneticAndCompassHeading(TrueHeadingRad, VariationRad, 0.0, Dummy);
end;

class function TE6B.TrueAirspeed(const PressureAltitudeFt, OutsideAirTempDegC,
  IndicatedAirspeed: Double): Double;
const
  MpsToKts  = 3600.0 / 1852.0;
  GammaAir  = 1.4;
  RAir      = 8314.32 / 28.964420;
  T0Kelvin  = 288.15;
var
  AltM, OatK, Delta, A0Kts, ALocalKts, VcRatio, QcP0, QcP, MachTerm, Mach, Tas: Double;
begin
  if (not IsFiniteDbl(PressureAltitudeFt)) or (not IsFiniteDbl(OutsideAirTempDegC)) or
     (not IsNonNegFinite(IndicatedAirspeed)) then
  begin
    Result := -1.0;
    Exit;
  end;
  OatK := OutsideAirTempDegC + E6B_KELVIN_OFFSET;
  if not IsPosFinite(OatK) then
  begin
    Result := -1.0;
    Exit;
  end;
  AltM := PressureAltitudeFt * E6B_M_PER_FT;
  Delta := IsaPressureRatio(AltM);
  if not IsPosFinite(Delta) then
  begin
    Result := -1.0;
    Exit;
  end;
  if IndicatedAirspeed = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  A0Kts := Sqrt(GammaAir * RAir * T0Kelvin) * MpsToKts;
  VcRatio := IndicatedAirspeed / A0Kts;
  if VcRatio > 1.0e40 then
  begin
    Result := -1.0;
    Exit;
  end;
  QcP0 := Power(1.0 + (0.2 * VcRatio * VcRatio), 3.5) - 1.0;
  QcP  := QcP0 / Delta;
  MachTerm := Power(QcP + 1.0, 2.0 / 7.0) - 1.0;
  if MachTerm < 0.0 then MachTerm := 0.0;
  Mach := Sqrt(5.0 * MachTerm);
  ALocalKts := Sqrt(GammaAir * RAir * OatK) * MpsToKts;
  Tas := Mach * ALocalKts;
  if IsNonNegFinite(Tas) then Result := Tas else Result := -1.0;
end;

class function TE6B.IndicatedAirspeed(const PressureAltitudeFt, OutsideAirTempDegC,
  TrueAirspeed: Double): Double;
const
  MpsToKts  = 3600.0 / 1852.0;
  GammaAir  = 1.4;
  RAir      = 8314.32 / 28.964420;
  T0Kelvin  = 288.15;
var
  AltM, OatK, Delta, A0Kts, ALocalKts, Mach, QcP, QcP0, IasTerm, Ias: Double;
begin
  if (not IsFiniteDbl(PressureAltitudeFt)) or (not IsFiniteDbl(OutsideAirTempDegC)) or
     (not IsNonNegFinite(TrueAirspeed)) then
  begin
    Result := -1.0;
    Exit;
  end;
  OatK := OutsideAirTempDegC + E6B_KELVIN_OFFSET;
  if not IsPosFinite(OatK) then
  begin
    Result := -1.0;
    Exit;
  end;
  AltM := PressureAltitudeFt * E6B_M_PER_FT;
  Delta := IsaPressureRatio(AltM);
  if not IsPosFinite(Delta) then
  begin
    Result := -1.0;
    Exit;
  end;
  if TrueAirspeed = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  ALocalKts := Sqrt(GammaAir * RAir * OatK) * MpsToKts;
  Mach := TrueAirspeed / ALocalKts;
  if Mach > 1.0e40 then
  begin
    Result := -1.0;
    Exit;
  end;
  QcP  := Power(1.0 + (0.2 * Mach * Mach), 3.5) - 1.0;
  QcP0 := QcP * Delta;
  IasTerm := Power(QcP0 + 1.0, 2.0 / 7.0) - 1.0;
  if IasTerm < 0.0 then IasTerm := 0.0;
  A0Kts := Sqrt(GammaAir * RAir * T0Kelvin) * MpsToKts;
  Ias := A0Kts * Sqrt(5.0 * IasTerm);
  if IsNonNegFinite(Ias) then Result := Ias else Result := -1.0;
end;

class function TE6B.DewPoint(const AirTemp: Double; const IsCelsius: Boolean;
  const RelativeHumidityPct: Double): Double;
const
  A = 17.625;
  B = 243.04;
var
  TempC, Gamma, DewC: Double;
begin
  if (not IsFiniteDbl(AirTemp)) or (not IsPosFinite(RelativeHumidityPct)) or
     (RelativeHumidityPct > 100.0) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  if IsCelsius then
  begin
    if (AirTemp < -100.0) or (AirTemp > 100.0) then
    begin
      Result := E6B_INVALID_TEMP;
      Exit;
    end;
    TempC := AirTemp;
  end
  else
  begin
    if (AirTemp < -148.0) or (AirTemp > 212.0) then
    begin
      Result := E6B_INVALID_TEMP;
      Exit;
    end;
    TempC := ((AirTemp - 32.0) * 5.0) / 9.0;
  end;
  if RelativeHumidityPct = 100.0 then
  begin
    Result := AirTemp;
    Exit;
  end;
  Gamma := Ln(RelativeHumidityPct / 100.0) + ((A * TempC) / (B + TempC));
  DewC := (B * Gamma) / (A - Gamma);
  if DewC > TempC then DewC := TempC;
  if IsCelsius then Result := DewC else Result := ((DewC * 9.0) / 5.0) + 32.0;
end;

class function TE6B.RelativeHumidity(const AirTemp: Double; const IsCelsius: Boolean;
  const DewPointTemp: Double): Double;
const
  A = 17.625;
  B = 243.04;
var
  TempC, DewC, Num, Den, Rh: Double;
begin
  if (not IsFiniteDbl(AirTemp)) or (not IsFiniteDbl(DewPointTemp)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if IsCelsius then
  begin
    if (AirTemp < -100.0) or (AirTemp > 100.0) or (DewPointTemp < -200.0) or
       (DewPointTemp > AirTemp) then
    begin
      Result := -1.0;
      Exit;
    end;
    TempC := AirTemp;
    DewC  := DewPointTemp;
  end
  else
  begin
    if (AirTemp < -148.0) or (AirTemp > 212.0) or (DewPointTemp < -328.0) or
       (DewPointTemp > AirTemp) then
    begin
      Result := -1.0;
      Exit;
    end;
    TempC := ((AirTemp - 32.0) * 5.0) / 9.0;
    DewC  := ((DewPointTemp - 32.0) * 5.0) / 9.0;
  end;
  if DewC = TempC then
  begin
    Result := 100.0;
    Exit;
  end;
  Num := A * B * (DewC - TempC);
  Den := (B + DewC) * (B + TempC);
  Rh := 100.0 * Exp(Num / Den);
  if Rh < 0.0 then Rh := 0.0
  else if Rh > 100.0 then Rh := 100.0;
  Result := Rh;
end;

class function TE6B.WindCorrectionAngle(const TrueCourseRad, TrueAirspeedKts,
  WindDirectionRad, WindSpeedKts: Double; out HeadingRad, GroundSpeedKts: Double): Double;
var
  AngleDiff, SinWca, Wca, CosWca, Gs, Hdg: Double;
begin
  HeadingRad := -1.0;
  GroundSpeedKts := -1.0;
  if (not IsFiniteDbl(TrueCourseRad)) or (not IsPosFinite(TrueAirspeedKts)) or
     (not IsFiniteDbl(WindDirectionRad)) or (not IsNonNegFinite(WindSpeedKts)) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;
  AngleDiff := E6BFMod(WindDirectionRad, E6B_TWO_PI) - E6BFMod(TrueCourseRad, E6B_TWO_PI);
  SinWca := (WindSpeedKts / TrueAirspeedKts) * Sin(AngleDiff);
  if (not IsFiniteDbl(SinWca)) or (Abs(SinWca) > 1.0) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;
  Wca := SafeArcSin(SinWca);
  CosWca := Sqrt(Max(0.0, 1.0 - (SinWca * SinWca)));
  Gs := (TrueAirspeedKts * CosWca) - (WindSpeedKts * Cos(AngleDiff));
  if (not IsFiniteDbl(Gs)) or (Gs < 0.0) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;
  Hdg := NormalizeRadians(E6BFMod(TrueCourseRad, E6B_TWO_PI) + Wca);
  HeadingRad := Hdg;
  GroundSpeedKts := Gs;
  Result := Wca;
end;

class function TE6B.GetWindCorrectionAngle(const Tas, Crs, WindDir, WindSpeed: Double;
  out Wca, Gs, Hdg: Double): Boolean;
var
  OutHdg, OutGs, OutWca: Double;
begin
  OutWca := WindCorrectionAngle(Crs, Tas, WindDir, WindSpeed, OutHdg, OutGs);
  if OutWca = E6B_INVALID_ANGLE then
  begin
    Wca := 0.0;
    Gs  := 0.0;
    Hdg := 0.0;
    Result := False;
    Exit;
  end;
  Wca := OutWca;
  Gs  := OutGs;
  Hdg := OutHdg;
  Result := True;
end;

class function TE6B.WindDirection(const HeadingRad, CourseRad, TrueAirspeedKts,
  GroundSpeedKts: Double; out WindSpeedKts: Double): Double;
var
  H, C, Wx, Wy, WSpd, WDir: Double;
begin
  WindSpeedKts := -1.0;
  if (not IsFiniteDbl(HeadingRad)) or (not IsFiniteDbl(CourseRad)) or
     (not IsNonNegFinite(TrueAirspeedKts)) or (not IsNonNegFinite(GroundSpeedKts)) then
  begin
    Result := -1.0;
    Exit;
  end;
  H := E6BFMod(HeadingRad, E6B_TWO_PI);
  C := E6BFMod(CourseRad, E6B_TWO_PI);
  Wx := (TrueAirspeedKts * Sin(H)) - (GroundSpeedKts * Sin(C));
  Wy := (TrueAirspeedKts * Cos(H)) - (GroundSpeedKts * Cos(C));
  WSpd := Hypot(Wx, Wy);
  if not IsNonNegFinite(WSpd) then
  begin
    Result := -1.0;
    Exit;
  end;
  if WSpd = 0.0 then
    WDir := 0.0
  else
    WDir := NormalizeRadians(ArcTan2(Wx, Wy));
  WindSpeedKts := WSpd;
  Result := WDir;
end;

class function TE6B.TasToGs(const TasKts, MagVarRad, CourseRad, WindSpeedKts,
  WindDirRad: Double; out WcaRad, GsKts, MagHdgRad: Double): Boolean;
var
  TrueHdg, OutGs, OutWca, OutMag: Double;
begin
  WcaRad := 0.0;
  GsKts := 0.0;
  MagHdgRad := 0.0;
  if not IsFiniteDbl(MagVarRad) then
  begin
    Result := False;
    Exit;
  end;
  OutWca := WindCorrectionAngle(CourseRad, TasKts, WindDirRad, WindSpeedKts, TrueHdg, OutGs);
  if OutWca = E6B_INVALID_ANGLE then
  begin
    Result := False;
    Exit;
  end;
  OutMag := MagneticAndCompassHeading(TrueHdg, MagVarRad);
  if OutMag < 0.0 then
  begin
    Result := False;
    Exit;
  end;
  WcaRad := OutWca;
  GsKts := OutGs;
  MagHdgRad := OutMag;
  Result := True;
end;

{ ===========================================================================
  Elapsed Time Decomposition (Exact Proleptic Gregorian Calendar)
  =========================================================================== }

class function TE6B.FormatElapsedTimeU64(const ElapsedTimeMs: UInt64;
  out Centuries: Int64; out Years, Months, Days, Hours, Minutes, Seconds,
  Milliseconds: Integer): Boolean;
const
  MsPerSec: UInt64  = 1000;
  MsPerMin: UInt64  = 60000;
  MsPerHr: UInt64   = 3600000;
  MsPerDay: UInt64  = 86400000;
  DaysPer400Y: UInt64 = 146097;
  DaysInMonth: array[0..11] of Integer = (31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31);
var
  TotalDays, RemMs, Cycles400, TotalY: UInt64;
  Y, M, Dim: Integer;
  IsLeap: Boolean;
begin
  TotalDays := ElapsedTimeMs div MsPerDay;
  RemMs     := ElapsedTimeMs mod MsPerDay;

  Hours        := Integer(RemMs div MsPerHr);  RemMs := RemMs mod MsPerHr;
  Minutes      := Integer(RemMs div MsPerMin); RemMs := RemMs mod MsPerMin;
  Seconds      := Integer(RemMs div MsPerSec);
  Milliseconds := Integer(RemMs mod MsPerSec);

  Cycles400 := TotalDays div DaysPer400Y;
  TotalDays := TotalDays mod DaysPer400Y;
  TotalY    := Cycles400 * 400;

  { Walk years from proleptic Gregorian epoch year 0001 (matches e6b.c) }
  Y := 1;
  while True do
  begin
    IsLeap := ((Y mod 4 = 0) and (Y mod 100 <> 0)) or (Y mod 400 = 0);
    if IsLeap then
    begin
      if TotalDays < 366 then Break;
      Dec(TotalDays, 366);
    end
    else
    begin
      if TotalDays < 365 then Break;
      Dec(TotalDays, 365);
    end;
    Inc(Y);
    Inc(TotalY);
  end;

  IsLeap := ((Y mod 4 = 0) and (Y mod 100 <> 0)) or (Y mod 400 = 0);
  M := 0;
  while M < 12 do
  begin
    Dim := DaysInMonth[M];
    if (M = 1) and IsLeap then Dim := 29;
    if TotalDays < UInt64(Dim) then Break;
    Dec(TotalDays, UInt64(Dim));
    Inc(M);
  end;

  Centuries := Int64(TotalY div 100);
  Years     := Integer(TotalY mod 100);
  Months    := M;
  Days      := Integer(TotalDays);
  Result    := True;
end;

class function TE6B.FormatElapsedTimeU64(const ElapsedTimeMs: UInt64;
  out Hours, Minutes, Seconds: Integer): Boolean;
var
  TotalSec: UInt64;
begin
  TotalSec := ElapsedTimeMs div 1000;
  Hours    := Integer(TotalSec div 3600);
  Minutes  := Integer((TotalSec mod 3600) div 60);
  Seconds  := Integer(TotalSec mod 60);
  Result   := True;
end;

class function TE6B.FormatElapsedTime(const ElapsedTimeMs: Double;
  out Centuries: Int64; out Years, Months, Days, Hours, Minutes, Seconds,
  Milliseconds: Integer): Boolean;
var
  Rounded: Double;
begin
  Centuries := 0; Years := 0; Months := 0; Days := 0;
  Hours := 0; Minutes := 0; Seconds := 0; Milliseconds := 0;
  if (not IsNonNegFinite(ElapsedTimeMs)) or (ElapsedTimeMs > 1.8446744e19) then
  begin
    Result := False;
    Exit;
  end;
  Rounded := Floor(ElapsedTimeMs + 0.5);
  Result := FormatElapsedTimeU64(UInt64(Trunc(Rounded)), Centuries, Years, Months,
    Days, Hours, Minutes, Seconds, Milliseconds);
end;

class function TE6B.FormatElapsedTime(const ElapsedTimeMs: Double;
  out Hours, Minutes, Seconds: Integer): Boolean;
var
  Rounded: Double;
begin
  Hours := 0; Minutes := 0; Seconds := 0;
  if (not IsNonNegFinite(ElapsedTimeMs)) or (ElapsedTimeMs > 1.8446744e19) then
  begin
    Result := False;
    Exit;
  end;
  Rounded := Floor(ElapsedTimeMs + 0.5);
  Result := FormatElapsedTimeU64(UInt64(Trunc(Rounded)), Hours, Minutes, Seconds);
end;


{ ===========================================================================
  METAR / SPECI / TAF Buffer Decoder (Zero-Dependency)
  =========================================================================== }

function MetarIsSpace(const C: Char): Boolean; inline;
begin
  Result := (C = ' ') or (C = #9) or (C = #13) or (C = #10) or (C = #12) or (C = #11);
end;

function MetarIsDigit(const C: Char): Boolean; inline;
begin
  Result := (C >= '0') and (C <= '9');
end;

function MetarIsAlpha(const C: Char): Boolean; inline;
begin
  Result := ((C >= 'A') and (C <= 'Z')) or ((C >= 'a') and (C <= 'z'));
end;

function MetarToUpper(const C: Char): Char; inline;
begin
  if (C >= 'a') and (C <= 'z') then
    Result := Chr(Ord(C) - (Ord('a') - Ord('A')))
  else
    Result := C;
end;

function MetarNextToken(const Buf: string; var PosIdx: Integer; out Tok: string): Integer;
var
  LenBuf, StartIdx, EndIdx, OutLen, I: Integer;
begin
  Tok := '';
  LenBuf := Length(Buf);
  while (PosIdx <= LenBuf) and MetarIsSpace(Buf[PosIdx]) do
    Inc(PosIdx);
  if PosIdx > LenBuf then
  begin
    Result := 0;
    Exit;
  end;
  StartIdx := PosIdx;
  while (PosIdx <= LenBuf) and (not MetarIsSpace(Buf[PosIdx])) do
    Inc(PosIdx);
  EndIdx := PosIdx - 1;
  { Strip trailing WMO/ICAO end-of-bulletin '=' markers }
  while (EndIdx >= StartIdx) and (Buf[EndIdx] = '=') do
    Dec(EndIdx);
  OutLen := EndIdx - StartIdx + 1;
  if OutLen <= 0 then
  begin
    Result := 0;
    Exit;
  end;
  SetLength(Tok, OutLen);
  for I := 1 to OutLen do
    Tok[I] := MetarToUpper(Buf[StartIdx + I - 1]);
  Result := OutLen;
end;

function MetarParseDigits(const S: string; const StartIdx, Count: Integer;
  out Val: Integer): Boolean;
var
  I, V: Integer;
  C: Char;
begin
  Val := 0;
  if (Count <= 0) or (StartIdx < 1) or (StartIdx + Count - 1 > Length(S)) then
  begin
    Result := False;
    Exit;
  end;
  V := 0;
  for I := 0 to Count - 1 do
  begin
    C := S[StartIdx + I];
    if not MetarIsDigit(C) then
    begin
      Result := False;
      Exit;
    end;
    V := (V * 10) + (Ord(C) - Ord('0'));
  end;
  Val := V;
  Result := True;
end;

function MetarIsValidPeriod(const Tok: string): Boolean;
var
  A, B: Integer;
begin
  Result := (Length(Tok) = 9) and (Tok[5] = '/') and
            MetarParseDigits(Tok, 1, 4, A) and
            MetarParseDigits(Tok, 6, 4, B);
end;

function MetarIsIssueTime(const Tok: string): Boolean;
var
  V: Integer;
begin
  Result := (Length(Tok) = 7) and (Tok[7] = 'Z') and
            MetarParseDigits(Tok, 1, 6, V);
end;

function MetarIsStationIcao(const Tok: string): Boolean;
var
  I: Integer;
begin
  if (Length(Tok) <> 4) or (not MetarIsAlpha(Tok[1])) then
  begin
    Result := False;
    Exit;
  end;
  for I := 2 to 4 do
  begin
    if (not MetarIsAlpha(Tok[I])) and (not MetarIsDigit(Tok[I])) then
    begin
      Result := False;
      Exit;
    end;
  end;
  if (Tok = 'AUTO') or (Tok = 'CORR') or (Tok = 'PROB') or (Tok = 'RMK') then
  begin
    Result := False;
    Exit;
  end;
  Result := True;
end;

function MetarParseWindToken(const Tok: string; out IsVar: Boolean;
  out DirRad, SpdKts, GustKts: Double): Boolean;
const
  MpsToKts = 3600.0 / 1852.0;
  KmhToKts = 1.0 / 1.852;
var
  Len, BodyLen, PosIdx, SpdStart, SpdLen, GLen: Integer;
  UnitScale: Double;
  DirDeg, Spd, Gust: Integer;
begin
  IsVar := False;
  DirRad := -1.0;
  SpdKts := -1.0;
  GustKts := 0.0;
  Len := Length(Tok);
  if Len < 7 then
  begin
    Result := False;
    Exit;
  end;
  if (Tok[Len - 1] = 'K') and (Tok[Len] = 'T') then
  begin
    BodyLen := Len - 2;
    UnitScale := 1.0;
  end
  else if (Tok[Len - 2] = 'M') and (Tok[Len - 1] = 'P') and (Tok[Len] = 'S') then
  begin
    BodyLen := Len - 3;
    UnitScale := MpsToKts;
  end
  else if (Tok[Len - 2] = 'K') and (Tok[Len - 1] = 'M') and (Tok[Len] = 'H') then
  begin
    BodyLen := Len - 3;
    UnitScale := KmhToKts;
  end
  else
  begin
    Result := False;
    Exit;
  end;

  if BodyLen < 5 then
  begin
    Result := False;
    Exit;
  end;

  DirDeg := 0;
  if (Tok[1] = 'V') and (Tok[2] = 'R') and (Tok[3] = 'B') then
    IsVar := True
  else
  begin
    if (not MetarParseDigits(Tok, 1, 3, DirDeg)) or (DirDeg > 360) then
    begin
      Result := False;
      Exit;
    end;
  end;

  PosIdx := 4;
  SpdStart := PosIdx;
  while (PosIdx <= BodyLen) and MetarIsDigit(Tok[PosIdx]) do
    Inc(PosIdx);
  SpdLen := PosIdx - SpdStart;
  if (SpdLen < 2) or (SpdLen > 3) or (not MetarParseDigits(Tok, SpdStart, SpdLen, Spd)) then
  begin
    Result := False;
    Exit;
  end;

  Gust := 0;
  if PosIdx <= BodyLen then
  begin
    if Tok[PosIdx] <> 'G' then
    begin
      Result := False;
      Exit;
    end;
    Inc(PosIdx);
    GLen := BodyLen - PosIdx + 1;
    if (GLen < 2) or (GLen > 3) or (not MetarParseDigits(Tok, PosIdx, GLen, Gust)) then
    begin
      Result := False;
      Exit;
    end;
  end;

  if IsVar then
    DirRad := -1.0
  else
    DirRad := NormalizeRadians(Double(DirDeg) * E6B_RADIANS);
  SpdKts  := Double(Spd) * UnitScale;
  GustKts := Double(Gust) * UnitScale;
  Result  := True;
end;

function MetarParseWindVarSector(const Tok: string; out FromRad, ToRad: Double): Boolean;
var
  A, B: Integer;
begin
  FromRad := -1.0;
  ToRad   := -1.0;
  if (Length(Tok) <> 7) or (Tok[4] <> 'V') then
  begin
    Result := False;
    Exit;
  end;
  if (not MetarParseDigits(Tok, 1, 3, A)) or (not MetarParseDigits(Tok, 5, 3, B)) then
  begin
    Result := False;
    Exit;
  end;
  if (A > 360) or (B > 360) then
  begin
    Result := False;
    Exit;
  end;
  FromRad := NormalizeRadians(Double(A) * E6B_RADIANS);
  ToRad   := NormalizeRadians(Double(B) * E6B_RADIANS);
  Result  := True;
end;

function MetarParseVisSm(const Tok: string; const WholePrefix: Double;
  out VisM: Double): Boolean;
var
  Len, StartIdx, BodyEnd, SlashIdx, I, Num, Den, Whole: Integer;
  HasSlash: Boolean;
  Sm: Double;
begin
  VisM := -1.0;
  Len := Length(Tok);
  if (Len < 3) or (Tok[Len - 1] <> 'S') or (Tok[Len] <> 'M') then
  begin
    Result := False;
    Exit;
  end;
  BodyEnd := Len - 2;
  StartIdx := 1;
  if (Tok[1] = 'P') or (Tok[1] = 'M') then
    StartIdx := 2;
  if StartIdx > BodyEnd then
  begin
    Result := False;
    Exit;
  end;

  HasSlash := False;
  SlashIdx := 0;
  for I := StartIdx to BodyEnd do
  begin
    if Tok[I] = '/' then
    begin
      if HasSlash then
      begin
        Result := False;
        Exit;
      end;
      HasSlash := True;
      SlashIdx := I;
    end
    else if not MetarIsDigit(Tok[I]) then
    begin
      Result := False;
      Exit;
    end;
  end;

  if HasSlash then
  begin
    if (SlashIdx <= StartIdx) or (SlashIdx >= BodyEnd) then
    begin
      Result := False;
      Exit;
    end;
    if (not MetarParseDigits(Tok, StartIdx, SlashIdx - StartIdx, Num)) or
       (not MetarParseDigits(Tok, SlashIdx + 1, BodyEnd - SlashIdx, Den)) or
       (Den <= 0) then
    begin
      Result := False;
      Exit;
    end;
    Sm := WholePrefix + (Double(Num) / Double(Den));
  end
  else
  begin
    if not MetarParseDigits(Tok, StartIdx, BodyEnd - StartIdx + 1, Whole) then
    begin
      Result := False;
      Exit;
    end;
    Sm := Double(Whole);
  end;

  VisM := TE6B.SmToM(Sm);
  Result := True;
end;

function MetarParseVisMetric(const Tok: string; out VisM: Double): Boolean;
var
  Len, V: Integer;
  Suf: string;
begin
  VisM := -1.0;
  Len := Length(Tok);
  if (Len >= 4) and MetarParseDigits(Tok, 1, 4, V) then
  begin
    if Len = 4 then
    begin
      VisM := Double(V);
      Result := True;
      Exit;
    end;
    Suf := Copy(Tok, 5, Len - 4);
    if (Suf = 'NDV') or (Suf = 'N') or (Suf = 'NE') or (Suf = 'E') or
       (Suf = 'SE') or (Suf = 'S') or (Suf = 'SW') or (Suf = 'W') or (Suf = 'NW') then
    begin
      VisM := Double(V);
      Result := True;
      Exit;
    end;
    Result := False;
    Exit;
  end;

  if (Len >= 3) and (Len <= 4) and (Tok[Len - 1] = 'K') and (Tok[Len] = 'M') then
  begin
    if MetarParseDigits(Tok, 1, Len - 2, V) then
    begin
      VisM := Double(V) * 1000.0;
      Result := True;
      Exit;
    end;
  end;

  Result := False;
end;

function MetarParseCloudToken(const Tok: string; out Layer: TE6BCloudLayer): Boolean;
var
  Len, HPos, HHundreds: Integer;
  Cov: TE6BCloudCover;
  HeightFt: Double;
  IsCb, IsTcu: Boolean;
  Suf: string;
begin
  Layer.Cover    := ccNone;
  Layer.HeightFt := -1.0;
  Layer.IsCb     := False;
  Layer.IsTcu    := False;

  if (Tok = 'SKC') or (Tok = 'CLR') or (Tok = 'NSC') or (Tok = 'NCD') then
  begin
    Layer.Cover := ccSkc;
    Result := True;
    Exit;
  end;

  Len := Length(Tok);
  if (Len >= 5) and (Tok[1] = 'V') and (Tok[2] = 'V') then
  begin
    Cov  := ccVv;
    HPos := 3;
  end
  else if Len >= 6 then
  begin
    if (Tok[1] = 'F') and (Tok[2] = 'E') and (Tok[3] = 'W') then
    begin
      Cov := ccFew; HPos := 4;
    end
    else if (Tok[1] = 'S') and (Tok[2] = 'C') and (Tok[3] = 'T') then
    begin
      Cov := ccSct; HPos := 4;
    end
    else if (Tok[1] = 'B') and (Tok[2] = 'K') and (Tok[3] = 'N') then
    begin
      Cov := ccBkn; HPos := 4;
    end
    else if (Tok[1] = 'O') and (Tok[2] = 'V') and (Tok[3] = 'C') then
    begin
      Cov := ccOvc; HPos := 4;
    end
    else
    begin
      Result := False;
      Exit;
    end;
  end
  else
  begin
    Result := False;
    Exit;
  end;

  if HPos + 2 > Len then
  begin
    Result := False;
    Exit;
  end;

  if (Tok[HPos] = '/') and (Tok[HPos + 1] = '/') and (Tok[HPos + 2] = '/') then
    HeightFt := -1.0
  else if MetarParseDigits(Tok, HPos, 3, HHundreds) then
    HeightFt := Double(HHundreds) * 100.0
  else
  begin
    Result := False;
    Exit;
  end;

  IsCb  := False;
  IsTcu := False;
  if HPos + 3 <= Len then
  begin
    Suf := Copy(Tok, HPos + 3, Len - (HPos + 2));
    if Suf = 'CB' then
      IsCb := True
    else if Suf = 'TCU' then
      IsTcu := True
    else if Suf <> '///' then
    begin
      Result := False;
      Exit;
    end;
  end;

  Layer.Cover    := Cov;
  Layer.HeightFt := HeightFt;
  Layer.IsCb     := IsCb;
  Layer.IsTcu    := IsTcu;
  Result         := True;
end;

function MetarParseSignedTemp2(const S: string; const StartIdx, Count: Integer;
  out OutC: Double): Boolean;
var
  Val: Integer;
begin
  OutC := E6B_INVALID_TEMP;
  if (Count = 3) and (S[StartIdx] = 'M') then
  begin
    if not MetarParseDigits(S, StartIdx + 1, 2, Val) then
    begin
      Result := False;
      Exit;
    end;
    OutC := -Double(Val);
    Result := True;
  end
  else if Count = 2 then
  begin
    if not MetarParseDigits(S, StartIdx, 2, Val) then
    begin
      Result := False;
      Exit;
    end;
    OutC := Double(Val);
    Result := True;
  end
  else
    Result := False;
end;

function MetarParseTempDewToken(const Tok: string; out HasT: Boolean; out TC: Double;
  out HasTd: Boolean; out TdC: Double): Boolean;
var
  Len, I, SlashIdx, RightLen: Integer;
  Found: Boolean;
  TV, TdV: Double;
begin
  HasT  := False;
  TC    := E6B_INVALID_TEMP;
  HasTd := False;
  TdC   := E6B_INVALID_TEMP;

  Len := Length(Tok);
  if (Len < 3) or (Len > 7) then
  begin
    Result := False;
    Exit;
  end;

  Found := False;
  SlashIdx := 0;
  for I := 1 to Len do
  begin
    if Tok[I] = '/' then
    begin
      if Found then
      begin
        Result := False;
        Exit;
      end;
      Found := True;
      SlashIdx := I;
    end;
  end;
  if (not Found) or (SlashIdx < 3) or (SlashIdx > 4) then
  begin
    Result := False;
    Exit;
  end;

  if not MetarParseSignedTemp2(Tok, 1, SlashIdx - 1, TV) then
  begin
    Result := False;
    Exit;
  end;

  RightLen := Len - SlashIdx;
  if (RightLen = 0) or
     ((RightLen = 2) and (Tok[SlashIdx + 1] = '/') and (Tok[SlashIdx + 2] = '/')) or
     ((RightLen = 3) and (Tok[SlashIdx + 1] = '/') and (Tok[SlashIdx + 2] = '/') and
      (Tok[SlashIdx + 3] = '/')) then
  begin
    HasT  := True;
    TC    := TV;
    HasTd := False;
    TdC   := E6B_INVALID_TEMP;
    Result := True;
    Exit;
  end;

  if not MetarParseSignedTemp2(Tok, SlashIdx + 1, RightLen, TdV) then
  begin
    Result := False;
    Exit;
  end;

  HasT  := True;
  TC    := TV;
  HasTd := True;
  TdC   := TdV;
  Result := True;
end;

function MetarParseAltimeterToken(const Tok: string; out OutHpa: Double): Boolean;
var
  Len, V: Integer;
begin
  OutHpa := -1.0;
  Len := Length(Tok);

  if (Len = 5) and (Tok[1] = 'Q') and MetarParseDigits(Tok, 2, 4, V) then
  begin
    if (V >= 800) and (V <= 1100) then
    begin
      OutHpa := Double(V);
      Result := True;
      Exit;
    end;
    Result := False;
    Exit;
  end;

  if (Len = 5) and (Tok[1] = 'A') and MetarParseDigits(Tok, 2, 4, V) then
  begin
    if (V >= 2500) and (V <= 3300) then
    begin
      OutHpa := TE6B.InhgToHpa(Double(V) / 100.0);
      Result := True;
      Exit;
    end;
    Result := False;
    Exit;
  end;

  if (Len = 10) and (Copy(Tok, 1, 3) = 'QNH') and (Copy(Tok, 8, 3) = 'INS') and
     MetarParseDigits(Tok, 4, 4, V) then
  begin
    if (V >= 2500) and (V <= 3300) then
    begin
      OutHpa := TE6B.InhgToHpa(Double(V) / 100.0);
      Result := True;
      Exit;
    end;
    Result := False;
    Exit;
  end;

  if ((Len = 7) or ((Len = 10) and (Copy(Tok, 8, 3) = 'HPA'))) and
     (Copy(Tok, 1, 3) = 'QNH') and MetarParseDigits(Tok, 4, 4, V) then
  begin
    if (V >= 800) and (V <= 1100) then
    begin
      OutHpa := Double(V);
      Result := True;
      Exit;
    end;
    Result := False;
    Exit;
  end;

  Result := False;
end;

function MetarParseRmkPreciseTemp(const Tok: string; out OutTC: Double;
  out OutHasTd: Boolean; out OutTdC: Double): Boolean;
var
  Len, TTenths, TdTenths: Integer;
begin
  OutTC    := E6B_INVALID_TEMP;
  OutHasTd := False;
  OutTdC   := E6B_INVALID_TEMP;
  Len := Length(Tok);
  if ((Len <> 5) and (Len <> 9)) or (Tok[1] <> 'T') then
  begin
    Result := False;
    Exit;
  end;
  if ((Tok[2] <> '0') and (Tok[2] <> '1')) or (not MetarParseDigits(Tok, 3, 3, TTenths)) then
  begin
    Result := False;
    Exit;
  end;
  if Tok[2] = '1' then
    OutTC := -(Double(TTenths) / 10.0)
  else
    OutTC := Double(TTenths) / 10.0;

  if Len = 9 then
  begin
    if ((Tok[6] <> '0') and (Tok[6] <> '1')) or (not MetarParseDigits(Tok, 7, 3, TdTenths)) then
    begin
      Result := False;
      Exit;
    end;
    OutHasTd := True;
    if Tok[6] = '1' then
      OutTdC := -(Double(TdTenths) / 10.0)
    else
      OutTdC := Double(TdTenths) / 10.0;
  end;
  Result := True;
end;

procedure InitMetarChange(out Chg: TE6BMetarChange);
var
  I: Integer;
begin
  Chg.ChangeType    := '';
  Chg.Period        := '';
  Chg.HasWind       := False;
  Chg.WindVariable  := False;
  Chg.WindDirRad    := -1.0;
  Chg.WindSpeedKts  := -1.0;
  Chg.WindGustKts   := 0.0;
  Chg.HasVisibility := False;
  Chg.VisibilityM   := -1.0;
  Chg.Cavok         := False;
  Chg.HasCeiling    := False;
  Chg.CeilingFt     := -1.0;
  Chg.LowestCloudFt := -1.0;
  Chg.CloudCount    := 0;
  for I := 0 to E6B_METAR_MAX_CLOUDS - 1 do
  begin
    Chg.Clouds[I].Cover    := ccNone;
    Chg.Clouds[I].HeightFt := -1.0;
    Chg.Clouds[I].IsCb     := False;
    Chg.Clouds[I].IsTcu    := False;
  end;
end;

procedure InitMetar(out M: TE6BMetar);
var
  I: Integer;
begin
  M.ReportType       := rtUnknown;
  M.Station          := '';
  M.IssueTime        := '';
  M.ValidPeriod      := '';
  M.IsAuto           := False;
  M.IsAmended        := False;
  M.IsCorrected      := False;
  M.Cavok            := False;
  M.HasWind          := False;
  M.WindVariable     := False;
  M.WindDirRad       := -1.0;
  M.WindSpeedKts     := -1.0;
  M.WindGustKts      := 0.0;
  M.HasWindVarSector := False;
  M.WindVarFromRad   := -1.0;
  M.WindVarToRad     := -1.0;
  M.HasVisibility    := False;
  M.VisibilityM      := -1.0;
  M.HasCeiling       := False;
  M.CeilingFt        := -1.0;
  M.LowestCloudFt    := -1.0;
  M.CloudCount       := 0;
  for I := 0 to E6B_METAR_MAX_CLOUDS - 1 do
  begin
    M.Clouds[I].Cover    := ccNone;
    M.Clouds[I].HeightFt := -1.0;
    M.Clouds[I].IsCb     := False;
    M.Clouds[I].IsTcu    := False;
  end;
  M.HasTemperature   := False;
  M.TemperatureC     := E6B_INVALID_TEMP;
  M.HasDewpoint      := False;
  M.DewpointC        := E6B_INVALID_TEMP;
  M.HasAltimeter     := False;
  M.AltimeterHpa     := -1.0;
  M.ChangeCount      := 0;
  for I := 0 to E6B_METAR_MAX_CHANGES - 1 do
    InitMetarChange(M.Changes[I]);
end;

procedure MetarRecordCloud(const Layer: TE6BCloudLayer;
  var Arr: array of TE6BCloudLayer; var Count: Integer;
  var HasCeiling: Boolean; var CeilingFt, LowestCloudFt: Double);
begin
  if Count < E6B_METAR_MAX_CLOUDS then
  begin
    Arr[Count] := Layer;
    Inc(Count);
  end;
  if Layer.HeightFt >= 0.0 then
  begin
    if Layer.Cover >= ccFew then
    begin
      if (LowestCloudFt < 0.0) or (Layer.HeightFt < LowestCloudFt) then
        LowestCloudFt := Layer.HeightFt;
    end;
    if (Layer.Cover = ccBkn) or (Layer.Cover = ccOvc) or (Layer.Cover = ccVv) then
    begin
      if (not HasCeiling) or (Layer.HeightFt < CeilingFt) then
      begin
        CeilingFt  := Layer.HeightFt;
        HasCeiling := True;
      end;
    end;
  end;
end;

function MetarIsChangeKeyword(const Tok: string): Boolean;
var
  Dummy: Integer;
begin
  if (Tok = 'BECMG') or (Tok = 'TEMPO') or (Tok = 'PROB30') or (Tok = 'PROB40') then
  begin
    Result := True;
    Exit;
  end;
  if (Length(Tok) = 8) and (Tok[1] = 'F') and (Tok[2] = 'M') and
     MetarParseDigits(Tok, 3, 6, Dummy) then
  begin
    Result := True;
    Exit;
  end;
  Result := False;
end;

class function TE6B.DecodeMetar(const Buffer: string; out Metar: TE6BMetar): Boolean;
var
  PosIdx, TokLen, ActiveChange, PendingVisWhole: Integer;
  Tok: string;
  InRmk, DecodedAny: Boolean;
  D1, D2, D3: Integer;
  RT, RTd, WDir, WSpd, WGust, VFrom, VTo, VisM, TC, TdC, Hpa, WholePref: Double;
  RHasTd, WVar, HT, HTd: Boolean;
  Cl: TE6BCloudLayer;
begin
  InitMetar(Metar);
  if Buffer = '' then
  begin
    Result := False;
    Exit;
  end;

  PosIdx          := 1;
  InRmk           := False;
  ActiveChange    := -1;
  PendingVisWhole := -1;
  DecodedAny      := False;

  while MetarNextToken(Buffer, PosIdx, Tok) > 0 do
  begin
    TokLen := Length(Tok);

    { Skip optional NOAA header timestamps (YYYY/MM/DD or HH:MM) before station }
    if (Metar.Station = '') and (ActiveChange < 0) then
    begin
      if (TokLen = 10) and (Tok[5] = '/') and (Tok[8] = '/') and
         MetarParseDigits(Tok, 1, 4, D1) and
         MetarParseDigits(Tok, 6, 2, D2) and
         MetarParseDigits(Tok, 9, 2, D3) then
        Continue;
      if (TokLen = 5) and (Tok[3] = ':') and
         MetarParseDigits(Tok, 1, 2, D1) and
         MetarParseDigits(Tok, 4, 2, D2) then
        Continue;
    end;

    { Remarks section (METAR/SPECI) }
    if InRmk then
    begin
      if MetarParseRmkPreciseTemp(Tok, RT, RHasTd, RTd) then
      begin
        Metar.HasTemperature := True;
        Metar.TemperatureC   := RT;
        if RHasTd then
        begin
          Metar.HasDewpoint := True;
          Metar.DewpointC   := RTd;
        end;
        DecodedAny := True;
      end;
      Continue;
    end;

    if Tok = 'RMK' then
    begin
      InRmk           := True;
      PendingVisWhole := -1;
      Continue;
    end;

    { Report header keywords }
    if (ActiveChange < 0) and (Metar.Station = '') then
    begin
      if Tok = 'METAR' then begin Metar.ReportType := rtMetar; Continue; end;
      if Tok = 'SPECI' then begin Metar.ReportType := rtSpeci; Continue; end;
      if Tok = 'TAF'   then begin Metar.ReportType := rtTaf;   Continue; end;
      if Tok = 'AMD'   then begin Metar.IsAmended := True;     Continue; end;
      if Tok = 'COR'   then begin Metar.IsCorrected := True;   Continue; end;
      if MetarIsStationIcao(Tok) then
      begin
        Metar.Station := Tok;
        if Metar.ReportType = rtUnknown then
          Metar.ReportType := rtMetar;
        DecodedAny := True;
        Continue;
      end;
    end;

    if Tok = 'AUTO'  then begin Metar.IsAuto := True;      PendingVisWhole := -1; Continue; end;
    if Tok = 'COR'   then begin Metar.IsCorrected := True; PendingVisWhole := -1; Continue; end;
    if Tok = 'AMD'   then begin Metar.IsAmended := True;   PendingVisWhole := -1; Continue; end;
    if Tok = 'NOSIG' then begin PendingVisWhole := -1;     Continue; end;

    { TAF / trend change group boundary }
    if MetarIsChangeKeyword(Tok) then
    begin
      PendingVisWhole := -1;
      if (ActiveChange >= 0) and (ActiveChange < E6B_METAR_MAX_CHANGES) and
         (Tok = 'TEMPO') and
         ((Metar.Changes[ActiveChange].ChangeType = 'PROB30') or
          (Metar.Changes[ActiveChange].ChangeType = 'PROB40')) and
         (Metar.Changes[ActiveChange].Period = '') then
      begin
        Metar.Changes[ActiveChange].ChangeType := Metar.Changes[ActiveChange].ChangeType + ' TEMPO';
        Continue;
      end;

      if Metar.ChangeCount < E6B_METAR_MAX_CHANGES then
      begin
        ActiveChange := Metar.ChangeCount;
        Inc(Metar.ChangeCount);
        InitMetarChange(Metar.Changes[ActiveChange]);
        if (TokLen = 8) and (Tok[1] = 'F') and (Tok[2] = 'M') then
        begin
          Metar.Changes[ActiveChange].ChangeType := 'FM';
          Metar.Changes[ActiveChange].Period     := Copy(Tok, 3, 6);
        end
        else
          Metar.Changes[ActiveChange].ChangeType := Tok;
      end
      else
        ActiveChange := E6B_METAR_MAX_CHANGES;
      Continue;
    end;

    if ActiveChange >= E6B_METAR_MAX_CHANGES then
      Continue;

    { Active TAF change group decoding }
    if ActiveChange >= 0 then
    begin
      if (Metar.Changes[ActiveChange].Period = '') and MetarIsValidPeriod(Tok) then
      begin
        Metar.Changes[ActiveChange].Period := Tok;
        PendingVisWhole := -1;
        Continue;
      end;
      if Tok = 'CAVOK' then
      begin
        Metar.Changes[ActiveChange].Cavok         := True;
        Metar.Changes[ActiveChange].HasVisibility := True;
        Metar.Changes[ActiveChange].VisibilityM   := 10000.0;
        PendingVisWhole := -1;
        DecodedAny      := True;
        Continue;
      end;
      if (not Metar.Changes[ActiveChange].HasWind) and
         MetarParseWindToken(Tok, WVar, WDir, WSpd, WGust) then
      begin
        Metar.Changes[ActiveChange].HasWind      := True;
        Metar.Changes[ActiveChange].WindVariable := WVar;
        Metar.Changes[ActiveChange].WindDirRad   := WDir;
        Metar.Changes[ActiveChange].WindSpeedKts := WSpd;
        Metar.Changes[ActiveChange].WindGustKts  := WGust;
        PendingVisWhole := -1;
        DecodedAny      := True;
        Continue;
      end;
      if PendingVisWhole >= 0 then WholePref := Double(PendingVisWhole) else WholePref := 0.0;
      if (not Metar.Changes[ActiveChange].HasVisibility) and
         MetarParseVisSm(Tok, WholePref, VisM) then
      begin
        Metar.Changes[ActiveChange].HasVisibility := True;
        Metar.Changes[ActiveChange].VisibilityM   := VisM;
        PendingVisWhole := -1;
        DecodedAny      := True;
        Continue;
      end;
      if (not Metar.Changes[ActiveChange].HasVisibility) and
         MetarParseVisMetric(Tok, VisM) then
      begin
        Metar.Changes[ActiveChange].HasVisibility := True;
        Metar.Changes[ActiveChange].VisibilityM   := VisM;
        PendingVisWhole := -1;
        DecodedAny      := True;
        Continue;
      end;
      if MetarParseCloudToken(Tok, Cl) then
      begin
        MetarRecordCloud(Cl, Metar.Changes[ActiveChange].Clouds,
          Metar.Changes[ActiveChange].CloudCount,
          Metar.Changes[ActiveChange].HasCeiling,
          Metar.Changes[ActiveChange].CeilingFt,
          Metar.Changes[ActiveChange].LowestCloudFt);
        PendingVisWhole := -1;
        DecodedAny      := True;
        Continue;
      end;
      if (not Metar.Changes[ActiveChange].HasVisibility) and
         (TokLen >= 1) and (TokLen <= 2) and
         MetarParseDigits(Tok, 1, TokLen, PendingVisWhole) then
        Continue;
      PendingVisWhole := -1;
      Continue;
    end;

    { Primary METAR / SPECI / TAF body decoding }
    if (Metar.IssueTime = '') and MetarIsIssueTime(Tok) then
    begin
      Metar.IssueTime := Tok;
      PendingVisWhole := -1;
      Continue;
    end;

    if (Metar.ValidPeriod = '') and MetarIsValidPeriod(Tok) then
    begin
      Metar.ValidPeriod := Tok;
      if (Metar.ReportType = rtUnknown) or (Metar.ReportType = rtMetar) then
        Metar.ReportType := rtTaf;
      PendingVisWhole := -1;
      Continue;
    end;

    if Tok = 'CAVOK' then
    begin
      Metar.Cavok         := True;
      Metar.HasVisibility := True;
      Metar.VisibilityM   := 10000.0;
      PendingVisWhole     := -1;
      DecodedAny          := True;
      Continue;
    end;

    if (not Metar.HasWind) and MetarParseWindToken(Tok, WVar, WDir, WSpd, WGust) then
    begin
      Metar.HasWind      := True;
      Metar.WindVariable := WVar;
      Metar.WindDirRad   := WDir;
      Metar.WindSpeedKts := WSpd;
      Metar.WindGustKts  := WGust;
      PendingVisWhole    := -1;
      DecodedAny         := True;
      Continue;
    end;

    if Metar.HasWind and (not Metar.HasWindVarSector) and
       MetarParseWindVarSector(Tok, VFrom, VTo) then
    begin
      Metar.HasWindVarSector := True;
      Metar.WindVarFromRad   := VFrom;
      Metar.WindVarToRad     := VTo;
      PendingVisWhole        := -1;
      Continue;
    end;

    if PendingVisWhole >= 0 then WholePref := Double(PendingVisWhole) else WholePref := 0.0;
    if (not Metar.HasVisibility) and MetarParseVisSm(Tok, WholePref, VisM) then
    begin
      Metar.HasVisibility := True;
      Metar.VisibilityM   := VisM;
      PendingVisWhole     := -1;
      DecodedAny          := True;
      Continue;
    end;

    if (not Metar.HasVisibility) and MetarParseVisMetric(Tok, VisM) then
    begin
      Metar.HasVisibility := True;
      Metar.VisibilityM   := VisM;
      PendingVisWhole     := -1;
      DecodedAny          := True;
      Continue;
    end;

    if MetarParseCloudToken(Tok, Cl) then
    begin
      MetarRecordCloud(Cl, Metar.Clouds, Metar.CloudCount,
        Metar.HasCeiling, Metar.CeilingFt, Metar.LowestCloudFt);
      PendingVisWhole := -1;
      DecodedAny      := True;
      Continue;
    end;

    if (not Metar.HasTemperature) and MetarParseTempDewToken(Tok, HT, TC, HTd, TdC) then
    begin
      Metar.HasTemperature := HT;
      Metar.TemperatureC   := TC;
      Metar.HasDewpoint    := HTd;
      Metar.DewpointC      := TdC;
      PendingVisWhole      := -1;
      DecodedAny           := True;
      Continue;
    end;

    if (not Metar.HasAltimeter) and MetarParseAltimeterToken(Tok, Hpa) then
    begin
      Metar.HasAltimeter := True;
      Metar.AltimeterHpa := Hpa;
      PendingVisWhole    := -1;
      DecodedAny         := True;
      Continue;
    end;

    if (not Metar.HasVisibility) and (TokLen >= 1) and (TokLen <= 2) and
       MetarParseDigits(Tok, 1, TokLen, PendingVisWhole) then
      Continue;

    PendingVisWhole := -1;
  end;

  Result := DecodedAny;
end;

{ ===========================================================================
  Geodesy, 3D Transforms & Solar Position
  =========================================================================== }

class function TE6B.GcDist(const Lat1, Lon1, Lat2, Lon2: Double;
  out BearingDeg: Double): Double;
var
  DLon, Lat1Rad, Lat2Rad, CosLat1, CosLat2, LA, LO, X, RootX, Brg: Double;
begin
  BearingDeg := -1.0;
  if (not IsFiniteDbl(Lat1)) or (not IsFiniteDbl(Lon1)) or
     (not IsFiniteDbl(Lat2)) or (not IsFiniteDbl(Lon2)) or
     (Lat1 < -90.0) or (Lat1 > 90.0) or
     (Lat2 < -90.0) or (Lat2 > 90.0) or
     (Lon1 < -180.0) or (Lon1 > 180.0) or
     (Lon2 < -180.0) or (Lon2 > 180.0) then
  begin
    Result := -1.0;
    Exit;
  end;

  DLon    := (Lon2 - Lon1) * E6B_RADIANS;
  Lat1Rad := Lat1 * E6B_RADIANS;
  Lat2Rad := Lat2 * E6B_RADIANS;
  CosLat1 := Cos(Lat1Rad);
  CosLat2 := Cos(Lat2Rad);

  if (Lat1 = Lat2) and (Lon1 = Lon2) then
    Brg := 0.0
  else
  begin
    Brg := ArcTan2(Sin(DLon) * CosLat2,
      (CosLat1 * Sin(Lat2Rad)) - (Sin(Lat1Rad) * CosLat2 * Cos(DLon))) * E6B_DEGREES;
    if Brg < 0.0 then
      Brg := Brg + 360.0;
    if (Brg >= 360.0) or (Brg = 0.0) then
      Brg := 0.0;
  end;
  BearingDeg := Brg;

  LA := Sin((Lat2Rad - Lat1Rad) * 0.5);
  LO := Sin(DLon * 0.5);
  X  := (LA * LA) + (CosLat1 * CosLat2 * LO * LO);
  if X < 0.0 then X := 0.0;
  RootX := Sqrt(X);
  Result := 2.0 * E6B_EARTH_RADIUS * SafeArcSin(RootX);
end;

class function TE6B.GcDist(const Lat1, Lon1, Lat2, Lon2: Double): Double;
var
  DummyBrg: Double;
begin
  Result := GcDist(Lat1, Lon1, Lat2, Lon2, DummyBrg);
end;

class function TE6B.GcOffset(out Lat2, Lon2: Double; const Lat1, Lon1,
  HeadingDeg, DistM: Double): Boolean;
var
  Lat1Rad, Lon1Rad, HeadRad, DistRad, SinLat1, CosDist, ETerm: Double;
  SinLat2, Lat2Rad, DLon, Lon2Rad: Double;
begin
  Lat2 := 0.0;
  Lon2 := 0.0;
  if (not IsFiniteDbl(Lat1)) or (not IsFiniteDbl(Lon1)) or
     (not IsFiniteDbl(HeadingDeg)) or (not IsNonNegFinite(DistM)) or
     (Lat1 < -90.0) or (Lat1 > 90.0) or
     (Lon1 < -180.0) or (Lon1 > 180.0) then
  begin
    Result := False;
    Exit;
  end;

  if DistM = 0.0 then
  begin
    Lat2 := Lat1;
    Lon2 := Lon1;
    Result := True;
    Exit;
  end;

  Lat1Rad := Lat1 * E6B_RADIANS;
  Lon1Rad := Lon1 * E6B_RADIANS;
  HeadRad := E6BFMod(HeadingDeg, 360.0) * E6B_RADIANS;
  DistRad := E6BFMod(DistM / E6B_EARTH_RADIUS, E6B_TWO_PI);

  SinLat1 := Sin(Lat1Rad);
  CosDist := Cos(DistRad);
  ETerm   := Sin(DistRad) * Cos(Lat1Rad);

  SinLat2 := (CosDist * SinLat1) + (Cos(HeadRad) * ETerm);
  Lat2Rad := SafeArcSin(SinLat2);

  DLon := ArcTan2(Sin(HeadRad) * ETerm,
    CosDist - (SinLat1 * Sin(Lat2Rad)));

  Lon2Rad := E6BFMod(Lon1Rad + DLon + E6B_PI, E6B_TWO_PI);
  if Lon2Rad < 0.0 then
    Lon2Rad := Lon2Rad + E6B_TWO_PI;
  Lon2Rad := Lon2Rad - E6B_PI;
  if Lon2Rad = 0.0 then Lon2Rad := 0.0;

  Lat2 := Lat2Rad * E6B_DEGREES;
  Lon2 := Lon2Rad * E6B_DEGREES;
  Result := True;
end;

class function TE6B.GcBearing(const Lat1, Lon1, Lat2, Lon2: Double): Double;
var
  DLon, SinHalfDLon, CosDLon, Lat1Rad, Lat2Rad, Y, FE: Double;
begin
  if (not IsFiniteDbl(Lat1)) or (not IsFiniteDbl(Lon1)) or
     (not IsFiniteDbl(Lat2)) or (not IsFiniteDbl(Lon2)) or
     (Lat1 < -90.0) or (Lat1 > 90.0) or
     (Lat2 < -90.0) or (Lat2 > 90.0) or
     (Lon1 < -180.0) or (Lon1 > 180.0) or
     (Lon2 < -180.0) or (Lon2 > 180.0) then
  begin
    Result := -1.0;
    Exit;
  end;

  if (Lat1 = Lat2) and (Lon1 = Lon2) then
  begin
    Result := 0.0;
    Exit;
  end;

  DLon        := (Lon2 - Lon1) * E6B_RADIANS;
  SinHalfDLon := Sin(0.5 * DLon);
  CosDLon     := Cos(DLon);
  Lat1Rad     := Lat1 * E6B_RADIANS;
  Lat2Rad     := Lat2 * E6B_RADIANS;

  Y  := Sin(DLon) * Cos(Lat2Rad);
  FE := (Sin(Lat1Rad + Lat2Rad) * (SinHalfDLon * SinHalfDLon)) -
        (0.5 * Sin(Lat1Rad - Lat2Rad) * (1.0 + CosDLon));

  if (Y = 0.0) and (FE = 0.0) then
  begin
    Result := 0.0;
    Exit;
  end;
  Result := NormalizeRadians(ArcTan2(Y, FE));
end;

class function TE6B.CtoS(const X, Y, Z: Double; out Lat, Lon, R: Double): Boolean;
var
  AX, AY, AZ, MaxAbs, SX, SY, SZ, Radius: Double;
begin
  Lat := 0.0;
  Lon := 0.0;
  R   := 0.0;
  if (not IsFiniteDbl(X)) or (not IsFiniteDbl(Y)) or (not IsFiniteDbl(Z)) then
  begin
    Result := False;
    Exit;
  end;

  AX := Abs(X);
  AY := Abs(Y);
  AZ := Abs(Z);
  MaxAbs := AX;
  if AY > MaxAbs then MaxAbs := AY;
  if AZ > MaxAbs then MaxAbs := AZ;

  if MaxAbs = 0.0 then
  begin
    Result := True;
    Exit;
  end;

  SX := X / MaxAbs;
  SY := Y / MaxAbs;
  SZ := Z / MaxAbs;
  Radius := MaxAbs * Sqrt((SX * SX) + (SY * SY) + (SZ * SZ));
  if not IsPosFinite(Radius) then
  begin
    Result := False;
    Exit;
  end;

  Lat := 90.0 - (SafeArcCos(Y / Radius) * E6B_DEGREES);
  if Lat = 0.0 then Lat := 0.0;

  if (X = 0.0) and (Z = 0.0) then
    Lon := 0.0
  else
  begin
    Lon := ArcTan2(X, Z) * E6B_DEGREES;
    if Lon = 0.0 then Lon := 0.0;
  end;
  R := Radius;
  Result := True;
end;

class function TE6B.StoC(out X, Y, Z: Double; const Lat, Lon, R: Double): Boolean;
var
  LatRad, LonRad, CosLat, SinLat: Double;
begin
  X := 0.0; Y := 0.0; Z := 0.0;
  if (not IsFiniteDbl(Lat)) or (not IsFiniteDbl(Lon)) or
     (not IsNonNegFinite(R)) or (Lat < -90.0) or (Lat > 90.0) then
  begin
    Result := False;
    Exit;
  end;

  if R = 0.0 then
  begin
    Result := True;
    Exit;
  end;

  if Lat = 90.0 then
  begin
    CosLat := 0.0;
    SinLat := 1.0;
  end
  else if Lat = -90.0 then
  begin
    CosLat := 0.0;
    SinLat := -1.0;
  end
  else
  begin
    LatRad := Lat * E6B_RADIANS;
    CosLat := Cos(LatRad);
    SinLat := Sin(LatRad);
  end;

  LonRad := E6BFMod(Lon, 360.0) * E6B_RADIANS;
  X := R * Sin(LonRad) * CosLat;
  Y := R * SinLat;
  Z := R * Cos(LonRad) * CosLat;
  if X = 0.0 then X := 0.0;
  if Y = 0.0 then Y := 0.0;
  if Z = 0.0 then Z := 0.0;
  Result := True;
end;

class function TE6B.StoCe(out X, Y, Z: Double; const Lat, Lon: Double): Boolean;
var
  LatRad, CosLat, LonDeg, LonRad: Double;
begin
  X := 0.0; Y := 0.0; Z := 0.0;
  if (not IsFiniteDbl(Lat)) or (not IsFiniteDbl(Lon)) or
     (Lat < -90.0) or (Lat > 90.0) then
  begin
    Result := False;
    Exit;
  end;

  if (Lat = 90.0) or (Lat = -90.0) then
  begin
    if Lat > 0.0 then Y := 1.0 else Y := -1.0;
    Result := True;
    Exit;
  end;

  if Lat = 0.0 then
  begin
    CosLat := 1.0;
    Y      := 0.0;
  end
  else
  begin
    LatRad := Lat * E6B_RADIANS;
    CosLat := Cos(LatRad);
    Y      := Sin(LatRad);
  end;

  if (Lon < -360.0) or (Lon > 360.0) then
    LonDeg := E6BFMod(Lon, 360.0)
  else
    LonDeg := Lon;
  LonRad := LonDeg * E6B_RADIANS;

  X := Sin(LonRad) * CosLat;
  Z := Cos(LonRad) * CosLat;
  if X = 0.0 then X := 0.0;
  if Y = 0.0 then Y := 0.0;
  if Z = 0.0 then Z := 0.0;
  Result := True;
end;

class function TE6B.GcDistInterpolate(const Lat1, Lon1, Lat2, Lon2, Percent: Double;
  out Lat3, Lon3: Double): Boolean;
var
  Radius, X1, Y1, Z1, X2, Y2, Z2, Dot, Omega, SinOmega: Double;
  PX, PY, PZ, OutR, UX, UY, UZ, ULen, CAng, SAng, W1, W2: Double;
begin
  Lat3 := 0.0;
  Lon3 := 0.0;
  if (not IsFiniteDbl(Lat1)) or (not IsFiniteDbl(Lon1)) or
     (not IsFiniteDbl(Lat2)) or (not IsFiniteDbl(Lon2)) or
     (not IsFiniteDbl(Percent)) or
     (Lat1 < -90.0) or (Lat1 > 90.0) or
     (Lat2 < -90.0) or (Lat2 > 90.0) or
     (Lon1 < -180.0) or (Lon1 > 180.0) or
     (Lon2 < -180.0) or (Lon2 > 180.0) or
     (Percent < 0.0) or (Percent > 1.0) then
  begin
    Result := False;
    Exit;
  end;

  if Percent = 0.0 then
  begin
    Lat3 := Lat1; Lon3 := Lon1;
    Result := True;
    Exit;
  end;
  if Percent = 1.0 then
  begin
    Lat3 := Lat2; Lon3 := Lon2;
    Result := True;
    Exit;
  end;

  Radius := (180.0 * E6B_DEGTOMETRES) / E6B_PI;
  if (not StoC(X1, Y1, Z1, Lat1, Lon1, Radius)) or
     (not StoC(X2, Y2, Z2, Lat2, Lon2, Radius)) then
  begin
    Result := False;
    Exit;
  end;

  Dot      := ((X1 * X2) + (Y1 * Y2) + (Z1 * Z2)) / (Radius * Radius);
  Omega    := SafeArcCos(Dot);
  SinOmega := Sin(Omega);

  if Omega < 1.0e-9 then
  begin
    PX := X1 + ((X2 - X1) * Percent);
    PY := Y1 + ((Y2 - Y1) * Percent);
    PZ := Z1 + ((Z2 - Z1) * Percent);
  end
  else if SinOmega < 1.0e-12 then
  begin
    CAng := Cos(Percent * E6B_PI);
    SAng := Sin(Percent * E6B_PI);
    if Abs(Y1) < (0.9 * Radius) then
    begin
      UX := Z1; UY := 0.0; UZ := -X1;
    end
    else
    begin
      UX := 0.0; UY := -Z1; UZ := Y1;
    end;
    ULen := Sqrt((UX * UX) + (UY * UY) + (UZ * UZ));
    if ULen <= 0.0 then
    begin
      Result := False;
      Exit;
    end;
    UX := (UX / ULen) * Radius;
    UY := (UY / ULen) * Radius;
    UZ := (UZ / ULen) * Radius;
    PX := (X1 * CAng) + (UX * SAng);
    PY := (Y1 * CAng) + (UY * SAng);
    PZ := (Z1 * CAng) + (UZ * SAng);
  end
  else
  begin
    W1 := Sin((1.0 - Percent) * Omega) / SinOmega;
    W2 := Sin(Percent * Omega) / SinOmega;
    PX := (W1 * X1) + (W2 * X2);
    PY := (W1 * Y1) + (W2 * Y2);
    PZ := (W1 * Z1) + (W2 * Z2);
  end;

  Result := CtoS(PX, PY, PZ, Lat3, Lon3, OutR);
end;

class function TE6B.MidPoint(const SLat, SLon, ELat, ELon: Double;
  out MLat, MLon: Double): Boolean;
var
  BX, BY, BZ, EX, EY, EZ, MX, MY, MZ, Dummy: Double;
begin
  MLat := 0.0;
  MLon := 0.0;
  if (not IsFiniteDbl(SLat)) or (not IsFiniteDbl(SLon)) or
     (not IsFiniteDbl(ELat)) or (not IsFiniteDbl(ELon)) or
     (SLat < -90.0) or (SLat > 90.0) or
     (ELat < -90.0) or (ELat > 90.0) or
     (SLon < -180.0) or (SLon > 180.0) or
     (ELon < -180.0) or (ELon > 180.0) then
  begin
    Result := False;
    Exit;
  end;

  if (not StoCe(BX, BY, BZ, SLat, SLon)) or
     (not StoCe(EX, EY, EZ, ELat, ELon)) then
  begin
    Result := False;
    Exit;
  end;

  MX := BX + EX;
  MY := BY + EY;
  MZ := BZ + EZ;
  if ((MX * MX) + (MY * MY) + (MZ * MZ)) < 1.0e-24 then
  begin
    Result := GcDistInterpolate(SLat, SLon, ELat, ELon, 0.5, MLat, MLon);
    Exit;
  end;
  Result := CtoS(MX, MY, MZ, MLat, MLon, Dummy);
end;

class function TE6B.NormalizeAngle(const Value, MinVal, MaxVal: Double): Double;
var
  V: Double;
begin
  if (not IsFiniteDbl(Value)) or (not IsFiniteDbl(MinVal)) or
     (not IsFiniteDbl(MaxVal)) or (MaxVal < MinVal) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;

  if (Value >= MinVal) and (Value <= MaxVal) then
  begin
    if Value = 0.0 then Result := 0.0 else Result := Value;
    Exit;
  end;

  V := MinVal + E6BFMod(Value - MinVal, 360.0);
  if V < MinVal then
    V := V + 360.0;
  if (V > MaxVal) and ((V - 360.0) >= MinVal) then
    V := V - 360.0;
  if V = 0.0 then V := 0.0;
  Result := V;
end;

class function TE6B.Ang(const DX, DY: Double): Double;
var
  A: Double;
begin
  if (not IsFiniteDbl(DX)) or (not IsFiniteDbl(DY)) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;

  if DX = 0.0 then
  begin
    if DY > 0.0 then Result := E6B_HALF_PI
    else if DY < 0.0 then Result := -E6B_HALF_PI
    else Result := 0.0;
    Exit;
  end;
  if DY = 0.0 then
  begin
    if DX > 0.0 then Result := 0.0 else Result := E6B_PI;
    Exit;
  end;
  A := ArcTan2(DY, DX);
  if A = 0.0 then Result := 0.0 else Result := A;
end;

class function TE6B.C2P(const DX, DY, DZ: Double; out DAz, DEl: Double): Boolean;
var
  AX, AY, Hi, Lo, Ratio, Rxy, A: Double;
begin
  DAz := 0.0;
  DEl := 0.0;
  if (not IsFiniteDbl(DX)) or (not IsFiniteDbl(DY)) or (not IsFiniteDbl(DZ)) then
  begin
    Result := False;
    Exit;
  end;

  AX := Abs(DX);
  AY := Abs(DY);
  if (AX = 0.0) and (AY = 0.0) then
    Rxy := 0.0
  else
  begin
    if AX >= AY then begin Hi := AX; Lo := AY; end
    else begin Hi := AY; Lo := AX; end;
    Ratio := Lo / Hi;
    Rxy := Hi * Sqrt(1.0 + (Ratio * Ratio));
    if not IsNonNegFinite(Rxy) then
    begin
      Result := False;
      Exit;
    end;
  end;

  DEl := Ang(Rxy, DZ);
  if DEl = E6B_INVALID_ANGLE then
  begin
    Result := False;
    Exit;
  end;

  if (DX = 0.0) and (DY = 0.0) then
    DAz := 0.0
  else
  begin
    A := Ang(-DY, -DX);
    if A = E6B_INVALID_ANGLE then
    begin
      Result := False;
      Exit;
    end;
    DAz := NormalizeRadians(A);
  end;
  Result := True;
end;

class function TE6B.P2C(const DAz, DEl: Double; out DX, DY, DZ: Double): Boolean;
var
  C: Double;
begin
  DX := 0.0; DY := 0.0; DZ := 0.0;
  if (not IsFiniteDbl(DAz)) or (not IsFiniteDbl(DEl)) then
  begin
    Result := False;
    Exit;
  end;
  DZ := Sin(DEl);
  C  := -Cos(DEl);
  DX := C * Sin(DAz);
  DY := C * Cos(DAz);
  if DX = 0.0 then DX := 0.0;
  if DY = 0.0 then DY := 0.0;
  if DZ = 0.0 then DZ := 0.0;
  Result := True;
end;

class function TE6B.GetSunData(const Lat, Lon: Double; const Tzn, Month, Day,
  Hour, Min: Integer; out AzimuthRad, ElevationRad: Double): Boolean;
const
  W    = E6B_TWO_PI / 365.0;
  WR   = E6B_PI / 12.0;
  Tilt = -23.45 * E6B_RADIANS;
  E2   = 2.0 * 0.0167;
  SN   = 10.0 * W;
  SP   = 12.0 * W;
var
  ST, CT, Lt, Lg, Cl: Double;
  Doy: Integer;
  A, B, C, SL, DC, LD, DAz, DEl, DX, DY, DZ: Double;
begin
  AzimuthRad   := E6B_INVALID_ANGLE;
  ElevationRad := E6B_INVALID_ANGLE;

  if (not IsFiniteDbl(Lat)) or (not IsFiniteDbl(Lon)) or
     (Lat < -90.0) or (Lat > 90.0) or
     (Lon < -180.0) or (Lon > 180.0) or
     (Tzn < -12) or (Tzn > 14) or
     (Month < 1) or (Month > 12) or
     (Day < 1) or (Day > 31) or
     (Hour < 0) or (Hour > 23) or
     (Min < 0) or (Min > 59) then
  begin
    Result := False;
    Exit;
  end;

  ST  := Sin(Tilt);
  CT  := Cos(Tilt);
  Lt  := Lat * E6B_RADIANS;
  Lg  := Lon * E6B_RADIANS;
  Cl  := E6B_HALF_PI - Lt;

  Doy := Floor((30.6 * Double((Month + 9) mod 12)) + 58.5 + Double(Day)) mod 365;
  A   := (W * Double(Doy)) + SN;
  B   := A + (E2 * Sin(A - SP));
  C   := (A - ArcTan2(Sin(B), Cos(B) * CT)) / E6B_PI;
  SL  := E6B_PI * (C - Floor(C + 0.5));
  DC  := SafeArcSin(ST * Cos(B));
  LD  := ((Double(Hour) - Double(Tzn)) + (Double(Min) / 60.0)) * WR + SL + Lg;

  P2C(LD, DC, DX, DY, DZ);
  C2P(DY, DZ, DX, DAz, DEl);
  P2C(DAz - Cl, DEl, DY, DZ, DX);
  C2P(DX, DY, DZ, DAz, DEl);

  AzimuthRad   := DAz;
  ElevationRad := DEl;
  Result       := (DZ >= 0.0);
end;

{ ===========================================================================
  Compressible Mach / IAS / TAS / Pressure Correction
  =========================================================================== }

class function TE6B.PCorrFromAlt(const AltM: Double): Double;
var
  Delta: Double;
begin
  if not IsFiniteDbl(AltM) then
  begin
    Result := -1.0;
    Exit;
  end;
  Delta := IsaPressureRatio(AltM);
  if not IsPosFinite(Delta) then
  begin
    Result := -1.0;
    Exit;
  end;
  Result := 1.0 / Delta;
end;

class function TE6B.MachFromTasOat(const OatC, TasKts: Double): Double;
const
  MpsToKts = 3600.0 / 1852.0;
  GammaAir = 1.4;
  RAir     = 8314.32 / 28.964420;
var
  OatK, ALocalKts, Mach: Double;
begin
  if (not IsFiniteDbl(OatC)) or (not IsNonNegFinite(TasKts)) then
  begin
    Result := -1.0;
    Exit;
  end;
  OatK := OatC + E6B_KELVIN_OFFSET;
  if not IsPosFinite(OatK) then
  begin
    Result := -1.0;
    Exit;
  end;
  if TasKts = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  ALocalKts := Sqrt(GammaAir * RAir * OatK) * MpsToKts;
  if not IsPosFinite(ALocalKts) then
  begin
    Result := -1.0;
    Exit;
  end;
  Mach := TasKts / ALocalKts;
  if IsNonNegFinite(Mach) then Result := Mach else Result := -1.0;
end;

class function TE6B.TasFromMachOat(const OatC, Mach: Double): Double;
const
  MpsToKts = 3600.0 / 1852.0;
  GammaAir = 1.4;
  RAir     = 8314.32 / 28.964420;
var
  OatK, ALocalKts, Tas: Double;
begin
  if (not IsFiniteDbl(OatC)) or (not IsNonNegFinite(Mach)) then
  begin
    Result := -1.0;
    Exit;
  end;
  OatK := OatC + E6B_KELVIN_OFFSET;
  if not IsPosFinite(OatK) then
  begin
    Result := -1.0;
    Exit;
  end;
  if Mach = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  ALocalKts := Sqrt(GammaAir * RAir * OatK) * MpsToKts;
  if not IsPosFinite(ALocalKts) then
  begin
    Result := -1.0;
    Exit;
  end;
  if (ALocalKts > 1.0) and (Mach > E6B_DBL_MAX / ALocalKts) then
  begin
    Result := -1.0;
    Exit;
  end;
  Tas := Mach * ALocalKts;
  if IsNonNegFinite(Tas) then Result := Tas else Result := -1.0;
end;

class function TE6B.IasFromMach(const AltM, Mach: Double): Double;
const
  MpsToKts = 3600.0 / 1852.0;
  GammaAir = 1.4;
  RAir     = 8314.32 / 28.964420;
  T0K      = 288.15;
var
  Delta, QcOverP, QcOverP0, IasTerm, A0Kts, Ias: Double;
begin
  if (not IsFiniteDbl(AltM)) or (not IsNonNegFinite(Mach)) then
  begin
    Result := -1.0;
    Exit;
  end;
  Delta := IsaPressureRatio(AltM);
  if not IsPosFinite(Delta) then
  begin
    Result := -1.0;
    Exit;
  end;
  if Mach = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  if Mach > 1.0e40 then
  begin
    Result := -1.0;
    Exit;
  end;
  QcOverP  := Power(1.0 + (0.2 * Mach * Mach), 3.5) - 1.0;
  QcOverP0 := QcOverP * Delta;
  IasTerm  := Power(QcOverP0 + 1.0, 2.0 / 7.0) - 1.0;
  if IasTerm < 0.0 then IasTerm := 0.0;
  A0Kts := Sqrt(GammaAir * RAir * T0K) * MpsToKts;
  Ias   := A0Kts * Sqrt(5.0 * IasTerm);
  if IsNonNegFinite(Ias) then Result := Ias else Result := -1.0;
end;

class function TE6B.MachFromIas(const AltM, IasKts: Double): Double;
const
  MpsToKts = 3600.0 / 1852.0;
  GammaAir = 1.4;
  RAir     = 8314.32 / 28.964420;
  T0K      = 288.15;
var
  Delta, A0Kts, VcRatio, QcOverP0, QcOverP, MachTerm, Mach: Double;
begin
  if (not IsFiniteDbl(AltM)) or (not IsNonNegFinite(IasKts)) then
  begin
    Result := -1.0;
    Exit;
  end;
  Delta := IsaPressureRatio(AltM);
  if not IsPosFinite(Delta) then
  begin
    Result := -1.0;
    Exit;
  end;
  if IasKts = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  A0Kts   := Sqrt(GammaAir * RAir * T0K) * MpsToKts;
  VcRatio := IasKts / A0Kts;
  if VcRatio > 1.0e40 then
  begin
    Result := -1.0;
    Exit;
  end;
  QcOverP0 := Power(1.0 + (0.2 * VcRatio * VcRatio), 3.5) - 1.0;
  QcOverP  := QcOverP0 / Delta;
  MachTerm := Power(QcOverP + 1.0, 2.0 / 7.0) - 1.0;
  if MachTerm < 0.0 then MachTerm := 0.0;
  Mach := Sqrt(5.0 * MachTerm);
  if IsNonNegFinite(Mach) then Result := Mach else Result := -1.0;
end;

{ ===========================================================================
  Group 1: Standard Atmosphere, Altitudes, TAT/SAT & QFE/QNH
  =========================================================================== }

class function TE6B.IsaTemp(const AltM: Double): Double;
begin
  if (not IsFiniteDbl(AltM)) or (AltM < -5000.0) or (AltM > 32000.0) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  if AltM <= 11000.0 then
    Result := 15.0 - (0.0065 * AltM)
  else if AltM <= 20000.0 then
    Result := -56.5
  else
    Result := -56.5 + (0.001 * (AltM - 20000.0));
end;

class function TE6B.IsaDeviation(const AltM, OatC: Double): Double;
var
  IsaT: Double;
begin
  if (not IsFiniteDbl(OatC)) or ((OatC + E6B_KELVIN_OFFSET) <= 0.0) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  IsaT := IsaTemp(AltM);
  if IsaT = E6B_INVALID_TEMP then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  Result := OatC - IsaT;
end;

class function TE6B.PressureAltitude(const FieldElevM, QnhHpa: Double): Double;
const
  G0    = 9.80665;
  RAir  = 8314.32 / 28.964420;
  T0    = 288.15;
  LTrop = 0.0065;
  P0    = 1013.25;
var
  PA: Double;
begin
  if (not IsFiniteDbl(FieldElevM)) or (not IsPosFinite(QnhHpa)) or
     (QnhHpa <= 100.0) or (QnhHpa > 1200.0) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;
  PA := FieldElevM + ((T0 / LTrop) * (1.0 - Power(QnhHpa / P0, (RAir * LTrop) / G0)));
  if IsFiniteDbl(PA) then Result := PA else Result := E6B_INVALID_ALT;
end;

class function TE6B.DensityAltitude(const PaM, OatC, DewPointC: Double): Double;
const
  G0      = 9.80665;
  RAir    = 8314.32 / 28.964420;
  T0      = 288.15;
  LTrop   = 0.0065;
  HTrop   = 11000.0;
  TTrop   = 216.65;
  HStrat1 = 20000.0;
  LStrat2 = 0.001;
  P0      = 1013.25;
var
  Delta, PHpa, TK, TvK, EHpa, ERatio, Sigma: Double;
  ExpTrop, Sigma11, Sigma20, ExpS2, TDa, DA: Double;
begin
  if (not IsFiniteDbl(PaM)) or (not IsFiniteDbl(OatC)) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;
  TK := OatC + E6B_KELVIN_OFFSET;
  if not IsPosFinite(TK) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;
  Delta := IsaPressureRatio(PaM);
  if not IsPosFinite(Delta) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;
  PHpa := P0 * Delta;
  TvK  := TK;

  if DewPointC <> E6B_INVALID_TEMP then
  begin
    if (not IsFiniteDbl(DewPointC)) or (DewPointC > OatC) or
       (DewPointC < -200.0) or (DewPointC > 100.0) then
    begin
      Result := E6B_INVALID_ALT;
      Exit;
    end;
    EHpa   := 6.1094 * Exp((17.625 * DewPointC) / (243.04 + DewPointC));
    ERatio := EHpa / PHpa;
    if ERatio >= 0.99 then ERatio := 0.99;
    TvK := TK / (1.0 - (0.37803 * ERatio));
  end;

  Sigma := Delta * (T0 / TvK);
  if not IsPosFinite(Sigma) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;

  ExpTrop := (G0 / (RAir * LTrop)) - 1.0;
  Sigma11 := Power(TTrop / T0, ExpTrop);

  if Sigma >= Sigma11 then
  begin
    DA := (T0 / LTrop) * (1.0 - Power(Sigma, 1.0 / ExpTrop));
    if IsFiniteDbl(DA) then Result := DA else Result := E6B_INVALID_ALT;
    Exit;
  end;

  Sigma20 := Sigma11 * Exp((-G0 * (HStrat1 - HTrop)) / (RAir * TTrop));
  if Sigma >= Sigma20 then
  begin
    DA := HTrop - (((RAir * TTrop) / G0) * Ln(Sigma / Sigma11));
    if IsFiniteDbl(DA) then Result := DA else Result := E6B_INVALID_ALT;
    Exit;
  end;

  ExpS2 := (G0 / (RAir * LStrat2)) + 1.0;
  TDa   := TTrop * Power(Sigma20 / Sigma, 1.0 / ExpS2);
  DA    := HStrat1 + ((TDa - TTrop) / LStrat2);
  if IsFiniteDbl(DA) then Result := DA else Result := E6B_INVALID_ALT;
end;

class function TE6B.TrueAltitude(const IndAltM, StationElevM, OatC: Double): Double;
var
  TIsaStn, DT, TTrue: Double;
begin
  if (not IsFiniteDbl(IndAltM)) or (not IsFiniteDbl(StationElevM)) or
     (not IsFiniteDbl(OatC)) or ((OatC + E6B_KELVIN_OFFSET) <= 0.0) or
     (StationElevM < -5000.0) or (StationElevM > 11000.0) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;
  TIsaStn := 15.0 - (0.0065 * StationElevM);
  DT      := OatC - TIsaStn;
  TTrue   := IndAltM + ((IndAltM - StationElevM) * (DT / (TIsaStn + E6B_KELVIN_OFFSET)));
  if IsFiniteDbl(TTrue) then Result := TTrue else Result := E6B_INVALID_ALT;
end;

class function TE6B.CloudBase(const OatC, DewPointC: Double): Double;
var
  CB: Double;
begin
  if (not IsFiniteDbl(OatC)) or (not IsFiniteDbl(DewPointC)) or (DewPointC > OatC) then
  begin
    Result := -1.0;
    Exit;
  end;
  CB := 125.0 * (OatC - DewPointC);
  if IsNonNegFinite(CB) then Result := CB else Result := -1.0;
end;

class function TE6B.FreezingLevel(const AltM, OatC: Double): Double;
var
  FL: Double;
begin
  if (not IsFiniteDbl(AltM)) or (not IsFiniteDbl(OatC)) or
     ((OatC + E6B_KELVIN_OFFSET) <= 0.0) then
  begin
    Result := E6B_INVALID_ALT;
    Exit;
  end;
  FL := AltM + (OatC / 0.0065);
  if IsFiniteDbl(FL) then Result := FL else Result := E6B_INVALID_ALT;
end;

class function TE6B.TatFromSatMach(const SatC, Mach, Recovery: Double): Double;
var
  SatK, TatC: Double;
begin
  if (not IsFiniteDbl(SatC)) or (not IsNonNegFinite(Mach)) or
     (not IsNonNegFinite(Recovery)) or (Recovery > 1.0) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  SatK := SatC + E6B_KELVIN_OFFSET;
  if (not IsPosFinite(SatK)) or (Mach > 1.0e100) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  TatC := (SatK * (1.0 + (0.2 * Recovery * Mach * Mach))) - E6B_KELVIN_OFFSET;
  if IsFiniteDbl(TatC) then Result := TatC else Result := E6B_INVALID_TEMP;
end;

class function TE6B.SatFromTatMach(const TatC, Mach, Recovery: Double): Double;
var
  TatK, Denom, SatC: Double;
begin
  if (not IsFiniteDbl(TatC)) or (not IsNonNegFinite(Mach)) or
     (not IsNonNegFinite(Recovery)) or (Recovery > 1.0) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  TatK := TatC + E6B_KELVIN_OFFSET;
  if (not IsPosFinite(TatK)) or (Mach > 1.0e100) then
  begin
    Result := E6B_INVALID_TEMP;
    Exit;
  end;
  Denom := 1.0 + (0.2 * Recovery * Mach * Mach);
  SatC  := (TatK / Denom) - E6B_KELVIN_OFFSET;
  if IsFiniteDbl(SatC) then Result := SatC else Result := E6B_INVALID_TEMP;
end;

class function TE6B.QfeFromQnh(const QnhHpa, FieldElevM, OatC: Double): Double;
const
  G0   = 9.80665;
  RAir = 8314.32 / 28.964420;
var
  TK, TMean, Qfe: Double;
begin
  if (not IsPosFinite(QnhHpa)) or (not IsFiniteDbl(FieldElevM)) or
     (not IsFiniteDbl(OatC)) or (FieldElevM < -5000.0) or (FieldElevM > 11000.0) then
  begin
    Result := -1.0;
    Exit;
  end;
  TK    := OatC + E6B_KELVIN_OFFSET;
  TMean := TK + (0.5 * 0.0065 * FieldElevM);
  if (not IsPosFinite(TK)) or (not IsPosFinite(TMean)) then
  begin
    Result := -1.0;
    Exit;
  end;
  Qfe := QnhHpa * Exp((-G0 * FieldElevM) / (RAir * TMean));
  if IsPosFinite(Qfe) then Result := Qfe else Result := -1.0;
end;

class function TE6B.QnhFromQfe(const QfeHpa, FieldElevM, OatC: Double): Double;
const
  G0   = 9.80665;
  RAir = 8314.32 / 28.964420;
var
  TK, TMean, Qnh: Double;
begin
  if (not IsPosFinite(QfeHpa)) or (not IsFiniteDbl(FieldElevM)) or
     (not IsFiniteDbl(OatC)) or (FieldElevM < -5000.0) or (FieldElevM > 11000.0) then
  begin
    Result := -1.0;
    Exit;
  end;
  TK    := OatC + E6B_KELVIN_OFFSET;
  TMean := TK + (0.5 * 0.0065 * FieldElevM);
  if (not IsPosFinite(TK)) or (not IsPosFinite(TMean)) then
  begin
    Result := -1.0;
    Exit;
  end;
  Qnh := QfeHpa * Exp((G0 * FieldElevM) / (RAir * TMean));
  if IsPosFinite(Qnh) then Result := Qnh else Result := -1.0;
end;

{ ===========================================================================
  Group 2: Runway Wind Components
  =========================================================================== }

class function TE6B.WindComponents(const RunwayHdgRad, WindDirRad,
  WindSpeedKts: Double; out HeadwindKts, CrosswindKts: Double): Boolean;
var
  Diff: Double;
begin
  HeadwindKts  := 0.0;
  CrosswindKts := 0.0;
  if (not IsFiniteDbl(RunwayHdgRad)) or (not IsFiniteDbl(WindDirRad)) or
     (not IsNonNegFinite(WindSpeedKts)) then
  begin
    Result := False;
    Exit;
  end;
  Diff         := E6BFMod(WindDirRad, E6B_TWO_PI) - E6BFMod(RunwayHdgRad, E6B_TWO_PI);
  HeadwindKts  := WindSpeedKts * Cos(Diff);
  CrosswindKts := WindSpeedKts * Sin(Diff);
  if HeadwindKts  = 0.0 then HeadwindKts  := 0.0;
  if CrosswindKts = 0.0 then CrosswindKts := 0.0;
  Result := True;
end;

{ ===========================================================================
  Group 3: VNAV, Turn Performance & Weight/Balance
  =========================================================================== }

class function TE6B.TopOfDescent(const StartAltM, TargetAltM, GsKts,
  DescentAngleRad: Double; out DistNm, VsMps, TimeMs: Double): Boolean;
var
  AltDiffM, TanAng, DNm, Vs, TMs: Double;
begin
  DistNm := 0.0; VsMps := 0.0; TimeMs := 0.0;
  if (not IsFiniteDbl(StartAltM)) or (not IsFiniteDbl(TargetAltM)) or
     (not IsPosFinite(GsKts)) or (not IsPosFinite(DescentAngleRad)) or
     (TargetAltM > StartAltM) or (DescentAngleRad >= E6B_HALF_PI) then
  begin
    Result := False;
    Exit;
  end;
  AltDiffM := StartAltM - TargetAltM;
  TanAng   := Tan(DescentAngleRad);
  if not IsPosFinite(TanAng) then
  begin
    Result := False;
    Exit;
  end;
  DNm := MToNm(AltDiffM / TanAng);
  Vs  := KtsToMps(GsKts) * TanAng;
  TMs := FlightTime(DNm, GsKts);
  if (not IsNonNegFinite(DNm)) or (not IsNonNegFinite(Vs)) or (TMs < 0.0) then
  begin
    Result := False;
    Exit;
  end;
  DistNm := DNm;
  VsMps  := Vs;
  TimeMs := TMs;
  Result := True;
end;

class function TE6B.ClimbGradientToRoc(const GradientPct, GsKts: Double): Double;
var
  Roc: Double;
begin
  if (not IsNonNegFinite(GradientPct)) or (not IsNonNegFinite(GsKts)) then
  begin
    Result := -1.0;
    Exit;
  end;
  Roc := KtsToMps(GsKts) * (GradientPct / 100.0);
  if IsNonNegFinite(Roc) then Result := Roc else Result := -1.0;
end;

class function TE6B.TurnPerformance(const TasKts, BankRad: Double;
  out RadiusM, RateRadS, LoadFactor: Double): Boolean;
const
  G0 = 9.80665;
var
  VMps, CBank, TBank, LF, OutR, OutRate: Double;
begin
  RadiusM := 0.0; RateRadS := 0.0; LoadFactor := 0.0;
  if (not IsPosFinite(TasKts)) or (not IsFiniteDbl(BankRad)) or
     (Abs(BankRad) >= E6B_HALF_PI) then
  begin
    Result := False;
    Exit;
  end;
  CBank := Cos(BankRad);
  if not IsPosFinite(CBank) then
  begin
    Result := False;
    Exit;
  end;
  LF := 1.0 / CBank;
  if BankRad = 0.0 then
  begin
    OutR    := E6B_DBL_MAX;
    OutRate := 0.0;
  end
  else
  begin
    TBank   := Tan(BankRad);
    VMps    := KtsToMps(TasKts);
    OutR    := (VMps * VMps) / (G0 * Abs(TBank));
    OutRate := (G0 * TBank) / VMps;
    if (not IsPosFinite(OutR)) or (not IsFiniteDbl(OutRate)) then
    begin
      Result := False;
      Exit;
    end;
  end;
  RadiusM    := OutR;
  RateRadS   := OutRate;
  LoadFactor := LF;
  Result     := True;
end;

class function TE6B.StandardRateBank(const TasKts: Double): Double;
const
  G0          = 9.80665;
  StdRateRadS = 3.0 * E6B_RADIANS;
begin
  if not IsNonNegFinite(TasKts) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;
  if TasKts = 0.0 then
  begin
    Result := 0.0;
    Exit;
  end;
  Result := ArcTan((KtsToMps(TasKts) * StdRateRadS) / G0);
end;

class function TE6B.WeightAndBalance(const Weights, Arms: array of Double;
  out TotalWeight, CgArm: Double): Boolean;
var
  I: Integer;
  SumW, SumM: Double;
begin
  TotalWeight := 0.0;
  CgArm       := 0.0;
  if (Length(Weights) = 0) or (Length(Weights) <> Length(Arms)) then
  begin
    Result := False;
    Exit;
  end;
  SumW := 0.0;
  SumM := 0.0;
  for I := 0 to High(Weights) do
  begin
    if (not IsNonNegFinite(Weights[I])) or (not IsFiniteDbl(Arms[I])) then
    begin
      Result := False;
      Exit;
    end;
    SumW := SumW + Weights[I];
    SumM := SumM + (Weights[I] * Arms[I]);
    if (not IsFiniteDbl(SumW)) or (not IsFiniteDbl(SumM)) then
    begin
      Result := False;
      Exit;
    end;
  end;
  if SumW <= 0.0 then
  begin
    Result := False;
    Exit;
  end;
  TotalWeight := SumW;
  CgArm       := SumM / SumW;
  Result      := True;
end;

{ ===========================================================================
  Group 4: RNAV Cross-Track, Great-Circle Intersection, ETP & PNR
  =========================================================================== }

class function TE6B.CrossTrackError(const Lat1, Lon1, Lat2, Lon2, CurLat,
  CurLon: Double; out XteM, AtdM: Double): Boolean;
var
  D13M, D13, Brg12, Brg13, DBrg, DXt, DAt, CosDXt: Double;
begin
  XteM := 0.0;
  AtdM := 0.0;
  if (Lat1 = Lat2) and (Lon1 = Lon2) then
  begin
    Result := False;
    Exit;
  end;
  Brg12 := GcBearing(Lat1, Lon1, Lat2, Lon2);
  if Brg12 < 0.0 then
  begin
    Result := False;
    Exit;
  end;
  D13M := GcDist(Lat1, Lon1, CurLat, CurLon);
  if D13M < 0.0 then
  begin
    Result := False;
    Exit;
  end;
  if D13M = 0.0 then
  begin
    Result := True;
    Exit;
  end;
  Brg13 := GcBearing(Lat1, Lon1, CurLat, CurLon);
  D13   := D13M / E6B_EARTH_RADIUS;
  DBrg  := Brg13 - Brg12;

  DXt  := SafeArcSin(Sin(D13) * Sin(DBrg));
  XteM := DXt * E6B_EARTH_RADIUS;
  if XteM = 0.0 then XteM := 0.0;

  CosDXt := Cos(DXt);
  if CosDXt <= 1.0e-12 then
    DAt := E6B_HALF_PI
  else
    DAt := SafeArcCos(Cos(D13) / CosDXt);
  if Cos(DBrg) < 0.0 then
    DAt := -DAt;
  AtdM := DAt * E6B_EARTH_RADIUS;
  if AtdM = 0.0 then AtdM := 0.0;
  Result := True;
end;

procedure Cross3(const AX, AY, AZ, BX, BY, BZ: Double; out CX, CY, CZ: Double); inline;
begin
  CX := (AY * BZ) - (AZ * BY);
  CY := (AZ * BX) - (AX * BZ);
  CZ := (AX * BY) - (AY * BX);
end;

procedure GcTangentAndNormal(const LatDeg, LonDeg, BrgRad: Double;
  out TX, TY, TZ, NX, NY, NZ: Double);
var
  LatR, LonR, SLat, CLat, SLon, CLon, SBrg, CBrg: Double;
  PX, PY, PZ, EX, EY, EZ, NoX, NoY, NoZ: Double;
begin
  LatR := LatDeg * E6B_RADIANS;
  LonR := LonDeg * E6B_RADIANS;
  SLat := Sin(LatR); CLat := Cos(LatR);
  SLon := Sin(LonR); CLon := Cos(LonR);
  SBrg := Sin(BrgRad); CBrg := Cos(BrgRad);

  PX := SLon * CLat; PY := SLat; PZ := CLon * CLat;
  EX := CLon; EY := 0.0; EZ := -SLon;
  NoX := -SLon * SLat; NoY := CLat; NoZ := -CLon * SLat;

  TX := (NoX * CBrg) + (EX * SBrg);
  TY := (NoY * CBrg) + (EY * SBrg);
  TZ := (NoZ * CBrg) + (EZ * SBrg);
  Cross3(PX, PY, PZ, TX, TY, TZ, NX, NY, NZ);
end;

class function TE6B.GcIntersection(const Lat1, Lon1, Brg1Rad, Lat2, Lon2,
  Brg2Rad: Double; out ILat, ILon: Double): Boolean;
var
  T1X, T1Y, T1Z, N1X, N1Y, N1Z: Double;
  T2X, T2Y, T2Z, N2X, N2Y, N2Z: Double;
  IX, IY, IZ, ILen, D1, D2, Dummy: Double;
begin
  ILat := 0.0;
  ILon := 0.0;
  if (not IsFiniteDbl(Lat1)) or (not IsFiniteDbl(Lon1)) or (not IsFiniteDbl(Brg1Rad)) or
     (not IsFiniteDbl(Lat2)) or (not IsFiniteDbl(Lon2)) or (not IsFiniteDbl(Brg2Rad)) or
     (Lat1 < -90.0) or (Lat1 > 90.0) or (Lat2 < -90.0) or (Lat2 > 90.0) or
     (Lon1 < -180.0) or (Lon1 > 180.0) or (Lon2 < -180.0) or (Lon2 > 180.0) then
  begin
    Result := False;
    Exit;
  end;

  GcTangentAndNormal(Lat1, Lon1, Brg1Rad, T1X, T1Y, T1Z, N1X, N1Y, N1Z);
  GcTangentAndNormal(Lat2, Lon2, Brg2Rad, T2X, T2Y, T2Z, N2X, N2Y, N2Z);
  Cross3(N1X, N1Y, N1Z, N2X, N2Y, N2Z, IX, IY, IZ);
  ILen := Sqrt((IX * IX) + (IY * IY) + (IZ * IZ));
  if ILen < 1.0e-12 then
  begin
    Result := False;
    Exit;
  end;

  IX := IX / ILen;
  IY := IY / ILen;
  IZ := IZ / ILen;

  D1 := (T1X * IX) + (T1Y * IY) + (T1Z * IZ);
  D2 := (T2X * IX) + (T2Y * IY) + (T2Z * IZ);
  if (D1 >= -1.0e-12) and (D2 >= -1.0e-12) then
  begin
    { +I is forward along both radials }
  end
  else if (D1 <= 1.0e-12) and (D2 <= 1.0e-12) then
  begin
    IX := -IX; IY := -IY; IZ := -IZ;
  end
  else
  begin
    Result := False;
    Exit;
  end;
  Result := CtoS(IX, IY, IZ, ILat, ILon, Dummy);
end;

class function TE6B.EqualTimePoint(const TotalDistNm, GsOutKts,
  GsBackKts: Double; out EtpDistNm, EtpTimeMs: Double): Boolean;
var
  Denom, Dist, TMs: Double;
begin
  EtpDistNm := 0.0;
  EtpTimeMs := 0.0;
  if (not IsNonNegFinite(TotalDistNm)) or
     (not IsPosFinite(GsOutKts)) or
     (not IsPosFinite(GsBackKts)) then
  begin
    Result := False;
    Exit;
  end;
  Denom := GsOutKts + GsBackKts;
  if not IsPosFinite(Denom) then
  begin
    Result := False;
    Exit;
  end;
  Dist := TotalDistNm * (GsBackKts / Denom);
  TMs  := FlightTime(Dist, GsOutKts);
  if (not IsNonNegFinite(Dist)) or (TMs < 0.0) then
  begin
    Result := False;
    Exit;
  end;
  EtpDistNm := Dist;
  EtpTimeMs := TMs;
  Result    := True;
end;

class function TE6B.PointOfNoReturn(const EnduranceMs, GsOutKts,
  GsHomeKts: Double; out PnrDistNm, PnrTimeMs: Double): Boolean;
var
  Denom, TMs, Dist: Double;
begin
  PnrDistNm := 0.0;
  PnrTimeMs := 0.0;
  if (not IsNonNegFinite(EnduranceMs)) or
     (not IsPosFinite(GsOutKts)) or
     (not IsPosFinite(GsHomeKts)) then
  begin
    Result := False;
    Exit;
  end;
  Denom := GsOutKts + GsHomeKts;
  if not IsPosFinite(Denom) then
  begin
    Result := False;
    Exit;
  end;
  TMs  := EnduranceMs * (GsHomeKts / Denom);
  Dist := Distance(GsOutKts, TMs);
  if (not IsNonNegFinite(TMs)) or (Dist < 0.0) then
  begin
    Result := False;
    Exit;
  end;
  PnrDistNm := Dist;
  PnrTimeMs := TMs;
  Result    := True;
end;

{ ===========================================================================
  Group 5: Radio Horizon, DME Slant Range & Sunrise / Sunset / Twilight
  =========================================================================== }

class function TE6B.RadioHorizon(const TxAltM, RxAltM: Double): Double;
const
  TwoREff = (8.0 / 3.0) * E6B_EARTH_RADIUS;
var
  D1, D2, Total: Double;
begin
  if (not IsNonNegFinite(TxAltM)) or (not IsNonNegFinite(RxAltM)) then
  begin
    Result := -1.0;
    Exit;
  end;
  if TxAltM > 0.0 then D1 := Sqrt(TwoREff * TxAltM) else D1 := 0.0;
  if RxAltM > 0.0 then D2 := Sqrt(TwoREff * RxAltM) else D2 := 0.0;
  Total := D1 + D2;
  if IsNonNegFinite(Total) then Result := Total else Result := -1.0;
end;

class function TE6B.SlantToGroundDist(const SlantDistM, AltDiffM: Double): Double;
var
  AbsAlt, Prod: Double;
begin
  if (not IsNonNegFinite(SlantDistM)) or (not IsFiniteDbl(AltDiffM)) then
  begin
    Result := -1.0;
    Exit;
  end;
  AbsAlt := Abs(AltDiffM);
  if SlantDistM < AbsAlt then
  begin
    Result := -1.0;
    Exit;
  end;
  if SlantDistM = AbsAlt then
  begin
    Result := 0.0;
    Exit;
  end;
  Prod := (SlantDistM - AbsAlt) * (SlantDistM + AbsAlt);
  if not IsNonNegFinite(Prod) then
  begin
    Result := -1.0;
    Exit;
  end;
  Result := Sqrt(Prod);
end;

function WrapHours24(const H: Double): Double; inline;
var
  R: Double;
begin
  R := E6BFMod(H, 24.0);
  if R < 0.0 then R := R + 24.0;
  if (R >= 24.0) or (R = 0.0) then R := 0.0;
  Result := R;
end;

class function TE6B.SunriseSunset(const Lat, Lon: Double; const Tzn, Month,
  Day: Integer; out SunriseHr, SunsetHr, CivilDawnHr, CivilDuskHr: Double): Integer;
var
  Doy, Status: Integer;
  Gamma, EqTimeMin, DeclRad, LatRad, Denom, NumS, NumC: Double;
  CosHaSun, CosHaCiv, SolarNoonHr, HaHr, HaCivHr: Double;
begin
  SunriseHr   := -1.0;
  SunsetHr    := -1.0;
  CivilDawnHr := -1.0;
  CivilDuskHr := -1.0;

  if (not IsFiniteDbl(Lat)) or (not IsFiniteDbl(Lon)) or
     (Lat < -90.0) or (Lat > 90.0) or
     (Lon < -180.0) or (Lon > 180.0) or
     (Tzn < -12) or (Tzn > 14) or
     (Month < 1) or (Month > 12) or
     (Day < 1) or (Day > 31) then
  begin
    Result := -1;
    Exit;
  end;

  Doy := (Floor((30.6 * Double((Month + 9) mod 12)) + 58.5 + Double(Day)) mod 365) + 1;
  Gamma := (E6B_TWO_PI / 365.0) * (Double(Doy) - 1.0);

  EqTimeMin := 229.18 * (0.000075
               + (0.001868 * Cos(Gamma)) - (0.032077 * Sin(Gamma))
               - (0.014615 * Cos(2.0 * Gamma)) - (0.040849 * Sin(2.0 * Gamma)));
  DeclRad := 0.006918
             - (0.399912 * Cos(Gamma)) + (0.070257 * Sin(Gamma))
             - (0.006758 * Cos(2.0 * Gamma)) + (0.000907 * Sin(2.0 * Gamma))
             - (0.002697 * Cos(3.0 * Gamma)) + (0.001480 * Sin(3.0 * Gamma));

  LatRad      := Lat * E6B_RADIANS;
  SolarNoonHr := ((720.0 - (4.0 * Lon) - EqTimeMin) / 60.0) + Double(Tzn);

  Denom := Cos(LatRad) * Cos(DeclRad);
  NumS  := Cos(90.833 * E6B_RADIANS) - (Sin(LatRad) * Sin(DeclRad));
  NumC  := Cos(96.0   * E6B_RADIANS) - (Sin(LatRad) * Sin(DeclRad));

  if Abs(Denom) < 1.0e-12 then
  begin
    if NumS > 0.0 then CosHaSun := 2.0 else CosHaSun := -2.0;
    if NumC > 0.0 then CosHaCiv := 2.0 else CosHaCiv := -2.0;
  end
  else
  begin
    CosHaSun := NumS / Denom;
    CosHaCiv := NumC / Denom;
  end;

  if CosHaSun > 1.0 then
    Status := 0
  else if CosHaSun < -1.0 then
    Status := 2
  else
  begin
    HaHr      := (SafeArcCos(CosHaSun) * E6B_DEGREES) / 15.0;
    Status    := 1;
    SunriseHr := WrapHours24(SolarNoonHr - HaHr);
    SunsetHr  := WrapHours24(SolarNoonHr + HaHr);
  end;

  if (CosHaCiv <= 1.0) and (CosHaCiv >= -1.0) then
  begin
    HaCivHr     := (SafeArcCos(CosHaCiv) * E6B_DEGREES) / 15.0;
    CivilDawnHr := WrapHours24(SolarNoonHr - HaCivHr);
    CivilDuskHr := WrapHours24(SolarNoonHr + HaCivHr);
  end;

  Result := Status;
end;

{ ===========================================================================
  Group 6: Step-Climb Flight Performance & Range Engine (3-Table Native)
  =========================================================================== }

function PerfKeyCmp(const A, B: TE6BPerfKey): Integer; inline;
begin
  if A.FlightLevel < B.FlightLevel then Result := -1
  else if A.FlightLevel > B.FlightLevel then Result := 1
  else if A.WeightLimitKg < B.WeightLimitKg then Result := -1
  else if A.WeightLimitKg > B.WeightLimitKg then Result := 1
  else Result := 0;
end;

class procedure TE6B.AircraftInit(out Aircraft: TE6BAircraft);
begin
  Aircraft.IcaoType         := '';
  Aircraft.EmptyWeightKg    := 0.0;
  Aircraft.MaxTowKg         := 0.0;
  Aircraft.MaxZfwKg         := 0.0;
  Aircraft.MaxFuelKg        := 0.0;
  Aircraft.MaxPayloadKg     := 0.0;
  Aircraft.PayloadKg        := 0.0;
  Aircraft.FuelKg           := 0.0;
  Aircraft.ReserveFuelKg    := 0.0;
  Aircraft.ContingencyPct   := 5.0;
  Aircraft.ContingencyFuelKg := 0.0;
  Aircraft.CruiseMach       := 0.0;
  Aircraft.MaxMach          := 0.0;
  Aircraft.CostIndex        := E6B_DEFAULT_COST_INDEX;
  Aircraft.DepElevM         := 0.0;
  Aircraft.DestElevM        := 0.0;
  Aircraft.StepClimbFuelKg  := 0.0;
  Aircraft.StepClimbDistM   := 0.0;
  Aircraft.WindComponentKts := 0.0;
  Aircraft.IsaDevC          := 0.0;
end;

class function TE6B.PerfCostIndexAdjust(const CostIndex, BaseMach,
  MaxMach: Double; out EffMach, FfScale: Double): Boolean;
var
  CI, U, DM, M, Scale: Double;
begin
  EffMach := 0.0;
  FfScale := 1.0;
  if (not IsFiniteDbl(CostIndex)) or
     (not IsPosFinite(BaseMach)) or
     (not IsFiniteDbl(MaxMach)) then
  begin
    Result := False;
    Exit;
  end;

  if CostIndex < 0.0 then CI := E6B_DEFAULT_COST_INDEX else CI := CostIndex;
  if CI > 9999.0 then CI := 9999.0;

  U  := Ln((CI + 25.0) / (E6B_DEFAULT_COST_INDEX + 25.0));
  DM := 0.015 * U;
  if DM < -0.04 then DM := -0.04
  else if DM > 0.035 then DM := 0.035;

  M := BaseMach + DM;
  if M < 0.1 then M := 0.1;
  if (MaxMach > 0.0) and (M > MaxMach) then M := MaxMach;

  Scale := 1.0 + (0.038 * U) + (0.009 * U * U);
  if Scale < 0.75 then Scale := 0.75;

  EffMach := M;
  FfScale := Scale;
  Result  := True;
end;

class procedure TE6B.PerfTableInit(out Table: TE6BPerfTable);
begin
  SetLength(Table.Buckets, 0);
end;

class function TE6B.PerfTableAdd(var Table: TE6BPerfTable;
  const Key: TE6BPerfKey; const Point: TE6BPerfPoint): Boolean;
var
  I, InsertPos, N, PtLen, Cmp: Integer;
begin
  if (not IsNonNegFinite(Key.FlightLevel)) or
     (not IsFiniteDbl(Key.WeightLimitKg)) or
     (not IsPosFinite(Point.GrossWeightKg)) or
     (not IsPosFinite(Point.FuelFlowKgh)) or
     (not IsFiniteDbl(Point.Mach)) or
     (not IsFiniteDbl(Point.TasKts)) or
     (not IsFiniteDbl(Point.GsKts)) or
     (not IsFiniteDbl(Point.VsFpm)) or
     (not IsFiniteDbl(Point.IsaDevC)) then
  begin
    Result := False;
    Exit;
  end;

  N := Length(Table.Buckets);
  InsertPos := N;
  for I := 0 to N - 1 do
  begin
    Cmp := PerfKeyCmp(Key, Table.Buckets[I].Key);
    if Cmp = 0 then
    begin
      PtLen := Length(Table.Buckets[I].Points);
      SetLength(Table.Buckets[I].Points, PtLen + 1);
      Table.Buckets[I].Points[PtLen] := Point;
      Result := True;
      Exit;
    end
    else if Cmp < 0 then
    begin
      InsertPos := I;
      Break;
    end;
  end;

  SetLength(Table.Buckets, N + 1);
  for I := N downto InsertPos + 1 do
    Table.Buckets[I] := Table.Buckets[I - 1];
  Table.Buckets[InsertPos].Key := Key;
  SetLength(Table.Buckets[InsertPos].Points, 1);
  Table.Buckets[InsertPos].Points[0] := Point;
  Result := True;
end;

function PerfEvalPoint(const Fl: Double; const Pt: TE6BPerfPoint;
  const CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC: Double;
  out OutTas, OutGs, OutFf, OutVs: Double): Boolean;
var
  BaseMach, EffMach, CiFf, EffTas, EffGs, EffFf, IsaFactor, IsaT, OatC: Double;
begin
  OutTas := 0.0; OutGs := 0.0; OutFf := 0.0; OutVs := 0.0;
  if Pt.Mach > 0.0 then BaseMach := Pt.Mach else BaseMach := CruiseMach;
  EffMach := BaseMach;
  CiFf    := 1.0;

  if IsPosFinite(BaseMach) then
  begin
    if not TE6B.PerfCostIndexAdjust(CostIndex, BaseMach, MaxMach, EffMach, CiFf) then
    begin
      Result := False;
      Exit;
    end;
  end;

  if Pt.TasKts > 0.0 then
  begin
    EffTas := Pt.TasKts;
    if IsPosFinite(BaseMach) and (EffMach > 0.0) then
      EffTas := EffTas * (EffMach / BaseMach);
  end
  else
  begin
    if not IsPosFinite(EffMach) then
    begin
      Result := False;
      Exit;
    end;
    IsaT := TE6B.IsaTemp(TE6B.FlToM(Fl));
    if IsaT = E6B_INVALID_TEMP then IsaT := -56.5;
    OatC   := IsaT + IsaDevC;
    EffTas := TE6B.TasFromMachOat(OatC, EffMach);
    if not IsPosFinite(EffTas) then
    begin
      Result := False;
      Exit;
    end;
  end;

  if Pt.GsKts > 0.0 then EffGs := Pt.GsKts else EffGs := EffTas + WindCompKts;

  IsaFactor := 1.0 + (0.003 * (IsaDevC - Pt.IsaDevC));
  if IsaFactor < 0.5 then IsaFactor := 0.5;
  EffFf := Pt.FuelFlowKgh * IsaFactor * CiFf;
  if not IsPosFinite(EffFf) then
  begin
    Result := False;
    Exit;
  end;

  OutTas := EffTas;
  OutGs  := EffGs;
  OutFf  := EffFf;
  OutVs  := Pt.VsFpm;
  Result := True;
end;

function PerfEvalBucket(const Bucket: TE6BPerfBucket;
  const GrossWeightKg, CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC: Double;
  out OutTas, OutGs, OutFf, OutVs: Double): Boolean;
var
  I, LoIdx, HiIdx, MinIdx, MaxIdx: Integer;
  T1, G1, F1, V1, T2, G2, F2, V2, Frac: Double;
begin
  OutTas := 0.0; OutGs := 0.0; OutFf := 0.0; OutVs := 0.0;
  if Length(Bucket.Points) = 0 then
  begin
    Result := False;
    Exit;
  end;

  LoIdx := -1; HiIdx := -1; MinIdx := -1; MaxIdx := -1;
  for I := 0 to High(Bucket.Points) do
  begin
    if (MinIdx < 0) or (Bucket.Points[I].GrossWeightKg < Bucket.Points[MinIdx].GrossWeightKg) then
      MinIdx := I;
    if (MaxIdx < 0) or (Bucket.Points[I].GrossWeightKg > Bucket.Points[MaxIdx].GrossWeightKg) then
      MaxIdx := I;
    if Bucket.Points[I].GrossWeightKg <= GrossWeightKg then
    begin
      if (LoIdx < 0) or (Bucket.Points[I].GrossWeightKg > Bucket.Points[LoIdx].GrossWeightKg) then
        LoIdx := I;
    end;
    if Bucket.Points[I].GrossWeightKg >= GrossWeightKg then
    begin
      if (HiIdx < 0) or (Bucket.Points[I].GrossWeightKg < Bucket.Points[HiIdx].GrossWeightKg) then
        HiIdx := I;
    end;
  end;

  if LoIdx < 0 then
  begin
    Result := PerfEvalPoint(Bucket.Key.FlightLevel, Bucket.Points[MinIdx],
      CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC, OutTas, OutGs, OutFf, OutVs);
    Exit;
  end;
  if HiIdx < 0 then
  begin
    Result := PerfEvalPoint(Bucket.Key.FlightLevel, Bucket.Points[MaxIdx],
      CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC, OutTas, OutGs, OutFf, OutVs);
    Exit;
  end;
  if (LoIdx = HiIdx) or
     (Bucket.Points[HiIdx].GrossWeightKg <= Bucket.Points[LoIdx].GrossWeightKg) then
  begin
    Result := PerfEvalPoint(Bucket.Key.FlightLevel, Bucket.Points[LoIdx],
      CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC, OutTas, OutGs, OutFf, OutVs);
    Exit;
  end;

  if (not PerfEvalPoint(Bucket.Key.FlightLevel, Bucket.Points[LoIdx],
        CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC, T1, G1, F1, V1)) or
     (not PerfEvalPoint(Bucket.Key.FlightLevel, Bucket.Points[HiIdx],
        CruiseMach, MaxMach, CostIndex, WindCompKts, IsaDevC, T2, G2, F2, V2)) then
  begin
    Result := False;
    Exit;
  end;

  Frac   := (GrossWeightKg - Bucket.Points[LoIdx].GrossWeightKg) /
            (Bucket.Points[HiIdx].GrossWeightKg - Bucket.Points[LoIdx].GrossWeightKg);
  OutTas := T1 + ((T2 - T1) * Frac);
  OutGs  := G1 + ((G2 - G1) * Frac);
  OutFf  := F1 + ((F2 - F1) * Frac);
  OutVs  := V1 + ((V2 - V1) * Frac);
  Result := True;
end;

function PerfInterpInternal(const Table: TE6BPerfTable;
  const FlightLevel, GrossWeightKg, CruiseMach, MaxMach, CostIndex,
  WindComponentKts, IsaDevC: Double;
  out TasKts, GsKts, FuelFlowKgh, VsFpm: Double): Boolean;
var
  I, KLo, KHi: Integer;
  T1, G1, F1, V1, T2, G2, F2, V2, Frac: Double;
begin
  TasKts := 0.0; GsKts := 0.0; FuelFlowKgh := 0.0; VsFpm := 0.0;
  if (Length(Table.Buckets) = 0) or
     (not IsNonNegFinite(FlightLevel)) or (not IsPosFinite(GrossWeightKg)) or
     (not IsFiniteDbl(CruiseMach)) or (not IsFiniteDbl(MaxMach)) or
     (not IsFiniteDbl(CostIndex)) or (not IsFiniteDbl(WindComponentKts)) or
     (not IsFiniteDbl(IsaDevC)) then
  begin
    Result := False;
    Exit;
  end;

  KLo := -1; KHi := -1;
  for I := 0 to High(Table.Buckets) do
  begin
    if Table.Buckets[I].Key.FlightLevel <= FlightLevel then
      KLo := I;
    if Table.Buckets[I].Key.FlightLevel >= FlightLevel then
    begin
      KHi := I;
      Break;
    end;
  end;

  if (KLo < 0) and (KHi < 0) then
  begin
    Result := False;
    Exit;
  end;

  if KLo < 0 then
    Result := PerfEvalBucket(Table.Buckets[KHi], GrossWeightKg, CruiseMach, MaxMach,
      CostIndex, WindComponentKts, IsaDevC, TasKts, GsKts, FuelFlowKgh, VsFpm)
  else if (KHi < 0) or (KLo = KHi) then
    Result := PerfEvalBucket(Table.Buckets[KLo], GrossWeightKg, CruiseMach, MaxMach,
      CostIndex, WindComponentKts, IsaDevC, TasKts, GsKts, FuelFlowKgh, VsFpm)
  else
  begin
    if (not PerfEvalBucket(Table.Buckets[KLo], GrossWeightKg, CruiseMach, MaxMach,
          CostIndex, WindComponentKts, IsaDevC, T1, G1, F1, V1)) or
       (not PerfEvalBucket(Table.Buckets[KHi], GrossWeightKg, CruiseMach, MaxMach,
          CostIndex, WindComponentKts, IsaDevC, T2, G2, F2, V2)) then
    begin
      Result := False;
      Exit;
    end;

    if Table.Buckets[KHi].Key.FlightLevel <= Table.Buckets[KLo].Key.FlightLevel then
    begin
      TasKts := T1; GsKts := G1; FuelFlowKgh := F1; VsFpm := V1;
    end
    else
    begin
      Frac := (FlightLevel - Table.Buckets[KLo].Key.FlightLevel) /
              (Table.Buckets[KHi].Key.FlightLevel - Table.Buckets[KLo].Key.FlightLevel);
      TasKts      := T1 + ((T2 - T1) * Frac);
      GsKts       := G1 + ((G2 - G1) * Frac);
      FuelFlowKgh := F1 + ((F2 - F1) * Frac);
      VsFpm       := V1 + ((V2 - V1) * Frac);
    end;
    Result := True;
  end;
end;

class function TE6B.PerfInterpolate(const Table: TE6BPerfTable;
  const FlightLevel, GrossWeightKg, CruiseMach, CostIndex, WindComponentKts,
  IsaDevC: Double; out TasKts, GsKts, FuelFlowKgh, VsFpm: Double): Boolean;
begin
  Result := PerfInterpInternal(Table, FlightLevel, GrossWeightKg, CruiseMach,
    0.0, CostIndex, WindComponentKts, IsaDevC, TasKts, GsKts, FuelFlowKgh, VsFpm);
end;

function PerfSelectFl(const Table: TE6BPerfTable; const CurrentWeightKg: Double;
  out NextStepWeightKg: Double): Integer;
var
  I, FirstIdx, BestIdx: Integer;
  NextW, WLim: Double;
begin
  FirstIdx := -1;
  BestIdx  := -1;
  NextW    := -1.0;

  for I := 0 to High(Table.Buckets) do
  begin
    if FirstIdx < 0 then FirstIdx := I;
    WLim := Table.Buckets[I].Key.WeightLimitKg;
    if (WLim <= 0.0) or (CurrentWeightKg <= WLim + 1.0e-6) then
      BestIdx := I
    else if (WLim < CurrentWeightKg) and (WLim > NextW) then
      NextW := WLim;
  end;

  if BestIdx < 0 then BestIdx := FirstIdx;
  NextStepWeightKg := NextW;
  Result := BestIdx;
end;

function PerfIntegrateVertical(const Table: TE6BPerfTable;
  const StartFl, EndFl, StartW, MinW, CruiseMach, WindKts, IsaDevC: Double;
  out OutFuel, OutDistM, OutTimeHr, OutTasHr, OutReachedFl: Double;
  out OutCompleted: Boolean): Boolean;
const
  MaxDFl = 10.0;
var
  Fl, W, Fuel, Dist, THr, TasHr: Double;
  Dir: Integer;
  Done: Boolean;
  RemFl, DFl, NextFl, MidFl, DAltFt, Tas, Gs, Ff, Vs, VsMag, DtHr, DFuel: Double;
  Tas2, Gs2, Ff2, Vs2, Avail, Frac: Double;
begin
  OutFuel := 0.0; OutDistM := 0.0; OutTimeHr := 0.0;
  OutTasHr := 0.0; OutReachedFl := StartFl; OutCompleted := False;
  if Length(Table.Buckets) = 0 then
  begin
    Result := False;
    Exit;
  end;

  Fl := StartFl; W := StartW;
  Fuel := 0.0; Dist := 0.0; THr := 0.0; TasHr := 0.0;
  if EndFl >= StartFl then Dir := 1 else Dir := -1;
  Done := True;

  while ((Dir > 0) and (Fl < EndFl - 1.0e-6)) or
        ((Dir < 0) and (Fl > EndFl + 1.0e-6)) do
  begin
    RemFl  := Abs(EndFl - Fl);
    if RemFl > MaxDFl then DFl := MaxDFl else DFl := RemFl;
    NextFl := Fl + (Double(Dir) * DFl);
    MidFl  := 0.5 * (Fl + NextFl);
    DAltFt := DFl * 100.0;

    if not PerfInterpInternal(Table, MidFl, W, CruiseMach, 0.0,
         E6B_DEFAULT_COST_INDEX, WindKts, IsaDevC, Tas, Gs, Ff, Vs) then
    begin
      Result := False;
      Exit;
    end;
    VsMag := Abs(Vs);
    if (not IsPosFinite(VsMag)) or (VsMag < 1.0) or (Gs <= 0.0) or (Ff <= 0.0) then
    begin
      Result := False;
      Exit;
    end;

    DtHr  := (DAltFt / VsMag) / 60.0;
    DFuel := Ff * DtHr;

    if (DFuel > 50.0) and ((W - (0.5 * DFuel)) > 1.0) then
    begin
      if PerfInterpInternal(Table, MidFl, W - (0.5 * DFuel), CruiseMach, 0.0,
           E6B_DEFAULT_COST_INDEX, WindKts, IsaDevC, Tas2, Gs2, Ff2, Vs2) and
         (Abs(Vs2) >= 1.0) and (Gs2 > 0.0) and (Ff2 > 0.0) then
      begin
        Tas   := Tas2; Gs := Gs2; Ff := Ff2; VsMag := Abs(Vs2);
        DtHr  := (DAltFt / VsMag) / 60.0;
        DFuel := Ff * DtHr;
      end;
    end;

    if (MinW > 0.0) and ((W - DFuel) < MinW) then
    begin
      Avail := W - MinW;
      if Avail <= 1.0e-6 then
      begin
        Done := False;
        Break;
      end;
      Frac  := Avail / DFuel;
      DFuel := Avail;
      DtHr  := DtHr * Frac;
      Fl    := Fl + (Double(Dir) * DFl * Frac);
      Fuel  := Fuel + DFuel;
      Dist  := Dist + TE6B.NmToM(Gs * DtHr);
      THr   := THr + DtHr;
      TasHr := TasHr + (Tas * DtHr);
      Done  := False;
      Break;
    end;

    Fl    := NextFl;
    W     := W - DFuel;
    Fuel  := Fuel + DFuel;
    Dist  := Dist + TE6B.NmToM(Gs * DtHr);
    THr   := THr + DtHr;
    TasHr := TasHr + (Tas * DtHr);
  end;

  OutFuel      := Fuel;
  OutDistM     := Dist;
  OutTimeHr    := THr;
  OutTasHr     := TasHr;
  OutReachedFl := Fl;
  OutCompleted := Done;
  Result       := True;
end;

function PerfEstimateDescentFuel(const DescentTable: TE6BPerfTable;
  const FromFl, ToFl, LandingW, CruiseMach, WindKts, IsaDevC: Double;
  out OutFuel: Double): Boolean;
var
  F1, F2, DumD, DumT, DumTas, DumFl: Double;
  DumDone: Boolean;
begin
  OutFuel := 0.0;
  if (Length(DescentTable.Buckets) = 0) or (FromFl <= ToFl) then
  begin
    Result := True;
    Exit;
  end;
  if not PerfIntegrateVertical(DescentTable, FromFl, ToFl, LandingW, 0.0,
       CruiseMach, WindKts, IsaDevC, F1, DumD, DumT, DumTas, DumFl, DumDone) then
  begin
    Result := False;
    Exit;
  end;
  if not PerfIntegrateVertical(DescentTable, FromFl, ToFl, LandingW + F1, 0.0,
       CruiseMach, WindKts, IsaDevC, F2, DumD, DumT, DumTas, DumFl, DumDone) then
  begin
    Result := False;
    Exit;
  end;
  OutFuel := F2;
  Result  := True;
end;

procedure InitRangeResult(out R: TE6BRangeResult);
var
  I: Integer;
begin
  R.TotalRangeM        := 0.0;
  R.TotalTimeMs        := 0.0;
  R.TakeoffWeightKg    := 0.0;
  R.LandingWeightKg    := 0.0;
  R.LoadedFuelKg       := 0.0;
  R.ReserveFuelKg      := 0.0;
  R.ContingencyFuelKg  := 0.0;
  R.UsableFuelKg       := 0.0;
  R.EffectiveCostIndex := 0.0;
  R.EffectiveMach      := 0.0;
  R.ClimbDistM         := 0.0;
  R.ClimbFuelKg        := 0.0;
  R.ClimbTimeMs        := 0.0;
  R.CruiseDistM        := 0.0;
  R.CruiseFuelKg       := 0.0;
  R.CruiseTimeMs       := 0.0;
  R.StepClimbCount     := 0;
  R.StepClimbDistM     := 0.0;
  R.StepClimbFuelKg    := 0.0;
  R.StepClimbTimeMs    := 0.0;
  R.DescentDistM       := 0.0;
  R.DescentFuelKg      := 0.0;
  R.DescentTimeMs      := 0.0;
  R.AvgTasKts          := 0.0;
  R.AvgGsKts           := 0.0;
  R.AvgFfKgh           := 0.0;
  R.StepCount          := 0;
  for I := 0 to E6B_PERF_MAX_STEPS - 1 do
  begin
    R.Steps[I].FlightLevel   := 0.0;
    R.Steps[I].StartWeightKg := 0.0;
    R.Steps[I].EndWeightKg   := 0.0;
    R.Steps[I].FuelBurnedKg  := 0.0;
    R.Steps[I].AvgTasKts     := 0.0;
    R.Steps[I].AvgGsKts      := 0.0;
    R.Steps[I].AvgFfKgh      := 0.0;
    R.Steps[I].DistanceM     := 0.0;
    R.Steps[I].TimeMs        := 0.0;
  end;
end;

class function TE6B.CalcFlightRange(const Aircraft: TE6BAircraft;
  const ClimbTable, CruiseTable, DescentTable: TE6BPerfTable;
  out RangeResult: TE6BRangeResult): Double;
const
  MaxSliceKg = 500.0;
var
  Zfw, LoadedFuel, MaxByMtow, Tow, AvailAfterRes, PctCont, ContFuel, TripFuel: Double;
  LandingW, EffCi, EffMach, DummyFfScale, DepFl, DestFl, CurW, CurFl: Double;
  TotalDistM, TotalTimeHr, TotalTasHr, TotalFuelBurned, CurStepTasHr: Double;
  Res: TE6BRangeResult;
  CurStepIdx, InitKeyIdx, SelKeyIdx, FkIdx: Integer;
  HasClimb, HasDescent, Completed, DidStepClimb, ScDone, DumDone: Boolean;
  InitFl, DescEst, ClimbMinW, CFuel, CDist, CHr, CTasHr, ReachedFl: Double;
  NextStepW, TargetFl, DescReq, CruiseStopW, NewDescReq, NewStopW: Double;
  ScFuel, ScDist, ScHr, ScTasHr, ScFl, PrevHr, LastHr: Double;
  CTas, CGs, CFf, CVs, DW, ToStep, MidW, TasMid, GsMid, FfMid, VsMid: Double;
  DtHr, DdM, TodFl, DFuel, DDist, DHr, DTasHr, DumFl, DumNextW: Double;
begin
  InitRangeResult(RangeResult);
  if Length(CruiseTable.Buckets) = 0 then
  begin
    Result := -1.0;
    Exit;
  end;

  if (not IsPosFinite(Aircraft.EmptyWeightKg)) or
     (not IsPosFinite(Aircraft.MaxTowKg)) or
     (not IsPosFinite(Aircraft.MaxFuelKg)) or
     (not IsNonNegFinite(Aircraft.MaxPayloadKg)) or
     (not IsNonNegFinite(Aircraft.PayloadKg)) or
     (not IsNonNegFinite(Aircraft.FuelKg)) or
     (not IsNonNegFinite(Aircraft.ReserveFuelKg)) or
     (not IsNonNegFinite(Aircraft.ContingencyPct)) or
     (not IsNonNegFinite(Aircraft.ContingencyFuelKg)) or
     (not IsPosFinite(Aircraft.CruiseMach)) or
     (not IsNonNegFinite(Aircraft.MaxMach)) or
     (not IsFiniteDbl(Aircraft.CostIndex)) or
     (not IsFiniteDbl(Aircraft.DepElevM)) or (Aircraft.DepElevM < -500.0) or
     (not IsFiniteDbl(Aircraft.DestElevM)) or (Aircraft.DestElevM < -500.0) or
     (not IsNonNegFinite(Aircraft.StepClimbFuelKg)) or
     (not IsNonNegFinite(Aircraft.StepClimbDistM)) or
     (not IsFiniteDbl(Aircraft.WindComponentKts)) or
     (not IsFiniteDbl(Aircraft.IsaDevC)) then
  begin
    Result := -1.0;
    Exit;
  end;

  if Aircraft.PayloadKg > Aircraft.MaxPayloadKg + 1.0e-6 then
  begin
    Result := -1.0;
    Exit;
  end;

  Zfw := Aircraft.EmptyWeightKg + Aircraft.PayloadKg;
  if (Aircraft.MaxZfwKg > 0.0) and (Zfw > Aircraft.MaxZfwKg + 1.0e-6) then
  begin
    Result := -1.0;
    Exit;
  end;
  if Zfw > Aircraft.MaxTowKg + 1.0e-6 then
  begin
    Result := -1.0;
    Exit;
  end;

  if Aircraft.FuelKg = 0.0 then
  begin
    MaxByMtow := Aircraft.MaxTowKg - Zfw;
    if Aircraft.MaxFuelKg < MaxByMtow then LoadedFuel := Aircraft.MaxFuelKg
    else LoadedFuel := MaxByMtow;
  end
  else
  begin
    LoadedFuel := Aircraft.FuelKg;
    if (LoadedFuel > Aircraft.MaxFuelKg + 1.0e-6) or
       ((Zfw + LoadedFuel) > Aircraft.MaxTowKg + 1.0e-6) then
    begin
      Result := -1.0;
      Exit;
    end;
  end;

  if Aircraft.CostIndex < 0.0 then EffCi := E6B_DEFAULT_COST_INDEX
  else EffCi := Aircraft.CostIndex;
  if EffCi > 9999.0 then EffCi := 9999.0;

  if not PerfCostIndexAdjust(EffCi, Aircraft.CruiseMach, Aircraft.MaxMach,
       EffMach, DummyFfScale) then
  begin
    Result := -1.0;
    Exit;
  end;

  Tow := Zfw + LoadedFuel;
  AvailAfterRes := LoadedFuel - Aircraft.ReserveFuelKg;
  if AvailAfterRes <= 0.0 then
  begin
    ContFuel := 0.0;
    TripFuel := 0.0;
    LandingW := Tow;
  end
  else
  begin
    if Aircraft.ContingencyPct > 0.0 then
      PctCont := AvailAfterRes - (AvailAfterRes / (1.0 + (Aircraft.ContingencyPct / 100.0)))
    else
      PctCont := 0.0;
    if PctCont > Aircraft.ContingencyFuelKg then ContFuel := PctCont
    else ContFuel := Aircraft.ContingencyFuelKg;
    if ContFuel > AvailAfterRes then ContFuel := AvailAfterRes;
    TripFuel := AvailAfterRes - ContFuel;
    LandingW := Zfw + Aircraft.ReserveFuelKg + ContFuel;
  end;

  InitRangeResult(Res);
  Res.TakeoffWeightKg    := Tow;
  Res.LandingWeightKg    := LandingW;
  Res.LoadedFuelKg       := LoadedFuel;
  if AvailAfterRes <= 0.0 then Res.ReserveFuelKg := LoadedFuel
  else Res.ReserveFuelKg := Aircraft.ReserveFuelKg;
  Res.ContingencyFuelKg  := ContFuel;
  Res.EffectiveCostIndex := EffCi;
  Res.EffectiveMach      := EffMach;

  if TripFuel <= 0.0 then
  begin
    RangeResult := Res;
    Result := 0.0;
    Exit;
  end;

  HasClimb   := Length(ClimbTable.Buckets) > 0;
  HasDescent := Length(DescentTable.Buckets) > 0;

  DepFl  := MToFl(Aircraft.DepElevM);
  DestFl := MToFl(Aircraft.DestElevM);
  if DepFl < 0.0  then DepFl  := 0.0;
  if DestFl < 0.0 then DestFl := 0.0;

  CurW            := Tow;
  CurFl           := -1.0;
  TotalDistM      := 0.0;
  TotalTimeHr     := 0.0;
  TotalTasHr      := 0.0;
  TotalFuelBurned := 0.0;
  CurStepIdx      := -1;
  CurStepTasHr    := 0.0;

  { Phase 1: Initial Climb }
  if HasClimb then
  begin
    InitKeyIdx := PerfSelectFl(CruiseTable, CurW, DumNextW);
    if InitKeyIdx < 0 then
    begin
      Result := -1.0;
      Exit;
    end;
    InitFl  := CruiseTable.Buckets[InitKeyIdx].Key.FlightLevel;
    DescEst := 0.0;
    if HasDescent then
    begin
      if not PerfEstimateDescentFuel(DescentTable, InitFl, DestFl, LandingW,
           Aircraft.CruiseMach, Aircraft.WindComponentKts, Aircraft.IsaDevC, DescEst) then
      begin
        Result := -1.0;
        Exit;
      end;
    end;
    ClimbMinW := LandingW + DescEst;
    if ClimbMinW > CurW then ClimbMinW := LandingW;

    if InitFl > DepFl then
    begin
      if not PerfIntegrateVertical(ClimbTable, DepFl, InitFl, CurW, ClimbMinW,
           Aircraft.CruiseMach, Aircraft.WindComponentKts, Aircraft.IsaDevC,
           CFuel, CDist, CHr, CTasHr, ReachedFl, Completed) then
      begin
        Result := -1.0;
        Exit;
      end;
      CurW              := CurW - CFuel;
      CurFl             := ReachedFl;
      Res.ClimbFuelKg   := CFuel;
      Res.ClimbDistM    := CDist;
      Res.ClimbTimeMs   := CHr * E6B_MS_PER_HOUR;
      TotalDistM        := TotalDistM + CDist;
      TotalTimeHr       := TotalTimeHr + CHr;
      TotalTasHr        := TotalTasHr + CTasHr;
      TotalFuelBurned   := TotalFuelBurned + CFuel;
    end;
  end;

  { Phase 2: Step-Climb Cruise }
  while CurW > LandingW + 1.0e-6 do
  begin
    SelKeyIdx := PerfSelectFl(CruiseTable, CurW, NextStepW);
    if SelKeyIdx < 0 then
    begin
      Result := -1.0;
      Exit;
    end;
    TargetFl := CruiseTable.Buckets[SelKeyIdx].Key.FlightLevel;

    DescReq := 0.0;
    if HasDescent then
    begin
      if CurFl > 0.0 then InitFl := CurFl else InitFl := TargetFl;
      if not PerfEstimateDescentFuel(DescentTable, InitFl, DestFl, LandingW,
           Aircraft.CruiseMach, Aircraft.WindComponentKts, Aircraft.IsaDevC, DescReq) then
      begin
        Result := -1.0;
        Exit;
      end;
    end;
    CruiseStopW := LandingW + DescReq;
    if CurW <= CruiseStopW + 1.0e-6 then
      Break;

    if (CurStepIdx < 0) or (TargetFl <> CurFl) then
    begin
      DidStepClimb := False;
      if (CurStepIdx >= 0) and (CurFl > 0.0) and (TargetFl > CurFl) then
      begin
        NewDescReq := DescReq;
        if HasDescent then
        begin
          if not PerfEstimateDescentFuel(DescentTable, TargetFl, DestFl, LandingW,
               Aircraft.CruiseMach, Aircraft.WindComponentKts, Aircraft.IsaDevC, NewDescReq) then
          begin
            Result := -1.0;
            Exit;
          end;
        end;
        NewStopW := LandingW + NewDescReq;

        if HasClimb then
        begin
          if not PerfIntegrateVertical(ClimbTable, CurFl, TargetFl, CurW, NewStopW,
               Aircraft.CruiseMach, Aircraft.WindComponentKts, Aircraft.IsaDevC,
               ScFuel, ScDist, ScHr, ScTasHr, ScFl, ScDone) then
          begin
            Result := -1.0;
            Exit;
          end;
          if ScDone and ((CurW - ScFuel) > NewStopW + 1.0e-6) then
          begin
            if (CurStepIdx >= 0) and (CurStepIdx < E6B_PERF_MAX_STEPS) then
            begin
              PrevHr := Res.Steps[CurStepIdx].TimeMs / E6B_MS_PER_HOUR;
              if PrevHr > 0.0 then
              begin
                Res.Steps[CurStepIdx].AvgTasKts := CurStepTasHr / PrevHr;
                Res.Steps[CurStepIdx].AvgGsKts  := MToNm(Res.Steps[CurStepIdx].DistanceM) / PrevHr;
                Res.Steps[CurStepIdx].AvgFfKgh  := Res.Steps[CurStepIdx].FuelBurnedKg / PrevHr;
              end;
            end;
            CurW                := CurW - ScFuel;
            Res.StepClimbCount  := Res.StepClimbCount + 1;
            Res.StepClimbFuelKg := Res.StepClimbFuelKg + ScFuel;
            Res.StepClimbDistM  := Res.StepClimbDistM + ScDist;
            Res.StepClimbTimeMs := Res.StepClimbTimeMs + (ScHr * E6B_MS_PER_HOUR);
            TotalDistM          := TotalDistM + ScDist;
            TotalTimeHr         := TotalTimeHr + ScHr;
            TotalTasHr          := TotalTasHr + ScTasHr;
            TotalFuelBurned     := TotalFuelBurned + ScFuel;
            DescReq             := NewDescReq;
            CruiseStopW         := NewStopW;
            DidStepClimb        := True;
          end
          else
            TargetFl := CurFl;
        end
        else
        begin
          ScFuel := Aircraft.StepClimbFuelKg;
          if (ScFuel <= 0.0) or ((CurW - ScFuel) > NewStopW + 1.0e-6) then
          begin
            if (CurStepIdx >= 0) and (CurStepIdx < E6B_PERF_MAX_STEPS) then
            begin
              PrevHr := Res.Steps[CurStepIdx].TimeMs / E6B_MS_PER_HOUR;
              if PrevHr > 0.0 then
              begin
                Res.Steps[CurStepIdx].AvgTasKts := CurStepTasHr / PrevHr;
                Res.Steps[CurStepIdx].AvgGsKts  := MToNm(Res.Steps[CurStepIdx].DistanceM) / PrevHr;
                Res.Steps[CurStepIdx].AvgFfKgh  := Res.Steps[CurStepIdx].FuelBurnedKg / PrevHr;
              end;
            end;
            if ScFuel > 0.0 then
            begin
              if PerfEvalBucket(CruiseTable.Buckets[SelKeyIdx], CurW - (0.5 * ScFuel),
                   Aircraft.CruiseMach, Aircraft.MaxMach, EffCi,
                   Aircraft.WindComponentKts, Aircraft.IsaDevC,
                   CTas, CGs, CFf, CVs) and (CGs > 0.0) and (CFf > 0.0) then
              begin
                if Aircraft.StepClimbDistM > 0.0 then
                  CHr := MToNm(Aircraft.StepClimbDistM) / CGs
                else
                  CHr := ScFuel / CFf;
                Res.StepClimbCount  := Res.StepClimbCount + 1;
                Res.StepClimbFuelKg := Res.StepClimbFuelKg + ScFuel;
                Res.StepClimbDistM  := Res.StepClimbDistM + Aircraft.StepClimbDistM;
                Res.StepClimbTimeMs := Res.StepClimbTimeMs + (CHr * E6B_MS_PER_HOUR);
                TotalDistM          := TotalDistM + Aircraft.StepClimbDistM;
                TotalTimeHr         := TotalTimeHr + CHr;
                TotalTasHr          := TotalTasHr + (CTas * CHr);
                TotalFuelBurned     := TotalFuelBurned + ScFuel;
              end;
              CurW := CurW - ScFuel;
            end
            else
              Res.StepClimbCount := Res.StepClimbCount + 1;
            DescReq      := NewDescReq;
            CruiseStopW  := NewStopW;
            DidStepClimb := True;
          end
          else
            TargetFl := CurFl;
        end;
      end;

      if (CurStepIdx < 0) or DidStepClimb or (TargetFl <> CurFl) then
      begin
        if (not DidStepClimb) and (CurStepIdx >= 0) and (CurStepIdx < E6B_PERF_MAX_STEPS) then
        begin
          PrevHr := Res.Steps[CurStepIdx].TimeMs / E6B_MS_PER_HOUR;
          if PrevHr > 0.0 then
          begin
            Res.Steps[CurStepIdx].AvgTasKts := CurStepTasHr / PrevHr;
            Res.Steps[CurStepIdx].AvgGsKts  := MToNm(Res.Steps[CurStepIdx].DistanceM) / PrevHr;
            Res.Steps[CurStepIdx].AvgFfKgh  := Res.Steps[CurStepIdx].FuelBurnedKg / PrevHr;
          end;
        end;
        CurFl        := TargetFl;
        CurStepTasHr := 0.0;
        if Res.StepCount < E6B_PERF_MAX_STEPS then
        begin
          CurStepIdx := Res.StepCount;
          Inc(Res.StepCount);
          Res.Steps[CurStepIdx].FlightLevel   := CurFl;
          Res.Steps[CurStepIdx].StartWeightKg := CurW;
          Res.Steps[CurStepIdx].EndWeightKg   := CurW;
        end
        else
          CurStepIdx := E6B_PERF_MAX_STEPS;
      end;
    end;

    DW := CurW - CruiseStopW;
    if (NextStepW > CruiseStopW) and (NextStepW < CurW) and
       (TargetFl = CruiseTable.Buckets[SelKeyIdx].Key.FlightLevel) then
    begin
      ToStep := CurW - NextStepW;
      if ToStep < DW then DW := ToStep;
    end;
    if DW > MaxSliceKg then DW := MaxSliceKg;
    if DW <= 1.0e-6 then Break;

    MidW := CurW - (0.5 * DW);
    if not PerfInterpInternal(CruiseTable, CurFl, MidW, Aircraft.CruiseMach,
         Aircraft.MaxMach, EffCi, Aircraft.WindComponentKts, Aircraft.IsaDevC,
         TasMid, GsMid, FfMid, VsMid) then
    begin
      Result := -1.0;
      Exit;
    end;
    if (GsMid <= 0.0) or (FfMid <= 0.0) then
    begin
      Result := -1.0;
      Exit;
    end;

    DtHr := DW / FfMid;
    DdM  := NmToM(GsMid * DtHr);

    CurW            := CurW - DW;
    Res.CruiseFuelKg := Res.CruiseFuelKg + DW;
    Res.CruiseDistM  := Res.CruiseDistM + DdM;
    Res.CruiseTimeMs := Res.CruiseTimeMs + (DtHr * E6B_MS_PER_HOUR);
    TotalDistM      := TotalDistM + DdM;
    TotalTimeHr     := TotalTimeHr + DtHr;
    TotalTasHr      := TotalTasHr + (TasMid * DtHr);
    TotalFuelBurned := TotalFuelBurned + DW;

    if (CurStepIdx >= 0) and (CurStepIdx < E6B_PERF_MAX_STEPS) then
    begin
      Res.Steps[CurStepIdx].EndWeightKg  := CurW;
      Res.Steps[CurStepIdx].FuelBurnedKg := Res.Steps[CurStepIdx].FuelBurnedKg + DW;
      Res.Steps[CurStepIdx].DistanceM    := Res.Steps[CurStepIdx].DistanceM + DdM;
      Res.Steps[CurStepIdx].TimeMs       := Res.Steps[CurStepIdx].TimeMs + (DtHr * E6B_MS_PER_HOUR);
      CurStepTasHr := CurStepTasHr + (TasMid * DtHr);
    end;
  end;

  if (CurStepIdx >= 0) and (CurStepIdx < E6B_PERF_MAX_STEPS) then
  begin
    LastHr := Res.Steps[CurStepIdx].TimeMs / E6B_MS_PER_HOUR;
    if LastHr > 0.0 then
    begin
      Res.Steps[CurStepIdx].AvgTasKts := CurStepTasHr / LastHr;
      Res.Steps[CurStepIdx].AvgGsKts  := MToNm(Res.Steps[CurStepIdx].DistanceM) / LastHr;
      Res.Steps[CurStepIdx].AvgFfKgh  := Res.Steps[CurStepIdx].FuelBurnedKg / LastHr;
    end;
  end;

  { Phase 3: Descent }
  if HasDescent and (CurW > LandingW + 1.0e-6) then
  begin
    TodFl := CurFl;
    if TodFl < 0.0 then
    begin
      FkIdx := PerfSelectFl(CruiseTable, CurW, DumNextW);
      if FkIdx >= 0 then
        TodFl := CruiseTable.Buckets[FkIdx].Key.FlightLevel;
    end;
    if TodFl > DestFl then
    begin
      if not PerfIntegrateVertical(DescentTable, TodFl, DestFl, CurW, LandingW,
           Aircraft.CruiseMach, Aircraft.WindComponentKts, Aircraft.IsaDevC,
           DFuel, DDist, DHr, DTasHr, DumFl, DumDone) then
      begin
        Result := -1.0;
        Exit;
      end;
      CurW              := CurW - DFuel;
      Res.DescentFuelKg := DFuel;
      Res.DescentDistM  := DDist;
      Res.DescentTimeMs := DHr * E6B_MS_PER_HOUR;
      TotalDistM        := TotalDistM + DDist;
      TotalTimeHr       := TotalTimeHr + DHr;
      TotalTasHr        := TotalTasHr + DTasHr;
      TotalFuelBurned   := TotalFuelBurned + DFuel;
    end;
  end;

  Res.TotalRangeM     := TotalDistM;
  Res.TotalTimeMs     := TotalTimeHr * E6B_MS_PER_HOUR;
  Res.LandingWeightKg := CurW;
  Res.UsableFuelKg    := TotalFuelBurned;
  if TotalTimeHr > 0.0 then
  begin
    Res.AvgTasKts := TotalTasHr / TotalTimeHr;
    Res.AvgGsKts  := MToNm(TotalDistM) / TotalTimeHr;
    Res.AvgFfKgh  := TotalFuelBurned / TotalTimeHr;
  end;

  RangeResult := Res;
  Result      := TotalDistM;
end;

class function TE6B.CalcFlightRange(const Aircraft: TE6BAircraft;
  const ClimbTable, CruiseTable, DescentTable: TE6BPerfTable): Double;
var
  DummyRes: TE6BRangeResult;
begin
  Result := CalcFlightRange(Aircraft, ClimbTable, CruiseTable, DescentTable, DummyRes);
end;

{ ===========================================================================
  Group 7: World Magnetic Model (WMM2005 / WMM2020 / WMM2025) MagVar
  =========================================================================== }

type
  TWmmCoeff = record
    G: Double;
    H: Double;
    Gt: Double;
    Ht: Double;
  end;
  TWmmCoeffTable = array[0..89] of TWmmCoeff;
  PWmmCoeffTable = ^TWmmCoeffTable;

const
  { World Magnetic Model 2005 (epoch 2005.0) }
  Wmm2005Coeffs: TWmmCoeffTable = (
    (G: -29556.8; H:      0.0; Gt:    8.0; Ht:    0.0), { n= 1, m= 0 }
    (G:  -1671.7; H:   5079.8; Gt:   10.6; Ht:  -20.9), { n= 1, m= 1 }
    (G:  -2340.6; H:      0.0; Gt:  -15.1; Ht:    0.0), { n= 2, m= 0 }
    (G:   3046.9; H:  -2594.7; Gt:   -7.8; Ht:  -23.2), { n= 2, m= 1 }
    (G:   1657.0; H:   -516.7; Gt:   -0.8; Ht:  -14.6), { n= 2, m= 2 }
    (G:   1335.4; H:      0.0; Gt:    0.4; Ht:    0.0), { n= 3, m= 0 }
    (G:  -2305.1; H:   -199.9; Gt:   -2.6; Ht:    5.0), { n= 3, m= 1 }
    (G:   1246.7; H:    269.3; Gt:   -1.2; Ht:   -7.0), { n= 3, m= 2 }
    (G:    674.0; H:   -524.2; Gt:   -6.5; Ht:   -0.6), { n= 3, m= 3 }
    (G:    919.8; H:      0.0; Gt:   -2.5; Ht:    0.0), { n= 4, m= 0 }
    (G:    798.1; H:    281.5; Gt:    2.8; Ht:    2.2), { n= 4, m= 1 }
    (G:    211.3; H:   -226.0; Gt:   -7.0; Ht:    1.6), { n= 4, m= 2 }
    (G:   -379.4; H:    145.8; Gt:    6.2; Ht:    5.8), { n= 4, m= 3 }
    (G:    100.0; H:   -304.7; Gt:   -3.8; Ht:    0.1), { n= 4, m= 4 }
    (G:   -227.4; H:      0.0; Gt:   -2.8; Ht:    0.0), { n= 5, m= 0 }
    (G:    354.6; H:     42.4; Gt:    0.7; Ht:    0.0), { n= 5, m= 1 }
    (G:    208.7; H:    179.8; Gt:   -3.2; Ht:    1.7), { n= 5, m= 2 }
    (G:   -136.5; H:   -123.0; Gt:   -1.1; Ht:    2.1), { n= 5, m= 3 }
    (G:   -168.3; H:    -19.5; Gt:    0.1; Ht:    4.8), { n= 5, m= 4 }
    (G:    -14.1; H:    103.6; Gt:   -0.8; Ht:   -1.1), { n= 5, m= 5 }
    (G:     73.2; H:      0.0; Gt:   -0.7; Ht:    0.0), { n= 6, m= 0 }
    (G:     69.7; H:    -20.3; Gt:    0.4; Ht:   -0.6), { n= 6, m= 1 }
    (G:     76.7; H:     54.7; Gt:   -0.3; Ht:   -1.9), { n= 6, m= 2 }
    (G:   -151.2; H:     63.6; Gt:    2.3; Ht:   -0.4), { n= 6, m= 3 }
    (G:    -14.9; H:    -63.4; Gt:   -2.1; Ht:   -0.5), { n= 6, m= 4 }
    (G:     14.6; H:     -0.1; Gt:   -0.6; Ht:   -0.3), { n= 6, m= 5 }
    (G:    -86.3; H:     50.4; Gt:    1.4; Ht:    0.7), { n= 6, m= 6 }
    (G:     80.1; H:      0.0; Gt:    0.2; Ht:    0.0), { n= 7, m= 0 }
    (G:    -74.5; H:    -61.5; Gt:   -0.1; Ht:    0.6), { n= 7, m= 1 }
    (G:     -1.4; H:    -22.4; Gt:   -0.3; Ht:    0.4), { n= 7, m= 2 }
    (G:     38.5; H:      7.2; Gt:    1.1; Ht:    0.2), { n= 7, m= 3 }
    (G:     12.4; H:     25.4; Gt:    0.6; Ht:    0.3), { n= 7, m= 4 }
    (G:      9.5; H:     11.0; Gt:    0.5; Ht:   -0.8), { n= 7, m= 5 }
    (G:      5.7; H:    -26.4; Gt:   -0.4; Ht:   -0.2), { n= 7, m= 6 }
    (G:      1.8; H:     -5.1; Gt:    0.6; Ht:    0.1), { n= 7, m= 7 }
    (G:     24.9; H:      0.0; Gt:    0.1; Ht:    0.0), { n= 8, m= 0 }
    (G:      7.7; H:     11.2; Gt:    0.3; Ht:   -0.2), { n= 8, m= 1 }
    (G:    -11.6; H:    -21.0; Gt:   -0.4; Ht:    0.1), { n= 8, m= 2 }
    (G:     -6.9; H:      9.6; Gt:    0.3; Ht:    0.3), { n= 8, m= 3 }
    (G:    -18.2; H:    -19.8; Gt:   -0.3; Ht:    0.4), { n= 8, m= 4 }
    (G:     10.0; H:     16.1; Gt:    0.2; Ht:    0.1), { n= 8, m= 5 }
    (G:      9.2; H:      7.7; Gt:    0.4; Ht:   -0.2), { n= 8, m= 6 }
    (G:    -11.6; H:    -12.9; Gt:   -0.7; Ht:    0.4), { n= 8, m= 7 }
    (G:     -5.2; H:     -0.2; Gt:    0.4; Ht:    0.4), { n= 8, m= 8 }
    (G:      5.6; H:      0.0; Gt:    0.0; Ht:    0.0), { n= 9, m= 0 }
    (G:      9.9; H:    -20.1; Gt:    0.0; Ht:    0.0), { n= 9, m= 1 }
    (G:      3.5; H:     12.9; Gt:    0.0; Ht:    0.0), { n= 9, m= 2 }
    (G:     -7.0; H:     12.6; Gt:    0.0; Ht:    0.0), { n= 9, m= 3 }
    (G:      5.1; H:     -6.7; Gt:    0.0; Ht:    0.0), { n= 9, m= 4 }
    (G:    -10.8; H:     -8.1; Gt:    0.0; Ht:    0.0), { n= 9, m= 5 }
    (G:     -1.3; H:      8.0; Gt:    0.0; Ht:    0.0), { n= 9, m= 6 }
    (G:      8.8; H:      2.9; Gt:    0.0; Ht:    0.0), { n= 9, m= 7 }
    (G:     -6.7; H:     -7.9; Gt:    0.0; Ht:    0.0), { n= 9, m= 8 }
    (G:     -9.1; H:      6.0; Gt:    0.0; Ht:    0.0), { n= 9, m= 9 }
    (G:     -2.3; H:      0.0; Gt:    0.0; Ht:    0.0), { n=10, m= 0 }
    (G:     -6.3; H:      2.4; Gt:    0.0; Ht:    0.0), { n=10, m= 1 }
    (G:      1.6; H:      0.2; Gt:    0.0; Ht:    0.0), { n=10, m= 2 }
    (G:     -2.6; H:      4.4; Gt:    0.0; Ht:    0.0), { n=10, m= 3 }
    (G:      0.0; H:      4.8; Gt:    0.0; Ht:    0.0), { n=10, m= 4 }
    (G:      3.1; H:     -6.5; Gt:    0.0; Ht:    0.0), { n=10, m= 5 }
    (G:      0.4; H:     -1.1; Gt:    0.0; Ht:    0.0), { n=10, m= 6 }
    (G:      2.1; H:     -3.4; Gt:    0.0; Ht:    0.0), { n=10, m= 7 }
    (G:      3.9; H:     -0.8; Gt:    0.0; Ht:    0.0), { n=10, m= 8 }
    (G:     -0.1; H:     -2.3; Gt:    0.0; Ht:    0.0), { n=10, m= 9 }
    (G:     -2.3; H:     -7.9; Gt:    0.0; Ht:    0.0), { n=10, m=10 }
    (G:      2.8; H:      0.0; Gt:    0.0; Ht:    0.0), { n=11, m= 0 }
    (G:     -1.6; H:      0.3; Gt:    0.0; Ht:    0.0), { n=11, m= 1 }
    (G:     -1.7; H:      1.2; Gt:    0.0; Ht:    0.0), { n=11, m= 2 }
    (G:      1.7; H:     -0.8; Gt:    0.0; Ht:    0.0), { n=11, m= 3 }
    (G:     -0.1; H:     -2.5; Gt:    0.0; Ht:    0.0), { n=11, m= 4 }
    (G:      0.1; H:      0.9; Gt:    0.0; Ht:    0.0), { n=11, m= 5 }
    (G:     -0.7; H:     -0.6; Gt:    0.0; Ht:    0.0), { n=11, m= 6 }
    (G:      0.7; H:     -2.7; Gt:    0.0; Ht:    0.0), { n=11, m= 7 }
    (G:      1.8; H:     -0.9; Gt:    0.0; Ht:    0.0), { n=11, m= 8 }
    (G:      0.0; H:     -1.3; Gt:    0.0; Ht:    0.0), { n=11, m= 9 }
    (G:      1.1; H:     -2.0; Gt:    0.0; Ht:    0.0), { n=11, m=10 }
    (G:      4.1; H:     -1.2; Gt:    0.0; Ht:    0.0), { n=11, m=11 }
    (G:     -2.4; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m= 0 }
    (G:     -0.4; H:     -0.4; Gt:    0.0; Ht:    0.0), { n=12, m= 1 }
    (G:      0.2; H:      0.3; Gt:    0.0; Ht:    0.0), { n=12, m= 2 }
    (G:      0.8; H:      2.4; Gt:    0.0; Ht:    0.0), { n=12, m= 3 }
    (G:     -0.3; H:     -2.6; Gt:    0.0; Ht:    0.0), { n=12, m= 4 }
    (G:      1.1; H:      0.6; Gt:    0.0; Ht:    0.0), { n=12, m= 5 }
    (G:     -0.5; H:      0.3; Gt:    0.0; Ht:    0.0), { n=12, m= 6 }
    (G:      0.4; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m= 7 }
    (G:     -0.3; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m= 8 }
    (G:     -0.3; H:      0.3; Gt:    0.0; Ht:    0.0), { n=12, m= 9 }
    (G:     -0.1; H:     -0.9; Gt:    0.0; Ht:    0.0), { n=12, m=10 }
    (G:     -0.3; H:     -0.4; Gt:    0.0; Ht:    0.0), { n=12, m=11 }
    (G:     -0.1; H:      0.8; Gt:    0.0; Ht:    0.0)  { n=12, m=12 }
  );

  { Official NOAA/BGS World Magnetic Model 2020 (epoch 2020.0) }
  Wmm2020Coeffs: TWmmCoeffTable = (
    (G: -29404.5; H:      0.0; Gt:    6.7; Ht:    0.0), { n= 1, m= 0 }
    (G:  -1450.7; H:   4652.9; Gt:    7.7; Ht:  -25.1), { n= 1, m= 1 }
    (G:  -2500.0; H:      0.0; Gt:  -11.5; Ht:    0.0), { n= 2, m= 0 }
    (G:   2982.0; H:  -2991.6; Gt:   -7.1; Ht:  -30.2), { n= 2, m= 1 }
    (G:   1676.8; H:   -734.8; Gt:   -2.2; Ht:  -23.9), { n= 2, m= 2 }
    (G:   1363.9; H:      0.0; Gt:    2.8; Ht:    0.0), { n= 3, m= 0 }
    (G:  -2381.0; H:    -82.2; Gt:   -6.2; Ht:    5.7), { n= 3, m= 1 }
    (G:   1236.2; H:    241.8; Gt:    3.4; Ht:   -1.0), { n= 3, m= 2 }
    (G:    525.7; H:   -542.9; Gt:  -12.2; Ht:    1.1), { n= 3, m= 3 }
    (G:    903.1; H:      0.0; Gt:   -1.1; Ht:    0.0), { n= 4, m= 0 }
    (G:    809.4; H:    282.0; Gt:   -1.6; Ht:    0.2), { n= 4, m= 1 }
    (G:     86.2; H:   -158.4; Gt:   -6.0; Ht:    6.9), { n= 4, m= 2 }
    (G:   -309.4; H:    199.8; Gt:    5.4; Ht:    3.7), { n= 4, m= 3 }
    (G:     47.9; H:   -350.1; Gt:   -5.5; Ht:   -5.6), { n= 4, m= 4 }
    (G:   -234.4; H:      0.0; Gt:   -0.3; Ht:    0.0), { n= 5, m= 0 }
    (G:    363.1; H:     47.7; Gt:    0.6; Ht:    0.1), { n= 5, m= 1 }
    (G:    187.8; H:    208.4; Gt:   -0.7; Ht:    2.5), { n= 5, m= 2 }
    (G:   -140.7; H:   -121.3; Gt:    0.1; Ht:   -0.9), { n= 5, m= 3 }
    (G:   -151.2; H:     32.2; Gt:    1.2; Ht:    3.0), { n= 5, m= 4 }
    (G:     13.7; H:     99.1; Gt:    1.0; Ht:    0.5), { n= 5, m= 5 }
    (G:     65.9; H:      0.0; Gt:   -0.6; Ht:    0.0), { n= 6, m= 0 }
    (G:     65.6; H:    -19.1; Gt:   -0.4; Ht:    0.1), { n= 6, m= 1 }
    (G:     73.0; H:     25.0; Gt:    0.5; Ht:   -1.8), { n= 6, m= 2 }
    (G:   -121.5; H:     52.7; Gt:    1.4; Ht:   -1.4), { n= 6, m= 3 }
    (G:    -36.2; H:    -64.4; Gt:   -1.4; Ht:    0.9), { n= 6, m= 4 }
    (G:     13.5; H:      9.0; Gt:    0.0; Ht:    0.1), { n= 6, m= 5 }
    (G:    -64.7; H:     68.1; Gt:    0.8; Ht:    1.0), { n= 6, m= 6 }
    (G:     80.6; H:      0.0; Gt:   -0.1; Ht:    0.0), { n= 7, m= 0 }
    (G:    -76.8; H:    -51.4; Gt:   -0.3; Ht:    0.5), { n= 7, m= 1 }
    (G:     -8.3; H:    -16.8; Gt:   -0.1; Ht:    0.6), { n= 7, m= 2 }
    (G:     56.5; H:      2.3; Gt:    0.7; Ht:   -0.7), { n= 7, m= 3 }
    (G:     15.8; H:     23.5; Gt:    0.2; Ht:   -0.2), { n= 7, m= 4 }
    (G:      6.4; H:     -2.2; Gt:   -0.5; Ht:   -1.2), { n= 7, m= 5 }
    (G:     -7.2; H:    -27.2; Gt:   -0.8; Ht:    0.2), { n= 7, m= 6 }
    (G:      9.8; H:     -1.9; Gt:    1.0; Ht:    0.3), { n= 7, m= 7 }
    (G:     23.6; H:      0.0; Gt:   -0.1; Ht:    0.0), { n= 8, m= 0 }
    (G:      9.8; H:      8.4; Gt:    0.1; Ht:   -0.3), { n= 8, m= 1 }
    (G:    -17.5; H:    -15.3; Gt:   -0.1; Ht:    0.7), { n= 8, m= 2 }
    (G:     -0.4; H:     12.8; Gt:    0.5; Ht:   -0.2), { n= 8, m= 3 }
    (G:    -21.1; H:    -11.8; Gt:   -0.1; Ht:    0.5), { n= 8, m= 4 }
    (G:     15.3; H:     14.9; Gt:    0.4; Ht:   -0.3), { n= 8, m= 5 }
    (G:     13.7; H:      3.6; Gt:    0.5; Ht:   -0.5), { n= 8, m= 6 }
    (G:    -16.5; H:     -6.9; Gt:    0.0; Ht:    0.4), { n= 8, m= 7 }
    (G:     -0.3; H:      2.8; Gt:    0.4; Ht:    0.1), { n= 8, m= 8 }
    (G:      5.0; H:      0.0; Gt:   -0.1; Ht:    0.0), { n= 9, m= 0 }
    (G:      8.2; H:    -23.3; Gt:   -0.2; Ht:   -0.3), { n= 9, m= 1 }
    (G:      2.9; H:     11.1; Gt:    0.0; Ht:    0.2), { n= 9, m= 2 }
    (G:     -1.4; H:      9.8; Gt:    0.4; Ht:   -0.4), { n= 9, m= 3 }
    (G:     -1.1; H:     -5.1; Gt:   -0.3; Ht:    0.4), { n= 9, m= 4 }
    (G:    -13.3; H:     -6.2; Gt:    0.0; Ht:    0.1), { n= 9, m= 5 }
    (G:      1.1; H:      7.8; Gt:    0.3; Ht:    0.0), { n= 9, m= 6 }
    (G:      8.9; H:      0.4; Gt:    0.0; Ht:   -0.2), { n= 9, m= 7 }
    (G:     -9.3; H:     -1.5; Gt:    0.0; Ht:    0.5), { n= 9, m= 8 }
    (G:    -11.9; H:      9.7; Gt:   -0.4; Ht:    0.2), { n= 9, m= 9 }
    (G:     -1.9; H:      0.0; Gt:    0.0; Ht:    0.0), { n=10, m= 0 }
    (G:     -6.2; H:      3.4; Gt:    0.0; Ht:    0.0), { n=10, m= 1 }
    (G:     -0.1; H:     -0.2; Gt:    0.0; Ht:    0.1), { n=10, m= 2 }
    (G:      1.7; H:      3.5; Gt:    0.2; Ht:   -0.3), { n=10, m= 3 }
    (G:     -0.9; H:      4.8; Gt:   -0.1; Ht:    0.1), { n=10, m= 4 }
    (G:      0.6; H:     -8.6; Gt:   -0.2; Ht:   -0.2), { n=10, m= 5 }
    (G:     -0.9; H:     -0.1; Gt:    0.0; Ht:    0.1), { n=10, m= 6 }
    (G:      1.9; H:     -4.2; Gt:   -0.1; Ht:    0.0), { n=10, m= 7 }
    (G:      1.4; H:     -3.4; Gt:   -0.2; Ht:   -0.1), { n=10, m= 8 }
    (G:     -2.4; H:     -0.1; Gt:   -0.1; Ht:    0.2), { n=10, m= 9 }
    (G:     -3.9; H:     -8.8; Gt:    0.0; Ht:    0.0), { n=10, m=10 }
    (G:      3.0; H:      0.0; Gt:    0.0; Ht:    0.0), { n=11, m= 0 }
    (G:     -1.4; H:      0.0; Gt:   -0.1; Ht:    0.0), { n=11, m= 1 }
    (G:     -2.5; H:      2.6; Gt:    0.0; Ht:    0.1), { n=11, m= 2 }
    (G:      2.4; H:     -0.5; Gt:    0.0; Ht:    0.0), { n=11, m= 3 }
    (G:     -0.9; H:     -0.4; Gt:    0.0; Ht:    0.2), { n=11, m= 4 }
    (G:      0.3; H:      0.6; Gt:   -0.1; Ht:    0.0), { n=11, m= 5 }
    (G:     -0.7; H:     -0.2; Gt:    0.0; Ht:    0.0), { n=11, m= 6 }
    (G:     -0.1; H:     -1.7; Gt:    0.0; Ht:    0.1), { n=11, m= 7 }
    (G:      1.4; H:     -1.6; Gt:   -0.1; Ht:    0.0), { n=11, m= 8 }
    (G:     -0.6; H:     -3.0; Gt:   -0.1; Ht:   -0.1), { n=11, m= 9 }
    (G:      0.2; H:     -2.0; Gt:   -0.1; Ht:    0.0), { n=11, m=10 }
    (G:      3.1; H:     -2.6; Gt:   -0.1; Ht:    0.0), { n=11, m=11 }
    (G:     -2.0; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m= 0 }
    (G:     -0.1; H:     -1.2; Gt:    0.0; Ht:    0.0), { n=12, m= 1 }
    (G:      0.5; H:      0.5; Gt:    0.0; Ht:    0.0), { n=12, m= 2 }
    (G:      1.3; H:      1.3; Gt:    0.0; Ht:   -0.1), { n=12, m= 3 }
    (G:     -1.2; H:     -1.8; Gt:    0.0; Ht:    0.1), { n=12, m= 4 }
    (G:      0.7; H:      0.1; Gt:    0.0; Ht:    0.0), { n=12, m= 5 }
    (G:      0.3; H:      0.7; Gt:    0.0; Ht:    0.0), { n=12, m= 6 }
    (G:      0.5; H:     -0.1; Gt:    0.0; Ht:    0.0), { n=12, m= 7 }
    (G:     -0.2; H:      0.6; Gt:    0.0; Ht:    0.1), { n=12, m= 8 }
    (G:     -0.5; H:      0.2; Gt:    0.0; Ht:    0.0), { n=12, m= 9 }
    (G:      0.1; H:     -0.9; Gt:    0.0; Ht:    0.0), { n=12, m=10 }
    (G:     -1.1; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m=11 }
    (G:     -0.3; H:      0.5; Gt:   -0.1; Ht:   -0.1)  { n=12, m=12 }
  );

  { Official NOAA/BGS World Magnetic Model 2025 (epoch 2025.0, valid 2025-2030) }
  Wmm2025Coeffs: TWmmCoeffTable = (
    (G: -29351.8; H:      0.0; Gt:   12.0; Ht:    0.0), { n= 1, m= 0 }
    (G:  -1410.8; H:   4545.4; Gt:    9.7; Ht:  -21.5), { n= 1, m= 1 }
    (G:  -2556.6; H:      0.0; Gt:  -11.6; Ht:    0.0), { n= 2, m= 0 }
    (G:   2951.1; H:  -3133.6; Gt:   -5.2; Ht:  -27.7), { n= 2, m= 1 }
    (G:   1649.3; H:   -815.1; Gt:   -8.0; Ht:  -12.1), { n= 2, m= 2 }
    (G:   1361.0; H:      0.0; Gt:   -1.3; Ht:    0.0), { n= 3, m= 0 }
    (G:  -2404.1; H:    -56.6; Gt:   -4.2; Ht:    4.0), { n= 3, m= 1 }
    (G:   1243.8; H:    237.5; Gt:    0.4; Ht:   -0.3), { n= 3, m= 2 }
    (G:    453.6; H:   -549.5; Gt:  -15.6; Ht:   -4.1), { n= 3, m= 3 }
    (G:    895.0; H:      0.0; Gt:   -1.6; Ht:    0.0), { n= 4, m= 0 }
    (G:    799.5; H:    278.6; Gt:   -2.4; Ht:   -1.1), { n= 4, m= 1 }
    (G:     55.7; H:   -133.9; Gt:   -6.0; Ht:    4.1), { n= 4, m= 2 }
    (G:   -281.1; H:    212.0; Gt:    5.6; Ht:    1.6), { n= 4, m= 3 }
    (G:     12.1; H:   -375.6; Gt:   -7.0; Ht:   -4.4), { n= 4, m= 4 }
    (G:   -233.2; H:      0.0; Gt:    0.6; Ht:    0.0), { n= 5, m= 0 }
    (G:    368.9; H:     45.4; Gt:    1.4; Ht:   -0.5), { n= 5, m= 1 }
    (G:    187.2; H:    220.2; Gt:    0.0; Ht:    2.2), { n= 5, m= 2 }
    (G:   -138.7; H:   -122.9; Gt:    0.6; Ht:    0.4), { n= 5, m= 3 }
    (G:   -142.0; H:     43.0; Gt:    2.2; Ht:    1.7), { n= 5, m= 4 }
    (G:     20.9; H:    106.1; Gt:    0.9; Ht:    1.9), { n= 5, m= 5 }
    (G:     64.4; H:      0.0; Gt:   -0.2; Ht:    0.0), { n= 6, m= 0 }
    (G:     63.8; H:    -18.4; Gt:   -0.4; Ht:    0.3), { n= 6, m= 1 }
    (G:     76.9; H:     16.8; Gt:    0.9; Ht:   -1.6), { n= 6, m= 2 }
    (G:   -115.7; H:     48.8; Gt:    1.2; Ht:   -0.4), { n= 6, m= 3 }
    (G:    -40.9; H:    -59.8; Gt:   -0.9; Ht:    0.9), { n= 6, m= 4 }
    (G:     14.9; H:     10.9; Gt:    0.3; Ht:    0.7), { n= 6, m= 5 }
    (G:    -60.7; H:     72.7; Gt:    0.9; Ht:    0.9), { n= 6, m= 6 }
    (G:     79.5; H:      0.0; Gt:    0.0; Ht:    0.0), { n= 7, m= 0 }
    (G:    -77.0; H:    -48.9; Gt:   -0.1; Ht:    0.6), { n= 7, m= 1 }
    (G:     -8.8; H:    -14.4; Gt:   -0.1; Ht:    0.5), { n= 7, m= 2 }
    (G:     59.3; H:     -1.0; Gt:    0.5; Ht:   -0.8), { n= 7, m= 3 }
    (G:     15.8; H:     23.4; Gt:   -0.1; Ht:    0.0), { n= 7, m= 4 }
    (G:      2.5; H:     -7.4; Gt:   -0.8; Ht:   -1.0), { n= 7, m= 5 }
    (G:    -11.1; H:    -25.1; Gt:   -0.8; Ht:    0.6), { n= 7, m= 6 }
    (G:     14.2; H:     -2.3; Gt:    0.8; Ht:   -0.2), { n= 7, m= 7 }
    (G:     23.2; H:      0.0; Gt:   -0.1; Ht:    0.0), { n= 8, m= 0 }
    (G:     10.8; H:      7.1; Gt:    0.2; Ht:   -0.2), { n= 8, m= 1 }
    (G:    -17.5; H:    -12.6; Gt:    0.0; Ht:    0.5), { n= 8, m= 2 }
    (G:      2.0; H:     11.4; Gt:    0.5; Ht:   -0.4), { n= 8, m= 3 }
    (G:    -21.7; H:     -9.7; Gt:   -0.1; Ht:    0.4), { n= 8, m= 4 }
    (G:     16.9; H:     12.7; Gt:    0.3; Ht:   -0.5), { n= 8, m= 5 }
    (G:     15.0; H:      0.7; Gt:    0.2; Ht:   -0.6), { n= 8, m= 6 }
    (G:    -16.8; H:     -5.2; Gt:    0.0; Ht:    0.3), { n= 8, m= 7 }
    (G:      0.9; H:      3.9; Gt:    0.2; Ht:    0.2), { n= 8, m= 8 }
    (G:      4.6; H:      0.0; Gt:    0.0; Ht:    0.0), { n= 9, m= 0 }
    (G:      7.8; H:    -24.8; Gt:   -0.1; Ht:   -0.3), { n= 9, m= 1 }
    (G:      3.0; H:     12.2; Gt:    0.1; Ht:    0.3), { n= 9, m= 2 }
    (G:     -0.2; H:      8.3; Gt:    0.3; Ht:   -0.3), { n= 9, m= 3 }
    (G:     -2.5; H:     -3.3; Gt:   -0.3; Ht:    0.3), { n= 9, m= 4 }
    (G:    -13.1; H:     -5.2; Gt:    0.0; Ht:    0.2), { n= 9, m= 5 }
    (G:      2.4; H:      7.2; Gt:    0.3; Ht:   -0.1), { n= 9, m= 6 }
    (G:      8.6; H:     -0.6; Gt:   -0.1; Ht:   -0.2), { n= 9, m= 7 }
    (G:     -8.7; H:      0.8; Gt:    0.1; Ht:    0.4), { n= 9, m= 8 }
    (G:    -12.9; H:     10.0; Gt:   -0.1; Ht:    0.1), { n= 9, m= 9 }
    (G:     -1.3; H:      0.0; Gt:    0.1; Ht:    0.0), { n=10, m= 0 }
    (G:     -6.4; H:      3.3; Gt:    0.0; Ht:    0.0), { n=10, m= 1 }
    (G:      0.2; H:      0.0; Gt:    0.1; Ht:    0.0), { n=10, m= 2 }
    (G:      2.0; H:      2.4; Gt:    0.1; Ht:   -0.2), { n=10, m= 3 }
    (G:     -1.0; H:      5.3; Gt:    0.0; Ht:    0.1), { n=10, m= 4 }
    (G:     -0.6; H:     -9.1; Gt:   -0.3; Ht:   -0.1), { n=10, m= 5 }
    (G:     -0.9; H:      0.4; Gt:    0.0; Ht:    0.1), { n=10, m= 6 }
    (G:      1.5; H:     -4.2; Gt:   -0.1; Ht:    0.0), { n=10, m= 7 }
    (G:      0.9; H:     -3.8; Gt:   -0.1; Ht:   -0.1), { n=10, m= 8 }
    (G:     -2.7; H:      0.9; Gt:    0.0; Ht:    0.2), { n=10, m= 9 }
    (G:     -3.9; H:     -9.1; Gt:    0.0; Ht:    0.0), { n=10, m=10 }
    (G:      2.9; H:      0.0; Gt:    0.0; Ht:    0.0), { n=11, m= 0 }
    (G:     -1.5; H:      0.0; Gt:    0.0; Ht:    0.0), { n=11, m= 1 }
    (G:     -2.5; H:      2.9; Gt:    0.0; Ht:    0.1), { n=11, m= 2 }
    (G:      2.4; H:     -0.6; Gt:    0.0; Ht:    0.0), { n=11, m= 3 }
    (G:     -0.6; H:      0.2; Gt:    0.0; Ht:    0.1), { n=11, m= 4 }
    (G:     -0.1; H:      0.5; Gt:   -0.1; Ht:    0.0), { n=11, m= 5 }
    (G:     -0.6; H:     -0.3; Gt:    0.0; Ht:    0.0), { n=11, m= 6 }
    (G:     -0.1; H:     -1.2; Gt:    0.0; Ht:    0.1), { n=11, m= 7 }
    (G:      1.1; H:     -1.7; Gt:   -0.1; Ht:    0.0), { n=11, m= 8 }
    (G:     -1.0; H:     -2.9; Gt:   -0.1; Ht:    0.0), { n=11, m= 9 }
    (G:     -0.2; H:     -1.8; Gt:   -0.1; Ht:    0.0), { n=11, m=10 }
    (G:      2.6; H:     -2.3; Gt:   -0.1; Ht:    0.0), { n=11, m=11 }
    (G:     -2.0; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m= 0 }
    (G:     -0.2; H:     -1.3; Gt:    0.0; Ht:    0.0), { n=12, m= 1 }
    (G:      0.3; H:      0.7; Gt:    0.0; Ht:    0.0), { n=12, m= 2 }
    (G:      1.2; H:      1.0; Gt:    0.0; Ht:   -0.1), { n=12, m= 3 }
    (G:     -1.3; H:     -1.4; Gt:    0.0; Ht:    0.1), { n=12, m= 4 }
    (G:      0.6; H:      0.0; Gt:    0.0; Ht:    0.0), { n=12, m= 5 }
    (G:      0.6; H:      0.6; Gt:    0.1; Ht:    0.0), { n=12, m= 6 }
    (G:      0.5; H:     -0.1; Gt:    0.0; Ht:    0.0), { n=12, m= 7 }
    (G:     -0.1; H:      0.8; Gt:    0.0; Ht:    0.0), { n=12, m= 8 }
    (G:     -0.4; H:      0.1; Gt:    0.0; Ht:    0.0), { n=12, m= 9 }
    (G:     -0.2; H:     -1.0; Gt:   -0.1; Ht:    0.0), { n=12, m=10 }
    (G:     -1.3; H:      0.1; Gt:    0.0; Ht:    0.0), { n=12, m=11 }
    (G:     -0.7; H:      0.2; Gt:   -0.1; Ht:   -0.1)  { n=12, m=12 }
  );

function WmmIsLeap(const Y: Integer): Boolean; inline;
begin
  Result := ((Y mod 4 = 0) and (Y mod 100 <> 0)) or (Y mod 400 = 0);
end;

function WmmNormalizeYear(const Year: Integer): Integer; inline;
begin
  if (Year >= 0) and (Year <= 99) then
  begin
    if Year < 50 then Result := 2000 + Year
    else Result := 1900 + Year;
  end
  else
    Result := Year;
end;

function WmmDaysInMonth(const Y, M: Integer): Integer;
const
  Dim: array[1..12] of Integer = (31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31);
begin
  if (M < 1) or (M > 12) then
    Result := 0
  else if (M = 2) and WmmIsLeap(Y) then
    Result := 29
  else
    Result := Dim[M];
end;

class function TE6B.YmdToJulianDay(const Year, Month, Day: Integer): LongWord;
var
  Y, MaxD: Integer;
  A, JD: LongInt;
begin
  Y := WmmNormalizeYear(Year);
  if (Y < 1900) or (Y > 2199) or (Month < 1) or (Month > 12) then
  begin
    Result := 0;
    Exit;
  end;
  MaxD := WmmDaysInMonth(Y, Month);
  if (Day < 1) or (Day > MaxD) then
  begin
    Result := 0;
    Exit;
  end;

  A  := (Month - 14) div 12;
  JD := (1461 * (Y + 4800 + A)) div 4
      + (367 * (Month - 2 - (12 * A))) div 12
      - (3 * ((Y + 4900 + A) div 100)) div 4
      + Day - 32075;
  if JD > 0 then Result := LongWord(JD) else Result := 0;
end;

procedure WmmJulianDayToYmd(const JD: LongWord; out Y, M, D: Integer);
var
  L, N, I, J: LongInt;
begin
  L := LongInt(JD) + 68569;
  N := (4 * L) div 146097;
  L := L - ((146097 * N + 3) div 4);
  I := (4000 * (L + 1)) div 1461001;
  L := L - ((1461 * I) div 4) + 31;
  J := (80 * L) div 2447;
  D := Integer(L - ((2447 * J) div 80));
  L := J div 11;
  M := Integer(J + 2 - (12 * L));
  Y := Integer(100 * (N - 49) + I + L);
end;

procedure InitMagVarResult(out R: TE6BMagVarResult);
var
  I: Integer;
begin
  R.MagVarRad    := E6B_INVALID_ANGLE;
  R.MagDipRad    := 0.0;
  for I := 0 to 5 do R.Field[I] := 0.0;
  R.HorizontalNt := 0.0;
  R.TotalNt      := 0.0;
  R.DecimalYear  := 0.0;
  R.ModelUsed    := wmmAuto;
end;

class function TE6B.CalcMagVar(const LatDeg, LonDeg, AltM, DecimalYear: Double;
  const Model: TE6BWmmModel; out MagResult: TE6BMagVarResult): Boolean;
const
  AKm  = 6378.137;
  BKm  = 6356.7523142;
  R0Km = 6371.2;
  NMax = 12;
var
  Coeffs: PWmmCoeffTable;
  UsedModel: TE6BWmmModel;
  Epoch, YearFrac, LatRad, LonRad, HKm: Double;
  SinLat, CosLat, A2, B2, SR, Theta, R, C, S, InvS: Double;
  P, DP: array[0..12, 0..12] of Double;
  SM, CM: array[0..12] of Double;
  BR, BTheta, BPhi, Fn0, Fn, RDiag, MM, R0, R1, TwoNM1: Double;
  C1N, C2N, C3N, G, H, Tmp, Psi, SinPsi, CosPsi, X, Y, Z, Horiz, Tot, DeclEast: Double;
  N, M, NStart, RowBase: Integer;
begin
  InitMagVarResult(MagResult);
  if (not IsFiniteDbl(LatDeg)) or (LatDeg < -90.0) or (LatDeg > 90.0) or
     (not IsFiniteDbl(LonDeg)) or (LonDeg < -180.0) or (LonDeg > 360.0) or
     (not IsFiniteDbl(AltM))   or (AltM < -10000.0) or (AltM > 1000000.0) or
     (not IsFiniteDbl(DecimalYear)) or (DecimalYear < 1900.0) or (DecimalYear > 2200.0) then
  begin
    Result := False;
    Exit;
  end;

  case Model of
    wmmAuto:
      begin
        if DecimalYear >= 2025.0 then UsedModel := wmm2025
        else if DecimalYear >= 2012.5 then UsedModel := wmm2020
        else UsedModel := wmm2005;
      end;
    wmm2005, wmm2020, wmm2025:
      UsedModel := Model;
  else
    begin
      Result := False;
      Exit;
    end;
  end;

  if UsedModel = wmm2025 then
  begin
    Coeffs := @Wmm2025Coeffs;
    Epoch  := 2025.0;
  end
  else if UsedModel = wmm2020 then
  begin
    Coeffs := @Wmm2020Coeffs;
    Epoch  := 2020.0;
  end
  else
  begin
    Coeffs := @Wmm2005Coeffs;
    Epoch  := 2005.0;
  end;

  LatRad   := LatDeg * E6B_RADIANS;
  LonRad   := LonDeg * E6B_RADIANS;
  HKm      := AltM * 0.001;
  YearFrac := DecimalYear - Epoch;

  SinLat := Sin(LatRad);
  CosLat := Cos(LatRad);
  A2     := AKm * AKm;
  B2     := BKm * BKm;

  SR    := Sqrt((A2 * CosLat * CosLat) + (B2 * SinLat * SinLat));
  Theta := ArcTan2(CosLat * ((HKm * SR) + A2),
                   SinLat * ((HKm * SR) + B2));
  R     := Sqrt((HKm * HKm) + (2.0 * HKm * SR) +
                (((A2 * A2) - (((A2 * A2) - (B2 * B2)) * SinLat * SinLat)) /
                 (A2 - ((A2 - B2) * SinLat * SinLat))));

  C := Cos(Theta);
  S := Sin(Theta);
  if Abs(S) < 1.0e-10 then
  begin
    if S < 0.0 then S := -1.0e-10 else S := 1.0e-10;
  end;
  InvS := 1.0 / S;

  for N := 0 to NMax do
    for M := 0 to NMax do
    begin
      P[N, M]  := 0.0;
      DP[N, M] := 0.0;
    end;

  P[0, 0]  := 1.0;
  P[1, 0]  := C;
  P[1, 1]  := S;
  DP[0, 0] := 0.0;
  DP[1, 0] := -S;
  DP[1, 1] := C;

  for N := 2 to NMax do
  begin
    RDiag    := Sqrt(((2.0 * Double(N)) - 1.0) / (2.0 * Double(N)));
    P[N, N]  := P[N - 1, N - 1] * S * RDiag;
    DP[N, N] := ((DP[N - 1, N - 1] * S) + (P[N - 1, N - 1] * C)) * RDiag;
  end;

  for M := 0 to NMax do
  begin
    MM := Double(M * M);
    if M + 1 > 2 then NStart := M + 1 else NStart := 2;
    for N := NStart to NMax do
    begin
      R0     := Sqrt(Double((N - 1) * (N - 1)) - MM);
      R1     := 1.0 / Sqrt(Double(N * N) - MM);
      TwoNM1 := (2.0 * Double(N)) - 1.0;

      P[N, M]  := ((P[N - 1, M] * C * TwoNM1) - (P[N - 2, M] * R0)) * R1;
      DP[N, M] := ((((DP[N - 1, M] * C) - (P[N - 1, M] * S)) * TwoNM1) -
                   (DP[N - 2, M] * R0)) * R1;
    end;
  end;

  SM[0] := 0.0;
  CM[0] := 1.0;
  SM[1] := Sin(LonRad);
  CM[1] := Cos(LonRad);
  for M := 2 to NMax do
  begin
    SM[M] := (SM[M - 1] * CM[1]) + (CM[M - 1] * SM[1]);
    CM[M] := (CM[M - 1] * CM[1]) - (SM[M - 1] * SM[1]);
  end;

  BR     := 0.0;
  BTheta := 0.0;
  BPhi   := 0.0;
  Fn0    := R0Km / R;
  Fn     := Fn0 * Fn0;

  for N := 1 to NMax do
  begin
    C1N     := 0.0;
    C2N     := 0.0;
    C3N     := 0.0;
    RowBase := ((N * (N + 1)) div 2) - 1;
    for M := 0 to N do
    begin
      G   := Coeffs^[RowBase + M].G + (YearFrac * Coeffs^[RowBase + M].Gt);
      H   := Coeffs^[RowBase + M].H + (YearFrac * Coeffs^[RowBase + M].Ht);
      Tmp := (G * CM[M]) + (H * SM[M]);

      C1N := C1N + (Tmp * P[N, M]);
      C2N := C2N + (Tmp * DP[N, M]);
      C3N := C3N + (Double(M) * ((G * SM[M]) - (H * CM[M])) * P[N, M]);
    end;
    Fn     := Fn * Fn0;
    BR     := BR     + (Double(N + 1) * C1N * Fn);
    BTheta := BTheta - (C2N * Fn);
    BPhi   := BPhi   + (C3N * Fn * InvS);
  end;

  Psi    := Theta - (E6B_HALF_PI - LatRad);
  SinPsi := Sin(Psi);
  CosPsi := Cos(Psi);

  X := (-BTheta * CosPsi) - (BR * SinPsi);
  Y := BPhi;
  Z := (BTheta * SinPsi) - (BR * CosPsi);

  Horiz := Sqrt((X * X) + (Y * Y));
  Tot   := Sqrt((Horiz * Horiz) + (Z * Z));

  if (X <> 0.0) or (Y <> 0.0) then DeclEast := ArcTan2(Y, X)
  else DeclEast := 0.0;

  MagResult.MagVarRad := -DeclEast;
  if (Horiz <> 0.0) or (Z <> 0.0) then
    MagResult.MagDipRad := ArcTan2(Z, Horiz)
  else
    MagResult.MagDipRad := 0.0;

  MagResult.Field[0]     := BR;
  MagResult.Field[1]     := BTheta;
  MagResult.Field[2]     := BPhi;
  MagResult.Field[3]     := X;
  MagResult.Field[4]     := Y;
  MagResult.Field[5]     := Z;
  MagResult.HorizontalNt := Horiz;
  MagResult.TotalNt      := Tot;
  MagResult.DecimalYear  := DecimalYear;
  MagResult.ModelUsed    := UsedModel;
  Result                 := True;
end;

class function TE6B.CalcMagVarYmd(const LatDeg, LonDeg, AltM: Double;
  const Year, Month, Day: Integer; const Model: TE6BWmmModel;
  out MagResult: TE6BMagVarResult): Boolean;
var
  Y, MaxD, M, Doy: Integer;
  DaysInYear, DecYear: Double;
begin
  InitMagVarResult(MagResult);
  Y := WmmNormalizeYear(Year);
  if (Y < 1900) or (Y > 2199) or (Month < 1) or (Month > 12) then
  begin
    Result := False;
    Exit;
  end;
  MaxD := WmmDaysInMonth(Y, Month);
  if (Day < 1) or (Day > MaxD) then
  begin
    Result := False;
    Exit;
  end;

  Doy := 0;
  for M := 1 to Month - 1 do
    Doy := Doy + WmmDaysInMonth(Y, M);
  Doy := Doy + (Day - 1);
  if WmmIsLeap(Y) then DaysInYear := 366.0 else DaysInYear := 365.0;
  DecYear := Double(Y) + (Double(Doy) / DaysInYear);

  Result := CalcMagVar(LatDeg, LonDeg, AltM, DecYear, Model, MagResult);
end;

class function TE6B.CalcMagVarJd(const LatDeg, LonDeg, AltM: Double;
  const JulianDay: LongWord; const Model: TE6BWmmModel;
  out MagResult: TE6BMagVarResult): Boolean;
var
  Y, M, D: Integer;
begin
  InitMagVarResult(MagResult);
  if (JulianDay < 2415021) or (JulianDay > 2524593) then
  begin
    Result := False;
    Exit;
  end;
  WmmJulianDayToYmd(JulianDay, Y, M, D);
  Result := CalcMagVarYmd(LatDeg, LonDeg, AltM, Y, M, D, Model, MagResult);
end;

class function TE6B.GetMagVar(const LatDeg, LonDeg, AltM: Double;
  const Year, Month, Day: Integer; const Model: TE6BWmmModel): Double;
var
  Res: TE6BMagVarResult;
begin
  if not CalcMagVarYmd(LatDeg, LonDeg, AltM, Year, Month, Day, Model, Res) then
  begin
    Result := E6B_INVALID_ANGLE;
    Exit;
  end;
  Result := Res.MagVarRad;
end;

class function TE6B.GetMagVarNow(const LatDeg, LonDeg, AltM: Double;
  const Model: TE6BWmmModel): Double;
var
  UtcNow: TDateTime;
  Y, M, D: Word;
begin
  {$IFDEF FPC}
  UtcNow := LocalTimeToUniversal(Now);
  {$ELSE}
  UtcNow := TTimeZone.Local.ToUniversalTime(Now);
  {$ENDIF}
  DecodeDate(UtcNow, Y, M, D);
  Result := GetMagVar(LatDeg, LonDeg, AltM, Integer(Y), Integer(M), Integer(D), Model);
end;

end.
