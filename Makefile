# =============================================================================
# BGLXML - Strict ANSI C89/C90 Makefile (MinGW / TDM-GCC & Linux / POSIX)
#
# Builds:
#   lib/libbglscan_static.a   Reusable static BGL SAX scanner library
#   lib/libbglscan.dll (.so)  Reusable shared BGL SAX scanner library
#   bin/bglxml(.exe)          ANSI & Unicode BGL-to-XML decompiler CLI
#   bin/sample_navaid_scan    Standalone SAX navaids scanner demo (no XML DOM)
#
# Usage:
#   mingw32-make               (default: release, builds static + shared + apps)
#   mingw32-make BUILD=debug   (debug symbols -g3 -O0)
#   mingw32-make static        (static library only)
#   mingw32-make shared        (shared DLL / .so library only)
#   mingw32-make apps          (CLI & sample applications)
#   mingw32-make clean         (remove build, lib, bin outputs)
#   mingw32-make rebuild       (clean + all)
# =============================================================================

ifeq ($(origin CC), default)
    CC = gcc
endif
ifeq ($(origin AR), default)
    AR = ar
endif
RANLIB ?= ranlib

BUILD        ?= release
LIBDGLIB_DIR ?= ../cdata

SRC_DIR    = src
SAMPLE_DIR = samples
LIB_DIR    = lib
BIN_DIR    = bin
OBJ_ROOT   = build

# Layer 1: Reusable SAX BGL scanner library sources
SCAN_SRCS = \
	$(SRC_DIR)/bgl_tables.c \
	$(SRC_DIR)/bgl_coord.c \
	$(SRC_DIR)/bgl_objlib.c \
	$(SRC_DIR)/bgl_scan.c \
	$(SRC_DIR)/bgl_scan_nav.c \
	$(SRC_DIR)/bgl_scan_obj.c \
	$(SRC_DIR)/bgl_scan_apt.c

# Layer 2: XML DOM consumer + ANSI/Unicode CLI sources
CLI_SRCS = \
	$(SRC_DIR)/bgl_xml_dom.c \
	$(SRC_DIR)/bglxml_cli.c

SAMPLE_SRCS = \
	$(SAMPLE_DIR)/sample_navaid_scan.c

# Platform abstractions (libdglib is linked statically into all targets)
ifeq ($(OS),Windows_NT)
    EXE_EXT        = .exe
    TARGET_SHARED  = $(LIB_DIR)/libbglscan.dll
    TARGET_DEF     = $(LIB_DIR)/libbglscan_def.def
    TARGET_IMPLIB  = $(LIB_DIR)/libbglscan.dll.a
    DGLIB_STATIC   = $(LIBDGLIB_DIR)/lib/libdglib_static.a
    OS_LIBS        = -lm -lws2_32
    SHARED_CFLAGS  = -DBGLSCAN_BUILDING_DLL=1 -DEXPORT=
    SHARED_LDFLAGS = -shared -Wl,--output-def,$(TARGET_DEF),--out-implib,$(TARGET_IMPLIB),--add-stdcall-alias
    SHARED_LIBS    = $(DGLIB_STATIC) -static-libgcc $(OS_LIBS)
    MKDIR_P        = if not exist "$(subst /,\,$(1))" mkdir "$(subst /,\,$(1))"
    RM_F           = if exist "$(subst /,\,$(1))" del /Q /F "$(subst /,\,$(1))"
    RM_RF          = if exist "$(subst /,\,$(1))" rmdir /S /Q "$(subst /,\,$(1))"
else
    EXE_EXT        =
    TARGET_SHARED  = $(LIB_DIR)/libbglscan.so
    TARGET_DEF     =
    TARGET_IMPLIB  =
    DGLIB_STATIC   = $(LIBDGLIB_DIR)/lib/libdglib_static.a
    OS_LIBS        = -lm -lpthread
    SHARED_CFLAGS  = -fPIC -DBGLSCAN_BUILDING_DLL=1 -DEXPORT=
    SHARED_LDFLAGS = -shared -Wl,-soname,libbglscan.so
    SHARED_LIBS    = $(DGLIB_STATIC) $(OS_LIBS)
    MKDIR_P        = mkdir -p "$(1)"
    RM_F           = rm -f "$(1)"
    RM_RF          = rm -rf "$(1)"
endif

TARGET_STATIC = $(LIB_DIR)/libbglscan_static.a
TARGET_CLI    = $(BIN_DIR)/bglxml$(EXE_EXT)
TARGET_SAMPLE = $(BIN_DIR)/sample_navaid_scan$(EXE_EXT)

# Windows-only graphical shell (bglxml_gui.exe)
ifeq ($(OS),Windows_NT)
    TARGET_GUI = $(BIN_DIR)/bglxml_gui$(EXE_EXT)
    GUI_SRCS   = $(SRC_DIR)/bglxml_gui.c
else
    TARGET_GUI =
    GUI_SRCS   =
endif

OBJ_STATIC = $(OBJ_ROOT)/static/$(BUILD)
OBJ_SHARED = $(OBJ_ROOT)/shared/$(BUILD)
OBJ_APPS   = $(OBJ_ROOT)/apps/$(BUILD)

SCAN_STATIC_OBJS = $(patsubst $(SRC_DIR)/%.c,$(OBJ_STATIC)/%.o,$(SCAN_SRCS))
SCAN_SHARED_OBJS = $(patsubst $(SRC_DIR)/%.c,$(OBJ_SHARED)/%.o,$(SCAN_SRCS))
CLI_OBJS         = $(patsubst $(SRC_DIR)/%.c,$(OBJ_APPS)/%.o,$(CLI_SRCS))
SAMPLE_OBJS      = $(patsubst $(SAMPLE_DIR)/%.c,$(OBJ_APPS)/%.o,$(SAMPLE_SRCS))
GUI_OBJS         = $(patsubst $(SRC_DIR)/%.c,$(OBJ_APPS)/%.o,$(GUI_SRCS))

WARN_CFLAGS = -ansi -pedantic -Wall -Wextra -Werror
INC_CFLAGS  = -I$(SRC_DIR) -I$(LIBDGLIB_DIR)/src

ifeq ($(BUILD),debug)
    OPT_CFLAGS = -g3 -O0 -DDEBUG
    STRIP_FLAG =
else ifeq ($(BUILD),release)
    OPT_CFLAGS = -O2 -DNDEBUG
    STRIP_FLAG = -s
else
    $(error Invalid BUILD='$(BUILD)'. Use BUILD=release or BUILD=debug)
endif

STATIC_CFLAGS = $(WARN_CFLAGS) $(INC_CFLAGS) $(OPT_CFLAGS) -DEXPORT=
DLL_CFLAGS    = $(WARN_CFLAGS) $(INC_CFLAGS) $(OPT_CFLAGS) $(SHARED_CFLAGS)

.PHONY: all static shared apps release debug clean rebuild help

all: static shared apps

static: $(TARGET_STATIC)

shared: $(TARGET_SHARED)

apps: $(TARGET_CLI) $(TARGET_SAMPLE) $(TARGET_GUI)

release:
	$(MAKE) BUILD=release all

debug:
	$(MAKE) BUILD=debug all

# --- Reusable static library ---
$(TARGET_STATIC): $(SCAN_STATIC_OBJS)
	@$(call MKDIR_P,$(LIB_DIR))
	@$(call RM_F,$@)
	$(AR) rcs $@ $(SCAN_STATIC_OBJS)
	$(RANLIB) $@

$(OBJ_STATIC)/%.o: $(SRC_DIR)/%.c
	@$(call MKDIR_P,$(OBJ_STATIC))
	$(CC) $(STATIC_CFLAGS) -c $< -o $@

# --- Reusable shared library (DLL / .so) ---
$(TARGET_SHARED): $(SCAN_SHARED_OBJS)
	@$(call MKDIR_P,$(LIB_DIR))
	$(CC) $(SHARED_LDFLAGS) $(STRIP_FLAG) $(SCAN_SHARED_OBJS) -o $@ $(SHARED_LIBS)

$(OBJ_SHARED)/%.o: $(SRC_DIR)/%.c
	@$(call MKDIR_P,$(OBJ_SHARED))
	$(CC) $(DLL_CFLAGS) -c $< -o $@

# --- BGLXML CLI (linked statically against libbglscan + libdglib) ---
$(TARGET_CLI): $(CLI_OBJS) $(TARGET_STATIC)
	@$(call MKDIR_P,$(BIN_DIR))
	$(CC) $(STRIP_FLAG) $(CLI_OBJS) $(TARGET_STATIC) $(DGLIB_STATIC) -o $@ $(OS_LIBS)

$(OBJ_APPS)/%.o: $(SRC_DIR)/%.c
	@$(call MKDIR_P,$(OBJ_APPS))
	$(CC) $(STATIC_CFLAGS) -c $< -o $@

# --- Standalone SAX Navaids Demo (no XML DOM dependency) ---
$(TARGET_SAMPLE): $(SAMPLE_OBJS) $(TARGET_STATIC)
	@$(call MKDIR_P,$(BIN_DIR))
	$(CC) $(STRIP_FLAG) $(SAMPLE_OBJS) $(TARGET_STATIC) $(DGLIB_STATIC) -o $@ $(OS_LIBS)

$(OBJ_APPS)/%.o: $(SAMPLE_DIR)/%.c
	@$(call MKDIR_P,$(OBJ_APPS))
	$(CC) $(STATIC_CFLAGS) -c $< -o $@

ifeq ($(OS),Windows_NT)
# --- BglXml graphical shell (GUI subsystem, libdglib linked statically) ---
$(TARGET_GUI): $(GUI_OBJS) $(TARGET_STATIC)
	@$(call MKDIR_P,$(BIN_DIR))
	$(CC) -mwindows $(STRIP_FLAG) $(GUI_OBJS) $(TARGET_STATIC) $(DGLIB_STATIC) -o $@ -lcomctl32 -lcomdlg32 -lgdi32 -luser32 $(OS_LIBS)
endif

clean:
	@$(call RM_RF,$(OBJ_ROOT))
	@$(call RM_RF,$(LIB_DIR))
	@$(call RM_RF,$(BIN_DIR))

rebuild: clean all

help:
	@echo Targets:
	@echo   all      Build static lib, shared lib, bglxml CLI, and navaid sample
	@echo   static   Build $(TARGET_STATIC)
	@echo   shared   Build $(TARGET_SHARED)
	@echo   apps     Build $(TARGET_CLI) and $(TARGET_SAMPLE)
	@echo   release  Build in release mode (-O2 -DNDEBUG)
	@echo   debug    Build in debug mode (-g3 -O0 -DDEBUG)
	@echo   clean    Remove build/, lib/, and bin/ directories
	@echo   rebuild  Clean and rebuild everything
