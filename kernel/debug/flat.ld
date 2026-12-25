SECTIONS { . = 0x1000; .text : { *(.text) *(.text.*) *(.rodata*) *(.data*) *(.got*) } /DISCARD/ : { *(.ARM.*) *(.comment) } }
