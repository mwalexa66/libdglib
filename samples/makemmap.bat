gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -I ../src sample_mmap.c ../lib/libdglib_static.a -lm -o sample_mmap.exe
sample_mmap.exe sample_guids.txt