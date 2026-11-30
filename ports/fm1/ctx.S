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
