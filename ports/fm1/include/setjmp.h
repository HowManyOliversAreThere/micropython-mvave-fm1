/* setjmp/longjmp for the pi32v2 SDK libc (sdk/lib/libc.a), which ships the
 * functions but no header. setjmp stores r0-r15 plus sp, ssp, usp, icfg, psr,
 * rets, retx, rete, reti: 100 bytes, matching newlib's _JBLEN (16+8+1). */
#ifndef FM1_SETJMP_H
#define FM1_SETJMP_H
typedef long jmp_buf[25];
int setjmp(jmp_buf env) __attribute__((returns_twice));
void longjmp(jmp_buf env, int value) __attribute__((noreturn));
#endif
