/* Stub of SDK components/driver/flash/flash.h (verified declarations only). */
#ifndef STUB_FLASH_H
#define STUB_FLASH_H
#include "types.h"
#define FLASH_BASE_ADDR 0x11000000
extern int spif_write(uint32_t addr, uint8_t *data, uint32_t size);
extern int spif_read(uint32_t addr, uint8_t *data, uint32_t size);
extern int spif_erase_sector(unsigned int addr);
extern int hal_flash_write(uint32_t addr, uint8_t *data, uint32_t size);
extern int hal_flash_read(uint32_t addr, uint8_t *data, uint32_t size);
extern int hal_flash_erase_sector(unsigned int addr);
#endif
