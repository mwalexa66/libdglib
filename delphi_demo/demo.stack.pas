unit demo.stack;

interface

procedure DoDemoStack;

implementation
uses
  system.Classes,system.SysUtils, libdglib;

function PCharFromString(const str:string):PChar;
var
  len:NativeInt;
begin
  len := length(str);
  Getmem(Result, sizeof(char) * (len + 1));
  if Result<>nil then
  begin
    if len>0 then
      Move(pointer(str)^, Result^, sizeof(char) * len);
    Result[len] := #0;
  end;
end;

procedure DoDemoStack;
var
  p: PStack;
  str: TStringList;
  s:string;
  ptr:pchar;
  i,len:integer;
begin
  if not (fileExists('regexp.c')) then
  begin
    Writeln('File regexp.c not found');
    exit;
  end;

  p := stack_init;
  if p<>nil then
    try
      str := TSTringList.Create;
      try
        str.LoadFromFile('regexp.c');
        writeln('Loaded ', str.count, ' lines');

      for i := 0 to str.Count-1 do
      begin
        s := str[i];
        if s.Length>0 then begin
          len := (s.Length) * sizeof(char);
          ptr := stack_newnode(len+1);
          move(pointer(s)^, ptr^, len);
          ptr[s.length]:=#0;
          stack_push(p,pointer(ptr));
        end;
      end;
      finally
        str.Free;
      end;

      // walk the stack now
      ptr := stack_first(p);
      while ptr<>nil do
      begin
        writeln(ptr);
        ptr := stack_next(ptr);
      end;

    finally
      stack_kill(p, stack_freenode_cb, nil);
    end;
    ReadLn;
end;
end.
