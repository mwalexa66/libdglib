@echo off
set "DIR=.\"

for %%f in ("%DIR%\*.bat") do (
   if /I not "%%~ff"=="%~f0" (
       echo Executing: %%f
       call "%%f"
    )
)

