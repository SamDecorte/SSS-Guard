/*
 * guard.h - Guard: source-level control-flow integrity for C.
 *
 * This header is included by every instrumented source file.
 * The macros below are pass-through placeholders: replace them with
 * real implementations.
 *
 * Building with -DGUARD_DISABLE turns every macro into a no-op, so the
 * same instrumented source also builds without libguard (the "plain"
 * build used to show that attacks succeed without protection).
 */
#ifndef GUARD_H
#define GUARD_H

#include <setjmp.h>

/* ------------------------------------------------------------------ */
/* Valid call target table                                            */
/* ------------------------------------------------------------------ */

/* Add fn to the table of valid indirect call targets.
 * Calling this after guard_seal() terminates the process. */
void guard_register(void *fn);

/* Make the table immutable (read-only). */
void guard_seal(void);

/* Return nonzero if addr is the start of a registered function. O(1). */
int guard_is_valid(const void *addr);

/* ------------------------------------------------------------------ */
/* Violations                                                         */
/* ------------------------------------------------------------------ */

/* Abort the program with the given reason. Supposed to be used for 
 * internal errors, as opposed to violations. */
_Noreturn void guard_abort(const char *reason);

/* Report a CFI violation on stderr and abort(). Never returns. */
_Noreturn void guard_violation(const char *what, const void *addr,
                               const char *file, int line);

/* ------------------------------------------------------------------ */
/* Shadow stack                                                       */
/* ------------------------------------------------------------------ */

/* Push a return address onto the shadow stack. */
void guard_ss_push(void *ret);

/* Compare ret with the top of the shadow stack and pop it.
 * A mismatch is a violation. */
void guard_ss_check_pop(void *ret, const char *file, int line);

/* Record the shadow stack depth for env. Returns env. */
void *guard_setjmp_mark(void *env);

/* Restore the depth recorded for env. Returns env. Unknown env, or a
 * frame that already returned, is a violation. */
void *guard_longjmp_restore(void *env, const char *file, int line);

/* ------------------------------------------------------------------ */
/* Instrumentation macros                                             */
/* ------------------------------------------------------------------ */

#ifdef GUARD_DISABLE

#define GUARD_ICALL(fp)       (fp)
#define GUARD_ENTER()         ((void)0)
#define GUARD_RETURN(expr)    return (expr)
#define GUARD_RETURN_VOID()   return
#define GUARD_SETJMP(env)     setjmp(env)
#define GUARD_LONGJMP(env, v) longjmp(env, v)

#else

/* Check fp, evaluate it exactly once, yield fp.
 * Usage: fp(x)  ->  GUARD_ICALL(fp)(x)                                */
#define GUARD_ICALL(fp) ({ typeof(fp) _fp = (fp); int is_valid = guard_is_valid((const void *)(_fp)); if(!is_valid) guard_violation("invalid indirect call", (const void *)(_fp), __FILE__, __LINE__); (_fp); })

/* TODO: first statement of every function. (done)*/
#define GUARD_ENTER() guard_ss_push(__builtin_return_address(0))


/* TODO: evaluate expr once, check the return address,
 * then return. Usage: return x;  ->  GUARD_RETURN(x);
 * NOTE: Must evaluate the expression before the shadow stack check. (done)*/
#define GUARD_RETURN(expr) \
    do { \
        __auto_type guard_saved_value = (expr); /* __auto_type decays arrays ("str") to pointers */ \
        guard_ss_check_pop(__builtin_return_address(0), __FILE__, __LINE__); \
        return guard_saved_value; \
    } while (0) // just use a do-while(0) loop to make it possible to use multilining...
// __FILE__ and __LINE__ for error messaging my compiler
// return only happens if the check passes

/* TODO: same for void functions. (done)*/
#define GUARD_RETURN_VOID() \
    do { \
        guard_ss_check_pop(__builtin_return_address(0), __FILE__, __LINE__); \
        return; \
    } while (0) // also just do-while(0) for easy use

/* setjmp stays the outer call, so GUARD_SETJMP may be used wherever the
 * C standard allows setjmp. */
#define GUARD_SETJMP(env)     setjmp(guard_setjmp_mark(env))
#define GUARD_LONGJMP(env, v) longjmp(guard_longjmp_restore(env, __FILE__, __LINE__), v)

#endif /* GUARD_DISABLE */

#endif /* GUARD_H */
