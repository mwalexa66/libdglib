@echo off
setlocal
if exist ..\lib\libdglib.dll.a (
    set LIBARG=..\lib\libdglib.dll.a
) else (
    set LIBARG=..\lib\libdglib.dll
)
gcc -ansi -pedantic -Wall -Wextra -Werror -O2 -I..\src ^
    sample_default_xml.c default_xml_data.c %LIBARG% -lm -o sample_default_xml.exe
if errorlevel 1 exit /b 1
if exist ..\lib\libdglib.dll copy /y ..\lib\libdglib.dll . >nul
echo Built sample_default_xml.exe successfully.
