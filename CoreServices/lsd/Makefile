# SPDX-License-Identifier: BSD-2-Clause
# Clean-room /usr/libexec/lsd (LaunchServices Daemon) Makefile for EdenOS.

CC ?= cc
AR ?= ar
BUILD_DIR ?= /tmp/eden-lsd-build

CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror -MMD -MP
ifdef ARCH
CFLAGS += -arch $(ARCH)
endif
LDFLAGS ?= -lpthread

LIB := $(BUILD_DIR)/liblsd_core.a
BIN := $(BUILD_DIR)/lsd
LIB_OBJS := $(BUILD_DIR)/uti.o $(BUILD_DIR)/lsdb.o
MAIN_OBJ := $(BUILD_DIR)/main.o
DEPS := $(LIB_OBJS:.o=.d) $(MAIN_OBJ:.o=.d)

.PHONY: all clean

all: $(LIB) $(BIN)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(LIB_OBJS)
	$(AR) rcs $@ $(LIB_OBJS)

$(BIN): $(MAIN_OBJ) $(LIB)
	$(CC) $(CFLAGS) $(MAIN_OBJ) $(LIB) $(LDFLAGS) -o $@

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
