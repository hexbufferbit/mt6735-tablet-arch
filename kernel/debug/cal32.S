@ ARM32 stage marker + switch to AArch64. r2 = device tree, must survive.
.arm
.syntax unified
.arch_extension sec
.global _start
_start:
 mov r8, r2
 mov r9, r1
 ldr sp, =0x4dff0000
 bl zones
 dsb
 mov r2, r8
 mov r1, r9
 mov r0, #0
 adr r3, _start
 ldr r6, =0x00c0ffee    @ offset back to the zImage
 add r3, r3, r6
 add r3, r3, #4
 bx r3
put:                   @ write a ramoops console record holding the text at r6
 ldr r9, =0x43474244
 str r9, [r5]
 mov r10, #0
2: ldrb r9, [r6, r10]
 cmp r9, #0
 beq 3f
 add r11, r5, r10
 strb r9, [r11, #12]
 add r10, r10, #1
 b 2b
3: str r10, [r5, #4]
 str r10, [r5, #8]
 dsb
 bx lr
bar:                   @ 40 lines of colour r8 at r7
 ldr r9, =32000
4: str r8, [r7], #4
 subs r9, r9, #1
 bne 4b
 dsb
 bx lr
msg1: .asciz "Q78 stage 1: arm32 entry reached\n"
.balign 4
msg2: .asciz "Q78 stage 1: arm32 entry reached\nQ78 stage 1b: SMC REFUSED, still 32-bit\n"
.balign 4
.ltorg
