# SPDX-FileCopyrightText: 2025, 2026 William Bell
#
# SPDX-License-Identifier: GPL-3.0-or-later

# ------------------------------------------------------------
# Configurable variables
# ------------------------------------------------------------
TARGET_OS ?= posix       # default target, can be 'posix' or 'windows'

ifeq ($(TARGET_OS),windows)
	CC     = x86_64-w64-mingw32-gcc
	BINARY = bin/argon.exe
	LDFLAGS = -lgc -lgmp -lm -lmpfr -lbcrypt
else
	CC     = gcc
	BINARY = bin/argon
	LDFLAGS = $(shell pkg-config --libs gmp mpfr bdw-gc) -lm
# 	CFLAGS  += $(shell pkg-config --cflags gmp mpfr bdw-gc)
endif

FLEX_TOOL  = flex
BUILD_DIR  = build/dev

# Install prefix
PREFIX	   ?= /usr/local
INSTALL_DIR	= $(PREFIX)/bin

# Source files
CFILES = \
	external/xxhash/xxhash.c \
	external/cwalk/src/cwalk.c \
	external/libdye/src/dye.c \
	$(filter-out $(LEXER_C),$(shell find src -name '*.c'))

# Include linenoise for any POSIX target (i.e., not Windows)
ifeq ($(TARGET_OS),windows)
# do nothing
else
CFILES += external/linenoise/linenoise.c
endif

LEXER_SRC = src/lexer/lex.l
LEXER_C   = src/lexer/lex.yy.c
LEXER_H   = src/lexer/lex.yy.h

# Object files
OBJFILES = $(patsubst %.c,$(BUILD_DIR)/%.o,$(CFILES)) \
           $(BUILD_DIR)/$(LEXER_C:.c=.o)

# Compiler flags
CFLAGS  = $(ARCHFLAGS) -Wall -Wextra -Wno-unused-function \
          -Werror=unused-result \
          -Iexternal/cwalk/include \
          -Iexternal/libdye/include \
          -Iexternal/bdwgc/include \
		  $(shell pkg-config --cflags gmp mpfr bdw-gc)

VERSION := $(shell git describe --tags)
CFLAGS += -DVERSION=\"$(VERSION)\"
# Strip flag (only for non-debug builds)
STRIP_FLAG = -s

# ------------------------------------------------------------
# Default target
# ------------------------------------------------------------
all: $(BINARY)

# ------------------------------------------------------------
# Lexer generation
# ------------------------------------------------------------
$(LEXER_C) $(LEXER_H): $(LEXER_SRC)
	$(FLEX_TOOL) --header-file=$(LEXER_H) -o $(LEXER_C) $(LEXER_SRC)

# ------------------------------------------------------------
# Compile rule
# ------------------------------------------------------------
# -MMD writes the headers each object includes to a .d file next to it, so a
# changed header rebuilds every object that uses it (-MP keeps a deleted header
# from breaking the build). Objects also depend on this Makefile, so a change
# to the flags rebuilds them all.
$(BUILD_DIR)/%.o: %.c Makefile
	@mkdir -p $(dir $@)
	$(CC) -O3 -MMD -MP -c $< -o $@ $(CFLAGS)

-include $(OBJFILES:.o=.d)

# ------------------------------------------------------------
# Link final binary
# ------------------------------------------------------------
$(BINARY): $(LEXER_C) $(LEXER_H) $(OBJFILES)
	mkdir -p bin
	$(CC) -o $(BINARY) $(OBJFILES) $(LDFLAGS) $(CFLAGS) $(STRIP_FLAG)

# ------------------------------------------------------------
# Variants
# ------------------------------------------------------------
# Native optimizations
native: CFLAGS += -march=native -O3
native: STRIP_FLAG = -s
native: $(BINARY)

# Debug (keep symbols)
debug: CFLAGS += -g -DARGON_DEBUG
debug: STRIP_FLAG =
debug: $(BINARY)

# Full debug (keep symbols, enable ASan)
full-debug: CFLAGS += -g -fsanitize=address -fno-omit-frame-pointer -DARGON_DEBUG
full-debug: STRIP_FLAG =
full-debug: $(BINARY)

# Optimized with profiling
optimised:
	$(MAKE) clean
	$(MAKE) CFLAGS="$(CFLAGS) -O3 -fprofile-generate" STRIP_FLAG=-s $(BINARY)
	$(BINARY) rand_test.ar
	$(MAKE) clean
	$(MAKE) CFLAGS="$(CFLAGS) -O3 -fprofile-use" STRIP_FLAG=-s $(BINARY)

# ------------------------------------------------------------
# Cleanup
# ------------------------------------------------------------
clean:
	rm -rf build bin
	find . -type d -name "__arcache__" -exec rm -rf {} +
	rm -f $(LEXER_C) $(LEXER_H)

# Install stuff
install: $(BINARY)
	install -d $(INSTALL_DIR)
	install -m 755 $(BINARY) $(INSTALL_DIR)/argon
uninstall:
	rm $(INSTALL_DIR)/argon