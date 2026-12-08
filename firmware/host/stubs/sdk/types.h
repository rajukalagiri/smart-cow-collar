/* HOST-ONLY stub SDK headers (host/stubs/sdk/).
 *
 * These are NOT the Phyplus SDK. They exist for one purpose: letting
 * host gcc -fsyntax-only parse the target-only sources (hal_phy6252.c,
 * app_main.c) without Keil or the SDK. Every declaration below copies
 * the name/signature of the real SDK header it stands in for (see
 * docs/SDK_NOTES.md for the real header + line); the bodies are empty
 * stubs and must never be linked into anything. If a stub signature
 * drifts from the real SDK, the syntax check passes but the Keil build
 * fails — re-verify against the real headers after any SDK change.
 */
#ifndef STUB_TYPES_H
#define STUB_TYPES_H
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
typedef uint8_t uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef int8_t int8;
typedef int16_t int16;
typedef int32_t int32;
typedef uint8_t bStatus_t;
#define SUCCESS 0
#define FAILURE 1
#define TRUE 1
#define FALSE 0
#define BIT(n) (1u << (n))
#endif
