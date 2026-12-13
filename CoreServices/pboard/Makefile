# SPDX-License-Identifier: BSD-2-Clause
# Clean-room /usr/libexec/pboard Makefile for EdenOS.

CC ?= cc
AR ?= ar
BUILD_DIR ?= /tmp/eden-pboard-build

CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror -MMD -MP
LDFLAGS ?= -lpthread

LIB_SRCS := uti_translate.c store.c
LIB_OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(LIB_SRCS))
DAEMON_OBJ := $(BUILD_DIR)/main.o
DEPS := $(LIB_OBJS:.o=.d) $(DAEMON_OBJ:.o=.d)

LIB := $(BUILD_DIR)/libpboard_store.a
BIN := $(BUILD_DIR)/pboard

.PHONY: all lib clean

all: $(LIB) $(BIN)

lib: $(LIB)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(LIB_OBJS)
	$(AR) rcs $@ $(LIB_OBJS)

$(BIN): $(DAEMON_OBJ) $(LIB)
	$(CC) $(CFLAGS) $(DAEMON_OBJ) $(LIB) $(LDFLAGS) -o $@

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
