@ uint32_t work_table(uint32_t op, uint32_t a): one step of `interpret` (work.h), as a jump table in
@ the form Nintendo's compiler (armcc) writes. Today's GCC writes another, which no 3DS game has
@ and the recompiler doesn't look for.
    .arm
    .text
    .global work_table
    .type work_table, %function
work_table:
    cmp r0, #7
    addcc pc, pc, r0, lsl #2
    b 7f
    b 0f
    b 1f
    b 2f
    b 3f
    b 4f
    b 5f
    b 6f
0:  add r0, r1, #100
    bx lr
1:  eor r0, r1, r1, lsl #7
    bx lr
2:  mov r0, r1, ror #3
    bx lr
3:  ldr r2, =0x01000193
    mul r0, r1, r2
    bx lr
4:  ldr r2, =0x01234567
    sub r0, r1, r2
    bx lr
5:  mvn r0, r1
    bx lr
6:  add r0, r1, r1, asr #5
    bx lr
7:  ldr r2, =0x55AA55AA
    eor r0, r1, r2
    bx lr
    .ltorg
