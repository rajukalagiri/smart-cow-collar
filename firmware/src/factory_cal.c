/* factory_cal.c — portable bench-calibration parser + offset math.
 * See factory_cal.h for the command set and the bench procedure.
 */
#include "factory_cal.h"
#include <stddef.h>

static int is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

static char lower(char c)
{
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

factory_cal_cmd_t factory_cal_parse(const char *line)
{
    const char *p;
    size_t len;
    if (line == NULL) return FACTORY_CAL_NONE;
    p = line;
    while (is_space(*p)) p++;
    if (*p == '\0') return FACTORY_CAL_NONE;
    /* Token length (to the next space or end). */
    len = 0;
    while (p[len] != '\0' && !is_space(p[len])) len++;
    /* "ID" takes exactly one decimal argument (v4.4-fw-4): the
     * argument is the second token; anything after it except
     * whitespace -> UNKNOWN ("ID 1 2" is not an ID command). */
    if (len == 2 && lower(p[0]) == 'i' && lower(p[1]) == 'd') {
        size_t i = len;
        size_t digits = 0;
        while (is_space(p[i])) i++;
        while (p[i] >= '0' && p[i] <= '9') { i++; digits++; }
        if (digits == 0) return FACTORY_CAL_UNKNOWN;  /* "ID" alone */
        while (p[i] != '\0') {
            if (!is_space(p[i])) return FACTORY_CAL_UNKNOWN;
            i++;
        }
        return FACTORY_CAL_SET_ID;
    }
    /* Anything after the token except whitespace -> UNKNOWN
     * (e.g. "CAL 1" is not CAL: no arguments are defined). */
    {
        size_t i = len;
        while (p[i] != '\0') {
            if (!is_space(p[i])) return FACTORY_CAL_UNKNOWN;
            i++;
        }
    }
    if (len == 3
        && lower(p[0]) == 'c' && lower(p[1]) == 'a' && lower(p[2]) == 'l')
        return FACTORY_CAL_CAL;
    if (len == 3
        && lower(p[0]) == 'v' && lower(p[1]) == 'e' && lower(p[2]) == 'r')
        return FACTORY_CAL_VER;
    if (len == 1 && p[0] == '?')
        return FACTORY_CAL_HELP;  /* '?' is help: VER + command list */
    return FACTORY_CAL_UNKNOWN;
}

/* Extract the ID argument from an "ID <n>" line. Re-validates the
 * whole line from scratch (does not trust a prior parse): first
 * token "ID" (case-insensitive), exactly one run of decimal digits,
 * then only whitespace. Accumulates with an early stop above the
 * maximum so a huge number cannot overflow the accumulator. */
int factory_cal_id_arg(const char *line, uint16_t *id_out)
{
    const char *p;
    uint32_t v = 0;
    size_t digits = 0;
    if (line == NULL || id_out == NULL) return 0;
    p = line;
    while (is_space(*p)) p++;
    if (lower(p[0]) != 'i' || lower(p[1]) != 'd'
        || !is_space(p[2]))
        return 0;
    p += 2;
    while (is_space(*p)) p++;
    while (*p >= '0' && *p <= '9') {
        digits++;
        v = v * 10u + (uint32_t)(*p - '0');
        if (v > FACTORY_CAL_ID_MAX) return 0;  /* above range */
        p++;
    }
    if (digits == 0) return 0;
    while (*p != '\0') {
        if (!is_space(*p)) return 0;
        p++;
    }
    if (v < FACTORY_CAL_ID_MIN) return 0;  /* 0 is "unset", rejected */
    *id_out = (uint16_t)v;
    return 1;
}

int factory_cal_offset_for(int32_t raw_mv, int32_t *offset_out)
{
    int32_t off;
    if (offset_out == NULL) return 0;
    off = (int32_t)FACTORY_CAL_TARGET_MV - raw_mv;
    if (off > FACTORY_CAL_MAX_OFFSET_MV
        || off < -FACTORY_CAL_MAX_OFFSET_MV)
        return 0;  /* rejected: wrong supply or a divider fault */
    *offset_out = off;
    return 1;
}
