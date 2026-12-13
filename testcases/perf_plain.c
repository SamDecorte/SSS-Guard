#include <stdio.h>

unsigned long fib(unsigned long n) {
    if (n <= 1) {
        // fib(1) = 1
        // fib(0) = 0
        return n;
    }

    unsigned long result = fib(n - 1) + fib(n - 2);
    return result;
}

int main(void) {
    printf("%lu", fib(40));
    
    return 0;
}
