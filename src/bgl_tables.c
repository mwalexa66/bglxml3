/******************************************************************************
 * MIT License
 *
 * Copyright (c) 2004-2026 Alessandro G. Antonini (Dogging God in Thailand)
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

/**
 * @file bgl_tables.c
 * @brief Hardened lookup tables, packed identifier/GUID decoders, and section
 *        bitset parsers.
 */

#include "bgl_tables.h"
#include <math.h>

#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/* =========================================================================
 * Static Lookup Tables
 * ========================================================================= */

static const char * const g_ndb_types[] = {
    "COMPASS_POINT", "MH", "H", "HH"
};

static const char * const g_vor_types[] = {
    "UNKNOWN", "TERMINAL", "LOW", "HIGH", "ILS", "VOT"
};

static const char * const g_wpt_types[] = {
    "UNNAMED", "NAMED", "UNNAMED", "VOR", "NDB", "OFFROUTE", "IAF", "FAF"
};

static const char * const g_route_types[] = {
    "BOTH", "VICTOR", "JET", "BOTH"
};

static const char * const g_marker_types[] = {
    "INNER", "MIDDLE", "OUTER", "BACKCOURSE"
};

static const char * const g_com_types[] = {
    "UNKNOWN", "ATIS", "MULTICOM", "UNICOM", "CTAF",
    "GROUND", "TOWER", "CLEARANCE", "APPROACH", "DEPARTURE",
    "CENTER", "FSS", "AWOS", "ASOS", "CLEARANCE_PRE_TAXI",
    "REMOTE_CLEARANCE_DELIVERY"
};

static const char * const g_complexity_types[] = {
    "VERY_SPARSE", "SPARSE", "NORMAL", "DENSE",
    "VERY_DENSE", "EXTREMELY_DENSE"
};

static const char * const g_weather_types[] = {
    "RIDGE_LIFT", "NONDIRECTIONAL_TURBULENCE",
    "DIRECTIONAL_TURBULENCE", "THERMAL"
};

static const char * const g_designators[] = {
    "NONE", "LEFT", "RIGHT", "CENTER", "WATER", "A", "B"
};

static const char * const g_surfaces[] = {
    "CONCRETE",    /* 0x00 */
    "GRASS",       /* 0x01 */
    "WATER",       /* 0x02 */
    "UNKNOWN",     /* 0x03 */
    "ASPHALT",     /* 0x04 */
    "UNKNOWN",     /* 0x05 */
    "UNKNOWN",     /* 0x06 */
    "CLAY",        /* 0x07 */
    "SNOW",        /* 0x08 */
    "ICE",         /* 0x09 */
    "UNKNOWN",     /* 0x0A */
    "UNKNOWN",     /* 0x0B */
    "DIRT",        /* 0x0C */
    "CORAL",       /* 0x0D */
    "GRAVEL",      /* 0x0E */
    "OIL_TREATED", /* 0x0F */
    "STEEL_MATS",  /* 0x10 */
    "BITUMINOUS",  /* 0x11 */
    "BRICK",       /* 0x12 */
    "MACADAM",     /* 0x13 */
    "PLANKS",      /* 0x14 */
    "SAND",        /* 0x15 */
    "SHALE",       /* 0x16 */
    "TARMAC",      /* 0x17 */
    "UNKNOWN"      /* 0x18 */
};

static const char * const g_start_types[] = {
    "RUNWAY", "RUNWAY", "WATER", "HELIPAD"
};

static const char * const g_vasi_types[] = {
    "NONE", "VASI21", "VASI31", "VASI22", "VASI32", "VASI23", "VASI33",
    "PAPI2", "PAPI4", "TRICOLOR", "PVASI", "TVASI", "BALL", "APAP"
};

static const char * const g_approach_types[] = {
    "NONE", "GPS", "VOR", "NDB", "ILS", "LOCALIZER", "SDF",
    "LDA", "VORDME", "NDBDME", "RNAV", "LOCALIZER_BACKCOURSE"
};

static const char * const g_applight_systems[] = {
    "NONE", "ODALS", "MALSF", "MALSR", "SSALF", "SSALR", "ALSF1", "ALSF2",
    "RAIL", "CALVERT", "CALVERT2", "MALS", "SALS", "SALSF", "SSALS", "SSALS"
};

static const char * const g_twp_types[] = {
    "NORMAL",                  /* 1 */
    "HOLD_SHORT",              /* 2 */
    "UNKNOWN",                 /* 3 */
    "ILS_HOLD_SHORT",          /* 4 */
    "HOLD_SHORT_NO_DRAW",      /* 5 (FSX) */
    "ILS_HOLD_SHORT_NO_DRAW"   /* 6 (FSX) */
};

static const char * const g_tpath_types[] = {
    "TAXI",    /* 1 */
    "RUNWAY",  /* 2 */
    "PARKING", /* 3 */
    "PATH",    /* 4 */
    "CLOSED",  /* 5 */
    "VEHICLE"  /* 6 (FSX) */
};

static const char * const g_tpath_edges[] = {
    "NONE", "SOLID", "DASHED", "SOLID_DASHED"
};

static const char * const g_heli_types[] = {
    "NONE", "H", "SQUARE", "CIRCLE", "MEDICAL"
};

static const char * const g_parking_names[] = {
    "NONE", "PARKING", "N_PARKING", "NE_PARKING", "E_PARKING",
    "SE_PARKING", "S_PARKING", "SW_PARKING", "W_PARKING", "NW_PARKING",
    "GATE", "DOCK"
};

static const char * const g_parking_types[] = {
    "NONE",
    "RAMP_GA", "RAMP_GA_SMALL", "RAMP_GA_MEDIUM", "RAMP_GA_LARGE",
    "RAMP_CARGO", "RAMP_MIL_CARGO", "RAMP_MIL_COMBAT",
    "GATE_SMALL", "GATE_MEDIUM", "GATE_HEAVY",
    "DOCK_GA", "FUEL", "VEHICLE"
};

static const char * const g_pushback_types[] = {
    "NONE", "LEFT", "RIGHT", "BOTH"
};

static const char * const g_leg_types[] = {
    "AF", "CA", "CD", "CF", "CI", "CR", "DF", "FA", "FC", "FD", "FM",
    "HA", "HF", "HM", "IF", "PI", "RF", "TF", "VA", "VD", "VI", "VM", "VR"
};

static const char * const g_fix_types[] = {
    "VOR",               /* 2 */
    "NDB",               /* 3 */
    "TERMINAL_NDB",      /* 4 */
    "WAYPOINT",          /* 5 */
    "TERMINAL_WAYPOINT", /* 6 */
    "TERMINAL_WAYPOINT", /* 7 */
    "LOCALIZER",         /* 8 */
    "RUNWAY"             /* 9 */
};

static const char * const g_rwy_named_numbers[] = {
    "NORTH", "NORTHEAST", "EAST", "SOUTHEAST",
    "SOUTH", "SOUTHWEST", "WEST", "NORTHWEST"
};

static const char * const g_boundary_types[] = {
    "NONE", "CENTER", "CLASS_A", "CLASS_B", "CLASS_C", "CLASS_D",
    "CLASS_E", "CLASS_F", "CLASS_G", "TOWER", "CLEARANCE", "GROUND",
    "DEPARTURE", "APPROACH", "MOA", "RESTRICTED", "PROHIBITED",
    "WARNING", "ALERT", "DANGER", "NATIONAL_PARK", "MODEC", "RADAR",
    "TRAINING"
};

static const char * const g_boundary_alt_types[] = {
    "UNKNOWN", "MEAN_SEA_LEVEL", "ABOVE_GROUND_LEVEL", "UNLIMITED"
};

static const char * const g_beacon_types[] = {
    "CIVILIAN", "MILITARY"
};

static const char * const g_beacon_bases[] = {
    "AIRPORT", "SEA_BASE", "HELIPORT"
};

static const char * const g_days_of_week[] = {
    "ANY", "SUNDAY", "MONDAY", "TUESDAY",
    "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"
};

static const char * const g_dst_regions[] = {
    "NONE", "BRITAIN", "CANADA", "CENTRAL_EUROPE", "EASTERN_EUROPE", "USA"
};

static const char * const g_section_names[] = {
    "airport",
    "vor",
    "ndb",
    "mkb",
    "boundary",
    "waypoint",
    "geopol",
    "scenery",
    "namelist",
    "modeldata",
    "exclusion",
    "timezone"
};

static const char g_region_charset[] = "  0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";

/* =========================================================================
 * Bounds-Checked Lookup Functions
 * ========================================================================= */

const char BGL_API *bgl_str_ndb_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_ndb_types)) ? g_ndb_types[v] : "H";
}

const char BGL_API *bgl_str_vor_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_vor_types)) ? g_vor_types[v] : "LOW";
}

const char BGL_API *bgl_str_wpt_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_wpt_types)) ? g_wpt_types[v] : "UNNAMED";
}

const char BGL_API *bgl_str_route_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_route_types)) ? g_route_types[v] : "BOTH";
}

const char BGL_API *bgl_str_marker_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_marker_types)) ? g_marker_types[v] : "OUTER";
}

const char BGL_API *bgl_str_com_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_com_types)) ? g_com_types[v] : "UNICOM";
}

const char BGL_API *bgl_str_complexity(unsigned int v)
{
    return (v < ARRAY_LEN(g_complexity_types)) ? g_complexity_types[v] : "VERY_SPARSE";
}

const char BGL_API *bgl_str_weather_type(unsigned int v)
{
    if (v >= 1U && (v - 1U) < ARRAY_LEN(g_weather_types)) {
        return g_weather_types[v - 1U];
    }
    return "THERMAL";
}

const char BGL_API *bgl_str_bool(int v)
{
    return v ? "TRUE" : "FALSE";
}

const char BGL_API *bgl_str_yesno(int v)
{
    return v ? "YES" : "NO";
}

const char BGL_API *bgl_str_designator(unsigned int v)
{
    return (v < ARRAY_LEN(g_designators)) ? g_designators[v] : "NONE";
}

const char BGL_API *bgl_str_surface(unsigned int v)
{
    if (v == 0xFEU) {
        return "UNKNOWN";
    }
    return (v < ARRAY_LEN(g_surfaces)) ? g_surfaces[v] : "UNKNOWN";
}

const char BGL_API *bgl_str_start_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_start_types)) ? g_start_types[v] : "RUNWAY";
}

const char BGL_API *bgl_str_vasi_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_vasi_types)) ? g_vasi_types[v] : "NONE";
}

const char BGL_API *bgl_str_approach_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_approach_types)) ? g_approach_types[v] : "GPS";
}

const char BGL_API *bgl_str_applight_system(unsigned int v)
{
    return (v < ARRAY_LEN(g_applight_systems)) ? g_applight_systems[v] : "NONE";
}

const char BGL_API *bgl_str_twp_type(unsigned int v)
{
    if (v >= 1U && (v - 1U) < ARRAY_LEN(g_twp_types)) {
        return g_twp_types[v - 1U];
    }
    return "NORMAL";
}

const char BGL_API *bgl_str_tpath_type(unsigned int v)
{
    if (v >= 1U && (v - 1U) < ARRAY_LEN(g_tpath_types)) {
        return g_tpath_types[v - 1U];
    }
    return "TAXI";
}

const char BGL_API *bgl_str_tpath_edge(unsigned int v)
{
    return (v < ARRAY_LEN(g_tpath_edges)) ? g_tpath_edges[v] : "NONE";
}

const char BGL_API *bgl_str_heli_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_heli_types)) ? g_heli_types[v] : "NONE";
}

const char BGL_API *bgl_str_parking_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_parking_types)) ? g_parking_types[v] : "NONE";
}

const char BGL_API *bgl_str_pushback(unsigned int v)
{
    return (v < ARRAY_LEN(g_pushback_types)) ? g_pushback_types[v] : "NONE";
}

const char BGL_API *bgl_str_leg_type(unsigned int v)
{
    if (v >= 1U && (v - 1U) < ARRAY_LEN(g_leg_types)) {
        return g_leg_types[v - 1U];
    }
    return "TF";
}

const char BGL_API *bgl_str_fix_type(unsigned int v)
{
    if (v >= 2U && (v - 2U) < ARRAY_LEN(g_fix_types)) {
        return g_fix_types[v - 2U];
    }
    return "TERMINAL_WAYPOINT";
}

const char BGL_API *bgl_str_boundary_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_boundary_types)) ? g_boundary_types[v] : "NONE";
}

const char BGL_API *bgl_str_boundary_alt_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_boundary_alt_types)) ? g_boundary_alt_types[v] : "UNKNOWN";
}

const char BGL_API *bgl_str_beacon_type(unsigned int v)
{
    return (v < ARRAY_LEN(g_beacon_types)) ? g_beacon_types[v] : "CIVILIAN";
}

const char BGL_API *bgl_str_beacon_base(unsigned int v)
{
    return (v < ARRAY_LEN(g_beacon_bases)) ? g_beacon_bases[v] : "AIRPORT";
}

const char BGL_API *bgl_str_day_of_week(unsigned int v)
{
    return (v < ARRAY_LEN(g_days_of_week)) ? g_days_of_week[v] : "ANY";
}

const char BGL_API *bgl_str_dst_region(unsigned int v)
{
    return (v < ARRAY_LEN(g_dst_regions)) ? g_dst_regions[v] : "NONE";
}

const char BGL_API *bgl_str_section_name(bgl_section_bit bit)
{
    if ((int)bit >= 0 && (size_t)bit < ARRAY_LEN(g_section_names)) {
        return g_section_names[(size_t)bit];
    }
    return "unknown";
}

const char BGL_API *bgl_str_sim_version(bgl_sim_version v)
{
    switch (v) {
        case BGL_SIM_FS9:      return "FS2004";
        case BGL_SIM_FSX:      return "FSX";
        case BGL_SIM_P3DV4:    return "P3Dv4";
        case BGL_SIM_P3DV5:    return "P3Dv5";
        case BGL_SIM_MSFS2020: return "MSFS2020";
        case BGL_SIM_MSFS2024: return "MSFS2024";
        default:               return "AUTO";
    }
}

int BGL_API bgl_sim_version_from_name(const char *name)
{
    if (name == NULL || *name == '\0') {
        return -1;
    }
    if (dg_strcasecmp(name, "auto") == 0) {
        return (int)BGL_SIM_AUTO;
    }
    if (dg_strcasecmp(name, "fs9") == 0 || dg_strcasecmp(name, "fs2004") == 0) {
        return (int)BGL_SIM_FS9;
    }
    if (dg_strcasecmp(name, "fsx") == 0 ||
        dg_strcasecmp(name, "p3d") == 0 ||
        dg_strcasecmp(name, "p3d1") == 0 || dg_strcasecmp(name, "p3dv1") == 0 ||
        dg_strcasecmp(name, "p3d2") == 0 || dg_strcasecmp(name, "p3dv2") == 0 ||
        dg_strcasecmp(name, "p3d3") == 0 || dg_strcasecmp(name, "p3dv3") == 0) {
        return (int)BGL_SIM_FSX;
    }
    if (dg_strcasecmp(name, "p3d4") == 0 || dg_strcasecmp(name, "p3dv4") == 0) {
        return (int)BGL_SIM_P3DV4;
    }
    if (dg_strcasecmp(name, "p3d5") == 0 || dg_strcasecmp(name, "p3dv5") == 0 ||
        dg_strcasecmp(name, "p3d6") == 0 || dg_strcasecmp(name, "p3dv6") == 0) {
        return (int)BGL_SIM_P3DV5;
    }
    if (dg_strcasecmp(name, "msfs") == 0 || dg_strcasecmp(name, "msfs2020") == 0 ||
        dg_strcasecmp(name, "fs20") == 0 || dg_strcasecmp(name, "fs2020") == 0) {
        return (int)BGL_SIM_MSFS2020;
    }
    if (dg_strcasecmp(name, "msfs2024") == 0 ||
        dg_strcasecmp(name, "fs24") == 0 || dg_strcasecmp(name, "fs2024") == 0) {
        return (int)BGL_SIM_MSFS2024;
    }
    return -1;
}

int BGL_API bgl_sim_version_from_name_w(const wchar_t *name)
{
    sbuf_w *ws;
    sbuf   *utf8;
    int     ver;

    if (name == NULL || *name == L'\0') {
        return -1;
    }
    ws = sbuf_from_cstr_w(name);
    if (ws == NULL) {
        return -1;
    }
    utf8 = sbuf_to_utf8_w(ws);
    sbuf_kill_w(ws);
    if (utf8 == NULL) {
        return -1;
    }
    ver = bgl_sim_version_from_name(sbuf_cstr(utf8));
    sbuf_kill(utf8);
    return ver;
}

void BGL_API bgl_format_parking_name(unsigned int code, char *buf, size_t cap)
{
    if (buf == NULL || cap == 0) {
        return;
    }
    if (code >= 0x0CU && code <= 0x25U) {
        char letter = (char)('A' + (int)(code - 0x0CU));
        if (cap >= 7) {
            buf[0] = 'G';
            buf[1] = 'A';
            buf[2] = 'T';
            buf[3] = 'E';
            buf[4] = '_';
            buf[5] = letter;
            buf[6] = '\0';
        } else {
            dg_strlcpy(buf, "GATE", cap);
        }
        return;
    }
    if (code < ARRAY_LEN(g_parking_names)) {
        dg_strlcpy(buf, g_parking_names[code], cap);
    } else {
        dg_strlcpy(buf, "NONE", cap);
    }
}

void BGL_API bgl_format_rwy_number(unsigned int code, char *buf, size_t cap)
{
    char tmp[16];

    if (buf == NULL || cap == 0) {
        return;
    }
    if (code == 0U) {
        dg_strlcpy(buf, "36", cap);
    } else if (code >= 0x25U && (code - 0x25U) < ARRAY_LEN(g_rwy_named_numbers)) {
        dg_strlcpy(buf, g_rwy_named_numbers[code - 0x25U], cap);
    } else if (code <= 36U) {
        sprintf(tmp, "%02u", code);
        dg_strlcpy(buf, tmp, cap);
    } else {
        dg_strlcpy(buf, "36", cap);
    }
}

dg_u16 BGL_API bgl_leg_attr_mask(unsigned int leg_type)
{
    static const dg_u16 masks[23] = {
        /* 0x01 AF */
        BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION | BGL_LEG_ATTR_FIXIDENT |
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2,
        /* 0x02 CA */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_COURSE |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x03 CD */
        BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION | BGL_LEG_ATTR_RECIDENT |
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_COURSE |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_TIME_OR_DIST,
        /* 0x04 CI */
        BGL_LEG_ATTR_FLYOVER | BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_COURSE |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2 |
        BGL_LEG_ATTR_TIME_OR_DIST,
        /* 0x05 CR */
        BGL_LEG_ATTR_FLYOVER | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_COURSE |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2,
        /* 0x06 DF */
        BGL_LEG_ATTR_FLYOVER | BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION |
        BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_THETA |
        BGL_LEG_ATTR_RHO | BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2,
        /* 0x07 FA (unused in table, fallback all) */
        0x7FFFU,
        /* 0x08 FA */
        0x7FFFU,
        /* 0x09 FC */
        0x7FFFU,
        /* 0x0A FD */
        0x7FFFU,
        /* 0x0B FM */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION |
        BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x0C HA */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION |
        BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_TIME_OR_DIST |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x0D HF */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION |
        BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_TIME_OR_DIST |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x0E HM */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION |
        BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_TIME_OR_DIST |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x0F IF */
        BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION | BGL_LEG_ATTR_FIXIDENT |
        BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION | BGL_LEG_ATTR_RECIDENT |
        BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2,
        /* 0x10 PI */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_FIXTYPE | BGL_LEG_ATTR_FIXREGION |
        BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA | BGL_LEG_ATTR_RHO |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_TIME_OR_DIST |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x11 RF */
        BGL_LEG_ATTR_FLYOVER | BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_FIXTYPE |
        BGL_LEG_ATTR_FIXREGION | BGL_LEG_ATTR_FIXIDENT | BGL_LEG_ATTR_RECTYPE |
        BGL_LEG_ATTR_RECREGION | BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_TIME_OR_DIST |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2,
        /* 0x12 TF */
        0x7FFFU,
        /* 0x13 VA */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_COURSE |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1,
        /* 0x14 VD */
        BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_RECTYPE | BGL_LEG_ATTR_RECREGION |
        BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_TIME_OR_DIST |
        BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2,
        /* 0x15 VI */
        BGL_LEG_ATTR_COURSE,
        /* 0x16 VM */
        BGL_LEG_ATTR_COURSE,
        /* 0x17 VR */
        BGL_LEG_ATTR_FLYOVER | BGL_LEG_ATTR_TURNDIRECTION | BGL_LEG_ATTR_RECTYPE |
        BGL_LEG_ATTR_RECREGION | BGL_LEG_ATTR_RECIDENT | BGL_LEG_ATTR_THETA |
        BGL_LEG_ATTR_COURSE | BGL_LEG_ATTR_ALT_DESC | BGL_LEG_ATTR_ALT1 | BGL_LEG_ATTR_ALT2
    };

    /* Note: 0x06=CR, 0x07=DF -> remap carefully using exact BGL leg enum values */
    switch (leg_type) {
        case 0x01U: return masks[0];  /* AF */
        case 0x02U: return masks[1];  /* CA */
        case 0x03U: return masks[2];  /* CD */
        case 0x04U: return 0x7FFFU;   /* CF */
        case 0x05U: return masks[3];  /* CI */
        case 0x06U: return masks[4];  /* CR */
        case 0x07U: return masks[5];  /* DF */
        case 0x08U: return 0x7FFFU;   /* FA */
        case 0x09U: return 0x7FFFU;   /* FC */
        case 0x0AU: return 0x7FFFU;   /* FD */
        case 0x0BU: return masks[10]; /* FM */
        case 0x0CU: return masks[11]; /* HA */
        case 0x0DU: return masks[12]; /* HF */
        case 0x0EU: return masks[13]; /* HM */
        case 0x0FU: return masks[14]; /* IF */
        case 0x10U: return masks[15]; /* PI */
        case 0x11U: return masks[16]; /* RF */
        case 0x12U: return masks[17]; /* TF */
        case 0x13U: return masks[18]; /* VA */
        case 0x14U: return masks[19]; /* VD */
        case 0x15U: return masks[20]; /* VI */
        case 0x16U: return masks[21]; /* VM */
        case 0x17U: return masks[22]; /* VR */
        default:    return 0U;
    }
}

/* =========================================================================
 * Packed BGL Coordinate, Magvar, & Identifier Decoders
 * ========================================================================= */

double BGL_API bgl_fslat_to_deg(long packed_lat)
{
    double f = ((double)packed_lat * 180.0) / BGL_MAX_SOUTH;
    return 90.0 - f;
}

double BGL_API bgl_fslon_to_deg(long packed_lon)
{
    double f = ((double)packed_lon * 360.0) / BGL_MAX_EAST;
    return f - 180.0;
}

double BGL_API bgl_magvar_deg(double raw_magvar)
{
    return (raw_magvar >= 180.0) ? (raw_magvar - 360.0) : raw_magvar;
}

void BGL_API bgl_cartesian_offset(double lat_deg, double lon_deg,
                                  double dx_m, double dy_m,
                                  double *out_lat, double *out_lon)
{
    const double earth_polar_circ   = 40007000.0;
    const double earth_equator_circ = 40075000.0;
    double rad_lat = lat_deg * E6B_RADIANS;
    double rad_lon = lon_deg * E6B_RADIANS;
    double rx = (dx_m / earth_equator_circ) * E6B_TWO_PI;
    double ry = (dy_m / earth_polar_circ) * E6B_TWO_PI;
    double srx = 0.0;

    if (rx != 0.0 && ry != 0.0) {
        double sin_lat = sin(rad_lat);
        double cos_lat = cos(rad_lat);
        if (cos_lat >= 0.000001) {
            double f = (cos(rx) - (sin_lat * sin_lat)) / (cos_lat * cos_lat);
            if (f > 1.0) {
                srx = 0.0;
            } else if (f < -1.0) {
                srx = E6B_PI;
            } else if (f != 0.0) {
                srx = acos(f);
            }
        }
    } else if (rx != 0.0) {
        double cos_lat = cos(rad_lat);
        if (cos_lat >= 0.000001) {
            srx = fabs(rx) / cos_lat;
        }
    }

    if (out_lat != NULL) {
        *out_lat = (rad_lat + ry) * E6B_DEGREES;
    }
    if (out_lon != NULL) {
        *out_lon = ((rx > 0.0) ? (rad_lon + srx) : (rad_lon - srx)) * E6B_DEGREES;
    }
}

void BGL_API bgl_decode_icao(dg_u32 packed, char *out, size_t cap)
{
    char tmp[16];
    size_t len = 0;
    dg_u32 q;

    if (out == NULL || cap == 0) {
        return;
    }

    q = (packed & ~0x0FUL) >> 5;
    while (q > 0U && len < sizeof(tmp) - 1U) {
        dg_u32 r = q % 38U;
        tmp[len++] = (char)((r < 12U) ? (r + 46U) : (r + 53U));
        q /= 38U;
    }
    tmp[len] = '\0';

    if (len == 0U) {
        dg_strlcpy(out, "0", cap);
        return;
    }
    dg_strrev(tmp);
    dg_strlcpy(out, tmp, cap);
}

void BGL_API bgl_decode_icao_fs24(dg_u32 packed, char *out, size_t cap)
{
    char   tmp[16];
    size_t len = 0;
    dg_u32 q;

    if (out == NULL || cap == 0) {
        return;
    }

    q = packed >> 6;
    while (q > 0U && len < sizeof(tmp) - 1U) {
        dg_u32 r = q % 38U;
        tmp[len++] = (char)((r < 12U) ? (r + 46U) : (r + 53U));
        q /= 38U;
    }
    tmp[len] = '\0';

    if (len == 0U) {
        dg_strlcpy(out, "0", cap);
        return;
    }
    dg_strrev(tmp);
    dg_strlcpy(out, tmp, cap);
}

void BGL_API bgl_decode_ils_ident(dg_u32 packed, char *out, size_t cap)
{
    char tmp[16];
    size_t len = 0;
    dg_u32 q = packed;

    if (out == NULL || cap == 0) {
        return;
    }

    while (q > 0U && len < sizeof(tmp) - 1U) {
        dg_u32 r = q % 38U;
        tmp[len++] = (char)((r < 12U) ? (r + 46U) : (r + 53U));
        q /= 38U;
    }
    tmp[len] = '\0';
    dg_strrev(tmp);
    dg_strlcpy(out, tmp, cap);
}

void BGL_API bgl_decode_region(dg_u32 packed, char *out, size_t cap)
{
    char tmp[4];
    dg_u32 n = packed;

    if (out == NULL || cap == 0) {
        return;
    }

    if (n > 1443U) {
        n = (n & 0xFFFFU) & ~0xF800U;
    }

    if (n == 0U) {
        out[0] = '\0';
        return;
    }

    if (n >= 2U && n <= 1443U) {
        dg_u32 a = n / 38U;
        dg_u32 b = n % 38U;
        tmp[0] = g_region_charset[a];
        tmp[1] = g_region_charset[b];
        tmp[2] = '\0';
    } else {
        tmp[0] = 'A';
        tmp[1] = 'A';
        tmp[2] = '\0';
    }

    if (tmp[0] == ' ') {
        tmp[0] = tmp[1];
        tmp[1] = '\0';
    }
    dg_strlcpy(out, tmp, cap);
}

/* =========================================================================
 * Fuel Bitmask Helpers
 * ========================================================================= */

typedef struct bgl_fuel_entry {
    unsigned int shift;
    const char  *kind;
} bgl_fuel_entry;

static const bgl_fuel_entry g_fuel_table[] = {
    {  0U, "73"    },
    {  2U, "87"    },
    {  4U, "100"   },
    {  6U, "130"   },
    {  8U, "145"   },
    { 10U, "MOGAS" },
    { 12U, "JET"   },
    { 14U, "JETA"  },
    { 16U, "JETA1" },
    { 18U, "JETAP" },
    { 20U, "JETB"  },
    { 22U, "JET4"  },
    { 24U, "JET5"  }
};

static const char * const g_fuel_avail[] = {
    "NO", "UNKNOWN", "PRIOR_REQUEST", "YES"
};

size_t BGL_API bgl_fuel_type_count(void)
{
    return ARRAY_LEN(g_fuel_table);
}

const char BGL_API *bgl_fuel_type_name(size_t idx)
{
    return (idx < ARRAY_LEN(g_fuel_table)) ? g_fuel_table[idx].kind : NULL;
}

const char BGL_API *bgl_fuel_availability(dg_u32 fuel_mask, size_t idx)
{
    unsigned int bits;

    if (idx >= ARRAY_LEN(g_fuel_table)) {
        return NULL;
    }
    bits = (unsigned int)((fuel_mask >> g_fuel_table[idx].shift) & 3U);
    return (bits != 0U) ? g_fuel_avail[bits] : NULL;
}

/* =========================================================================
 * Portable 128-bit GUID Helpers
 * ========================================================================= */

static int hex_nibble(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return 10 + (c - 'a');
    }
    if (c >= 'A' && c <= 'F') {
        return 10 + (c - 'A');
    }
    return -1;
}

int BGL_API bgl_guid_read(dg_filemap *fm, bgl_guid *out)
{
    if (fm == NULL || out == NULL) {
        return -1;
    }
    if (dg_mget4(fm, &out->data1) != 0 ||
        dg_mget2(fm, &out->data2) != 0 ||
        dg_mget2(fm, &out->data3) != 0 ||
        dg_mread_exact(fm, out->data4, 8) != 0) {
        return -1;
    }
    return 0;
}

int BGL_API bgl_guid_parse(const char *str, bgl_guid *out)
{
    const char *p;
    dg_u8 raw[16];
    int count = 0;

    if (str == NULL || out == NULL) {
        return -1;
    }

    p = str;
    while (*p == ' ' || *p == '\t' || *p == '{') {
        ++p;
    }

    while (*p != '\0' && *p != '}' && count < 16) {
        int hi;
        int lo;
        if (*p == '-') {
            ++p;
            continue;
        }
        hi = hex_nibble(p[0]);
        if (hi < 0 || p[1] == '\0') {
            return -1;
        }
        lo = hex_nibble(p[1]);
        if (lo < 0) {
            return -1;
        }
        raw[count++] = (dg_u8)((hi << 4) | lo);
        p += 2;
    }

    if (count != 16) {
        return -1;
    }

    /* Standard RFC-4122/Microsoft text representation -> Windows GUID fields */
    out->data1 = ((dg_u32)raw[0] << 24) | ((dg_u32)raw[1] << 16) |
                 ((dg_u32)raw[2] << 8)  |  (dg_u32)raw[3];
    out->data2 = (dg_u16)(((dg_u16)raw[4] << 8) | (dg_u16)raw[5]);
    out->data3 = (dg_u16)(((dg_u16)raw[6] << 8) | (dg_u16)raw[7]);
    memcpy(out->data4, &raw[8], 8);
    return 0;
}

int BGL_API bgl_guid_is_nil(const bgl_guid *g)
{
    size_t i;

    if (g == NULL) {
        return 1;
    }
    if (g->data1 != 0U || g->data2 != 0U || g->data3 != 0U) {
        return 0;
    }
    for (i = 0; i < 8; ++i) {
        if (g->data4[i] != 0U) {
            return 0;
        }
    }
    return 1;
}

void BGL_API bgl_guid_format_fsx(const bgl_guid *g, char *out, size_t cap)
{
    char tmp[40];

    if (g == NULL || out == NULL || cap == 0) {
        return;
    }
    sprintf(tmp,
            "{%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x}",
            (unsigned long)g->data1,
            (unsigned int)g->data2,
            (unsigned int)g->data3,
            (unsigned int)g->data4[0], (unsigned int)g->data4[1],
            (unsigned int)g->data4[2], (unsigned int)g->data4[3],
            (unsigned int)g->data4[4], (unsigned int)g->data4[5],
            (unsigned int)g->data4[6], (unsigned int)g->data4[7]);
    dg_strlcpy(out, tmp, cap);
}

void BGL_API bgl_guid_format_fs9(const bgl_guid *g, char *out, size_t cap)
{
    char tmp[36];
    dg_u32 d0;
    dg_u32 d1;
    dg_u32 d2;
    dg_u32 d3;

    if (g == NULL || out == NULL || cap == 0) {
        return;
    }
    /* FS9 BGLComp prints the 16 GUID bytes as 4 little-endian 32-bit integers */
    d0 = g->data1;
    d1 = ((dg_u32)g->data3 << 16) | (dg_u32)g->data2;
    d2 = ((dg_u32)g->data4[3] << 24) | ((dg_u32)g->data4[2] << 16) |
         ((dg_u32)g->data4[1] << 8)  |  (dg_u32)g->data4[0];
    d3 = ((dg_u32)g->data4[7] << 24) | ((dg_u32)g->data4[6] << 16) |
         ((dg_u32)g->data4[5] << 8)  |  (dg_u32)g->data4[4];
    sprintf(tmp, "%08lx%08lx%08lx%08lx",
            (unsigned long)d0, (unsigned long)d1,
            (unsigned long)d2, (unsigned long)d3);
    dg_strlcpy(out, tmp, cap);
}

/* =========================================================================
 * Section Type <-> Bitset Mapping & CLI List Parsers
 * ========================================================================= */

int BGL_API bgl_section_bit_from_type(dg_u32 section_type)
{
    switch (section_type) {
        case BGL_SEC_AIRPORT:     return (int)BGL_BIT_AIRPORT;
        case BGL_SEC_VOR:         return (int)BGL_BIT_VOR;
        case BGL_SEC_NDB:         return (int)BGL_BIT_NDB;
        case BGL_SEC_MARKER:      return (int)BGL_BIT_MARKER;
        case BGL_SEC_BOUNDARY:    return (int)BGL_BIT_BOUNDARY;
        case BGL_SEC_WAYPOINT:    return (int)BGL_BIT_WAYPOINT;
        case BGL_SEC_GEOPOL:      return (int)BGL_BIT_GEOPOL;
        case BGL_SEC_SCENERY_OBJ: return (int)BGL_BIT_SCENERY_OBJ;
        case BGL_SEC_NAMELIST:      return (int)BGL_BIT_NAMELIST;
        case BGL_SEC_NAMELIST_FS24: return (int)BGL_BIT_NAMELIST;
        case BGL_SEC_MODEL_DATA:  return (int)BGL_BIT_MODEL_DATA;
        case BGL_SEC_EXCLUSION:   return (int)BGL_BIT_EXCLUSION;
        case BGL_SEC_TIMEZONE:    return (int)BGL_BIT_TIMEZONE;
        default:                  return -1;
    }
}

typedef struct bgl_sec_alias {
    const char     *name;
    bgl_section_bit bit;
} bgl_sec_alias;

static const bgl_sec_alias g_sec_aliases[] = {
    { "airport",       BGL_BIT_AIRPORT     },
    { "airports",      BGL_BIT_AIRPORT     },
    { "apt",           BGL_BIT_AIRPORT     },
    { "vor",           BGL_BIT_VOR         },
    { "vors",          BGL_BIT_VOR         },
    { "ils",           BGL_BIT_VOR         },
    { "vorils",        BGL_BIT_VOR         },
    { "ndb",           BGL_BIT_NDB         },
    { "ndbs",          BGL_BIT_NDB         },
    { "mkb",           BGL_BIT_MARKER      },
    { "marker",        BGL_BIT_MARKER      },
    { "markers",       BGL_BIT_MARKER      },
    { "boundary",      BGL_BIT_BOUNDARY    },
    { "boundaries",    BGL_BIT_BOUNDARY    },
    { "airspace",      BGL_BIT_BOUNDARY    },
    { "waypoint",      BGL_BIT_WAYPOINT    },
    { "waypoints",     BGL_BIT_WAYPOINT    },
    { "wpt",           BGL_BIT_WAYPOINT    },
    { "geopol",        BGL_BIT_GEOPOL      },
    { "geopols",       BGL_BIT_GEOPOL      },
    { "scenery",       BGL_BIT_SCENERY_OBJ },
    { "sceneryobject", BGL_BIT_SCENERY_OBJ },
    { "scnobj",        BGL_BIT_SCENERY_OBJ },
    { "objects",       BGL_BIT_SCENERY_OBJ },
    { "namelist",      BGL_BIT_NAMELIST    },
    { "region",        BGL_BIT_NAMELIST    },
    { "regions",       BGL_BIT_NAMELIST    },
    { "modeldata",     BGL_BIT_MODEL_DATA  },
    { "model",         BGL_BIT_MODEL_DATA  },
    { "models",        BGL_BIT_MODEL_DATA  },
    { "mdl",           BGL_BIT_MODEL_DATA  },
    { "exclusion",     BGL_BIT_EXCLUSION   },
    { "exclusions",    BGL_BIT_EXCLUSION   },
    { "excrec",        BGL_BIT_EXCLUSION   },
    { "timezone",      BGL_BIT_TIMEZONE    },
    { "timezones",     BGL_BIT_TIMEZONE    },
    { "tz",            BGL_BIT_TIMEZONE    }
};

int BGL_API bgl_section_bit_from_name(const char *name)
{
    size_t i;

    if (name == NULL || *name == '\0') {
        return -1;
    }
    for (i = 0; i < ARRAY_LEN(g_sec_aliases); ++i) {
        if (dg_strcasecmp(name, g_sec_aliases[i].name) == 0) {
            return (int)g_sec_aliases[i].bit;
        }
    }
    return -1;
}

int BGL_API bgl_section_bit_from_name_w(const wchar_t *name)
{
    sbuf_w *ws;
    sbuf   *utf8;
    int     bit;

    if (name == NULL || *name == L'\0') {
        return -1;
    }
    ws = sbuf_from_cstr_w(name);
    if (ws == NULL) {
        return -1;
    }
    utf8 = sbuf_to_utf8_w(ws);
    sbuf_kill_w(ws);
    if (utf8 == NULL) {
        return -1;
    }
    bit = bgl_section_bit_from_name(sbuf_cstr(utf8));
    sbuf_kill(utf8);
    return bit;
}

int BGL_API bgl_section_parse_list(bitset *bs, const char *list,
                                   int set_val, sbuf *bad_tok)
{
    sbuf  *src;
    sbuf  *tok;
    size_t cursor = 0;
    int    rc;

    if (bs == NULL || list == NULL) {
        return -1;
    }
    if (bitset_size(bs) < (size_t)BGL_BIT_COUNT) {
        if (bitset_resize(bs, (size_t)BGL_BIT_COUNT) != 0) {
            return -1;
        }
    }

    src = sbuf_from_cstr(list);
    tok = sbuf_init(32);
    if (src == NULL || tok == NULL) {
        sbuf_kill(src);
        sbuf_kill(tok);
        return -1;
    }

    while ((rc = sbuf_next_token(src, ",;| \t", &cursor, tok)) == 1) {
        int bit;
        sbuf_trim(tok);
        if (sbuf_is_empty(tok)) {
            continue;
        }
        if (dg_strcasecmp(sbuf_cstr(tok), "all") == 0) {
            if (set_val) {
                bitset_set_all(bs);
            } else {
                bitset_clear(bs);
            }
            continue;
        }
        if (dg_strcasecmp(sbuf_cstr(tok), "navaids") == 0) {
            static const bgl_section_bit navs[4] = {
                BGL_BIT_VOR, BGL_BIT_NDB, BGL_BIT_MARKER, BGL_BIT_WAYPOINT
            };
            size_t k;
            for (k = 0; k < 4; ++k) {
                if (set_val) {
                    bitset_set(bs, (size_t)navs[k]);
                } else {
                    bitset_clear_bit(bs, (size_t)navs[k]);
                }
            }
            continue;
        }
        bit = bgl_section_bit_from_name(sbuf_cstr(tok));
        if (bit < 0) {
            if (bad_tok != NULL) {
                sbuf_clear(bad_tok);
                sbuf_append_sbuf(bad_tok, tok);
            }
            sbuf_kill(src);
            sbuf_kill(tok);
            return -1;
        }
        if (set_val) {
            bitset_set(bs, (size_t)bit);
        } else {
            bitset_clear_bit(bs, (size_t)bit);
        }
    }

    sbuf_kill(src);
    sbuf_kill(tok);
    return (rc < 0) ? -1 : 0;
}

int BGL_API bgl_section_parse_list_w(bitset *bs, const wchar_t *list,
                                     int set_val, sbuf_w *bad_tok)
{
    sbuf_w *src;
    sbuf_w *tok;
    size_t  cursor = 0;
    int     rc;

    if (bs == NULL || list == NULL) {
        return -1;
    }
    if (bitset_size(bs) < (size_t)BGL_BIT_COUNT) {
        if (bitset_resize(bs, (size_t)BGL_BIT_COUNT) != 0) {
            return -1;
        }
    }

    src = sbuf_from_cstr_w(list);
    tok = sbuf_init_w(32);
    if (src == NULL || tok == NULL) {
        sbuf_kill_w(src);
        sbuf_kill_w(tok);
        return -1;
    }

    while ((rc = sbuf_next_token_w(src, L",;| \t", &cursor, tok)) == 1) {
        int bit;
        sbuf_trim_w(tok);
        if (sbuf_is_empty_w(tok)) {
            continue;
        }
        if (dg_strcasecmp_w(sbuf_cstr_w(tok), L"all") == 0) {
            if (set_val) {
                bitset_set_all(bs);
            } else {
                bitset_clear(bs);
            }
            continue;
        }
        if (dg_strcasecmp_w(sbuf_cstr_w(tok), L"navaids") == 0) {
            static const bgl_section_bit navs[4] = {
                BGL_BIT_VOR, BGL_BIT_NDB, BGL_BIT_MARKER, BGL_BIT_WAYPOINT
            };
            size_t k;
            for (k = 0; k < 4; ++k) {
                if (set_val) {
                    bitset_set(bs, (size_t)navs[k]);
                } else {
                    bitset_clear_bit(bs, (size_t)navs[k]);
                }
            }
            continue;
        }
        bit = bgl_section_bit_from_name_w(sbuf_cstr_w(tok));
        if (bit < 0) {
            if (bad_tok != NULL) {
                sbuf_clear_w(bad_tok);
                sbuf_append_sbuf_w(bad_tok, tok);
            }
            sbuf_kill_w(src);
            sbuf_kill_w(tok);
            return -1;
        }
        if (set_val) {
            bitset_set(bs, (size_t)bit);
        } else {
            bitset_clear_bit(bs, (size_t)bit);
        }
    }

    sbuf_kill_w(src);
    sbuf_kill_w(tok);
    return (rc < 0) ? -1 : 0;
}
