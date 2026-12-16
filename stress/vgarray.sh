gcc -g -O0 -Wall -Wextra -I ../src parray_stress.c ../src/parray.c -o parray_stress
valgrind --leak-check=full --show-leak-kinds=all ./parray_stress