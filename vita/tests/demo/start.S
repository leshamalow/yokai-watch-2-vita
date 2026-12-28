    .arm
    .section .start, "ax"
    .global _start
_start:
    bl demo_main
1:  svc 0x03
    b 1b
