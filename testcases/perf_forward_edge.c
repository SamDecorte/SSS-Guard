#include "../libguard/guard.h"
#include <stdio.h>

unsigned long fib(unsigned long n) {
    if (n <= 1) {
        // fib(1) = 1
        // fib(0) = 0
        return n;
    }

    unsigned long (*fp)(unsigned long) = &fib;
    unsigned long result = GUARD_ICALL(fp)(n - 1) + GUARD_ICALL(fp)(n - 2);
    return result;
}

int main(void) {
    guard_register(fib);
    guard_seal();

    unsigned long (*fp)(unsigned long) = &fib;
    unsigned long result = GUARD_ICALL(fp)(40);

    printf("%lu", result);
    
    return 0;
}