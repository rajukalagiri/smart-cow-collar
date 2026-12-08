/* collar.h — Smart Cow Collar v4.4 firmware: shared config and pin map.
 *
 * Source: v4.4-pcb/README.md (GPIO assignment, register table, guard,
 * payload) + v4.4-pcb/POWER_BUDGET.md. Do not change the pin map without
 * changing the board — the pins below ARE the v4.4 schematic.
 */
#ifndef COLLAR_H
#define COLLAR_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

/* ------------------------------------------------------------------ chip */
#define COLLAR_CHIP_PHY6252      1   /* Ai-Thinker PB-03F = Phyplus PHY6252 */
#define COLLAR_FW_VERSION        "v4.5-fw-2"  /* fix round: round-4
                                        * list (reviewer) — second fix
                                        * round of v4.5 (parent v4.4
                                        * frozen at fw-4, the Drive
                                        * version); see README
                                        * FIX_LOG v4.5-fw-1 */
#define COLLAR_FLASH_KB          256
#define COLLAR_SRAM_KB           64

/* ------------------------------------------------------- PB-03F GPIO pins
 * (README "GPIO assignment", PB-03F datasheet Table 6).
 * These are the PHY6252 GPIO numbers (P0..P34), NOT the module pin numbers.
 * The SDK gpio_pin_e enum uses DIFFERENT numbers (GPIO_P11 = 7, NOT 11 —
 * the old comment said "the same numbers", which was wrong; review B16).
 * Never pass a PIN_* value straight to an SDK call — everything goes
 * through collar_gpio_pin() in hal_phy6252.h.
 */
#define PIN_I2C_SCL              11  /* P11 -> DW12 SCL, bit-banged I2C */
#define PIN_I2C_SDA              14  /* P14 -> DW12 SDA, bit-banged I2C */
#define PIN_ACC_INT1             7   /* P7  -> DW12 INT1 (wake/activity) */
#define PIN_ACC_INT2             24  /* P24 -> DW12 INT2 (FIFO watermark) */
#define PIN_VBAT_ADC             23  /* P23 -> VBAT divider midpoint + C7 */
#define PIN_VBAT_EN              31  /* P31 -> VBAT_EN (drives R14 only) */
#define PIN_LED                  18  /* P18 -> red LED D1 */
#define PIN_TAMPER               32  /* P32 -> tamper loop (DNP in Cheapest) */
#define PIN_SUP_OUT              34  /* P34 -> TPS3839 SUP_OUT (Safer only) */
#define PIN_SWDIO                2   /* P2  -> SWDIO (TC2030 J3) */
#define PIN_SWCLK                3   /* P3  -> SWCLK (TC2030 J3) */
#define PIN_UART_RX              10  /* P10 -> UART RX (TC2030 J3) */
#define PIN_UART_TX              9   /* P9  -> UART TX (TC2030 J3) */

/* ------------------------------------------------------------- DW12 (U2) */
#define DW12_I2C_ADDR            0x18  /* 7-bit, SA0 tied to GND (v2.1) */
#define DW12_WHO_AM_I            0x44
#define DW12_FS_G                2     /* +/-2 g full scale */
#define DW12_LSB_MG_X1000        977   /* 1 LSB = 4/4096 g = 0.977 mg */

/* Sampling: 12.5 Hz default (25 Hz is a build flag). */
#define COLLAR_ODR_HZ            12.5f
#define COLLAR_ODR_HZ_25         25.0f
#define COLLAR_WIN_SEC           10
#define COLLAR_WIN_SAMPLES       125   /* 12.5 Hz x 10 s */
#define COLLAR_FIFO_FTH          31    /* FIFO_CTRL FTH: INT2 at >=31 samples */
#define COLLAR_FIFO_BURST_BYTES  (COLLAR_FIFO_FTH * 6)

/* ------------------------------------------------------------ battery guard
 * (README §3.3 / brief §2.1. Thresholds are on the RESTING reading.) */
#define GUARD_V_OK_MV            3300  /* >= : normal (state) */
#define GUARD_V_RADIO_OFF_MV     3050  /* <  : radio off, deep sleep */
#define GUARD_V_RESUME_MV        3100  /* resume above (50 mV hysteresis) */
/* Flash gate latch (review B8, fix #7): the flash-write permission is
 * a separate latch from the state, with +30 mV hysteresis — it SETS
 * at >= 3330 mV and CLEARS at < 3300 mV. The state returns to NORMAL
 * at >= 3300 mV, but flash stays gated until 3330 mV, so a cell
 * hovering at the threshold cannot flap flash writes on and off. */
#define GUARD_V_FLASH_ON_MV      3330  /* flash latch sets at/above */
#define GUARD_V_FLASH_OFF_MV     3300  /* flash latch clears below */
#define GUARD_RECHECK_SEC        60    /* re-check interval while radio off */
#define GUARD_SETTLE_MS          45    /* P31 LOW settle, SLEEP not busy-wait */
#define GUARD_IGNORE_AFTER_TX_MS 150   /* ignore VBAT samples this soon after TX */
#define GUARD_FLASH_CHUNK_MS     2     /* max flash-write chunk */
#define GUARD_FLASH_CHUNK_GAP_MS 50    /* sleep between chunks */
/* VBAT divider: R13/R14 1M/1M from VDD, so VBAT_ADC = VDD/2. */
#define VBAT_DIVIDER_NUM         2
#define VBAT_DIVIDER_DEN         1
/* Battery byte: 10 mV steps above 2.5 V. */
#define BATT_BYTE_BASE_MV        2500
#define BATT_BYTE_STEP_MV        10

/* ---------------------------------------------------------------- payload
 * 12-byte payload per minute (README §3.4 / brief §2.3). The advert
 * length PAYLOAD_ADV_DATA_LEN is owned by payload.h (its LAYOUT NOTE
 * demands an explicit change on any growth) — it is NOT defined here,
 * so the two files cannot drift apart again (fw-3 left 19 here while
 * payload.h said 21). */
#define PAYLOAD_LEN              12
#define PAYLOAD_COMPANY_ID       0xFFFF  /* TEST ONLY — production needs a
                                           * registered Bluetooth company ID */
#define COLLAR_ADV_INTERVAL_DEF_MS 10000 /* 10 s adverts default (2 s option) */
#define COLLAR_ADV_INTERVAL_FAST_MS 2000

/* -------------------------------------------------------------- classifier */
#define COLLAR_STANDING_REF_DAYS 14   /* baseline the sim uses; the collar
                                        * approximates it with a slow EMA
                                        * (see classifier.c) */

/* Build flags (set in the Keil project / Makefile, not here). */
#ifndef COLLAR_ODR_25HZ
#define COLLAR_ODR_25HZ          0     /* 0 = 12.5 Hz default, 1 = 25 Hz */
#endif
#ifndef COLLAR_VARIANT_SAFER
#define COLLAR_VARIANT_SAFER     0     /* 0 = Cheapest, 1 = Safer (U6 fitted) */
#endif
#ifndef COLLAR_TAMPER_FITTED
#define COLLAR_TAMPER_FITTED     0     /* P32 tamper loop (DNP in Cheapest) */
#endif

#endif /* COLLAR_H */
