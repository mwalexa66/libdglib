gcc -g -O0 -Wall -Wextra -I../src sbuf_stress.c ../src/sbuf.c -o sbuf_stress
valgrind --leak-check=full --show-leak-kinds=all ./sbuf_stress