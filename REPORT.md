# 1.3 Shadow stack
## Why tail calls break the shadow stack
The shadow stack only works if every function pushes one return address
when it starts (GUARD_ENTER) and pops one when it returns (GUARD_RETURN).
The pushes and the pops have to stay balanced.

A tail call breaks that balance. When a function ends by returning the
result of another function, the compiler may reuse the current frame and
jump straight into that other function instead of doing a real call and
return. The first function already pushed its return address, but it
jumps away before its GUARD_RETURN runs, so that push is never popped.

We prevent this by building with -fno-optimize-sibling-calls, so every
call keeps its own frame and its own matching return.

# 2 Rewriter
## Limitations
1. The rewriter does not take preprocessor directives into account.
For example, it does not expand `#if` directives, and can therefore miss or misclassify calls.
2. The rewriter does not take other constructors into account. Another constructor can call a function before it is registered.

## Sealing in a constructor
Sealing in a constructor is unreliable with multiple translation units because we want to make sure all functions are registered before sealing.
When each file contains their own constructor, we cannot know in what order the constructors are executed.

# 3 Evaluation
## Security analysis
Three attacks that Guard does not stop:
1. The CFI is coarse-grained: it only registers valid targets, but does not take the caller into account.
An attacker can still jump to a different (validated) target that was not meant to be called by a certain caller.
2. The shadow stack only keeps track of return addresses, not data. This means that data can be freely changed without detection.
This allows, for example, an attacker to influence branching decisions and change the taken control flow path.
3. An attacker with write access to the shadow stack can overwrite the return address in both the program under attack and the shadow stack.
This allows an attacker to jump to arbitrary addresses.

`testcases/bypass.c` is an example of a data-only attack, that Guard does not protect against.

## Performance analysis

The performance analysis was done on a recursive Fibonacci sample (`testcases/perf_*.c`).

**Uninstrumented.**
Over ten runs: median (wall) time of
0.863664 s.

**Forward edge.**
Over ten runs: median (wall) time of
2.561950 s.

**Backward edge.**
Over ten runs: median (wall) time of
2.478902 s.

**Overhead.** From the performance results, we can calculate the overhead of the solution.
The forward edge protection has 
196.6 %
overhead,
and the backward edge protection has
187.0 %
overhead.


# Who did what?

**Part 1.1, 1.2**: Sam Decorte

**Part 1.3**: Senne Van Nieuwenhuyse

**Part 2.1, 2.2, 2.3**: Kevin Deneut

**Part 3**: Tuur Daneels

**Part 4**: Sam Decorte
