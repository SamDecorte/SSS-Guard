/*
 * deep_recursion.c (plain) - recurse until the shadow stack is full.
 * Uninstrumented input for guardcc.
 */
#include <stdio.h>

static int count_down(int n) {
    if (n == 0) {
        return 0;
    }

    int result = count_down(n - 1);
    return result + 1;
}

int main(void) {
    int depth = count_down(100000); // More than 65536

    printf("returned normally from depth %d\n", depth);

    return 0;
}
