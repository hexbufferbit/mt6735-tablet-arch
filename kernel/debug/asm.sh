#!/bin/bash
# assemble AND link the ARM32 stubs; fail if any branch still points at itself
/opt/homebrew/opt/llvm/bin/clang --target=armv7a-none-eabi -mcpu=cortex-a53 -mfloat-abi=soft -Os -ffreestanding -fno-builtin -fpie -c dbg/zones.c -o dbg/zones.o || exit 1
for n in stub32 cal32; do /opt/homebrew/opt/llvm/bin/clang --target=armv7a-none-eabi -c dbg/$n.S -o dbg/$n.o && /opt/homebrew/opt/lld@21/bin/ld.lld --image-base=0 -T dbg/flat.ld -e _start dbg/$n.o dbg/zones.o -o dbg/$n.elf && /opt/homebrew/opt/llvm/bin/llvm-objcopy -O binary -O binary dbg/$n.elf dbg/$n.bin || exit 1
/opt/homebrew/opt/llvm/bin/llvm-objdump -d dbg/$n.elf | grep -qi "ebfffffe" && { echo "$n: unresolved call"; exit 1; }; echo "$n ok $(wc -c < dbg/$n.bin)"; done
