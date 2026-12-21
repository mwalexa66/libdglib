@echo off
setlocal
if not exist out mkdir out
javac -encoding UTF-8 -d out com\dglib\LibDgLib.java com\dglib\DgLibDemo.java
if errorlevel 1 exit /b 1
java -Dfile.encoding=UTF-8 -Dstdout.encoding=UTF-8 --enable-native-access=ALL-UNNAMED -cp out com.dglib.DgLibDemo
