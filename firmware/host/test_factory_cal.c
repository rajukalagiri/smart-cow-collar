/* test_factory_cal.c — factory_cal.c (portable bench-cal path, fix #7).
 *
 * Verifies:
 *   - factory_cal_parse(): CAL / VER / ? / blank / unknown, case and
 *     whitespace handling, "CALX" and "CAL 1" are NOT CAL.
 *   - factory_cal_offset_for(): offset = 3300 - raw, accepted within
 *     +/-300 mV inclusive, rejected outside (and NULL out-pointer).
 *   - factory_cal_parse() + factory_cal_id_arg() (fw-4, collar ID):
 *     "ID <n>" parses as SET_ID; the argument is accepted only for
 *     1..300 (0 = "unset" is rejected, as are 301+, non-numbers,
 *     missing/extra tokens, and NULL). On the OLD (fw-3) code neither
 *     FACTORY_CAL_SET_ID nor factory_cal_id_arg exists, so this test
 *     cannot even compile against it (fail-on-old-code, see README
 *     FIX_LOG fw-4).
 * Exit 0 on pass, 1 on any failure.
 */
#include <stdio.h>
#include <stdint.h>
#include "factory_cal.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } \
} while (0)

int main(void)
{
    int32_t off;

    /* ---- parse ---- */
    CHECK(factory_cal_parse("CAL") == FACTORY_CAL_CAL, "CAL");
    CHECK(factory_cal_parse("cal") == FACTORY_CAL_CAL, "cal lowercase");
    CHECK(factory_cal_parse("Cal") == FACTORY_CAL_CAL, "Cal mixed case");
    CHECK(factory_cal_parse("  CAL  ") == FACTORY_CAL_CAL,
          "CAL with whitespace");
    CHECK(factory_cal_parse("CAL\r") == FACTORY_CAL_CAL, "CAL CR");
    CHECK(factory_cal_parse("CAL\n") == FACTORY_CAL_CAL, "CAL LF");
    CHECK(factory_cal_parse("VER") == FACTORY_CAL_VER, "VER");
    CHECK(factory_cal_parse("ver") == FACTORY_CAL_VER, "ver lowercase");
    CHECK(factory_cal_parse("?") == FACTORY_CAL_HELP, "? is help");
    CHECK(factory_cal_parse("  ?  ") == FACTORY_CAL_HELP, "? whitespace");
    CHECK(factory_cal_parse("") == FACTORY_CAL_NONE, "empty is NONE");
    CHECK(factory_cal_parse("   ") == FACTORY_CAL_NONE, "blank is NONE");
    CHECK(factory_cal_parse(NULL) == FACTORY_CAL_NONE, "NULL is NONE");
    CHECK(factory_cal_parse("CALX") == FACTORY_CAL_UNKNOWN,
          "CALX is NOT CAL");
    CHECK(factory_cal_parse("CAL 1") == FACTORY_CAL_UNKNOWN,
          "CAL 1 is NOT CAL (no args defined)");
    CHECK(factory_cal_parse("FOO") == FACTORY_CAL_UNKNOWN, "FOO unknown");
    CHECK(factory_cal_parse("V") == FACTORY_CAL_UNKNOWN, "V unknown");
    CHECK(factory_cal_parse("??") == FACTORY_CAL_UNKNOWN, "?? unknown");

    /* ---- ID command (fw-4) ---- */
    CHECK(factory_cal_parse("ID 42") == FACTORY_CAL_SET_ID, "ID 42");
    CHECK(factory_cal_parse("id 7") == FACTORY_CAL_SET_ID,
          "id 7 lowercase");
    CHECK(factory_cal_parse("Id 300") == FACTORY_CAL_SET_ID,
          "Id 300 mixed case");
    CHECK(factory_cal_parse("  ID  123  ") == FACTORY_CAL_SET_ID,
          "ID with whitespace");
    CHECK(factory_cal_parse("ID\t9") == FACTORY_CAL_SET_ID, "ID tab");
    CHECK(factory_cal_parse("ID 0") == FACTORY_CAL_SET_ID,
          "ID 0 parses as SET_ID (range check is id_arg's job)");
    CHECK(factory_cal_parse("ID 301") == FACTORY_CAL_SET_ID,
          "ID 301 parses as SET_ID (range check is id_arg's job)");
    CHECK(factory_cal_parse("ID") == FACTORY_CAL_UNKNOWN,
          "ID alone is UNKNOWN (no argument)");
    CHECK(factory_cal_parse("ID abc") == FACTORY_CAL_UNKNOWN,
          "ID abc is UNKNOWN (not a number)");
    CHECK(factory_cal_parse("ID 1 2") == FACTORY_CAL_UNKNOWN,
          "ID 1 2 is UNKNOWN (extra token)");
    CHECK(factory_cal_parse("ID42") == FACTORY_CAL_UNKNOWN,
          "ID42 is UNKNOWN (no space = one token)");
    CHECK(factory_cal_parse("ID 12x") == FACTORY_CAL_UNKNOWN,
          "ID 12x is UNKNOWN (trailing junk)");

    /* ---- ID argument (fw-4): 1..300 accepted, else rejected ---- */
    {
        uint16_t id;
        CHECK(factory_cal_id_arg("ID 1", &id) && id == 1,
              "ID 1 -> 1 (low edge)");
        CHECK(factory_cal_id_arg("ID 300", &id) && id == 300,
              "ID 300 -> 300 (high edge)");
        CHECK(factory_cal_id_arg("ID 42", &id) && id == 42, "ID 42 -> 42");
        CHECK(factory_cal_id_arg("id 7", &id) && id == 7,
              "id 7 lowercase -> 7");
        CHECK(factory_cal_id_arg("  ID  123  ", &id) && id == 123,
              "ID with whitespace -> 123");
        CHECK(factory_cal_id_arg("ID 042", &id) && id == 42,
              "ID 042 (leading zero) -> 42");
        id = 777;
        CHECK(!factory_cal_id_arg("ID 0", &id) && id == 777,
              "ID 0 REJECTED (0 is 'unset'), out untouched");
        id = 777;
        CHECK(!factory_cal_id_arg("ID 301", &id) && id == 777,
              "ID 301 REJECTED, out untouched");
        id = 777;
        CHECK(!factory_cal_id_arg("ID 99999", &id) && id == 777,
              "ID 99999 REJECTED, out untouched");
        CHECK(!factory_cal_id_arg("ID abc", &id),
              "ID abc REJECTED");
        CHECK(!factory_cal_id_arg("ID", &id), "ID alone REJECTED");
        CHECK(!factory_cal_id_arg("ID 1 2", &id),
              "ID 1 2 REJECTED (extra token)");
        CHECK(!factory_cal_id_arg("CAL", &id),
              "CAL is not an ID line");
        CHECK(!factory_cal_id_arg(NULL, &id), "NULL line REJECTED");
        CHECK(!factory_cal_id_arg("ID 42", NULL),
              "NULL out-pointer REJECTED");
    }

    /* ---- offset ---- */
    CHECK(factory_cal_offset_for(3300, &off) && off == 0,
          "raw 3300 -> offset 0");
    CHECK(factory_cal_offset_for(3312, &off) && off == -12,
          "raw 3312 -> offset -12");
    CHECK(factory_cal_offset_for(3288, &off) && off == 12,
          "raw 3288 -> offset +12");
    CHECK(factory_cal_offset_for(3000, &off) && off == 300,
          "raw 3000 -> offset +300 (boundary, accepted)");
    CHECK(factory_cal_offset_for(3600, &off) && off == -300,
          "raw 3600 -> offset -300 (boundary, accepted)");
    off = 777;
    CHECK(!factory_cal_offset_for(2999, &off) && off == 777,
          "raw 2999 -> offset +301 REJECTED, out untouched");
    off = 777;
    CHECK(!factory_cal_offset_for(3601, &off) && off == 777,
          "raw 3601 -> offset -301 REJECTED, out untouched");
    CHECK(!factory_cal_offset_for(2000, &off),
          "raw 2000 (dead cell) REJECTED");
    CHECK(!factory_cal_offset_for(4200, &off),
          "raw 4200 (wrong supply) REJECTED");
    CHECK(!factory_cal_offset_for(3300, NULL),
          "NULL out-pointer rejected");

    if (failures == 0) printf("RESULT: PASS — factory_cal\n");
    else printf("RESULT: FAIL — %d check(s) failed\n", failures);
    return failures ? 1 : 0;
}
