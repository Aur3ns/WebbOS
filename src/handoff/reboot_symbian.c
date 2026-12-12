/*
 * reboot_symbian.c — Reboot from Linux back to Symbian on Nokia N8
 *
 * From rapuyama-linux: write 0x0E to the SoC startup-mode register,
 * then trigger a software reset. The bootloader reads the startup mode
 * and boots Symbian instead of trying to find a Linux kernel.
 *
 * Startup mode register address: part of the RapuYama power management
 * controller. On E6 this is known; on N8 it should be the same SoC.
 *
 * Usage: reboot_symbian
 *   (requires root for /dev/mem access)
 *
 * Alternative: just let a watchdog fire — SoC always boots Symbian
 * after a watchdog reset (default startup mode = 0).
 */

#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/reboot.h>
#include <stdint.h>

/*
 * Startup mode register.
 * On RapuYama: a persistent scratch register in the power management
 * block that survives warm reset. The bootloader reads it at startup.
 *
 * Value 0x00 = normal Symbian boot
 * Value 0x0E = "reboot to Symbian" flag from rapuyama-linux
 *
 * Address TBD for N8 — using E6 value as reference.
 * This register is in the always-on power domain.
 *
 * ponytail: address placeholder, calibrate on HW
 */
#define STARTUP_MODE_PHYS   0x20033400  /* TBD — approximate */
#define STARTUP_MODE_VALUE  0x0E
#define PAGE_SIZE_          4096

int main(void)
{
    int fd;
    void *map;
    volatile uint32_t *reg;
    uint32_t page_base;
    uint32_t page_offset;

    printf("[reboot_symbian] Nokia N8 — returning to Symbian\n");

    fd = open("/dev/mem", O_RDWR | O_SYNC);
    if (fd < 0) {
        perror("[reboot_symbian] Cannot open /dev/mem (need root)");
        printf("[reboot_symbian] Alternative: just run 'reboot' — "
               "watchdog reset boots Symbian by default\n");
        return 1;
    }

    page_base = STARTUP_MODE_PHYS & ~(PAGE_SIZE_ - 1);
    page_offset = STARTUP_MODE_PHYS & (PAGE_SIZE_ - 1);

    map = mmap(NULL, PAGE_SIZE_, PROT_READ | PROT_WRITE, MAP_SHARED,
               fd, page_base);
    if (map == MAP_FAILED) {
        perror("[reboot_symbian] mmap failed");
        close(fd);
        return 1;
    }

    reg = (volatile uint32_t *)((char *)map + page_offset);

    printf("[reboot_symbian] Writing 0x%02X to startup mode @ 0x%08X\n",
           STARTUP_MODE_VALUE, STARTUP_MODE_PHYS);
    *reg = STARTUP_MODE_VALUE;

    munmap(map, PAGE_SIZE_);
    close(fd);

    printf("[reboot_symbian] Triggering reboot...\n");
    sync();
    reboot(0x01234567);  /* RB_AUTOBOOT */

    /* Shouldn't reach here */
    printf("[reboot_symbian] reboot() failed, trying watchdog timeout\n");
    return 1;
}
