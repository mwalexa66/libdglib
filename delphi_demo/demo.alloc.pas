unit demo.alloc;

{$IFDEF FPC}
  {$MODE DELPHI}
{$ENDIF}

interface

function c_malloc(Size: NativeUInt): Pointer; cdecl;
function c_calloc(Count, ElemSize: NativeUInt): Pointer; cdecl;
function c_realloc(Ptr: Pointer; NewSize: NativeUInt): Pointer; cdecl;
procedure c_free(Ptr: Pointer); cdecl;

implementation

uses
  libdglib;

const
  // Align header to 16 bytes on 64-bit, 8 bytes on 32-bit (matches C malloc ABI)
  ALIGN_SIZE = SizeOf(Pointer) shl 1;

type
  PCMemHeader = ^TCMemHeader;
  TCMemHeader = record
    Size: NativeUInt;
  end;

const
  // Round header size up to ALIGN_SIZE so the user payload is always properly aligned
  HEADER_SIZE = (SizeOf(TCMemHeader) + (ALIGN_SIZE - 1)) and not (ALIGN_SIZE - 1);

function c_malloc(Size: NativeUInt): Pointer; cdecl;
var
  Raw: PByte;
begin
  // Guard against size_t overflow when adding HEADER_SIZE
  if Size > High(NativeUInt) - HEADER_SIZE then
    Exit(nil);

  // In C, malloc(0) may return nil or a unique freeable pointer; nil is standard/safe
  if Size = 0 then
    Exit(nil);

  GetMem(Raw, HEADER_SIZE + Size);
  if Raw = nil then
    Exit(nil);

  PCMemHeader(Raw)^.Size := Size;
  Result := Raw + HEADER_SIZE;
end;

function c_calloc(Count, ElemSize: NativeUInt): Pointer; cdecl;
var
  TotalSize: NativeUInt;
begin
  if (Count = 0) or (ElemSize = 0) then
    Exit(nil);

  // Overflow check for Count * ElemSize
  if Count > (High(NativeUInt) div ElemSize) then
    Exit(nil);

  TotalSize := Count * ElemSize;
  Result := c_malloc(TotalSize);
  if Result <> nil then
    FillChar(Result^, TotalSize, 0);
end;

function c_realloc(Ptr: Pointer; NewSize: NativeUInt): Pointer; cdecl;
var
  OldRaw: PByte;
  OldSize: NativeUInt;
  NewPtr: Pointer;
  CopySize: NativeUInt;
begin
  // C standard: realloc(NULL, size) behaves like malloc(size)
  if Ptr = nil then
    Exit(c_malloc(NewSize));

  // C standard: realloc(ptr, 0) frees ptr and returns NULL
  if NewSize = 0 then
  begin
    c_free(Ptr);
    Exit(nil);
  end;

  OldRaw := PByte(Ptr) - HEADER_SIZE;
  OldSize := PCMemHeader(OldRaw)^.Size;

  // Allocate new block via GetMem (safer than ReallocMem for preserving exact user pointer alignment)
  NewPtr := c_malloc(NewSize);
  if NewPtr = nil then
    // C standard: on failure, original block MUST remain valid and untouched
    Exit(nil);

  if OldSize < NewSize then
    CopySize := OldSize
  else
    CopySize := NewSize;

  if CopySize > 0 then
    Move(Ptr^, NewPtr^, CopySize);

  FreeMem(OldRaw);
  Result := NewPtr;
end;

procedure c_free(Ptr: Pointer); cdecl;
var
  Raw: PByte;
begin
  if Ptr = nil then
    Exit;

  Raw := PByte(Ptr) - HEADER_SIZE;
  FreeMem(Raw);
end;


procedure DoInitialization;
var
  rec:dg_allocator;
begin
  with rec do
  begin
    malloc_fn:= c_malloc;
    calloc_fn := c_calloc;
    realloc_fn := c_realloc;
    free_fn:= c_free;
  end;
  dg_alloc_set(@rec);
end;

initialization
 DoInitialization;



end.