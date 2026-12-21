#!/bin/sh
set -e
mkdir -p out
javac -encoding UTF-8 -d out com/dglib/LibDgLib.java com/dglib/DgLibDemo.java
LIBDGLIB_PATH="../../lib/libdglib.so" \
    java -Dfile.encoding=UTF-8 --enable-native-access=ALL-UNNAMED -cp out com.dglib.DgLibDemo
