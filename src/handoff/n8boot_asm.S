/*
 * n8boot_asm.S — ARM assembly trampoline for Symbian→Linux handoff
 *
 * Nokia N8 (RapuYama D2800, ARM1176JZF-S, ARMv6K)
 *
 * Called from supervisor mode (inside the LDD's DoControl handler).
 * At entry:
 *   r0 = kernel entry physical address (normally 0x11608000)
 *   r1 = DTB physical address (normally 0x12400000)
 *
 * This code:
 *   1. Saves kernel/DTB addresses
 *   2. Disables IRQ + FIQ
 *   3. Cleans + invalidates entire L1 D-cache
 *   4. Invalidates entire L1 I-cache
 *   5. Drains write buffer (DSB)
 *   6. Invalidates unified TLB
 *   7. Disables MMU, D-cache, I-cache via CP15 SCTLR
 *   8. Flushes prefetch buffer (ISB)
 *   9. Sets ARM boot protocol registers:
 *        r0 = 0
 *        r1 = 0xFFFFFFFF (use DTB, not ATAGS)
 *        r2 = DTB physical address
 *   10. Branches to kernel entry point
 *
 * ARM1176JZF-S (ARMv6K) specific:
 *   - Cache clean: c7,c14,0 (clean+invalidate entire D-cache by set/way)
 *     But there's no "clean entire" in ARMv6 — must iterate sets/ways.
 *     Shortcut: c7,c10,0 = clean entire D-cache (deprecated but works on
 *     ARM1176). ARM ARM DDI0301H section 3.2.22.
 *   - Actually ARM1176 has: MCR p15,0,Rd,c7,c6,0  = invalidate entire D-cache
 *                           MCR p15,0,Rd,c7,c10,0 = clean entire D-cache
 *                           MCR p15,0,Rd,c7,c14,0 = clean+invalidate entire D-cache
 *   - I-cache invalidate: c7,c5,0
 *   - Write buffer drain: c7,c10,4 (DSB equivalent on ARMv6)
 *   - Prefetch flush: c7,c5,4 (ISB equivalent on ARMv6)
 *   - TLB invalidate: c8,c7,0 (unified TLB)
 *   - SCTLR: c1,c0,0 — bit 0=MMU, bit 2=D-cache, bit 12=I-cache
 *
 * MUST be position-independent (runs at KTrampolinePhys = 0x11604000).
 * Total size: ~128 bytes.
 */

    .arch armv6k
    .arm
    .section .text
    .global n8boot_trampoline
    .global n8boot_trampoline_end
    .global n8boot_trampoline_size

n8boot_trampoline:
    /* ── Save arguments ── */
    mov     r4, r0              @ r4 = kernel entry physical address
    mov     r5, r1              @ r5 = DTB physical address

    /* ── Step 1: Disable IRQ + FIQ ── */
    mrs     r0, cpsr
    orr     r0, r0, #0xC0      @ set I + F bits (disable IRQ + FIQ)
    msr     cpsr_c, r0

    /* ── Step 2: Enter SVC mode (should already be there from LDD) ── */
    mrs     r0, cpsr
    bic     r0, r0, #0x1F      @ clear mode bits
    orr     r0, r0, #0x13      @ SVC mode = 0x13
    msr     cpsr_c, r0

    /* ── Step 3: Clean + invalidate entire L1 D-cache ──
     * ARM1176JZF-S supports the "clean + invalidate entire D-cache"
     * operation via MCR p15,0,Rd,c7,c14,0 (deprecated in ARMv7 but
     * fully functional on ARMv6K). */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c14, 0     @ clean + invalidate entire D-cache

    /* ── Step 4: Drain write buffer (DSB on ARMv6) ── */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c10, 4     @ data synchronization barrier

    /* ── Step 5: Invalidate entire I-cache ── */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 0      @ invalidate entire I-cache

    /* ── Step 6: Invalidate branch predictor ── */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 6      @ invalidate branch predictor array

    /* ── Step 7: Invalidate entire TLB ── */
    mov     r0, #0
    mcr     p15, 0, r0, c8, c7, 0      @ invalidate unified TLB

    /* ── Step 8: Data synchronization barrier again ── */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c10, 4     @ DSB

    /* ── Step 9: Disable MMU, D-cache, I-cache ──
     * SCTLR (System Control Register), CP15 c1,c0,0:
     *   bit 0  = M (MMU enable)
     *   bit 2  = C (D-cache enable)
     *   bit 12 = I (I-cache enable)
     *   bit 13 = V (high vectors, clear for 0x00000000 vectors)
     *   bit 29 = AF (access flag, clear)
     * We clear M, C, I, V. Keep everything else as-is. */
    mrc     p15, 0, r0, c1, c0, 0      @ read SCTLR
    bic     r0, r0, #0x0005            @ clear M (bit 0) + C (bit 2)
    bic     r0, r0, #0x1000            @ clear I (bit 12)
    bic     r0, r0, #0x2000            @ clear V (bit 13) — low vectors
    mcr     p15, 0, r0, c1, c0, 0      @ write SCTLR — MMU OFF

    /* ── Step 10: Prefetch flush (ISB on ARMv6) ── */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c5, 4      @ prefetch flush / ISB

    /* ── Step 11: Post-MMU-off cache clean ──
     * With MMU off, we're running from physical addresses now.
     * One more cache clean to ensure nothing stale remains. */
    mov     r0, #0
    mcr     p15, 0, r0, c7, c14, 0     @ clean + invalidate entire D-cache
    mcr     p15, 0, r0, c7, c10, 4     @ DSB
    mcr     p15, 0, r0, c7, c5, 0      @ invalidate I-cache
    mcr     p15, 0, r0, c7, c5, 4      @ ISB

    /* ── Step 12: ARM Linux boot protocol ──
     *   r0 = 0
     *   r1 = machine type (0xFFFFFFFF = DTB, ignore ATAGS)
     *   r2 = physical address of DTB blob
     * Then branch to kernel entry point. */
    mov     r0, #0
    mvn     r1, #0                      @ r1 = 0xFFFFFFFF
    mov     r2, r5                      @ r2 = DTB physical address
    mov     pc, r4                      @ jump to kernel — POINT OF NO RETURN

    /* Should never reach here */
    b       .

n8boot_trampoline_end:

    .section .data
n8boot_trampoline_size:
    .word   n8boot_trampoline_end - n8boot_trampoline
