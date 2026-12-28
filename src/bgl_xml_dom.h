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
 * @file bgl_xml_dom.h
 * @brief BGL SAX-to-libdglib XML DOM builder and BGLComp XML serializer
 *        (supporting narrow and wide @c _w output paths).
 */

#ifndef BGL_XML_DOM_H
#define BGL_XML_DOM_H

#include "bgl_scan.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Formatting and extraction options for the XML DOM builder. */
typedef struct bgl_xml_options {
    int             terse;          /**< Non-zero to omit verbose offset/section comments. */
    int             latlon_dms;     /**< Non-zero to format coordinates as DD MM.mmmmm. */
    int             alt_feet;       /**< Non-zero to format altitudes/dims in feet (F). */
    int             range_nm;       /**< Non-zero to format ranges in nautical miles (N). */
    int             extract_models; /**< Non-zero to write extracted .mdl/.gltf.bin files to disk. */
    bgl_sim_version target_format;  /**< XML dialect (BGL_SIM_AUTO = auto-detect). */
    const char     *model_dir;      /**< Narrow directory for extracted model files (optional). */
    const wchar_t  *model_dir_w;    /**< Wide directory for extracted model files (optional). */
    dg_logger      *logger;         /**< Optional libdglib logger for diagnostics. */
} bgl_xml_options;

/** @brief Opaque XML DOM document builder handle. */
typedef struct bgl_xml_doc bgl_xml_doc;

/**
 * @brief Allocate and initialize an XML DOM document rooted at `<FSData>`.
 *
 * Populates the XML declaration prolog (`<?xml version="1.0" encoding="ISO-8859-1"?>`)
 * and timestamp comment using `dg_dt_now_local()`.
 *
 * @param opts Optional formatting/model-extraction options (NULL for defaults).
 * @return Newly initialized handle, or NULL on allocation failure.
 */
bgl_xml_doc *bgl_xml_doc_init(const bgl_xml_options *opts);

/** @brief Destroy the XML DOM document, prolog nodes, and underlying `dom_tree`. */
void bgl_xml_doc_kill(bgl_xml_doc *doc);

/**
 * @brief Populate a ::bgl_sax_callbacks table bound to build elements into @p doc.
 *
 * Pass @p doc as the `user_ctx` when calling bgl_scanner_init() or
 * bgl_scanner_set_callbacks().
 *
 * @param out_cb Destination callback table to fill.
 */
void bgl_xml_doc_fill_callbacks(bgl_sax_callbacks *out_cb);

/** @brief Return the underlying libdglib `dom_tree` (rooted at `<FSData>`). */
dom_tree *bgl_xml_doc_tree(bgl_xml_doc *doc);

/**
 * @brief Serialize the complete XML DOM (prolog + `<FSData>` tree) to a narrow file path.
 *
 * @param doc       Completed XML DOM document.
 * @param path      Narrow destination file path.
 * @param use_lf    Non-zero for Unix LF line endings, 0 for Windows CRLF.
 * @param out_bytes Optional output receiving bytes written.
 * @return BGL_OK on success, or a negative BGL_ERR_* code on error.
 */
int bgl_xml_doc_save(const bgl_xml_doc *doc, const char *path,
                     int use_lf, size_t *out_bytes);

/**
 * @brief Wide (@c wchar_t) counterpart to bgl_xml_doc_save().
 *
 * Uses native `_wfopen()` on Windows and UTF-8 encoding on POSIX.
 *
 * @param doc       Completed XML DOM document.
 * @param wpath     Wide destination file path.
 * @param use_lf    Non-zero for Unix LF line endings, 0 for Windows CRLF.
 * @param out_bytes Optional output receiving bytes written.
 * @return BGL_OK on success, or a negative BGL_ERR_* code on error.
 */
int bgl_xml_doc_save_w(const bgl_xml_doc *doc, const wchar_t *wpath,
                       int use_lf, size_t *out_bytes);

#ifdef __cplusplus
}
#endif

#endif /* BGL_XML_DOM_H */
