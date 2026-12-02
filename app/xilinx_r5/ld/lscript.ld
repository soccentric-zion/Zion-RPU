/*
 * lscript.ld - Cortex-R5F (RPU core 0, split mode) image loaded by Linux remoteproc into DDR.
 *
 * Memory map. These addresses MUST match zion_rpu_board.h, rsc_table.c and the device tree:
 *   0x3ED00000  firmware image (this script)        256 KB
 *   0x3ED40000  vring TX                            16 KB   (outside the image: not loaded, owned by virtio)
 *   0x3ED44000  vring RX                            16 KB
 *   0x3ED48000  RPMsg shared buffer pool            1 MB
 * The TCMs (ATCM 0x0, BTCM 0x20000, 64 KB each) hold the exception vectors and the ISR stacks when
 * ZION_RPU_USE_TCM is set up in the BSP; the default build keeps everything in DDR for simplicity.
 */
_STACK_SIZE = DEFINED(_STACK_SIZE) ? _STACK_SIZE : 0x4000;
_HEAP_SIZE  = DEFINED(_HEAP_SIZE)  ? _HEAP_SIZE  : 0x10000;
_ABORT_STACK_SIZE = DEFINED(_ABORT_STACK_SIZE) ? _ABORT_STACK_SIZE : 1024;
_SUPERVISOR_STACK_SIZE = DEFINED(_SUPERVISOR_STACK_SIZE) ? _SUPERVISOR_STACK_SIZE : 2048;
_IRQ_STACK_SIZE = DEFINED(_IRQ_STACK_SIZE) ? _IRQ_STACK_SIZE : 1024;
_FIQ_STACK_SIZE = DEFINED(_FIQ_STACK_SIZE) ? _FIQ_STACK_SIZE : 1024;
_UNDEF_STACK_SIZE = DEFINED(_UNDEF_STACK_SIZE) ? _UNDEF_STACK_SIZE : 1024;

MEMORY
{
    ddr_fw  : ORIGIN = 0x3ED00000, LENGTH = 0x00040000
    atcm    : ORIGIN = 0x00000000, LENGTH = 0x00010000
    btcm    : ORIGIN = 0x00020000, LENGTH = 0x00010000
}

ENTRY(_vector_table)

SECTIONS
{
    .vectors : {
        KEEP(*(.vectors))
    } > ddr_fw

    .text : {
        *(.text)
        *(.text.*)
        *(.gnu.linkonce.t.*)
        *(.plt)
        *(.gnu_warning)
        *(.gcc_execpt_table)
        *(.glue_7)
        *(.glue_7t)
        *(.vfp11_veneer)
        *(.ARM.extab)
        *(.gnu.linkonce.armextab.*)
    } > ddr_fw

    .init : { KEEP(*(.init)) } > ddr_fw
    .fini : { KEEP(*(.fini)) } > ddr_fw

    .interp : { KEEP(*(.interp)) } > ddr_fw
    .note-ABI-tag : { KEEP(*(.note-ABI-tag)) } > ddr_fw

    /* Linux reads this to learn the vring layout; keep it in the loaded image, 256-byte aligned. */
    .resource_table : ALIGN(0x100) {
        KEEP(*(.resource_table))
    } > ddr_fw

    .rodata : {
        . = ALIGN(4);
        __rodata_start = .;
        *(.rodata)
        *(.rodata.*)
        *(.gnu.linkonce.r.*)
        __rodata_end = .;
    } > ddr_fw

    .ARM.exidx : {
        __exidx_start = .;
        *(.ARM.exidx*)
        *(.gnu.linkonce.armexidx.*)
        __exidx_end = .;
    } > ddr_fw

    .ctors : {
        . = ALIGN(4);
        __CTOR_LIST__ = .;
        ___CTORS_LIST___ = .;
        KEEP(*crtbegin.o(.ctors))
        KEEP(*(EXCLUDE_FILE(*crtend.o) .ctors))
        KEEP(*(SORT(.ctors.*)))
        KEEP(*(.ctors))
        __CTOR_END__ = .;
        ___CTORS_END___ = .;
    } > ddr_fw

    .dtors : {
        . = ALIGN(4);
        __DTOR_LIST__ = .;
        ___DTORS_LIST___ = .;
        KEEP(*crtbegin.o(.dtors))
        KEEP(*(EXCLUDE_FILE(*crtend.o) .dtors))
        KEEP(*(SORT(.dtors.*)))
        KEEP(*(.dtors))
        __DTOR_END__ = .;
        ___DTORS_END___ = .;
    } > ddr_fw

    .data : {
        . = ALIGN(4);
        __data_start = .;
        *(.data)
        *(.data.*)
        *(.gnu.linkonce.d.*)
        *(.jcr)
        *(.got)
        *(.got.plt)
        __data_end = .;
    } > ddr_fw

    /* Survives a remoteproc stop/start: the fault record lives here and is never zeroed by startup. */
    .noinit (NOLOAD) : {
        . = ALIGN(4);
        __noinit_start = .;
        *(.noinit)
        *(.noinit.*)
        . = ALIGN(4);
        __noinit_end = .;
    } > ddr_fw

    .bss (NOLOAD) : {
        . = ALIGN(4);
        __bss_start__ = .;
        *(.bss)
        *(.bss.*)
        *(.gnu.linkonce.b.*)
        *(COMMON)
        . = ALIGN(4);
        __bss_end__ = .;
    } > ddr_fw

    _SDA_BASE_ = __data_start;
    _SDA2_BASE_ = __rodata_start;

    .heap (NOLOAD) : {
        . = ALIGN(16);
        _heap = .;
        HeapBase = .;
        _heap_start = .;
        . += _HEAP_SIZE;
        _heap_end = .;
        HeapLimit = .;
    } > ddr_fw

    .stack (NOLOAD) : {
        . = ALIGN(16);
        _stack_end = .;
        . += _STACK_SIZE;
        . = ALIGN(16);
        _stack = .;
        __stack = _stack;
        . = ALIGN(16);
        _irq_stack_end = .;
        . += _IRQ_STACK_SIZE;
        . = ALIGN(16);
        __irq_stack = .;
        _supervisor_stack_end = .;
        . += _SUPERVISOR_STACK_SIZE;
        . = ALIGN(16);
        __supervisor_stack = .;
        _abort_stack_end = .;
        . += _ABORT_STACK_SIZE;
        . = ALIGN(16);
        __abort_stack = .;
        _fiq_stack_end = .;
        . += _FIQ_STACK_SIZE;
        . = ALIGN(16);
        __fiq_stack = .;
        _undef_stack_end = .;
        . += _UNDEF_STACK_SIZE;
        . = ALIGN(16);
        __undef_stack = .;
    } > ddr_fw

    _end = .;
}
