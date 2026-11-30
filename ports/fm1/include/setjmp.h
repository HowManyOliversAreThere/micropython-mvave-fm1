/* setjmp/longjmp for MicroPython (NLR and the GC register scan): our own, in
 * ctx.S. They save only what the pi32v2 ABI keeps across calls (r4-r15,
 * rets, sp), where the SDK libc's versions also save and restore psr, icfg
 * and the other special registers. */
#ifndef FM1_SETJMP_H
#define FM1_SETJMP_H
typedef long jmp_buf[14];
int fm1_setjmp(jmp_buf env) __attribute__((returns_twice));
void fm1_longjmp(jmp_buf env, int value) __attribute__((noreturn));
#define setjmp fm1_setjmp
#define longjmp fm1_longjmp
#endif
