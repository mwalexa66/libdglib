mingw32-make clean
mingw32-make rebuild
cd samples
call makeallbat.bat
cd ..
copy /y lib\libdglib.dll c:\libs
cd help
doxygen DoxyFile
cd ..