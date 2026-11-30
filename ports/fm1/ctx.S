/* Cooperative stack switch for running MicroPython inside the SDK control
 * task (the SDK library does not export its RTOS task API).
 *
 * pi32v2 ABI (from the SDK's disassembly): r0-r3 arguments/scratch,
 * r4-r15 callee-saved, rets = return address.
 *
 *   void fm1_ctx_start(uint32_t *save_sp, uint32_t new_sp, void (*entry)(void))
 *       save the caller's context, switch to new_sp and call entry (which
 *       must never return; it leaves only through fm1_ctx_switch).
 *   void fm1_ctx_switch(uint32_t *save_sp, uint32_t resume_sp)
 *       save the current context to *save_sp and resume the one at resume_sp.
 *
 * Both saved SPs are in the same SDK task's guarded stack range. main.c
 * saves the suspended VM's live bytes before the SDK can reuse that range.
 */
    .text
    .global fm1_ctx_start
    .type fm1_ctx_start, @function
fm1_ctx_start:
    [--sp] = {rets, r15-r4}
    r3 = sp
    [r0+0] = r3
    sp = r1
    call r2
1:  goto 1b
    .size fm1_ctx_start, .-fm1_ctx_start

    .global fm1_ctx_switch
    .type fm1_ctx_switch, @function
fm1_ctx_switch:
    [--sp] = {rets, r15-r4}
    r3 = sp
    [r0+0] = r3
    sp = r1
    {pc, r15-r4} = [sp++]
    .size fm1_ctx_switch, .-fm1_ctx_switch

/* setjmp/longjmp for MicroPython's NLR and GC register scan.
 *
 *   int  fm1_setjmp(fm1_jmp_buf env)           returns 0, or longjmp's value
 *   void fm1_longjmp(fm1_jmp_buf env, int v)   v == 0 returns as 1
 *
 * env holds what fm1_setjmp's push saved (rets, r15-r4: 13 words) and the
 * stack pointer after it. longjmp copies the 13 words back below that stack
 * pointer and pops them, which restores r4-r15 and returns to setjmp's
 * caller. Unlike the SDK libc's longjmp it leaves psr, icfg and the other
 * special registers alone (and runs in fm1-emu, which can't decode the libc
 * version's special-register pop).
 */
    .global fm1_setjmp
    .type fm1_setjmp, @function
fm1_setjmp:
    [--sp] = {rets, r15-r4}
    r1 = [sp+0]
    [r0+0] = r1
    r1 = [sp+4]
    [r0+4] = r1
    r1 = [sp+8]
    [r0+8] = r1
    r1 = [sp+12]
    [r0+12] = r1
    r1 = [sp+16]
    [r0+16] = r1
    r1 = [sp+20]
    [r0+20] = r1
    r1 = [sp+24]
    [r0+24] = r1
    r1 = [sp+28]
    [r0+28] = r1
    r1 = [sp+32]
    [r0+32] = r1
    r1 = [sp+36]
    [r0+36] = r1
    r1 = [sp+40]
    [r0+40] = r1
    r1 = [sp+44]
    [r0+44] = r1
    r1 = [sp+48]
    [r0+48] = r1
    r1 = sp
    [r0+52] = r1
    r0 = 0
    {pc, r15-r4} = [sp++]
    .size fm1_setjmp, .-fm1_setjmp

    .global fm1_longjmp
    .type fm1_longjmp, @function
fm1_longjmp:
    r2 = [r0+52]
    r3 = [r0+0]
    [r2+0] = r3
    r3 = [r0+4]
    [r2+4] = r3
    r3 = [r0+8]
    [r2+8] = r3
    r3 = [r0+12]
    [r2+12] = r3
    r3 = [r0+16]
    [r2+16] = r3
    r3 = [r0+20]
    [r2+20] = r3
    r3 = [r0+24]
    [r2+24] = r3
    r3 = [r0+28]
    [r2+28] = r3
    r3 = [r0+32]
    [r2+32] = r3
    r3 = [r0+36]
    [r2+36] = r3
    r3 = [r0+40]
    [r2+40] = r3
    r3 = [r0+44]
    [r2+44] = r3
    r3 = [r0+48]
    [r2+48] = r3
    sp = r2
    r0 = r1
    if (r0 != 0) goto 1f
    r0 = 1
1:  {pc, r15-r4} = [sp++]
    .size fm1_longjmp, .-fm1_longjmp
