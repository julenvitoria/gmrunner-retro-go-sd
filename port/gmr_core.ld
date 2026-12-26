/* gmrunner's link script: sdk/ld/core_ram_emu.ld (read it first: the layout,
   its symbols and pitfalls) with one segment more, in ITCM. */

INCLUDE gnw_ram_emu.ld
INCLUDE gnw_itcm_core.ld

MEMORY
{
  /* (xrw) matches reality: the image executes from writable AXI SRAM. */
  RAM_EMU (xrw) : ORIGIN = __RAM_EMU_START__, LENGTH = __RAM_EMU_LENGTH__
  ITCM    (xrw) : ORIGIN = __ITCM_CORE_START__, LENGTH = __ITCM_CORE_LENGTH__
}

PHDRS
{
  text PT_LOAD FLAGS(5); /* PF_R | PF_X */
  data PT_LOAD FLAGS(6); /* PF_R | PF_W */
  itcm PT_LOAD FLAGS(5); /* PF_R | PF_X */
}

SECTIONS
{
  /* ------------------------------------------------------------------ */
  /* Segment 1: what runs every frame, in the 64 KB of ITCM: no wait, no */
  /* place taken in the 16 KB instruction cache, and none in RAM_EMU,    */
  /* which is the game's heap. It is listed first so that its input      */
  /* sections are not taken by .core_entry below; the payload carries it */
  /* after RAM_EMU's (LMA), and pack_core.py finds the three symbols.    */
  /* ------------------------------------------------------------------ */
  .core_itcm __ITCM_CORE_START__ :
  {
    /* address 0: nothing of ours, zeros. A read through NULL still finds
       zeros, a write through NULL hurts nobody, and no function is at 0. */
    LONG(0)
    . = 512;
    *vm.o(.text .text.* .rodata.jt*)
    *inst.o(.text .text.*)
    *draw.o(.text .text.*)
    *gmr_heap.o(.text .text.*)
    *gw_core_bridge.o(.text.memcpy .text.memset .text.__aeabi_mem*)
    *_fixunsdfdi.o(.text*) *_fixdfdi.o(.text*)
    . = ALIGN(4);
  } >ITCM :itcm
  __CORE_ITCM_CODE_END__ = .;
  __CORE_ITCM_BSS_END__ = .;                     /* code only */

  /* ------------------------------------------------------------------ */
  /* Segment 0 payload (file-backed): entry + text/rodata + init_array  */
  /* ------------------------------------------------------------------ */
  .core_entry __RAM_EMU_START__ :
  {
    /* Offset 0: Thumb trampoline — firmware jumps here blindly. */
    KEEP(*(.core_entry))

    /* ABI bake-ins for pack_core.py (KEEP: otherwise --gc-sections drops). */
    KEEP(*(.gw_core_bridge_probe))

    . = ALIGN(4);
    *(.text*)                                    /* .text_cold too */
    *(.rodata*)
    *(.glue_7)
    *(.glue_7t)

    /* Nested in .core_entry so packaging needs no third --only-section. */
    . = ALIGN(4);
    __CORE_INIT_ARRAY_START__ = .;
    KEEP(*(SORT(.init_array.*)))
    KEEP(*(.init_array*))
    __CORE_INIT_ARRAY_END__ = .;
  } >RAM_EMU :text

  /* ------------------------------------------------------------------ */
  /* Initialized data (file-backed). May be empty — do not ALIGN before. */
  /* ------------------------------------------------------------------ */
  .data :
  {
    *(.data*)
  } >RAM_EMU :data

  /* End of bytes stored in the CORE .bin for segment 0. */
  __CORE_CODE_END__ = .;

  /* ------------------------------------------------------------------ */
  /* BSS (NOT in the .bin). Firmware zeroes [__CORE_CODE_END__, here).  */
  /* ------------------------------------------------------------------ */
  .bss (NOLOAD) :
  {
    . = ALIGN(8);
    *(.bss*)
    *(COMMON)
    . = ALIGN(8);
  } >RAM_EMU :data

  __CORE_BSS_END__ = .;

  ASSERT(__CORE_BSS_END__ <= __RAM_EMU_END__,
         "Error: core code+data+bss overflows RAM_EMU")

  /* Empty unwind table bounds (Stella / -lstdc++ may still reference). */
  __exidx_start = .;
  __exidx_end = .;

  /DISCARD/ :
  {
    *(.fini_array*)
    *(.preinit_array*)
    *(.ARM.exidx*)
    *(.ARM.extab*)
    *(.comment)
    *(.ARM.attributes)
  }
}
