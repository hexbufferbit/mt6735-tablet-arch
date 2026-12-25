@ ARM32 stage marker + switch to AArch64. r2 = device tree, must survive.
.arm
.syntax unified
.arch_extension sec
.global _start
_start:
 ldr r5, =0x43fbf000
 adr r6, msg1
 bl put
 ldr r7, =0x14007000    @ the boot loader's texts ("Orange State", "USB transferring") are a display layer of their own, above ours,
 mov r8, #0             @ and would stay for ever. Keep only layer 0; the mixer must be restarted or it stops for good (black screen)
 str r8, [r7, #0x0c]
 mov r9, #1
 str r9, [r7, #0x2c]
 str r8, [r7, #0x120]
 str r9, [r7, #0x14]
 dsb
 ldr r3, =400000
9: subs r3, r3, #1
 bne 9b
 str r8, [r7, #0x14]
 str r9, [r7, #0x0c]
 dsb
 ldr r7, =0xff250000    @ wipe the boot loader's "Orange State" text at once: whole screen in the splash's dark blue
 ldr r8, =0xff05080d
 mov r9, r8
 mov r10, r8
 mov r11, r8
 ldr r3, =256000        @ 800 x 1280 / 4
8: stmia r7!, {r8-r11}
 subs r3, r3, #1
 bne 8b
 dsb
 mov r12, #0            @ boot mode from the tag 0x41000802 in the vendor tree
 mov r9, r2
 ldr r10, =0x8000
 ldr r11, =0x41000802
6: ldr r8, [r9], #4
 cmp r8, r11
 ldreq r12, [r9]
 beq 7f
 subs r10, r10, #1
 bne 6b
7: ldr r8, =0xde1007b0    @ placeholder in our tree
 adr r6, _start         @ hand the kernel our own device tree, copied over the vendor one
 ldr r3, =0x0d7bd7bd    @ replaced by the packer: offset from _start to our device tree
 add r6, r6, r3
 ldr r3, =0x0d7b512e    @ replaced by the packer: its size, rounded up
 ldr r2, =0x4e000000
 mov r7, r2
5: ldr r9, [r6], #4
 cmp r9, r8
 moveq r9, r12
 str r9, [r7], #4
 subs r3, r3, #4
 bne 5b
 ldr r0, =0x82000200
 adr r1, _start
 ldr r3, =0x00c0ffee   @ replaced by the packer: offset from _start to the 64-bit entry
 add r1, r1, r3
 mov r3, #0
 mov r4, #1
 dsb
 isb
 smc #0
 adr r6, msg2          @ only reached if the switch is refused
 bl put
 ldr r7, =0xff2f0000
 ldr r8, =0xff00ffff
 bl bar
1: wfe
 b 1b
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
