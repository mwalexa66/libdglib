@echo off
setlocal
if exist ..\lib\libdglib.dll.a (
    set LIBARG=..\lib\libdglib.dll.a
) else (
    set LIBARG=..\lib\libdglib.dll
)
gcc -ansi -pedantic -Wall -Wextra -Werror -O2 -I..\src ^
    samplexmldom.c %LIBARG% -lm -o samplexmldom.exe
if errorlevel 1 exit /b 1
if exist ..\lib\libdglib.dll copy /y ..\lib\libdglib.dll . >nul
echo Built samplexmldom.exe successfully.
