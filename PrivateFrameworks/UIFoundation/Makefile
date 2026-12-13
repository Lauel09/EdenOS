# SPDX-License-Identifier: BSD-2-Clause
# Clean-room UIFoundation NIBArchive codec Makefile for EdenOS.

CC ?= cc
AR ?= ar
BUILD_DIR ?= /tmp/eden-nibarchive-build

CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror -MMD -MP
ifdef ARCH
CFLAGS += -arch $(ARCH)
endif

LIB := $(BUILD_DIR)/libUIFoundation_nib.a
OBJ := $(BUILD_DIR)/nibarchive.o
DEP := $(BUILD_DIR)/nibarchive.d

.PHONY: all clean

all: $(LIB)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(OBJ): nibarchive.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJ)
	$(AR) rcs $@ $<

clean:
	rm -rf $(BUILD_DIR)

-include $(DEP)
