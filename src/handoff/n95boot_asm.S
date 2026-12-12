/*
 * n95boot_asm.S — ARM assembly trampoline for Nokia N95 (OMAP2420)
 *
 * ARM1136JF-S (ARMv6), same ISA as ARM1176JZF-S on N8.
 * Cache operations are identical. Only the entry addresses differ.
 *
 * At entry (supervisor mode, inside LDD DoControl):
 *   r0 = kernel entry physical address (0x80008000)
 *   r1 = DTB physical address (0x80E00000)
 *
 * ARM1136JF-S specifics vs ARM1176JZF-S:
 *   - No TrustZone (no monitor mode to worry about)
 *   - No L2 cache (simpler — no outer cache to flush)
 *   - Same CP15 cache ops as ARM1176
 *   - 16K I + 16K D caches (smaller than ARM1176's 32K)
 */

    .arch armv6
    .arm
    .section .text
    .global n95boot_trampoline
    .global n95boot_trampoline_end
    .global n95boot_trampoline_size

n95boot_trampoline:
    mov     r4, r0              @ r4 = kernel entry
    mov     r5, r1              @ r5 = DTB address

    /* Disable IRQ + FIQ */
    mrs     r0, cpsr
    orr     r0, r0, #0xC0
    msr     cpsr_c, r0

    /* Ensure SVC mode */
    mrs     r0, cpsr
    bic     r0, r0, #0x1F
    orr     r0, r0, #0x13
    msr     cpsr_c, r0

    /* Clean + invalidate D-cache (ARM1136 supports whole-cache ops) */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c14, 0

    /* DSB */
    mcr     p15, 0, r0, c7, c10, 4

    /* Invalidate I-cache */
    mcr     p15, 0, r0, c7, c5, 0

    /* Invalidate branch predictor */
    mcr     p15, 0, r0, c7, c5, 6

    /* Invalidate TLB */
    mcr     p15, 0, r0, c8, c7, 0

    /* DSB again */
    mcr     p15, 0, r0, c7, c10, 4

    /* Disable MMU + caches in SCTLR */
    mrc     p15, 0, r0, c1, c0, 0
    bic     r0, r0, #0x0005     @ clear M + C
    bic     r0, r0, #0x1000     @ clear I
    bic     r0, r0, #0x2000     @ clear V (low vectors)
    mcr     p15, 0, r0, c1, c0, 0

    /* ISB */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 4

    /* Post-MMU-off clean */
    mcr     p15, 0, r0, c7, c14, 0
    mcr     p15, 0, r0, c7, c10, 4
    mcr     p15, 0, r0, c7, c5, 0
    mcr     p15, 0, r0, c7, c5, 4

    /* ARM boot protocol */
    mov     r0, #0
    mvn     r1, #0              @ 0xFFFFFFFF = DTB mode
    mov     r2, r5              @ DTB address
    mov     pc, r4              @ jump to kernel

    b       .

n95boot_trampoline_end:

    .section .data
n95boot_trampoline_size:
    .word   n95boot_trampoline_end - n95boot_trampoline
