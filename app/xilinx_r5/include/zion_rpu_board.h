/**
 * @file zion_rpu_board.h
 * @brief Board/platform constants for the KV260 (Zynq UltraScale+ K26) Cortex-R5F build.
 * @author sandesh ghimire
 * @copyright (C) Soccentric LLC
 *
 * Every hardware constant lives here. Values marked CONFIRM are carrier-card or device-tree
 * choices that must be checked against the actual design before the first run on hardware.
 */
#ifndef ZION_RPU_BOARD_H
#define ZION_RPU_BOARD_H

/* ---- RPMsg / OpenAMP --------------------------------------------------------------------- */
#define ZION_RPU_EPT_NAME "zion-link" /**< must equal [link] endpoint_name in zion-apud.conf */
#define ZION_RPU_EPT_ADDR 1024u       /**< fixed local address; zion-apud [link] rpmsg_dst must match */

/*
 * Shared-memory layout. These MUST match, byte for byte:
 *   1. lscript.ld            (firmware image and vring/buffer carve-outs)
 *   2. rsc_table.c           (vring addresses in the resource table)
 *   3. the Linux device tree (reserved-memory node(s) and the r5f remoteproc memory-region list)
 * The defaults below are the AMD reference layout for the first R5 core in split mode.
 */
#define ZION_RPU_DDR_BASE 0x3ED00000u /* firmware image, loaded by remoteproc */
#define ZION_RPU_DDR_SIZE 0x00040000u
#define ZION_RPU_VRING_TX_ADDR 0x3ED40000u
#define ZION_RPU_VRING_RX_ADDR 0x3ED44000u
#define ZION_RPU_VRING_ALIGN 0x1000u
#define ZION_RPU_VRING_NUM_BUFFS 256u
#define ZION_RPU_SHM_POOL_ADDR 0x3ED48000u
#define ZION_RPU_SHM_POOL_SIZE 0x00100000u
#define ZION_RPU_NOTIFYID_TX 1u
#define ZION_RPU_NOTIFYID_RX 2u

/* ---- Clock -------------------------------------------------------------------------------- */
/* CONFIRM: the R5 clock for your design (K26 default 500-600 MHz). Used to turn the PMU cycle
 * counter into microseconds for I/O timing statistics. */
#define ZION_RPU_CPU_HZ 533333333u

/* ---- GPIO (PS MIO through the GPIO controller) -------------------------------------------- */
/* CONFIRM against the KV260 carrier schematic and the PMOD/RPi header assignment you use.     */
/* The pins must be assigned to the RPU domain (not owned by Linux) in the device tree/XPPU.   */
#define ZION_RPU_GPIO_INPUT_PINS                                                                                       \
    {                                                                                                                  \
        36u, 37u, 38u, 39u                                                                                             \
    } /* input bit n  <- MIO number */
#define ZION_RPU_GPIO_OUTPUT_PINS                                                                                      \
    {                                                                                                                  \
        40u, 41u, 42u, 43u                                                                                             \
    } /* output bit n+4 -> MIO number */
#define ZION_RPU_GPIO_N_INPUTS 4u
#define ZION_RPU_GPIO_N_OUTPUTS 4u
#define ZION_RPU_GPIO_DEBOUNCE_SAMPLES 5u

/* ---- Tasks ------------------------------------------------------------------------------- */
#define ZION_RPU_IO_PERIOD_US_DEFAULT 1000u
#define ZION_RPU_TASK_IO_PRIO 6u /* hard real-time loop: above everything else */
#define ZION_RPU_TASK_LINK_PRIO 4u
#define ZION_RPU_TASK_CONSOLE_PRIO 2u
#define ZION_RPU_TASK_IO_STACK_WORDS 512u
#define ZION_RPU_TASK_LINK_STACK_WORDS 1536u /* encoder/decoder buffers live on the engine, not the stack */
#define ZION_RPU_TASK_CONSOLE_STACK_WORDS 512u
#define ZION_RPU_LINK_POLL_MAX_MS 100u /* wake at least this often even with no IPI */

/* ---- Fault records ----------------------------------------------------------------------- */
#define ZION_RPU_FAULT_MAGIC 0x5A4C4654u /* "ZLFT" */

#endif /* ZION_RPU_BOARD_H */
