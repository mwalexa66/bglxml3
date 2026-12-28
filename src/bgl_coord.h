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
 * @file bgl_coord.h
 * @brief Narrow and wide (@c _w) regex-powered aviation latitude/longitude
 *        parsers (using libdglib @c dg_regcompile / @c dg_regcompile_w) and
 *        unit/coordinate formatters.
 */

#ifndef BGL_COORD_H
#define BGL_COORD_H

#include "bgl_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Parse a narrow latitude string using libdglib PCRE2 regex (@c regexp.h).
 *
 * Accepts decimal degrees (`N47.5`, `-34.8222`, `47.5S`), degrees + decimal
 * minutes (`N47:30.5`, `-34 49.60057`), and DMS (`N47:30:15.5`, `S34 49 20`).
 * Validates that result lies in `[-90.0, +90.0]`.
 *
 * @param str     NUL-terminated narrow latitude string.
 * @param out_deg Output decimal degrees (North positive, South negative).
 * @return 0 on success, or -1 if invalid or out of range.
 */
int BGL_API bgl_parse_lat(const char *str, double *out_deg);

/**
 * @brief Parse a narrow longitude string using libdglib PCRE2 regex (@c regexp.h).
 *
 * Accepts decimal degrees, DM, and DMS with optional `E`/`W`/`+`/`-` hemisphere.
 * Validates that result lies in `[-180.0, +180.0]`.
 *
 * @param str     NUL-terminated narrow longitude string.
 * @param out_deg Output decimal degrees (East positive, West negative).
 * @return 0 on success, or -1 if invalid or out of range.
 */
int BGL_API bgl_parse_lon(const char *str, double *out_deg);

/**
 * @brief Parse a wide (@c wchar_t) latitude string using native @c regexp_w.h.
 *
 * Supports Unicode degree (`U+00B0`) and prime (`U+2032`, `U+2033`) symbols in
 * addition to ASCII separators.
 *
 * @param str     NUL-terminated wide latitude string.
 * @param out_deg Output decimal degrees in `[-90.0, +90.0]`.
 * @return 0 on success, or -1 if invalid or out of range.
 */
int BGL_API bgl_parse_lat_w(const wchar_t *str, double *out_deg);

/**
 * @brief Parse a wide (@c wchar_t) longitude string using native @c regexp_w.h.
 *
 * @param str     NUL-terminated wide longitude string.
 * @param out_deg Output decimal degrees in `[-180.0, +180.0]`.
 * @return 0 on success, or -1 if invalid or out of range.
 */
int BGL_API bgl_parse_lon_w(const wchar_t *str, double *out_deg);

/* =========================================================================
 * BGLComp Coordinate & Unit Formatters
 * ========================================================================= */

/** @brief Format decimal latitude/longitude as decimal degrees or DD MM.mmmmm. */
const char BGL_API *bgl_format_coord(double deg, int as_dms, char *buf, size_t cap);

/** @brief Format altitude (in metres) as `"%.2fM"` or `"%.3fF"`. */
const char BGL_API *bgl_format_alt(double alt_m, int as_feet, char *buf, size_t cap);

/** @brief Format linear dimension (in metres) as `"%.2fM"` or `"%.3fF"`. */
const char BGL_API *bgl_format_dim(double dim_m, int as_feet, char *buf, size_t cap);

/** @brief Format radio/navaid range (in metres) as `"%.2fM"` or `"%.2fN"`. */
const char BGL_API *bgl_format_range(double range_m, int as_nm, char *buf, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* BGL_COORD_H */
