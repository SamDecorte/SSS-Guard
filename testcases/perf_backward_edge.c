#include "../libguard/guard.h"
#include <stdio.h>

unsigned long fib(unsigned long n) {
    GUARD_ENTER();

    if (n <= 1) {
        // fib(1) = 1
        // fib(0) = 0
        GUARD_RETURN(n);
    }

    unsigned long result = fib(n - 1) + fib(n - 2);
    GUARD_RETURN(result);
}

int main(void) {
    GUARD_ENTER();

    printf("%lu", fib(40));
    
    GUARD_RETURN(0);
}
