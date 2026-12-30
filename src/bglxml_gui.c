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
 * @file bglxml_gui.c
 * @brief BglXml graphical shell: a single Windows modal dialog (strict ANSI C89,
 *        Windows NT Unicode "W" APIs only, no @c TCHAR) that collects the
 *        @c bglxml command-line options, validates them, spawns @c bglxml.exe in
 *        a hidden child process and streams its piped output into a log view.
 *
 * Layout:
 * - Tab 1 "Options": input/output/objects/log file edits with Browse buttons
 *   (@c GetOpenFileNameW / @c GetSaveFileNameW), XML dialect combo, output
 *   switches, partial-decode circle (lat/lon/radius) and the section
 *   include/exclude bitset checkboxes.
 * - Tab 2 "Log": read-only multiline edit receiving the child's stdout/stderr.
 * - Buttons: "Decompile" (validate, then run) and "Cancel" (terminate any
 *   running child and exit).
 *
 * Persistence: every edit, combo and checkbox value plus the last directory used
 * by the input and output file dialogs is stored in @c %USERPROFILE%\\.bglxml\\bglxml.ini (UTF-16 INI, created with a
 * BOM so non-ANSI paths survive @c WritePrivateProfileStringW).
 *
 * The "Show decoded XML in Notepad" option launches notepad.exe on the result
 * when bglxml exits with code 0.
 *
 * Validation reuses the statically linked libbglscan / libdglib regex parsers
 * (@c bgl_parse_lat_w, @c bgl_parse_lon_w, @c dg_regcompile_w).
 */

/** @cond BGLXML_GUI_INTERNAL */
#ifndef UNICODE
#  define UNICODE
#endif
#ifndef _UNICODE
#  define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#endif

#include "bgl_coord.h"
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/* =========================================================================
 * Control IDs, custom messages, and geometry (dialog units)
 * ========================================================================= */

#define IDC_TAB          150
#define IDC_LOGVIEW      151
#define IDC_IN_EDIT      101
#define IDC_IN_BTN       102
#define IDC_OUT_EDIT     103
#define IDC_OUT_BTN      104
#define IDC_OBJ_EDIT     105
#define IDC_OBJ_BTN      106
#define IDC_LOGF_EDIT    107
#define IDC_LOGF_BTN     108
#define IDC_FORMAT       109
#define IDC_TERSE        110
#define IDC_DMS          111
#define IDC_FEET         112
#define IDC_MILES        113
#define IDC_NOMODELS     114
#define IDC_LF           115
#define IDC_VERBOSE      116
#define IDC_DEBUG        117
#define IDC_LAT          118
#define IDC_LON          119
#define IDC_RADIUS       120
#define IDC_SECMODE      121
#define IDC_SHOWXML      122
#define IDC_SEC_FIRST    130
#define SEC_COUNT        12

#define WM_APP_LINE      (WM_APP + 1)  /* lParam = malloc'd wchar_t line (receiver frees) */
#define WM_APP_DONE      (WM_APP + 2)  /* wParam = child exit code */

#define MAX_PAGE_CTLS    96
#define PATH_CAP         1024
#define PIPE_CHUNK       4096

/* =========================================================================
 * Static tables
 * ========================================================================= */

static const wchar_t * const g_fmt_args[7] = {
    L"auto", L"fs9", L"fsx", L"p3dv4", L"p3dv5", L"msfs2020", L"msfs2024"
};
static const wchar_t * const g_fmt_labels[7] = {
    L"Auto-detect (default)", L"FS2004 (fs9)", L"FSX / Prepar3D v1-v3 (fsx)",
    L"Prepar3D v4 (p3dv4)", L"Prepar3D v5 / v6 (p3dv5)",
    L"MSFS 2020 (msfs2020)", L"MSFS 2024 (msfs2024)"
};
static const wchar_t * const g_sec_args[SEC_COUNT] = {
    L"airport", L"vor", L"ndb", L"mkb", L"boundary", L"waypoint",
    L"geopol", L"scenery", L"namelist", L"modeldata", L"exclusion", L"timezone"
};
static const wchar_t * const g_sec_labels[SEC_COUNT] = {
    L"Airports", L"VOR / ILS", L"NDB", L"Marker beacons", L"Boundaries",
    L"Waypoints", L"Geopol", L"Scenery objects", L"Name list",
    L"Model data", L"Exclusions", L"Time zones"
};

static const wchar_t g_flt_bgl[] =
    L"BGL files (*.bgl)\0*.bgl\0All files (*.*)\0*.*\0";
static const wchar_t g_flt_xml[] =
    L"XML files (*.xml)\0*.xml\0All files (*.*)\0*.*\0";
static const wchar_t g_flt_txt[] =
    L"Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0";
static const wchar_t g_flt_log[] =
    L"Log files (*.log;*.txt)\0*.log;*.txt\0All files (*.*)\0*.*\0";

/* =========================================================================
 * Global GUI state (single modal dialog => file-scope state is sufficient)
 * ========================================================================= */

static HWND    g_page1[MAX_PAGE_CTLS];
static int     g_page1_count = 0;
static HFONT   g_log_font    = NULL;
static HANDLE  g_proc        = NULL;
static HANDLE  g_thread      = NULL;
static int     g_running     = 0;

static wchar_t g_ini_dir[MAX_PATH + 16];
static wchar_t g_ini_file[MAX_PATH + 40];
static int     g_ini_ok = 0;

static DWORD   g_tmpl[128]; /* DWORD-aligned in-memory DLGTEMPLATE */

static int     g_show_xml = 0;               /* open result in Notepad when the run succeeds */
static wchar_t g_result_xml[1024];           /* output file of the running job */

typedef struct run_ctx {
    HWND   hwnd;
    HANDLE read_pipe;
    HANDLE proc;
} run_ctx;

static run_ctx g_run;

/* =========================================================================
 * Growable wide-character buffer (command line assembly)
 * ========================================================================= */

typedef struct wbuf {
    wchar_t *p;
    size_t   len;
    size_t   cap;
} wbuf;

static int wb_reserve(wbuf *b, size_t extra)
{
    wchar_t *np;
    size_t   ncap;

    if (b->len + extra + 1U <= b->cap) {
        return 0;
    }
    ncap = (b->cap == 0U) ? 512U : b->cap;
    while (ncap < b->len + extra + 1U) {
        ncap *= 2U;
    }
    np = (wchar_t *)realloc(b->p, ncap * sizeof(wchar_t));
    if (np == NULL) {
        return -1;
    }
    b->p   = np;
    b->cap = ncap;
    return 0;
}

static int wb_putc(wbuf *b, wchar_t c)
{
    if (wb_reserve(b, 1U) != 0) {
        return -1;
    }
    b->p[b->len++] = c;
    b->p[b->len]   = L'\0';
    return 0;
}

/* Append s as one CommandLineToArgvW-compatible quoted argument preceded by a space. */
static int wb_arg(wbuf *b, const wchar_t *s)
{
    size_t bs = 0;

    if (wb_putc(b, L' ') != 0 || wb_putc(b, L'"') != 0) {
        return -1;
    }
    for (;; ++s) {
        if (*s == L'\\') {
            ++bs;
            continue;
        }
        if (*s == L'\0') {
            while (bs-- > 0U) { /* double the trailing backslashes before closing quote */
                if (wb_putc(b, L'\\') != 0 || wb_putc(b, L'\\') != 0) {
                    return -1;
                }
            }
            break;
        }
        if (*s == L'"') {
            while (bs-- > 0U) {
                if (wb_putc(b, L'\\') != 0 || wb_putc(b, L'\\') != 0) {
                    return -1;
                }
            }
            if (wb_putc(b, L'\\') != 0 || wb_putc(b, L'"') != 0) {
                return -1;
            }
            bs = 0;
            continue;
        }
        while (bs > 0U) {
            if (wb_putc(b, L'\\') != 0) {
                return -1;
            }
            --bs;
        }
        if (wb_putc(b, *s) != 0) {
            return -1;
        }
    }
    return wb_putc(b, L'"');
}

/* =========================================================================
 * INI persistence: %USERPROFILE%\.bglxml\bglxml.ini (UTF-16, BOM-created)
 * ========================================================================= */

static void ini_init(void)
{
    DWORD n;

    g_ini_ok = 0;
    n = GetEnvironmentVariableW(L"USERPROFILE", g_ini_dir, MAX_PATH);
    if (n == 0U || n >= MAX_PATH) {
        return;
    }
    wcscat(g_ini_dir, L"\\.bglxml");
    wcscpy(g_ini_file, g_ini_dir);
    wcscat(g_ini_file, L"\\bglxml.ini");
    g_ini_ok = 1;
}

static void ini_read_sec(const wchar_t *sec, const wchar_t *key, wchar_t *out, DWORD cap)
{
    out[0] = L'\0';
    if (g_ini_ok) {
        GetPrivateProfileStringW(sec, key, L"", out, cap, g_ini_file);
    }
}

static int ini_read_int(const wchar_t *sec, const wchar_t *key, int def)
{
    if (!g_ini_ok) {
        return def;
    }
    return (int)GetPrivateProfileIntW(sec, key, def, g_ini_file);
}

static void ini_write_sec(const wchar_t *sec, const wchar_t *key, const wchar_t *value)
{
    HANDLE        h;
    DWORD         wrote;
    static const unsigned char bom[2] = { 0xFFU, 0xFEU };

    if (!g_ini_ok) {
        return;
    }
    CreateDirectoryW(g_ini_dir, NULL);
    if (GetFileAttributesW(g_ini_file) == INVALID_FILE_ATTRIBUTES) {
        /* Create as UTF-16LE so non-ANSI folder names are stored losslessly */
        h = CreateFileW(g_ini_file, GENERIC_WRITE, 0, NULL, CREATE_NEW,
                        FILE_ATTRIBUTE_NORMAL, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            WriteFile(h, bom, 2U, &wrote, NULL);
            CloseHandle(h);
        }
    }
    WritePrivateProfileStringW(sec, key, value, g_ini_file);
}

static void ini_read(const wchar_t *key, wchar_t *out, DWORD cap)
{
    ini_read_sec(L"Folders", key, out, cap);
}

static void ini_write(const wchar_t *key, const wchar_t *value)
{
    ini_write_sec(L"Folders", key, value);
}

/* =========================================================================
 * Small string / path helpers
 * ========================================================================= */

static void trim_inplace(wchar_t *s)
{
    size_t n = wcslen(s);
    size_t lead = 0;

    while (n > 0U && (s[n - 1U] == L' ' || s[n - 1U] == L'\t')) {
        s[--n] = L'\0';
    }
    while (s[lead] == L' ' || s[lead] == L'\t') {
        ++lead;
    }
    if (lead > 0U) {
        memmove(s, s + lead, (n - lead + 1U) * sizeof(wchar_t));
    }
}

static void get_text(HWND dlg, int id, wchar_t *buf, int cap)
{
    buf[0] = L'\0';
    GetDlgItemTextW(dlg, id, buf, cap);
    trim_inplace(buf);
}

/* Return pointer to the last path separator, or NULL. */
static wchar_t *last_sep(wchar_t *s)
{
    wchar_t *a = wcsrchr(s, L'\\');
    wchar_t *b = wcsrchr(s, L'/');

    if (a == NULL) {
        return b;
    }
    if (b == NULL) {
        return a;
    }
    return (a > b) ? a : b;
}

static int file_exists(const wchar_t *path)
{
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) == 0U) ? 1 : 0;
}

static int dir_exists(const wchar_t *path)
{
    DWORD a = GetFileAttributesW(path);
    return (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0U) ? 1 : 0;
}

/* Non-zero if the folder that would contain @p path exists (or path is relative to CWD). */
static int parent_dir_exists(const wchar_t *path)
{
    wchar_t  tmp[PATH_CAP];
    wchar_t *sep;
    size_t   n;

    wcsncpy(tmp, path, PATH_CAP - 1U);
    tmp[PATH_CAP - 1U] = L'\0';
    sep = last_sep(tmp);
    if (sep == NULL) {
        return 1;
    }
    *sep = L'\0';
    n = wcslen(tmp);
    if (n == 0U) {
        return 1; /* "\file" => root of current drive */
    }
    if (tmp[n - 1U] == L':') {
        wcscat(tmp, L"\\");
    }
    return dir_exists(tmp);
}

/* Copy directory part of @p path into @p dir (empty if none). */
static void dir_of(const wchar_t *path, wchar_t *dir, size_t cap)
{
    wchar_t *sep;

    wcsncpy(dir, path, cap - 1U);
    dir[cap - 1U] = L'\0';
    sep = last_sep(dir);
    if (sep != NULL) {
        *sep = L'\0';
    } else {
        dir[0] = L'\0';
    }
}

/* =========================================================================
 * UI construction helpers (dialog-unit placement on a template-created dialog)
 * ========================================================================= */

static HWND mk(HWND dlg, const wchar_t *cls, const wchar_t *text,
               DWORD style, DWORD ex, int x, int y, int w, int h,
               int id, int on_page1)
{
    RECT  r;
    HWND  c;
    HFONT f;

    r.left   = x;
    r.top    = y;
    r.right  = x + w;
    r.bottom = y + h;
    MapDialogRect(dlg, &r);
    c = CreateWindowExW(ex, cls, text, style,
                        r.left, r.top, r.right - r.left, r.bottom - r.top,
                        dlg, (HMENU)(UINT_PTR)id, GetModuleHandleW(NULL), NULL);
    if (c != NULL) {
        f = (HFONT)SendMessageW(dlg, WM_GETFONT, 0, 0);
        if (f != NULL) {
            SendMessageW(c, WM_SETFONT, (WPARAM)f, MAKELPARAM(FALSE, 0));
        }
        if (on_page1 && g_page1_count < MAX_PAGE_CTLS) {
            g_page1[g_page1_count++] = c;
        }
    }
    return c;
}

#define ST_CHILD   (WS_CHILD | WS_VISIBLE)
#define ST_TAB     (WS_CHILD | WS_VISIBLE | WS_TABSTOP)

static void mk_label(HWND d, const wchar_t *t, int x, int y, int w)
{
    mk(d, L"STATIC", t, ST_CHILD | SS_LEFT, 0, x, y + 2, w, 8, -1, 1);
}

static void mk_edit(HWND d, int id, int x, int y, int w)
{
    HWND e = mk(d, L"EDIT", L"", ST_TAB | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                x, y, w, 12, id, 1);
    if (e != NULL) {
        SendMessageW(e, EM_SETLIMITTEXT, (WPARAM)(PATH_CAP - 24), 0);
    }
}

static void mk_check(HWND d, int id, const wchar_t *t, int x, int y, int w)
{
    mk(d, L"BUTTON", t, ST_TAB | BS_AUTOCHECKBOX, 0, x, y, w, 10, id, 1);
}

static void mk_group(HWND d, const wchar_t *t, int x, int y, int w, int h)
{
    mk(d, L"BUTTON", t, ST_CHILD | BS_GROUPBOX, 0, x, y, w, h, -1, 1);
}

static void mk_browse(HWND d, int id, int y)
{
    mk(d, L"BUTTON", L"Browse...", ST_TAB | BS_PUSHBUTTON, 0, 256, y - 1, 58, 14, id, 1);
}

static void show_page(HWND dlg, int page)
{
    int i;

    for (i = 0; i < g_page1_count; ++i) {
        ShowWindow(g_page1[i], (page == 0) ? SW_SHOW : SW_HIDE);
    }
    ShowWindow(GetDlgItem(dlg, IDC_LOGVIEW), (page == 1) ? SW_SHOW : SW_HIDE);
    SendMessageW(GetDlgItem(dlg, IDC_TAB), TCM_SETCURSEL, (WPARAM)page, 0);
}

static void build_ui(HWND dlg)
{
    INITCOMMONCONTROLSEX icc;
    TCITEMW              ti;
    HWND                 tab;
    HWND                 cb;
    HWND                 lv;
    int                  i;
    int                  col;
    int                  row;
    int                  sx;
    int                  sy;

    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);

    tab = mk(dlg, L"SysTabControl32", L"",
             WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS,
             0, 4, 4, 322, 278, IDC_TAB, 0);
    memset(&ti, 0, sizeof(ti));
    ti.mask    = TCIF_TEXT;
    ti.pszText = (LPWSTR)L"Options";
    SendMessageW(tab, TCM_INSERTITEMW, 0, (LPARAM)&ti);
    ti.pszText = (LPWSTR)L"Log";
    SendMessageW(tab, TCM_INSERTITEMW, 1, (LPARAM)&ti);

    /* ---- file selectors ---- */
    mk_label(dlg, L"Input BGL file:", 12, 26, 62);
    mk_edit(dlg, IDC_IN_EDIT, 76, 26, 176);
    mk_browse(dlg, IDC_IN_BTN, 27);

    mk_label(dlg, L"Output XML file:", 12, 44, 62);
    mk_edit(dlg, IDC_OUT_EDIT, 76, 44, 176);
    mk_browse(dlg, IDC_OUT_BTN, 45);

    mk_label(dlg, L"Library objects:", 12, 62, 62);
    mk_edit(dlg, IDC_OBJ_EDIT, 76, 62, 176);
    mk_browse(dlg, IDC_OBJ_BTN, 63);

    mk_label(dlg, L"Log file:", 12, 80, 62);
    mk_edit(dlg, IDC_LOGF_EDIT, 76, 80, 176);
    mk_browse(dlg, IDC_LOGF_BTN, 81);

    /* ---- dialect ---- */
    mk_label(dlg, L"XML dialect:", 12, 100, 62);
    cb = mk(dlg, L"COMBOBOX", L"",
            ST_TAB | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 76, 99, 112, 90,
            IDC_FORMAT, 1);
    mk_check(dlg, IDC_SHOWXML, L"Show decoded XML in Notepad", 194, 100, 124);
    if (cb != NULL) {
        for (i = 0; i < 7; ++i) {
            SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)g_fmt_labels[i]);
        }
        SendMessageW(cb, CB_SETCURSEL, 0, 0);
    }

    /* ---- switches ---- */
    mk_group(dlg, L"Output options", 12, 116, 148, 62);
    mk_check(dlg, IDC_TERSE, L"Terse (no offset comments)", 18, 128, 138);
    mk_check(dlg, IDC_DMS,   L"Coordinates as DD MM.mmmm", 18, 139, 138);
    mk_check(dlg, IDC_FEET,  L"Altitudes in feet",         18, 150, 138);
    mk_check(dlg, IDC_MILES, L"Ranges in nautical miles",  18, 161, 138);

    mk_group(dlg, L"Other options", 166, 116, 152, 62);
    mk_check(dlg, IDC_NOMODELS, L"Do not extract .mdl / glTF", 172, 128, 142);
    mk_check(dlg, IDC_LF,       L"Unix LF line endings",       172, 139, 142);
    mk_check(dlg, IDC_VERBOSE,  L"Verbose log",                172, 150, 142);
    mk_check(dlg, IDC_DEBUG,    L"Debug log",                  172, 161, 142);

    /* ---- partial decode circle ---- */
    mk_group(dlg, L"Partial decode circle (optional: all three or none)",
             12, 180, 306, 30);
    mk_label(dlg, L"Lat:", 18, 194, 16);
    mk_edit(dlg, IDC_LAT, 36, 193, 62);
    mk_label(dlg, L"Lon:", 106, 194, 16);
    mk_edit(dlg, IDC_LON, 124, 193, 62);
    mk_label(dlg, L"Radius (km):", 194, 194, 44);
    mk_edit(dlg, IDC_RADIUS, 240, 193, 40);

    /* ---- section filter ---- */
    mk_group(dlg, L"Section filter", 12, 212, 306, 66);
    cb = mk(dlg, L"COMBOBOX", L"",
            ST_TAB | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 18, 224, 150, 50,
            IDC_SECMODE, 1);
    if (cb != NULL) {
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Exclude the checked sections");
        SendMessageW(cb, CB_ADDSTRING, 0, (LPARAM)L"Include only the checked sections");
        SendMessageW(cb, CB_SETCURSEL, 0, 0);
    }
    for (i = 0; i < SEC_COUNT; ++i) {
        col = i / 3;
        row = i % 3;
        sx  = 18 + (col * 75);
        sy  = 240 + (row * 11);
        mk_check(dlg, IDC_SEC_FIRST + i, g_sec_labels[i], sx, sy, 73);
    }

    /* ---- log page ---- */
    lv = mk(dlg, L"EDIT", L"",
            WS_CHILD | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL |
            ES_MULTILINE | ES_READONLY | ES_AUTOHSCROLL | ES_AUTOVSCROLL,
            WS_EX_CLIENTEDGE, 10, 24, 310, 252, IDC_LOGVIEW, 0);
    if (lv != NULL) {
        SendMessageW(lv, EM_SETLIMITTEXT, 0x7FFFFFF0U, 0);
        g_log_font = CreateFontW(-12, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                                 CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                                 FIXED_PITCH | FF_MODERN, L"Consolas");
        if (g_log_font != NULL) {
            SendMessageW(lv, WM_SETFONT, (WPARAM)g_log_font, MAKELPARAM(FALSE, 0));
        }
    }

    /* ---- bottom buttons ---- */
    mk(dlg, L"BUTTON", L"Decompile", ST_TAB | BS_DEFPUSHBUTTON, 0,
       216, 288, 52, 14, IDOK, 0);
    mk(dlg, L"BUTTON", L"Cancel", ST_TAB | BS_PUSHBUTTON, 0,
       272, 288, 52, 14, IDCANCEL, 0);

    show_page(dlg, 0);
}

/* =========================================================================
 * Persistent dialog state: every edit, combo and checkbox <-> [Options] INI
 * ========================================================================= */

typedef struct ctl_key {
    int            id;
    const wchar_t *key;
} ctl_key;

static const ctl_key g_edit_keys[] = {
    { IDC_IN_EDIT,   L"Input"   }, { IDC_OUT_EDIT, L"Output" },
    { IDC_OBJ_EDIT,  L"Objects" }, { IDC_LOGF_EDIT, L"LogFile" },
    { IDC_LAT,       L"Lat"     }, { IDC_LON,      L"Lon" },
    { IDC_RADIUS,    L"Radius"  }
};
static const ctl_key g_combo_keys[] = {
    { IDC_FORMAT, L"Format" }, { IDC_SECMODE, L"SectionMode" }
};
static const ctl_key g_check_keys[] = {
    { IDC_TERSE,   L"Terse"   }, { IDC_DMS,     L"Dms"     },
    { IDC_FEET,    L"Feet"    }, { IDC_MILES,   L"Miles"   },
    { IDC_NOMODELS, L"NoModels" }, { IDC_LF,    L"UnixLF"  },
    { IDC_VERBOSE, L"Verbose" }, { IDC_DEBUG,   L"Debug"   },
    { IDC_SHOWXML, L"ShowXml" }
};
#define N_EDIT_KEYS  (int)(sizeof(g_edit_keys) / sizeof(g_edit_keys[0]))
#define N_COMBO_KEYS (int)(sizeof(g_combo_keys) / sizeof(g_combo_keys[0]))
#define N_CHECK_KEYS (int)(sizeof(g_check_keys) / sizeof(g_check_keys[0]))

static void save_state(HWND dlg)
{
    wchar_t buf[PATH_CAP];
    wchar_t key[32];
    int     i;
    int     v;

    for (i = 0; i < N_EDIT_KEYS; ++i) {
        get_text(dlg, g_edit_keys[i].id, buf, PATH_CAP);
        ini_write_sec(L"Options", g_edit_keys[i].key, buf);
    }
    for (i = 0; i < N_COMBO_KEYS; ++i) {
        v = (int)SendMessageW(GetDlgItem(dlg, g_combo_keys[i].id), CB_GETCURSEL, 0, 0);
        swprintf(buf, PATH_CAP, L"%d", (v < 0) ? 0 : v);
        ini_write_sec(L"Options", g_combo_keys[i].key, buf);
    }
    for (i = 0; i < N_CHECK_KEYS; ++i) {
        ini_write_sec(L"Options", g_check_keys[i].key,
                      (IsDlgButtonChecked(dlg, g_check_keys[i].id) == BST_CHECKED) ? L"1" : L"0");
    }
    for (i = 0; i < SEC_COUNT; ++i) {
        wcscpy(key, L"Sec_");
        wcscat(key, g_sec_args[i]);
        ini_write_sec(L"Options", key,
                      (IsDlgButtonChecked(dlg, IDC_SEC_FIRST + i) == BST_CHECKED) ? L"1" : L"0");
    }
}

static void load_state(HWND dlg)
{
    wchar_t buf[PATH_CAP];
    wchar_t key[32];
    int     i;
    int     v;
    int     count;
    HWND    c;

    if (!g_ini_ok) {
        return;
    }
    for (i = 0; i < N_EDIT_KEYS; ++i) {
        ini_read_sec(L"Options", g_edit_keys[i].key, buf, PATH_CAP);
        SetDlgItemTextW(dlg, g_edit_keys[i].id, buf);
    }
    for (i = 0; i < N_COMBO_KEYS; ++i) {
        c = GetDlgItem(dlg, g_combo_keys[i].id);
        count = (int)SendMessageW(c, CB_GETCOUNT, 0, 0);
        v = ini_read_int(L"Options", g_combo_keys[i].key, 0);
        if (v < 0 || v >= count) {
            v = 0;
        }
        SendMessageW(c, CB_SETCURSEL, (WPARAM)v, 0);
    }
    for (i = 0; i < N_CHECK_KEYS; ++i) {
        CheckDlgButton(dlg, g_check_keys[i].id,
                       ini_read_int(L"Options", g_check_keys[i].key, 0) ? BST_CHECKED : BST_UNCHECKED);
    }
    for (i = 0; i < SEC_COUNT; ++i) {
        wcscpy(key, L"Sec_");
        wcscat(key, g_sec_args[i]);
        CheckDlgButton(dlg, IDC_SEC_FIRST + i,
                       ini_read_int(L"Options", key, 0) ? BST_CHECKED : BST_UNCHECKED);
    }
}

/* =========================================================================
 * File browse dialogs with remembered directories
 * ========================================================================= */

static void do_browse(HWND dlg, int edit_id, int save, const wchar_t *filter,
                      const wchar_t *title, const wchar_t *ini_key,
                      const wchar_t *defext)
{
    OPENFILENAMEW ofn;
    wchar_t       file[PATH_CAP];
    wchar_t       cur[PATH_CAP];
    wchar_t       init_dir[PATH_CAP];
    wchar_t       dir[PATH_CAP];
    wchar_t      *sep;
    BOOL          ok;

    get_text(dlg, edit_id, cur, PATH_CAP);
    sep = last_sep(cur);
    wcscpy(file, (sep != NULL) ? sep + 1 : cur);

    ini_read(ini_key, init_dir, PATH_CAP);
    if (init_dir[0] == L'\0' && sep != NULL) {
        dir_of(cur, init_dir, PATH_CAP);
    }

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize     = sizeof(ofn);
    ofn.hwndOwner       = dlg;
    ofn.lpstrFilter     = filter;
    ofn.nFilterIndex    = 1;
    ofn.lpstrFile       = file;
    ofn.nMaxFile        = PATH_CAP;
    ofn.lpstrInitialDir = (init_dir[0] != L'\0') ? init_dir : NULL;
    ofn.lpstrTitle      = title;
    ofn.lpstrDefExt     = defext;
    if (save) {
        ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST |
                    OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
        ok = GetSaveFileNameW(&ofn);
    } else {
        ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                    OFN_NOCHANGEDIR | OFN_HIDEREADONLY;
        ok = GetOpenFileNameW(&ofn);
    }
    if (!ok) {
        return;
    }

    SetDlgItemTextW(dlg, edit_id, file);
    dir_of(file, dir, PATH_CAP);
    if (dir[0] != L'\0') {
        ini_write(ini_key, dir);
    }

    /* Convenience: suggest <input>.xml when the output field is still empty */
    if (edit_id == IDC_IN_EDIT) {
        wchar_t out[PATH_CAP];
        wchar_t *dot;
        wchar_t *s2;

        get_text(dlg, IDC_OUT_EDIT, out, PATH_CAP);
        if (out[0] == L'\0') {
            wcscpy(out, file);
            dot = wcsrchr(out, L'.');
            s2  = last_sep(out);
            if (dot != NULL && (s2 == NULL || dot > s2)) {
                *dot = L'\0';
            }
            wcscat(out, L".xml");
            SetDlgItemTextW(dlg, IDC_OUT_EDIT, out);
        }
    }
}

/* =========================================================================
 * Validation and command-line assembly
 * ========================================================================= */

static int fail(HWND dlg, int page, int ctl, const wchar_t *msg)
{
    HWND c;

    show_page(dlg, page);
    MessageBoxW(dlg, msg, L"BglXml - invalid option", MB_OK | MB_ICONWARNING);
    c = GetDlgItem(dlg, ctl);
    if (c != NULL) {
        SetFocus(c);
        SendMessageW(c, EM_SETSEL, 0, (LPARAM)-1);
    }
    return -1;
}

static int is_checked(HWND dlg, int id)
{
    return (IsDlgButtonChecked(dlg, id) == BST_CHECKED) ? 1 : 0;
}

/* Validate the radius text with a libdglib wide regex; returns the value or -1.0. */
static double parse_radius(const wchar_t *s)
{
    static const wchar_t pat[] = L"^[ \\t]*[0-9]+(?:\\.[0-9]+)?[ \\t]*$";
    dg_regexp_w         *re;
    dg_regexp_match_w    m;
    int                  rc;
    double               v;

    re = dg_regcompile_w(pat, 0U, NULL);
    if (re == NULL) {
        return -1.0;
    }
    rc = dg_regsearch_cstr_w(re, s, &m);
    dg_regfree_w(re);
    if (rc <= 0) {
        return -1.0;
    }
    v = wcstod(s, NULL);
    return v;
}

/* Validate every option; on success fill @p cl with the full child command line. */
static int build_cmdline(HWND dlg, wbuf *cl)
{
    wchar_t exe[PATH_CAP];
    wchar_t in[PATH_CAP];
    wchar_t out[PATH_CAP];
    wchar_t obj[PATH_CAP];
    wchar_t logf[PATH_CAP];
    wchar_t oarg[PATH_CAP + 16];
    wchar_t lat[64];
    wchar_t lon[64];
    wchar_t rad[64];
    wchar_t list[256];
    wchar_t *sep;
    double  dv;
    int     fmt;
    int     i;
    int     mode;
    int     nsel = 0;
    int     any_circle;
    int     all_circle;

    /* bglxml.exe must sit next to this program */
    if (GetModuleFileNameW(NULL, exe, PATH_CAP) == 0U) {
        return fail(dlg, 0, IDC_IN_EDIT, L"Cannot locate the application folder.");
    }
    sep = last_sep(exe);
    if (sep != NULL) {
        *(sep + 1) = L'\0';
    } else {
        exe[0] = L'\0';
    }
    wcscat(exe, L"bglxml.exe");
    if (!file_exists(exe)) {
        return fail(dlg, 0, IDC_IN_EDIT,
                    L"bglxml.exe was not found next to this program.");
    }

    get_text(dlg, IDC_IN_EDIT, in, PATH_CAP);
    get_text(dlg, IDC_OUT_EDIT, out, PATH_CAP);
    get_text(dlg, IDC_OBJ_EDIT, obj, PATH_CAP);
    get_text(dlg, IDC_LOGF_EDIT, logf, PATH_CAP);
    get_text(dlg, IDC_LAT, lat, 64);
    get_text(dlg, IDC_LON, lon, 64);
    get_text(dlg, IDC_RADIUS, rad, 64);

    if (in[0] == L'\0') {
        return fail(dlg, 0, IDC_IN_EDIT, L"Please choose the input BGL file.");
    }
    if (!file_exists(in)) {
        return fail(dlg, 0, IDC_IN_EDIT, L"The input BGL file does not exist.");
    }
    if (out[0] != L'\0') {
        if (!parent_dir_exists(out)) {
            return fail(dlg, 0, IDC_OUT_EDIT,
                        L"The folder of the output XML file does not exist.");
        }
        if (lstrcmpiW(in, out) == 0) {
            return fail(dlg, 0, IDC_OUT_EDIT,
                        L"The output file must differ from the input file.");
        }
    }
    if (obj[0] != L'\0' && !file_exists(obj)) {
        return fail(dlg, 0, IDC_OBJ_EDIT,
                    L"The library objects file does not exist.");
    }
    if (logf[0] != L'\0' && !parent_dir_exists(logf)) {
        return fail(dlg, 0, IDC_LOGF_EDIT,
                    L"The folder of the log file does not exist.");
    }

    any_circle = (lat[0] != L'\0' || lon[0] != L'\0' || rad[0] != L'\0') ? 1 : 0;
    all_circle = (lat[0] != L'\0' && lon[0] != L'\0' && rad[0] != L'\0') ? 1 : 0;
    if (any_circle && !all_circle) {
        return fail(dlg, 0,
                    (lat[0] == L'\0') ? IDC_LAT :
                    ((lon[0] == L'\0') ? IDC_LON : IDC_RADIUS),
                    L"Partial decode needs latitude, longitude AND radius.");
    }
    if (all_circle) {
        if (bgl_parse_lat_w(lat, &dv) != 0) {
            return fail(dlg, 0, IDC_LAT,
                        L"Invalid latitude. Examples: N47.4489, -34.8222, \"N47 26.93\", N47:26:56.0");
        }
        if (bgl_parse_lon_w(lon, &dv) != 0) {
            return fail(dlg, 0, IDC_LON,
                        L"Invalid longitude. Examples: W122.3093, 100.7472E, \"W122 18.56\", W122:18:33.5");
        }
        dv = parse_radius(rad);
        if (dv <= 0.0 || dv > 20000.0) {
            return fail(dlg, 0, IDC_RADIUS,
                        L"Radius must be a number greater than 0 and at most 20000 (km).");
        }
    }

    /* section list */
    mode = (int)SendMessageW(GetDlgItem(dlg, IDC_SECMODE), CB_GETCURSEL, 0, 0);
    list[0] = L'\0';
    for (i = 0; i < SEC_COUNT; ++i) {
        if (is_checked(dlg, IDC_SEC_FIRST + i)) {
            if (nsel > 0) {
                wcscat(list, L",");
            }
            wcscat(list, g_sec_args[i]);
            ++nsel;
        }
    }
    if (mode == 1 && nsel == 0) {
        return fail(dlg, 0, IDC_SECMODE,
                    L"\"Include only\" needs at least one checked section.");
    }
    if (mode != 1 && nsel == SEC_COUNT) {
        return fail(dlg, 0, IDC_SECMODE,
                    L"Every section is excluded: nothing would be decoded.");
    }

    /* assemble: "bglxml.exe" [options] input */
    cl->len = 0;
    if (cl->p != NULL) {
        cl->p[0] = L'\0';
    }
    if (wb_arg(cl, exe) != 0) {
        return fail(dlg, 0, IDC_IN_EDIT, L"Out of memory.");
    }
    fmt = (int)SendMessageW(GetDlgItem(dlg, IDC_FORMAT), CB_GETCURSEL, 0, 0);
    g_show_xml = is_checked(dlg, IDC_SHOWXML);
    if (out[0] != L'\0') {
        wcscpy(g_result_xml, out);
    } else {
        /* same rule as bglxml: input with its extension replaced by .xml */
        wchar_t *dot;
        wchar_t *s2;
        wcscpy(g_result_xml, in);
        dot = wcsrchr(g_result_xml, L'.');
        s2  = last_sep(g_result_xml);
        if (dot != NULL && (s2 == NULL || dot > s2)) {
            *dot = L'\0';
        }
        wcscat(g_result_xml, L".xml");
    }
    if (fmt > 0 && fmt < 7) {
        wb_arg(cl, L"-F");
        wb_arg(cl, g_fmt_args[fmt]);
    }
    if (is_checked(dlg, IDC_TERSE))    { wb_arg(cl, L"-t"); }
    if (is_checked(dlg, IDC_DMS))      { wb_arg(cl, L"-d"); }
    if (is_checked(dlg, IDC_FEET))     { wb_arg(cl, L"-f"); }
    if (is_checked(dlg, IDC_MILES))    { wb_arg(cl, L"-m"); }
    if (is_checked(dlg, IDC_NOMODELS)) { wb_arg(cl, L"-M"); }
    if (is_checked(dlg, IDC_LF))       { wb_arg(cl, L"--lf"); }
    if (is_checked(dlg, IDC_VERBOSE))  { wb_arg(cl, L"-v"); }
    if (is_checked(dlg, IDC_DEBUG))    { wb_arg(cl, L"-g"); }
    if (all_circle) {
        wb_arg(cl, L"-n"); wb_arg(cl, lat);
        wb_arg(cl, L"-e"); wb_arg(cl, lon);
        wb_arg(cl, L"-r"); wb_arg(cl, rad);
    }
    if (nsel > 0) {
        wb_arg(cl, (mode == 1) ? L"-i" : L"-x");
        wb_arg(cl, list);
    }
    if (out[0] != L'\0') {
        /* -o takes an optional (attached) argument: pass it as --output=FILE */
        wcscpy(oarg, L"--output=");
        wcscat(oarg, out);
        wb_arg(cl, oarg);
    }
    if (obj[0] != L'\0')  { wb_arg(cl, L"-b"); wb_arg(cl, obj); }
    if (logf[0] != L'\0') { wb_arg(cl, L"-l"); wb_arg(cl, logf); }
    if (wb_arg(cl, in) != 0) {
        return fail(dlg, 0, IDC_IN_EDIT, L"Out of memory.");
    }
    return 0;
}

/* =========================================================================
 * Child process: pipe capture on a worker thread -> posted to the dialog
 * ========================================================================= */

/* Convert one narrow output line (UTF-8, falling back to the ANSI code page). */
static wchar_t *decode_line(const char *s, int len)
{
    wchar_t *w;
    int      n;
    UINT     cp = CP_UTF8;
    DWORD    fl = MB_ERR_INVALID_CHARS;

    n = (len > 0) ? MultiByteToWideChar(cp, fl, s, len, NULL, 0) : 0;
    if (len > 0 && n == 0) {
        cp = CP_ACP;
        fl = 0;
        n  = MultiByteToWideChar(cp, fl, s, len, NULL, 0);
    }
    w = (wchar_t *)malloc(((size_t)n + 3U) * sizeof(wchar_t));
    if (w == NULL) {
        return NULL;
    }
    if (n > 0) {
        MultiByteToWideChar(cp, fl, s, len, w, n);
    }
    w[n]     = L'\r';
    w[n + 1] = L'\n';
    w[n + 2] = L'\0';
    return w;
}

static void post_line(HWND hwnd, const char *s, int len)
{
    wchar_t *w;

    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n')) {
        --len;
    }
    w = decode_line(s, len);
    if (w != NULL && !PostMessageW(hwnd, WM_APP_LINE, 0, (LPARAM)w)) {
        free(w);
    }
}

static DWORD WINAPI reader_proc(LPVOID arg)
{
    run_ctx *rc = (run_ctx *)arg;
    char     chunk[PIPE_CHUNK];
    char    *acc = NULL;
    size_t   acc_len = 0;
    size_t   acc_cap = 0;
    DWORD    got;
    DWORD    code = 1;
    size_t   start;
    size_t   i;

    for (;;) {
        if (!ReadFile(rc->read_pipe, chunk, (DWORD)sizeof(chunk), &got, NULL) ||
            got == 0U) {
            break;
        }
        if (acc_len + got > acc_cap) {
            size_t ncap = (acc_cap == 0U) ? 8192U : acc_cap;
            char  *np;
            while (ncap < acc_len + got) {
                ncap *= 2U;
            }
            np = (char *)realloc(acc, ncap);
            if (np == NULL) {
                break;
            }
            acc     = np;
            acc_cap = ncap;
        }
        memcpy(acc + acc_len, chunk, got);
        acc_len += got;

        start = 0;
        for (i = 0; i < acc_len; ++i) {
            if (acc[i] == '\n') {
                post_line(rc->hwnd, acc + start, (int)(i - start + 1U));
                start = i + 1U;
            }
        }
        if (start > 0U) {
            memmove(acc, acc + start, acc_len - start);
            acc_len -= start;
        }
    }
    if (acc != NULL && acc_len > 0U) {
        post_line(rc->hwnd, acc, (int)acc_len);
    }
    free(acc);

    WaitForSingleObject(rc->proc, INFINITE);
    GetExitCodeProcess(rc->proc, &code);
    CloseHandle(rc->read_pipe);
    PostMessageW(rc->hwnd, WM_APP_DONE, (WPARAM)code, 0);
    return 0;
}

static void log_append(HWND dlg, const wchar_t *text)
{
    HWND lv = GetDlgItem(dlg, IDC_LOGVIEW);
    int  n  = GetWindowTextLengthW(lv);

    SendMessageW(lv, EM_SETSEL, (WPARAM)n, (LPARAM)n);
    SendMessageW(lv, EM_REPLACESEL, FALSE, (LPARAM)text);
    SendMessageW(lv, EM_SCROLLCARET, 0, 0);
}

static void set_running(HWND dlg, int running)
{
    g_running = running;
    EnableWindow(GetDlgItem(dlg, IDOK), running ? FALSE : TRUE);
    SetDlgItemTextW(dlg, IDOK, running ? L"Running..." : L"Decompile");
}

static void do_decompile(HWND dlg)
{
    wbuf                cl;
    SECURITY_ATTRIBUTES sa;
    STARTUPINFOW        si;
    PROCESS_INFORMATION pi;
    HANDLE              rd = NULL;
    HANDLE              wr = NULL;
    HANDLE              nul;
    DWORD               tid;
    wchar_t             msg[PATH_CAP + 64];

    if (g_running) {
        return;
    }
    save_state(dlg);
    memset(&cl, 0, sizeof(cl));
    if (build_cmdline(dlg, &cl) != 0) {
        free(cl.p);
        return;
    }

    sa.nLength              = sizeof(sa);
    sa.lpSecurityDescriptor = NULL;
    sa.bInheritHandle       = TRUE;
    if (!CreatePipe(&rd, &wr, &sa, 0U)) {
        MessageBoxW(dlg, L"Cannot create the output pipe.", L"BglXml",
                    MB_OK | MB_ICONERROR);
        free(cl.p);
        return;
    }
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0U);
    nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                      &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    memset(&si, 0, sizeof(si));
    si.cb         = sizeof(si);
    si.dwFlags    = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput  = (nul != INVALID_HANDLE_VALUE) ? nul : NULL;
    si.hStdOutput = wr;
    si.hStdError  = wr;
    memset(&pi, 0, sizeof(pi));

    SetDlgItemTextW(dlg, IDC_LOGVIEW, L"");
    show_page(dlg, 1);
    log_append(dlg, L"> ");
    log_append(dlg, cl.p + 1);
    log_append(dlg, L"\r\n\r\n");

    if (!CreateProcessW(NULL, cl.p + 1, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                        NULL, NULL, &si, &pi)) {
        swprintf(msg, sizeof(msg) / sizeof(msg[0]),
                 L"Cannot start bglxml.exe (error %lu).\r\n",
                 (unsigned long)GetLastError());
        log_append(dlg, msg);
        CloseHandle(rd);
        CloseHandle(wr);
        if (nul != INVALID_HANDLE_VALUE) {
            CloseHandle(nul);
        }
        free(cl.p);
        return;
    }
    CloseHandle(wr); /* parent must drop its write end so ReadFile sees EOF */
    if (nul != INVALID_HANDLE_VALUE) {
        CloseHandle(nul);
    }
    CloseHandle(pi.hThread);
    free(cl.p);

    g_proc = pi.hProcess;
    g_run.hwnd      = dlg;
    g_run.read_pipe = rd;
    g_run.proc      = pi.hProcess;
    g_thread = CreateThread(NULL, 0U, reader_proc, &g_run, 0U, &tid);
    if (g_thread == NULL) {
        TerminateProcess(pi.hProcess, 1U);
        CloseHandle(rd);
        CloseHandle(pi.hProcess);
        g_proc = NULL;
        log_append(dlg, L"Cannot create the reader thread.\r\n");
        return;
    }
    set_running(dlg, 1);
}

static void launch_notepad(HWND dlg, const wchar_t *path)
{
    wbuf                cl;
    STARTUPINFOW        si;
    PROCESS_INFORMATION pi;

    memset(&cl, 0, sizeof(cl));
    if (wb_arg(&cl, L"notepad.exe") != 0 || wb_arg(&cl, path) != 0) {
        free(cl.p);
        return;
    }
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (CreateProcessW(NULL, cl.p + 1, NULL, NULL, FALSE, 0U, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        log_append(dlg, L"Cannot start notepad.exe.\r\n");
    }
    free(cl.p);
}

static void on_done(HWND dlg, DWORD code)
{
    wchar_t msg[96];

    if (g_thread != NULL) {
        WaitForSingleObject(g_thread, 2000U);
        CloseHandle(g_thread);
        g_thread = NULL;
    }
    if (g_proc != NULL) {
        CloseHandle(g_proc);
        g_proc = NULL;
    }
    swprintf(msg, sizeof(msg) / sizeof(msg[0]),
             (code == 0U) ? L"\r\n--- bglxml finished successfully (exit code 0) ---\r\n"
                          : L"\r\n--- bglxml FAILED (exit code %lu) ---\r\n",
             (unsigned long)code);
    log_append(dlg, msg);
    set_running(dlg, 0);
    if (code == 0U && g_show_xml && file_exists(g_result_xml)) {
        launch_notepad(dlg, g_result_xml);
    }
}

static void do_cancel(HWND dlg)
{
    save_state(dlg);
    if (g_running && g_proc != NULL) {
        TerminateProcess(g_proc, 1U);
        if (g_thread != NULL) {
            WaitForSingleObject(g_thread, 3000U);
        }
    }
    EndDialog(dlg, IDCANCEL);
}

/* =========================================================================
 * Dialog procedure and in-memory dialog template
 * ========================================================================= */

static INT_PTR CALLBACK dlg_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    NMHDR *nh;

    switch (msg) {
        case WM_INITDIALOG:
            build_ui(dlg);
            load_state(dlg);
            SetFocus(GetDlgItem(dlg, IDC_IN_EDIT));
            return FALSE; /* we set the focus ourselves */

        case WM_COMMAND:
            switch (LOWORD(wp)) {
                case IDOK:
                    do_decompile(dlg);
                    return TRUE;
                case IDCANCEL:
                    do_cancel(dlg);
                    return TRUE;
                case IDC_IN_BTN:
                    do_browse(dlg, IDC_IN_EDIT, 0, g_flt_bgl,
                              L"Select input BGL file", L"InputDir", NULL);
                    return TRUE;
                case IDC_OUT_BTN:
                    do_browse(dlg, IDC_OUT_EDIT, 1, g_flt_xml,
                              L"Select output XML file", L"OutputDir", L"xml");
                    return TRUE;
                case IDC_OBJ_BTN:
                    do_browse(dlg, IDC_OBJ_EDIT, 0, g_flt_txt,
                              L"Select library objects file", L"InputDir", NULL);
                    return TRUE;
                case IDC_LOGF_BTN:
                    do_browse(dlg, IDC_LOGF_EDIT, 1, g_flt_log,
                              L"Select log file", L"OutputDir", L"log");
                    return TRUE;
                default:
                    break;
            }
            break;

        case WM_NOTIFY:
            nh = (NMHDR *)lp;
            if (nh != NULL && nh->idFrom == (UINT_PTR)IDC_TAB &&
                nh->code == TCN_SELCHANGE) {
                show_page(dlg, (int)SendMessageW(nh->hwndFrom, TCM_GETCURSEL, 0, 0));
                return TRUE;
            }
            break;

        case WM_APP_LINE:
            if (lp != 0) {
                log_append(dlg, (const wchar_t *)lp);
                free((void *)lp);
            }
            return TRUE;

        case WM_APP_DONE:
            on_done(dlg, (DWORD)wp);
            return TRUE;

        case WM_CLOSE:
            do_cancel(dlg);
            return TRUE;

        case WM_DESTROY:
            if (g_log_font != NULL) {
                DeleteObject(g_log_font);
                g_log_font = NULL;
            }
            break;

        default:
            break;
    }
    return FALSE;
}

/* Build an empty DS_SETFONT dialog template (controls are created in WM_INITDIALOG). */
static DLGTEMPLATE *make_template(void)
{
    static const wchar_t title[] = L"BglXml - FS2004 / FSX / Prepar3D / MSFS BGL decompiler";
    static const wchar_t font[]  = L"MS Shell Dlg";
    DLGTEMPLATE *t = (DLGTEMPLATE *)g_tmpl;
    WORD        *p;

    memset(g_tmpl, 0, sizeof(g_tmpl));
    t->style = DS_MODALFRAME | DS_CENTER | DS_SETFONT |
               WS_POPUP | WS_CAPTION | WS_SYSMENU;
    t->dwExtendedStyle = 0;
    t->cdit = 0;
    t->x  = 0;
    t->y  = 0;
    t->cx = 330;
    t->cy = 308;

    p = (WORD *)(t + 1);
    *p++ = 0;                                  /* no menu */
    *p++ = 0;                                  /* default dialog class */
    memcpy(p, title, sizeof(title));
    p += sizeof(title) / sizeof(WORD);
    *p++ = 8;                                  /* point size */
    memcpy(p, font, sizeof(font));
    return t;
}

/** @endcond */

/**
 * @brief Application entry point: initializes libdglib, remembers the INI
 *        location and runs the modal BglXml dialog.
 *
 * @param hInst     Module instance handle.
 * @param hPrev     Unused (always NULL on Win32/Win64).
 * @param lpCmdLine Unused (the shell takes no command-line arguments).
 * @param nShow     Unused.
 * @return Process exit code (0).
 */
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmdLine, int nShow)
{
    (void)hPrev;
    (void)lpCmdLine;
    (void)nShow;

    dg_alloc_init();
    ini_init();
    DialogBoxIndirectParamW(hInst, make_template(), NULL, dlg_proc, 0);
    dglib_shutdown();
    return 0;
}
