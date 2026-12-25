// AArch64 payload for the shim: append a marker to the ramoops console
.global _start
_start:
 movz x5, #0xf000
 movk x5, #0x43fb, lsl #16
 ldr w6, [x5, #8]
 adr x7, msg
 add x8, x5, #12
1: ldrb w9, [x7], #1
 cbz w9, 2f
 strb w9, [x8, x6]
 add w6, w6, #1
 b 1b
2: str w6, [x5, #4]
 str w6, [x5, #8]
 dsb sy
 ret
msg: .asciz "Q78 stage 2: running in AArch64\n"
.balign 8
