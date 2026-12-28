/* Magic Lantern's linker leaves 10 KB unused behind every section that has addresses in it. So there is one, not five. */
SECTIONS
{
    .text 0 : { *(.text .text.* .rodata .rodata.* .data .data.*) }
    .module_strings 0 : { *(.module_strings) }
    .bss 0 : { *(.bss .bss.*) }
}
