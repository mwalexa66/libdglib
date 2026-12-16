gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -I ../src sample_htab.c ../lib/libdglib_static.a -lm -o sample_htab.exe
sample_htab.exe sample_guids.txt