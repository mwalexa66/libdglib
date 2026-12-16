gcc -g -O0 -Wall -Wextra -I../src bitset_stress.c ../src/bitset.c -o bitset_stress
valgrind --leak-check=full --show-leak-kinds=all ./bitset_stress