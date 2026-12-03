/*
 * robust.c - Part 3: real-world code that must not trigger Guard.
 *
 * Benign test with three parts: library functions as indirect call
 * targets, longjmp out of instrumented calls, and threads.
 * Usage: ./robust [libs|setjmp|threads]   (no argument runs all three)
 */
#define _GNU_SOURCE
#include "../libguard/guard.h"
#include <dlfcn.h>
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 1. Library functions: taken directly, and obtained with dlsym
 *    (strlen is an IFUNC in glibc). */
static void test_libs(void)
{
    GUARD_ENTER();

    int (*print)(const char *) = puts;
    GUARD_ICALL(print)("libs: puts through a pointer");

    size_t (*len)(const char *) =
        (size_t (*)(const char *))dlsym(RTLD_DEFAULT, "strlen");
    if (len == NULL) {
        fprintf(stderr, "dlsym(strlen) failed: %s\n", dlerror());
        exit(1);
    }
    printf("libs: strlen through dlsym = %zu\n", GUARD_ICALL(len)("hello"));

    GUARD_RETURN_VOID();
}

/* 2. setjmp/longjmp: dive() never runs its GUARD_RETURN. */
static jmp_buf escape;

static void dive(int depth)
{
    GUARD_ENTER();
    if (depth > 0)
        dive(depth - 1);
    else if (depth == 0)
        GUARD_LONGJMP(escape, 1);
    GUARD_RETURN_VOID();
}

static int add_one(int x)
{
    GUARD_ENTER();
    GUARD_RETURN(x + 1);
}

static void test_setjmp(void)
{
    GUARD_ENTER();

    for (int round = 0; round < 3; round++) {
        if (GUARD_SETJMP(escape) == 0) {
            dive(10);
            printf("setjmp: not reached\n");
        } else {
            printf("setjmp: round %d escaped, add_one(41) = %d\n",
                   round, add_one(41));
        }
    }

    GUARD_RETURN_VOID();
}

/* 3. Threads: the barrier makes all threads be deep in climb() at the
 *    same time, so a shared shadow stack would always get mixed up. */
#define NTHREADS 4
#define DEPTH    20

static pthread_barrier_t all_deep;

static long climb(int depth)
{
    GUARD_ENTER();
    if (depth == 0) {
        pthread_barrier_wait(&all_deep);
        GUARD_RETURN(0);
    }
    GUARD_RETURN(depth + climb(depth - 1));
}

static void *worker(void *arg)
{
    GUARD_ENTER();
    long *result = arg;
    *result = climb(DEPTH);
    GUARD_RETURN(NULL);
}

static void test_threads(void)
{
    GUARD_ENTER();

    pthread_t tid[NTHREADS];
    long result[NTHREADS];

    if (pthread_barrier_init(&all_deep, NULL, NTHREADS) != 0) {
        fprintf(stderr, "pthread_barrier_init failed\n");
        exit(1);
    }
    for (int i = 0; i < NTHREADS; i++) {
        if (pthread_create(&tid[i], NULL, worker, &result[i]) != 0) {
            fprintf(stderr, "pthread_create failed\n");
            exit(1);
        }
    }
    for (int i = 0; i < NTHREADS; i++) {
        if (pthread_join(tid[i], NULL) != 0) {
            fprintf(stderr, "pthread_join failed\n");
            exit(1);
        }
    }
    if (pthread_barrier_destroy(&all_deep) != 0) {
        fprintf(stderr, "pthread_barrier_destroy failed\n");
        exit(1);
    }

    /* Print after joining so the output order is fixed. */
    for (int i = 0; i < NTHREADS; i++)
        printf("threads: thread %d sum = %ld\n", i, result[i]);

    GUARD_RETURN_VOID();
}

int main(int argc, char **argv)
{
    GUARD_ENTER();
    guard_seal();

    const char *only = argc > 1 ? argv[1] : NULL;

    if (only == NULL || strcmp(only, "libs") == 0)
        test_libs();
    if (only == NULL || strcmp(only, "setjmp") == 0)
        test_setjmp();
    if (only == NULL || strcmp(only, "threads") == 0)
        test_threads();

    GUARD_RETURN(0);
}
