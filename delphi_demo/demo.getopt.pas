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
 * Native Delphi & Free Pascal (OBJFPC / DELPHI) equivalent of libdglib's
 * dg_getopt (dggetopt.h / dggetopt.c) command-line parser — zero DLL required.
 *
 * Features:
 *  - Aligns Pascal ParamCount / ParamStr directly to the C argc / argv
 *    convention where Argc = ParamCount + 1, Argv[0] = ParamStr(0), and
 *    Argv[1 .. ParamCount] = ParamStr(1 .. ParamCount).
 *  - Procedural records (TDgOption, TDgGetOptState) with record helpers
 *    (TDgOptionHelper, TDgGetOptStateHelper), paired with class methods and
 *    class vars on TDgGetOpt for clean structured procedural Pascal.
 *  - Full GNU/dg_getopt parity:
 *      * Global (ParamCount/ParamStr) and reentrant (GetOptR / GetOptLongR /
 *        GetOptLongOnlyR) parsing modes.
 *      * Enriched TDgOption descriptors with Desc text and auto-aligned help
 *        formatters / printers (stdout, TextFile, TStream UTF-8, TStrings).
 *      * Unified Flag handling: when Flag <> nil, both --name and its paired
 *        short option -val set Flag^ and return 1 (or 0 when Val = 0).
 *      * Short-option consistency check against OptString.
 *      * O(N) time, O(1) extra space GCC-style Argv permutation so non-option
 *        operands slide to Argv[OptInd .. Argc - 1] preserving relative order.
 *      * Concatenated short clusters (-stf file), optional arguments (d::),
 *        silent mode (leading ':'), '--' terminator, unambiguous long-option
 *        prefix abbreviations, and single-dash GetOptLongOnly.
 *}
unit demo.getopt;

{$IFDEF FPC}
  {$MODE OBJFPC}{$H+}
  {$MODESWITCH ADVANCEDRECORDS}
  {$MODESWITCH TYPEHELPERS}
{$ENDIF}
{$POINTERMATH OFF}

interface

uses
{$IFDEF FPC}
  SysUtils, Classes;
{$ELSE}
  System.SysUtils, System.Classes;
{$ENDIF}

const
  { Option argument requirement constants (1:1 parity with dggetopt.h) }
  DG_NO_ARGUMENT       = 0;
  DG_REQUIRED_ARGUMENT = 1;
  DG_OPTIONAL_ARGUMENT = 2;

type
  TDgStringArray = array of string;

  PDgOption = ^TDgOption;

  {**
   * Long-option descriptor with built-in help text (equivalent to C dgoption).
   *
   * Behavior of Flag and Val:
   *  - Flag = nil: matching --Name or -Val returns Val.
   *  - Flag <> nil and Val = 0: long-only boolean flag; sets Flag^ := 1 and returns 0.
   *  - Flag <> nil and Val <> 0: matching --Name or -Val sets Flag^ (to 1 for
   *    printable ASCII short-option chars, or to Val for non-printable values
   *    such as 256+) and returns 1.
   *  - If Val is a printable ASCII short-option char ($21..$7E, excluding ':'
   *    and '?'), it must also appear in OptString; otherwise '?' is returned.
   *}
  TDgOption = record
    Name: string;
    HasArg: Integer;
    Flag: PInteger;
    Val: Integer;
    Desc: string;

    class function Create(const AName: string; AHasArg: Integer;
      AFlag: PInteger; AVal: Integer; const ADesc: string = ''): TDgOption;
      overload; static;
    class function Create(const AName: string; AHasArg: Integer;
      AShortOpt: Char; const ADesc: string = ''): TDgOption;
      overload; static;
    class function FlagOpt(const AName: string; AFlag: PInteger;
      AShortOpt: Char; const ADesc: string = ''): TDgOption; static;
    class function LongFlagOpt(const AName: string; AFlag: PInteger;
      const ADesc: string = ''): TDgOption; static;
    class function Sentinel: TDgOption; static;
  end;

  {**
   * Record helper extending TDgOption with inspection and help-layout routines.
   *}
  TDgOptionHelper = record helper for TDgOption
    function IsSentinel: Boolean; inline;
    function HasShortOpt: Boolean; inline;
    function ShortChar: Char; inline;
    function LeftColumnWidth: Integer;
    function FormatLeftColumn: string;
  end;

  PDgGetOptState = ^TDgGetOptState;

  {**
   * Reentrant parser state (equivalent to C dg_getopt_data) holding the
   * permutable Argv vector aligned with C argc = ParamCount + 1.
   *}
  TDgGetOptState = record
    OptArg: string;
    HasOptArg: Boolean;
    OptInd: Integer;
    OptErr: Integer;
    OptOpt: Integer;
    Argc: Integer;
    Argv: TDgStringArray;
    { Internal parser cursors (do not modify directly) }
    Initialized: Boolean;
    NextCharPos: Integer; { 1-based char index inside Argv[OptInd]; 0 = none }
    FirstNonOpt: Integer;
    LastNonOpt: Integer;

    class function Create: TDgGetOptState; overload; static;
    class function Create(const AArgs: array of string;
      AIncludeProgName: Boolean = True): TDgGetOptState; overload; static;
    procedure Init;
    procedure InitFrom(const AArgs: array of string;
      AIncludeProgName: Boolean = True);
    procedure Reset;
  end;

  {**
   * Record helper extending TDgGetOptState with ergonomic operand accessors.
   *}
  TDgGetOptStateHelper = record helper for TDgGetOptState
    function ProgName: string;
    function HasMore: Boolean; inline;
    function NonOptCount: Integer; inline;
    function NonOpt(AIndex: Integer): string;
    function NonOpts: TDgStringArray;
  end;

  {**
   * Procedural class implementing the full dg_getopt API using class vars,
   * class functions, and class procedures (matching TE6B / TConverter style).
   *}
  TDgGetOpt = class
  private
    class var FState: TDgGetOptState;

    class function IsShortOptChar(AVal: Integer): Boolean; inline;
    class function IsNonOpt(const AArg: string): Boolean; inline;
    class procedure ReverseArgv(var AArgv: TDgStringArray;
      ALeft, ARight: Integer);
    class procedure Exchange(var AState: TDgGetOptState);
    class function FindShortOpt(const AOptString: string; ACh: Integer;
      AOutHasArg: PInteger): Boolean;
    class function FindLongByVal(const ALongOpts: array of TDgOption;
      AVal: Integer): Integer;
    class procedure EmitError(const AMsg: string);
    class function ParseInternal(var AState: TDgGetOptState;
      const AOptString: string; const ALongOpts: array of TDgOption;
      AHasLongOpts: Boolean; ALongIndex: PInteger;
      ALongOnly: Boolean): Integer;
    class procedure EnsureGlobalInit; inline;
  public
    { --- Argv construction & state initialization --- }
    class function BuildArgvFromParams: TDgStringArray;

    class function GlobalState: PDgGetOptState;
    class procedure Init; overload;
    class procedure Init(var AState: TDgGetOptState); overload;
    class procedure InitFrom(const AArgs: array of string;
      AIncludeProgName: Boolean = True); overload;
    class procedure InitFrom(var AState: TDgGetOptState;
      const AArgs: array of string;
      AIncludeProgName: Boolean = True); overload;

    { --- Global state property-like accessors (optarg/optind/opterr/optopt) --- }
    class function OptArg: string; inline;
    class function HasOptArg: Boolean; inline;
    class function OptInd: Integer; inline;
    class procedure SetOptInd(AValue: Integer); inline;
    class function OptErr: Integer; inline;
    class procedure SetOptErr(AValue: Integer); inline;
    class function OptOpt: Integer; inline;
    class function Argc: Integer; inline;
    class function Argv(AIndex: Integer): string;
    class function NonOptCount: Integer; inline;
    class function NonOpt(AIndex: Integer): string;
    class function NonOpts: TDgStringArray;

    { --- Global API (automatically aligned to ParamCount / ParamStr) --- }
    class function GetOpt(const AOptString: string): Integer;
    class function GetOptLong(const AOptString: string;
      const ALongOpts: array of TDgOption;
      ALongIndex: PInteger = nil): Integer;
    class function GetOptLongOnly(const AOptString: string;
      const ALongOpts: array of TDgOption;
      ALongIndex: PInteger = nil): Integer;

    { --- Reentrant API (thread-safe, caller-owned TDgGetOptState) --- }
    class function GetOptR(var AState: TDgGetOptState;
      const AOptString: string): Integer;
    class function GetOptLongR(var AState: TDgGetOptState;
      const AOptString: string; const ALongOpts: array of TDgOption;
      ALongIndex: PInteger = nil): Integer;
    class function GetOptLongOnlyR(var AState: TDgGetOptState;
      const AOptString: string; const ALongOpts: array of TDgOption;
      ALongIndex: PInteger = nil): Integer;

    { --- Auto-generated help formatting & printing --- }
    class function FormatHelp(const AProgName, AUsageSuffix: string;
      const ALongOpts: array of TDgOption): string;
    class procedure PrintHelp(const AProgName, AUsageSuffix: string;
      const ALongOpts: array of TDgOption); overload;
    class procedure PrintHelp(var ATextFile: TextFile;
      const AProgName, AUsageSuffix: string;
      const ALongOpts: array of TDgOption); overload;
    class procedure PrintHelp(AStream: TStream;
      const AProgName, AUsageSuffix: string;
      const ALongOpts: array of TDgOption); overload;
    class procedure PrintHelp(AStrings: TStrings;
      const AProgName, AUsageSuffix: string;
      const ALongOpts: array of TDgOption); overload;
  end;

implementation

{ ============================================================================
  TDgOption (procedural record) & TDgOptionHelper
  ============================================================================ }

class function TDgOption.Create(const AName: string; AHasArg: Integer;
  AFlag: PInteger; AVal: Integer; const ADesc: string): TDgOption;
begin
  Result.Name   := AName;
  Result.HasArg := AHasArg;
  Result.Flag   := AFlag;
  Result.Val    := AVal;
  Result.Desc   := ADesc;
end;

class function TDgOption.Create(const AName: string; AHasArg: Integer;
  AShortOpt: Char; const ADesc: string): TDgOption;
begin
  Result.Name   := AName;
  Result.HasArg := AHasArg;
  Result.Flag   := nil;
  Result.Val    := Ord(AShortOpt);
  Result.Desc   := ADesc;
end;

class function TDgOption.FlagOpt(const AName: string; AFlag: PInteger;
  AShortOpt: Char; const ADesc: string): TDgOption;
begin
  Result.Name   := AName;
  Result.HasArg := DG_NO_ARGUMENT;
  Result.Flag   := AFlag;
  Result.Val    := Ord(AShortOpt);
  Result.Desc   := ADesc;
end;

class function TDgOption.LongFlagOpt(const AName: string; AFlag: PInteger;
  const ADesc: string): TDgOption;
begin
  Result.Name   := AName;
  Result.HasArg := DG_NO_ARGUMENT;
  Result.Flag   := AFlag;
  Result.Val    := 0;
  Result.Desc   := ADesc;
end;

class function TDgOption.Sentinel: TDgOption;
begin
  Result.Name   := '';
  Result.HasArg := 0;
  Result.Flag   := nil;
  Result.Val    := 0;
  Result.Desc   := '';
end;

function TDgOptionHelper.IsSentinel: Boolean;
begin
  Result := Name = '';
end;

function TDgOptionHelper.HasShortOpt: Boolean;
begin
  Result := (Val >= $21) and (Val <= $7E) and
            (Val <> Ord(':')) and (Val <> Ord('?'));
end;

function TDgOptionHelper.ShortChar: Char;
begin
  if HasShortOpt then
    Result := Char(Val)
  else
    Result := #0;
end;

function TDgOptionHelper.LeftColumnWidth: Integer;
begin
  { "  -x, --" or "      --" is always 8 columns }
  Result := 8 + Length(Name);
  if (HasArg = DG_REQUIRED_ARGUMENT) or (HasArg = DG_OPTIONAL_ARGUMENT) then
    Inc(Result, 6); { " <arg>" or "[=arg]" }
end;

function TDgOptionHelper.FormatLeftColumn: string;
begin
  if HasShortOpt then
    Result := '  -' + Char(Val) + ', --' + Name
  else
    Result := '      --' + Name;

  if HasArg = DG_REQUIRED_ARGUMENT then
    Result := Result + ' <arg>'
  else if HasArg = DG_OPTIONAL_ARGUMENT then
    Result := Result + '[=arg]';
end;

{ ============================================================================
  TDgGetOptState (procedural record) & TDgGetOptStateHelper
  ============================================================================ }

class function TDgGetOptState.Create: TDgGetOptState;
begin
  Result.Init;
end;

class function TDgGetOptState.Create(const AArgs: array of string;
  AIncludeProgName: Boolean): TDgGetOptState;
begin
  Result.InitFrom(AArgs, AIncludeProgName);
end;

procedure TDgGetOptState.Init;
begin
  Argv := TDgGetOpt.BuildArgvFromParams;
  Argc := Length(Argv);
  OptArg      := '';
  HasOptArg   := False;
  OptInd      := 1;
  OptErr      := 1;
  OptOpt      := 0;
  Initialized := True;
  NextCharPos := 0;
  FirstNonOpt := 1;
  LastNonOpt  := 1;
end;

procedure TDgGetOptState.InitFrom(const AArgs: array of string;
  AIncludeProgName: Boolean);
var
  I, N, Base: Integer;
begin
  N := Length(AArgs);
  if AIncludeProgName then
  begin
    if N = 0 then
    begin
      SetLength(Argv, 1);
      Argv[0] := ParamStr(0);
    end
    else
    begin
      SetLength(Argv, N);
      for I := 0 to N - 1 do
        Argv[I] := AArgs[I];
    end;
  end
  else
  begin
    Base := 1;
    SetLength(Argv, N + Base);
    Argv[0] := ParamStr(0);
    for I := 0 to N - 1 do
      Argv[Base + I] := AArgs[I];
  end;

  Argc        := Length(Argv);
  OptArg      := '';
  HasOptArg   := False;
  OptInd      := 1;
  OptErr      := 1;
  OptOpt      := 0;
  Initialized := True;
  NextCharPos := 0;
  FirstNonOpt := 1;
  LastNonOpt  := 1;
end;

procedure TDgGetOptState.Reset;
begin
  OptArg      := '';
  HasOptArg   := False;
  OptInd      := 1;
  OptOpt      := 0;
  Initialized := True;
  NextCharPos := 0;
  FirstNonOpt := 1;
  LastNonOpt  := 1;
end;

function TDgGetOptStateHelper.ProgName: string;
begin
  if (Argc > 0) and (Length(Argv) > 0) and (Argv[0] <> '') then
    Result := Argv[0]
  else
    Result := 'program';
end;

function TDgGetOptStateHelper.HasMore: Boolean;
begin
  Result := OptInd < Argc;
end;

function TDgGetOptStateHelper.NonOptCount: Integer;
begin
  if OptInd < Argc then
    Result := Argc - OptInd
  else
    Result := 0;
end;

function TDgGetOptStateHelper.NonOpt(AIndex: Integer): string;
var
  Idx: Integer;
begin
  Idx := OptInd + AIndex;
  if (AIndex >= 0) and (Idx < Argc) and (Idx < Length(Argv)) then
    Result := Argv[Idx]
  else
    Result := '';
end;

function TDgGetOptStateHelper.NonOpts: TDgStringArray;
var
  Cnt, I: Integer;
begin
  Cnt := NonOptCount;
  SetLength(Result, Cnt);
  for I := 0 to Cnt - 1 do
    Result[I] := Argv[OptInd + I];
end;

{ ============================================================================
  TDgGetOpt (procedural class with class vars & class methods)
  ============================================================================ }

class function TDgGetOpt.IsShortOptChar(AVal: Integer): Boolean;
begin
  Result := (AVal >= $21) and (AVal <= $7E) and
            (AVal <> Ord(':')) and (AVal <> Ord('?'));
end;

class function TDgGetOpt.IsNonOpt(const AArg: string): Boolean;
begin
  Result := (Length(AArg) <= 1) or (AArg[1] <> '-');
end;

class procedure TDgGetOpt.ReverseArgv(var AArgv: TDgStringArray;
  ALeft, ARight: Integer);
var
  Tmp: string;
begin
  while ALeft < ARight do
  begin
    Tmp := AArgv[ALeft];
    AArgv[ALeft] := AArgv[ARight];
    AArgv[ARight] := Tmp;
    Inc(ALeft);
    Dec(ARight);
  end;
end;

{ O(N) time, O(1) extra space in-place block rotation preserving relative order }
class procedure TDgGetOpt.Exchange(var AState: TDgGetOptState);
var
  Bottom, Middle, Top: Integer;
begin
  Bottom := AState.FirstNonOpt;
  Middle := AState.LastNonOpt;
  Top    := AState.OptInd;

  if (Bottom < Middle) and (Middle < Top) then
  begin
    ReverseArgv(AState.Argv, Bottom, Middle - 1);
    ReverseArgv(AState.Argv, Middle, Top - 1);
    ReverseArgv(AState.Argv, Bottom, Top - 1);
    Inc(AState.FirstNonOpt, Top - Middle);
    AState.LastNonOpt := Top;
  end;
end;

class function TDgGetOpt.FindShortOpt(const AOptString: string; ACh: Integer;
  AOutHasArg: PInteger): Boolean;
var
  Len, P: Integer;
  Target: Char;
begin
  Result := False;
  Len := Length(AOptString);
  if (Len = 0) or (ACh <= 0) or (ACh = Ord(':')) then
    Exit;

  Target := Char(ACh);
  P := 1;
  { Skip optional leading modifier character (':', '+', '-') }
  if (AOptString[P] = ':') or (AOptString[P] = '+') or (AOptString[P] = '-') then
    Inc(P);

  while P <= Len do
  begin
    if AOptString[P] = Target then
    begin
      if AOutHasArg <> nil then
      begin
        if (P + 1 <= Len) and (AOptString[P + 1] = ':') then
        begin
          if (P + 2 <= Len) and (AOptString[P + 2] = ':') then
            AOutHasArg^ := DG_OPTIONAL_ARGUMENT
          else
            AOutHasArg^ := DG_REQUIRED_ARGUMENT;
        end
        else
          AOutHasArg^ := DG_NO_ARGUMENT;
      end;
      Result := True;
      Exit;
    end;
    Inc(P);
    while (P <= Len) and (AOptString[P] = ':') do
      Inc(P);
  end;
end;

class function TDgGetOpt.FindLongByVal(const ALongOpts: array of TDgOption;
  AVal: Integer): Integer;
var
  I: Integer;
begin
  Result := -1;
  for I := 0 to High(ALongOpts) do
  begin
    if ALongOpts[I].IsSentinel then
      Break;
    if ALongOpts[I].Val = AVal then
    begin
      Result := I;
      Exit;
    end;
  end;
end;

class procedure TDgGetOpt.EmitError(const AMsg: string);
begin
  if IsConsole then
    Writeln(ErrOutput, AMsg);
end;

class function TDgGetOpt.BuildArgvFromParams: TDgStringArray;
var
  Cnt, I: Integer;
begin
  { Align Pascal ParamCount/ParamStr with C convention: argc = ParamCount + 1 }
  Cnt := ParamCount;
  SetLength(Result, Cnt + 1);
  for I := 0 to Cnt do
    Result[I] := ParamStr(I);
end;

class procedure TDgGetOpt.EnsureGlobalInit;
begin
  if not FState.Initialized then
    FState.Init;
end;

class function TDgGetOpt.GlobalState: PDgGetOptState;
begin
  EnsureGlobalInit;
  Result := @FState;
end;

class procedure TDgGetOpt.Init;
begin
  FState.Init;
end;

class procedure TDgGetOpt.Init(var AState: TDgGetOptState);
begin
  AState.Init;
end;

class procedure TDgGetOpt.InitFrom(const AArgs: array of string;
  AIncludeProgName: Boolean);
begin
  FState.InitFrom(AArgs, AIncludeProgName);
end;

class procedure TDgGetOpt.InitFrom(var AState: TDgGetOptState;
  const AArgs: array of string; AIncludeProgName: Boolean);
begin
  AState.InitFrom(AArgs, AIncludeProgName);
end;

class function TDgGetOpt.OptArg: string;
begin
  EnsureGlobalInit;
  Result := FState.OptArg;
end;

class function TDgGetOpt.HasOptArg: Boolean;
begin
  EnsureGlobalInit;
  Result := FState.HasOptArg;
end;

class function TDgGetOpt.OptInd: Integer;
begin
  EnsureGlobalInit;
  Result := FState.OptInd;
end;

class procedure TDgGetOpt.SetOptInd(AValue: Integer);
begin
  EnsureGlobalInit;
  FState.OptInd := AValue;
end;

class function TDgGetOpt.OptErr: Integer;
begin
  EnsureGlobalInit;
  Result := FState.OptErr;
end;

class procedure TDgGetOpt.SetOptErr(AValue: Integer);
begin
  EnsureGlobalInit;
  FState.OptErr := AValue;
end;

class function TDgGetOpt.OptOpt: Integer;
begin
  EnsureGlobalInit;
  Result := FState.OptOpt;
end;

class function TDgGetOpt.Argc: Integer;
begin
  EnsureGlobalInit;
  Result := FState.Argc;
end;

class function TDgGetOpt.Argv(AIndex: Integer): string;
begin
  EnsureGlobalInit;
  if (AIndex >= 0) and (AIndex < FState.Argc) then
    Result := FState.Argv[AIndex]
  else
    Result := '';
end;

class function TDgGetOpt.NonOptCount: Integer;
begin
  EnsureGlobalInit;
  Result := FState.NonOptCount;
end;

class function TDgGetOpt.NonOpt(AIndex: Integer): string;
begin
  EnsureGlobalInit;
  Result := FState.NonOpt(AIndex);
end;

class function TDgGetOpt.NonOpts: TDgStringArray;
begin
  EnsureGlobalInit;
  Result := FState.NonOpts;
end;

class function TDgGetOpt.ParseInternal(var AState: TDgGetOptState;
  const AOptString: string; const ALongOpts: array of TDgOption;
  AHasLongOpts: Boolean; ALongIndex: PInteger; ALongOnly: Boolean): Integer;
var
  PrintErrors, SilentColon: Boolean;
  Prog, Tok, OptName: string;
  TokLen, EqPos, NameLen: Integer;
  IsDoubleDash, TryLong: Boolean;
  I, ExactIdx, AmbigIdx, AmbigCount, MatchIdx: Integer;
  Ch: Char;
  HasArg, LIdx: Integer;
  Prefix: string;
begin
  if not AState.Initialized then
    AState.Init
  else if AState.OptInd = 0 then
    { GNU reset convention: preserve caller's OptErr }
    AState.Reset;

  AState.OptArg    := '';
  AState.HasOptArg := False;

  if (AState.Argc < 1) or (Length(AState.Argv) = 0) then
  begin
    Result := -1;
    Exit;
  end;

  Prog        := AState.ProgName;
  SilentColon := (Length(AOptString) > 0) and (AOptString[1] = ':');
  PrintErrors := (AState.OptErr <> 0) and (not SilentColon);

  { Advance to next Argv token if no clustered short options remain }
  if (AState.NextCharPos <= 0) or
     (AState.OptInd >= AState.Argc) or
     (AState.NextCharPos > Length(AState.Argv[AState.OptInd])) then
  begin
    if AState.LastNonOpt > AState.OptInd then
      AState.LastNonOpt := AState.OptInd;
    if AState.FirstNonOpt > AState.OptInd then
      AState.FirstNonOpt := AState.OptInd;

    if (AState.FirstNonOpt <> AState.LastNonOpt) and
       (AState.LastNonOpt <> AState.OptInd) then
      Exchange(AState)
    else if AState.LastNonOpt <> AState.OptInd then
    begin
      AState.FirstNonOpt := AState.OptInd;
      AState.LastNonOpt  := AState.OptInd;
    end;

    { Skip non-option elements (GCC-style permutation; POSIXLY_CORRECT ignored) }
    while (AState.OptInd < AState.Argc) and
          IsNonOpt(AState.Argv[AState.OptInd]) do
      Inc(AState.OptInd);
    AState.LastNonOpt := AState.OptInd;

    { Special '--' terminates option scanning }
    if (AState.OptInd < AState.Argc) and (AState.Argv[AState.OptInd] = '--') then
    begin
      Inc(AState.OptInd);
      if (AState.FirstNonOpt <> AState.LastNonOpt) and
         (AState.LastNonOpt <> AState.OptInd) then
        Exchange(AState)
      else if AState.FirstNonOpt = AState.LastNonOpt then
        AState.FirstNonOpt := AState.OptInd;

      AState.LastNonOpt  := AState.Argc;
      AState.OptInd      := AState.FirstNonOpt;
      AState.NextCharPos := 0;
      Result := -1;
      Exit;
    end;

    { End of argument vector }
    if AState.OptInd >= AState.Argc then
    begin
      if AState.FirstNonOpt <> AState.LastNonOpt then
        AState.OptInd := AState.FirstNonOpt;
      AState.NextCharPos := 0;
      Result := -1;
      Exit;
    end;

    Tok := AState.Argv[AState.OptInd];
    if AHasLongOpts and (Length(Tok) >= 2) and (Tok[2] = '-') then
      AState.NextCharPos := 3
    else
      AState.NextCharPos := 2;
  end;

  Tok    := AState.Argv[AState.OptInd];
  TokLen := Length(Tok);

  { Long-option matching (--name, or -name in GetOptLongOnly at token start) }
  IsDoubleDash := (TokLen >= 2) and (Tok[2] = '-');
  TryLong := False;
  if AHasLongOpts then
  begin
    if IsDoubleDash and (AState.NextCharPos = 3) then
      TryLong := True
    else if ALongOnly and (AState.NextCharPos = 2) and
            ((TokLen >= 3) or (not FindShortOpt(AOptString, Ord(Tok[2]), nil))) then
      TryLong := True;
  end;

  if TryLong then
  begin
    EqPos := AState.NextCharPos;
    while (EqPos <= TokLen) and (Tok[EqPos] <> '=') do
      Inc(EqPos);
    NameLen := EqPos - AState.NextCharPos;
    OptName := Copy(Tok, AState.NextCharPos, NameLen);

    ExactIdx   := -1;
    AmbigIdx   := -1;
    AmbigCount := 0;

    if NameLen > 0 then
    begin
      for I := 0 to High(ALongOpts) do
      begin
        if ALongOpts[I].IsSentinel then
          Break;
        if (Length(ALongOpts[I].Name) >= NameLen) and
           (Copy(ALongOpts[I].Name, 1, NameLen) = OptName) then
        begin
          if Length(ALongOpts[I].Name) = NameLen then
          begin
            ExactIdx := I;
            Break;
          end;
          if AmbigCount = 0 then
            AmbigIdx := I;
          Inc(AmbigCount);
        end;
      end;
    end;

    if ExactIdx >= 0 then
      MatchIdx := ExactIdx
    else if AmbigCount = 1 then
      MatchIdx := AmbigIdx
    else if AmbigCount > 1 then
    begin
      if PrintErrors then
        EmitError(Prog + ': option ''' + Tok + ''' is ambiguous');
      AState.NextCharPos := 0;
      Inc(AState.OptInd);
      AState.OptOpt := 0;
      Result := Ord('?');
      Exit;
    end
    else
    begin
      { No long-option match }
      if (not ALongOnly) or IsDoubleDash or
         (not FindShortOpt(AOptString, Ord(Tok[2]), nil)) then
      begin
        if PrintErrors then
        begin
          if IsDoubleDash then
            EmitError(Prog + ': unrecognized option ''--' +
              Copy(Tok, AState.NextCharPos, TokLen - AState.NextCharPos + 1) + '''')
          else
            EmitError(Prog + ': unrecognized option ''-' +
              Copy(Tok, AState.NextCharPos, TokLen - AState.NextCharPos + 1) + '''');
        end;
        AState.NextCharPos := 0;
        Inc(AState.OptInd);
        AState.OptOpt := 0;
        Result := Ord('?');
        Exit;
      end;
      { In long_only mode, fall through to short-option parsing }
      MatchIdx := -1;
    end;

    if MatchIdx >= 0 then
    begin
      Inc(AState.OptInd);
      AState.NextCharPos := 0;

      if IsDoubleDash then
        Prefix := '--'
      else
        Prefix := '-';

      { Enforce short-option consistency when Val holds a short-option char }
      if IsShortOptChar(ALongOpts[MatchIdx].Val) and
         (not FindShortOpt(AOptString, ALongOpts[MatchIdx].Val, nil)) then
      begin
        if PrintErrors then
          EmitError(Prog + ': invalid option ''--' + ALongOpts[MatchIdx].Name +
            ''' (short option ''-' + Char(ALongOpts[MatchIdx].Val) +
            ''' missing in optstring)');
        AState.OptOpt := ALongOpts[MatchIdx].Val;
        Result := Ord('?');
        Exit;
      end;

      if (EqPos <= TokLen) and (Tok[EqPos] = '=') then
      begin
        if ALongOpts[MatchIdx].HasArg <> DG_NO_ARGUMENT then
        begin
          AState.OptArg    := Copy(Tok, EqPos + 1, TokLen - EqPos);
          AState.HasOptArg := True;
        end
        else
        begin
          if PrintErrors then
            EmitError(Prog + ': option ''' + Prefix + ALongOpts[MatchIdx].Name +
              ''' doesn''t allow an argument');
          AState.OptOpt := ALongOpts[MatchIdx].Val;
          Result := Ord('?');
          Exit;
        end;
      end
      else if ALongOpts[MatchIdx].HasArg = DG_REQUIRED_ARGUMENT then
      begin
        if AState.OptInd < AState.Argc then
        begin
          AState.OptArg    := AState.Argv[AState.OptInd];
          AState.HasOptArg := True;
          Inc(AState.OptInd);
        end
        else
        begin
          if PrintErrors then
            EmitError(Prog + ': option ''' + Prefix + ALongOpts[MatchIdx].Name +
              ''' requires an argument');
          AState.OptOpt := ALongOpts[MatchIdx].Val;
          if SilentColon then
            Result := Ord(':')
          else
            Result := Ord('?');
          Exit;
        end;
      end;

      if ALongIndex <> nil then
        ALongIndex^ := MatchIdx;

      if ALongOpts[MatchIdx].Flag <> nil then
      begin
        if ALongOpts[MatchIdx].Val = 0 then
        begin
          ALongOpts[MatchIdx].Flag^ := 1;
          Result := 0;
          Exit;
        end;
        if IsShortOptChar(ALongOpts[MatchIdx].Val) then
          ALongOpts[MatchIdx].Flag^ := 1
        else
          ALongOpts[MatchIdx].Flag^ := ALongOpts[MatchIdx].Val;
        Result := 1;
        Exit;
      end;

      Result := ALongOpts[MatchIdx].Val;
      Exit;
    end;
  end;

  { Short-option parsing (handles concatenated clusters like -stf filename) }
  Ch := Tok[AState.NextCharPos];
  Inc(AState.NextCharPos);
  if AState.NextCharPos > TokLen then
  begin
    Inc(AState.OptInd);
    AState.NextCharPos := 0;
  end;

  HasArg := DG_NO_ARGUMENT;
  if not FindShortOpt(AOptString, Ord(Ch), @HasArg) then
  begin
    if PrintErrors then
      EmitError(Prog + ': invalid option -- ''' + Ch + '''');
    AState.OptOpt := Ord(Ch);
    Result := Ord('?');
    Exit;
  end;

  if HasArg = DG_OPTIONAL_ARGUMENT then
  begin
    if (AState.NextCharPos > 0) and (AState.NextCharPos <= TokLen) then
    begin
      AState.OptArg      := Copy(Tok, AState.NextCharPos, TokLen - AState.NextCharPos + 1);
      AState.HasOptArg   := True;
      Inc(AState.OptInd);
      AState.NextCharPos := 0;
    end;
  end
  else if HasArg = DG_REQUIRED_ARGUMENT then
  begin
    if (AState.NextCharPos > 0) and (AState.NextCharPos <= TokLen) then
    begin
      AState.OptArg      := Copy(Tok, AState.NextCharPos, TokLen - AState.NextCharPos + 1);
      AState.HasOptArg   := True;
      Inc(AState.OptInd);
      AState.NextCharPos := 0;
    end
    else if AState.OptInd < AState.Argc then
    begin
      AState.OptArg    := AState.Argv[AState.OptInd];
      AState.HasOptArg := True;
      Inc(AState.OptInd);
    end
    else
    begin
      if PrintErrors then
        EmitError(Prog + ': option requires an argument -- ''' + Ch + '''');
      AState.OptOpt := Ord(Ch);
      if SilentColon then
        Result := Ord(':')
      else
        Result := Ord('?');
      Exit;
    end;
  end;

  { Sync with matching ALongOpts entry so Flag <> nil works for -val too }
  if AHasLongOpts then
  begin
    LIdx := FindLongByVal(ALongOpts, Ord(Ch));
    if LIdx >= 0 then
    begin
      if ALongIndex <> nil then
        ALongIndex^ := LIdx;
      if ALongOpts[LIdx].Flag <> nil then
      begin
        ALongOpts[LIdx].Flag^ := 1;
        Result := 1;
        Exit;
      end;
    end;
  end;

  Result := Ord(Ch);
end;

class function TDgGetOpt.GetOpt(const AOptString: string): Integer;
begin
  EnsureGlobalInit;
  Result := ParseInternal(FState, AOptString, [], False, nil, False);
end;

class function TDgGetOpt.GetOptLong(const AOptString: string;
  const ALongOpts: array of TDgOption; ALongIndex: PInteger): Integer;
begin
  EnsureGlobalInit;
  Result := ParseInternal(FState, AOptString, ALongOpts,
    Length(ALongOpts) > 0, ALongIndex, False);
end;

class function TDgGetOpt.GetOptLongOnly(const AOptString: string;
  const ALongOpts: array of TDgOption; ALongIndex: PInteger): Integer;
begin
  EnsureGlobalInit;
  Result := ParseInternal(FState, AOptString, ALongOpts,
    Length(ALongOpts) > 0, ALongIndex, True);
end;

class function TDgGetOpt.GetOptR(var AState: TDgGetOptState;
  const AOptString: string): Integer;
begin
  Result := ParseInternal(AState, AOptString, [], False, nil, False);
end;

class function TDgGetOpt.GetOptLongR(var AState: TDgGetOptState;
  const AOptString: string; const ALongOpts: array of TDgOption;
  ALongIndex: PInteger): Integer;
begin
  Result := ParseInternal(AState, AOptString, ALongOpts,
    Length(ALongOpts) > 0, ALongIndex, False);
end;

class function TDgGetOpt.GetOptLongOnlyR(var AState: TDgGetOptState;
  const AOptString: string; const ALongOpts: array of TDgOption;
  ALongIndex: PInteger): Integer;
begin
  Result := ParseInternal(AState, AOptString, ALongOpts,
    Length(ALongOpts) > 0, ALongIndex, True);
end;

{ ============================================================================
  Auto-generated Help Formatter & Printers (1:1 layout with dg_getopt_print_help)
  ============================================================================ }

class function TDgGetOpt.FormatHelp(const AProgName, AUsageSuffix: string;
  const ALongOpts: array of TDgOption): string;
var
  SB: TStringBuilder;
  I, MaxW, CurW, Pad, P, DescLen: Integer;
  Desc: string;
begin
  SB := TStringBuilder.Create;
  try
    if AProgName <> '' then
    begin
      SB.Append('Usage: ');
      SB.Append(AProgName);
      if AUsageSuffix <> '' then
      begin
        SB.Append(' ');
        SB.Append(AUsageSuffix);
      end
      else
        SB.Append(' [OPTIONS]');
      SB.Append(sLineBreak);
      SB.Append(sLineBreak);
    end;

    if Length(ALongOpts) > 0 then
    begin
      MaxW := 0;
      for I := 0 to High(ALongOpts) do
      begin
        if ALongOpts[I].IsSentinel then
          Break;
        CurW := ALongOpts[I].LeftColumnWidth;
        if (CurW > MaxW) and (CurW <= 34) then
          MaxW := CurW;
      end;
      if MaxW < 16 then
        MaxW := 16;

      SB.Append('Options:');
      SB.Append(sLineBreak);

      for I := 0 to High(ALongOpts) do
      begin
        if ALongOpts[I].IsSentinel then
          Break;

        CurW := ALongOpts[I].LeftColumnWidth;
        SB.Append(ALongOpts[I].FormatLeftColumn);

        Desc := ALongOpts[I].Desc;
        DescLen := Length(Desc);
        if DescLen > 0 then
        begin
          if CurW > MaxW then
          begin
            SB.Append(sLineBreak);
            Pad := MaxW + 2;
          end
          else
            Pad := (MaxW - CurW) + 2;

          SB.Append(StringOfChar(' ', Pad));

          P := 1;
          while P <= DescLen do
          begin
            if Desc[P] = #13 then
            begin
              Inc(P);
              Continue;
            end;
            if Desc[P] = #10 then
            begin
              SB.Append(sLineBreak);
              if P < DescLen then
                SB.Append(StringOfChar(' ', MaxW + 2));
            end
            else
              SB.Append(Desc[P]);
            Inc(P);
          end;
        end;

        SB.Append(sLineBreak);
      end;
    end;

    Result := SB.ToString;
  finally
    SB.Free;
  end;
end;

class procedure TDgGetOpt.PrintHelp(const AProgName, AUsageSuffix: string;
  const ALongOpts: array of TDgOption);
begin
  if IsConsole then
    Write(FormatHelp(AProgName, AUsageSuffix, ALongOpts));
end;

class procedure TDgGetOpt.PrintHelp(var ATextFile: TextFile;
  const AProgName, AUsageSuffix: string; const ALongOpts: array of TDgOption);
begin
  Write(ATextFile, FormatHelp(AProgName, AUsageSuffix, ALongOpts));
end;

class procedure TDgGetOpt.PrintHelp(AStream: TStream;
  const AProgName, AUsageSuffix: string; const ALongOpts: array of TDgOption);
var
  Utf8: UTF8String;
begin
  if AStream = nil then
    Exit;
  Utf8 := UTF8Encode(FormatHelp(AProgName, AUsageSuffix, ALongOpts));
  if Length(Utf8) > 0 then
    AStream.WriteBuffer(Utf8[1], Length(Utf8));
end;

class procedure TDgGetOpt.PrintHelp(AStrings: TStrings;
  const AProgName, AUsageSuffix: string; const ALongOpts: array of TDgOption);
begin
  if AStrings = nil then
    Exit;
  AStrings.Text := FormatHelp(AProgName, AUsageSuffix, ALongOpts);
end;

end.
