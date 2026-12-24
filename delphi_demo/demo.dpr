program demo;

{$APPTYPE CONSOLE}

{$R *.res}

uses
  System.SysUtils,
  demo.getopt in 'demo.getopt.pas',
  demo.stack in 'demo.stack.pas',
  dg.math.e6b in '..\wrappers\dg.math.e6b.pas',
  libdglib in '..\wrappers\libdglib.pas',
  demo.alloc in 'demo.alloc.pas';

var
 Opts: array[0..2] of TDgOption;
 //C, I: Integer;
 DoStack:longbool=false;
 C: integer;
begin
try
  try
    { TODO -oUser -cConsole Main : Insert code here }
    Opts[0] := TDgOption.Create('help', DG_NO_ARGUMENT, 'h',
      'Display this help message and exit');
    Opts[2] := TDgOption.Sentinel;
    Opts[1] := TDgOption.FlagOpt('stack', PInteger(@DoStack), 's',
      'Test stack');

    TDgGetOpt.Init;

    while True do
    begin
      C := TDgGetOpt.GetOptLong('hs', Opts);
      if C = -1 then
        Break;

      case C of
        Ord('h'):
          begin
            TDgGetOpt.PrintHelp('demo', '[OPTIONS] [FILES...]', Opts);
            Exit;
          end;
        1:
          ; { paired flag (-v / --verbose) already set Verbose := LongBool(1) }
        Ord('?'): begin
          TDgGetOpt.PrintHelp('demo', '[OPTIONS] [FILES...]', Opts);
          Halt(1); { error already printed to ErrOutput }
        end;
      end;
    end;

    if DoStack then
      DoDemoStack;

  except
    on E: Exception do
      Writeln(E.ClassName, ': ', E.Message);
  end;
finally
  dglib_shutdown;
end;
end.
