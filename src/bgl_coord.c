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
 * @file bgl_coord.c
 * @brief Narrow (@c regexp.h) and wide (@c regexp_w.h) regex coordinate
 *        parsers and BGLComp unit/coordinate formatters.
 */

#include "bgl_coord.h"
#include <math.h>

/*
 * Anchored PCRE2 patterns for latitude and longitude:
 *   Group 1: optional leading hemisphere (N/S or E/W) or sign (+/-)
 *   Group 2: degrees (1..3 digits, optional fractional part)
 *   Group 3: optional minutes (1..2 digits, optional fractional part)
 *   Group 4: optional seconds (1..2 digits, optional fractional part)
 *   Group 5: optional trailing hemisphere (N/S or E/W)
 */
static const char g_pat_lat[] =
    "^[ \\t]*([NnSs+-])?[ \\t]*"
    "([0-9]{1,3}(?:\\.[0-9]+)?)"
    "(?:(?:[dD:][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)"
    "(?:(?:[mM:'][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)[sS\"]?)?"
    "['mM]?)?"
    "[ \\t]*([NnSs])?[ \\t]*$";

static const char g_pat_lon[] =
    "^[ \\t]*([EeWw+-])?[ \\t]*"
    "([0-9]{1,3}(?:\\.[0-9]+)?)"
    "(?:(?:[dD:][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)"
    "(?:(?:[mM:'][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)[sS\"]?)?"
    "['mM]?)?"
    "[ \\t]*([EeWw])?[ \\t]*$";

static const wchar_t g_pat_lat_w[] =
    L"^[ \\t]*([NnSs+-])?[ \\t]*"
    L"([0-9]{1,3}(?:\\.[0-9]+)?)"
    L"(?:(?:[dD:\\x{00B0}][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)"
    L"(?:(?:[mM:'\\x{2032}][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)"
    L"[sS\"\\x{2033}]?)?['mM\\x{2032}]?)?"
    L"[ \\t]*([NnSs])?[ \\t]*$";

static const wchar_t g_pat_lon_w[] =
    L"^[ \\t]*([EeWw+-])?[ \\t]*"
    L"([0-9]{1,3}(?:\\.[0-9]+)?)"
    L"(?:(?:[dD:\\x{00B0}][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)"
    L"(?:(?:[mM:'\\x{2032}][ \\t]*|[ \\t]+)([0-9]{1,2}(?:\\.[0-9]+)?)"
    L"[sS\"\\x{2033}]?)?['mM\\x{2032}]?)?"
    L"[ \\t]*([EeWw])?[ \\t]*$";

/* Validate and combine parsed numeric components + hemisphere character. */
static int combine_coord(char lead, char trail,
                         const char *deg_str,
                         const char *min_str,
                         const char *sec_str,
                         double max_abs,
                         double *out_deg)
{
    double deg_val;
    double min_val = 0.0;
    double sec_val = 0.0;
    double total;
    int    sign = 1;
    char   hemi = '\0';

    if (deg_str == NULL || *deg_str == '\0' || out_deg == NULL) {
        return -1;
    }

    /* Reject conflicting leading + trailing sign/hemisphere */
    if (lead != '\0' && trail != '\0') {
        return -1;
    }

    hemi = (lead != '\0') ? lead : trail;
    if (hemi == '-' || hemi == 'S' || hemi == 's' || hemi == 'W' || hemi == 'w') {
        sign = -1;
    }

    /* Fractional degrees cannot be followed by minutes; fractional minutes cannot be followed by seconds */
    if (min_str != NULL && *min_str != '\0') {
        if (strchr(deg_str, '.') != NULL) {
            return -1;
        }
        min_val = atof(min_str);
        if (min_val < 0.0 || min_val >= 60.0) {
            return -1;
        }
    }
    if (sec_str != NULL && *sec_str != '\0') {
        if (min_str == NULL || strchr(min_str, '.') != NULL) {
            return -1;
        }
        sec_val = atof(sec_str);
        if (sec_val < 0.0 || sec_val >= 60.0) {
            return -1;
        }
    }

    deg_val = atof(deg_str);
    total = deg_val + (min_val / 60.0) + (sec_val / 3600.0);
    if (total > max_abs) {
        return -1;
    }

    *out_deg = (sign < 0) ? -total : total;
    return 0;
}

static int parse_coord_narrow(const char *str, const char *pattern,
                              double max_abs, double *out_deg)
{
    dg_pcre2_code  *re;
    dg_regexp_match m;
    char lead_buf[4];
    char trail_buf[4];
    char deg_buf[32];
    char min_buf[32];
    char sec_buf[32];
    int  rc;

    if (str == NULL || *str == '\0' || out_deg == NULL) {
        return -1;
    }

    re = dg_regcompile(pattern, 0U, NULL);
    if (re == NULL) {
        return -1;
    }

    memset(&m, 0, sizeof(m));
    rc = dg_regsearch_cstr(re, str, &m);
    dg_regfree(re);
    if (rc != 1) {
        return -1;
    }

    lead_buf[0]  = '\0';
    trail_buf[0] = '\0';
    deg_buf[0]   = '\0';
    min_buf[0]   = '\0';
    sec_buf[0]   = '\0';

    dg_reggroup_copy(&m, 1, str, lead_buf,  sizeof(lead_buf));
    dg_reggroup_copy(&m, 2, str, deg_buf,   sizeof(deg_buf));
    dg_reggroup_copy(&m, 3, str, min_buf,   sizeof(min_buf));
    dg_reggroup_copy(&m, 4, str, sec_buf,   sizeof(sec_buf));
    dg_reggroup_copy(&m, 5, str, trail_buf, sizeof(trail_buf));

    return combine_coord(lead_buf[0], trail_buf[0],
                         deg_buf,
                         (min_buf[0] != '\0') ? min_buf : NULL,
                         (sec_buf[0] != '\0') ? sec_buf : NULL,
                         max_abs, out_deg);
}

static void copy_wgroup_ascii(const dg_regexp_match_w *m, int grp,
                              const wchar_t *subj, char *dst, size_t dst_cap)
{
    const wchar_t *ptr = NULL;
    size_t         len = 0;
    size_t         i;

    if (dst == NULL || dst_cap == 0) {
        return;
    }
    dst[0] = '\0';
    if (dg_reggroup_slice_w(m, grp, subj, &ptr, &len) != 0 || ptr == NULL) {
        return;
    }
    if (len >= dst_cap) {
        len = dst_cap - 1U;
    }
    for (i = 0; i < len; ++i) {
        dst[i] = (ptr[i] < 128) ? (char)ptr[i] : '?';
    }
    dst[len] = '\0';
}

static int parse_coord_wide(const wchar_t *str, const wchar_t *pattern,
                            double max_abs, double *out_deg)
{
    dg_regexp_w      *re;
    dg_regexp_match_w m;
    char lead_buf[4];
    char trail_buf[4];
    char deg_buf[32];
    char min_buf[32];
    char sec_buf[32];
    int  rc;

    if (str == NULL || *str == L'\0' || out_deg == NULL) {
        return -1;
    }

    re = dg_regcompile_w(pattern, 0U, NULL);
    if (re == NULL) {
        return -1;
    }

    memset(&m, 0, sizeof(m));
    rc = dg_regsearch_cstr_w(re, str, &m);
    dg_regfree_w(re);
    if (rc != 1) {
        return -1;
    }

    copy_wgroup_ascii(&m, 1, str, lead_buf,  sizeof(lead_buf));
    copy_wgroup_ascii(&m, 2, str, deg_buf,   sizeof(deg_buf));
    copy_wgroup_ascii(&m, 3, str, min_buf,   sizeof(min_buf));
    copy_wgroup_ascii(&m, 4, str, sec_buf,   sizeof(sec_buf));
    copy_wgroup_ascii(&m, 5, str, trail_buf, sizeof(trail_buf));

    return combine_coord(lead_buf[0], trail_buf[0],
                         deg_buf,
                         (min_buf[0] != '\0') ? min_buf : NULL,
                         (sec_buf[0] != '\0') ? sec_buf : NULL,
                         max_abs, out_deg);
}

int BGL_API bgl_parse_lat(const char *str, double *out_deg)
{
    return parse_coord_narrow(str, g_pat_lat, 90.0, out_deg);
}

int BGL_API bgl_parse_lon(const char *str, double *out_deg)
{
    return parse_coord_narrow(str, g_pat_lon, 180.0, out_deg);
}

int BGL_API bgl_parse_lat_w(const wchar_t *str, double *out_deg)
{
    return parse_coord_wide(str, g_pat_lat_w, 90.0, out_deg);
}

int BGL_API bgl_parse_lon_w(const wchar_t *str, double *out_deg)
{
    return parse_coord_wide(str, g_pat_lon_w, 180.0, out_deg);
}

/* =========================================================================
 * BGLComp Coordinate & Unit Formatters
 * ========================================================================= */

const char BGL_API *bgl_format_coord(double deg, int as_dms, char *buf, size_t cap)
{
    char tmp[64];

    if (buf == NULL || cap == 0) {
        return "";
    }
    if (as_dms) {
        double abs_val = (deg < 0.0) ? -deg : deg;
        int    d = (int)abs_val;
        double m = (abs_val - (double)d) * 60.0;
        if (deg < 0.0) {
            sprintf(tmp, "-%d %.5f", d, m);
        } else {
            sprintf(tmp, "%d %.5f", d, m);
        }
    } else {
        sprintf(tmp, "%.6f", deg);
    }
    dg_strlcpy(buf, tmp, cap);
    return buf;
}

const char BGL_API *bgl_format_alt(double alt_m, int as_feet, char *buf, size_t cap)
{
    char tmp[64];

    if (buf == NULL || cap == 0) {
        return "";
    }
    if (as_feet) {
        sprintf(tmp, "%.3fF", E6B_M_TO_FT(alt_m));
    } else {
        sprintf(tmp, "%.2fM", alt_m);
    }
    dg_strlcpy(buf, tmp, cap);
    return buf;
}

const char BGL_API *bgl_format_dim(double dim_m, int as_feet, char *buf, size_t cap)
{
    char tmp[64];

    if (buf == NULL || cap == 0) {
        return "";
    }
    if (as_feet) {
        sprintf(tmp, "%.3fF", E6B_M_TO_FT(dim_m));
    } else {
        sprintf(tmp, "%.2fM", dim_m);
    }
    dg_strlcpy(buf, tmp, cap);
    return buf;
}

const char BGL_API *bgl_format_range(double range_m, int as_nm, char *buf, size_t cap)
{
    char tmp[64];

    if (buf == NULL || cap == 0) {
        return "";
    }
    if (as_nm) {
        sprintf(tmp, "%.2fN", E6B_M_TO_NM(range_m));
    } else {
        sprintf(tmp, "%.2fM", range_m);
    }
    dg_strlcpy(buf, tmp, cap);
    return buf;
}
