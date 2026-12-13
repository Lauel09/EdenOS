# SPDX-License-Identifier: BSD-2-Clause
# Clean-room /usr/sbin/distnoted Makefile for EdenOS.

CC ?= cc
AR ?= ar
BUILD_DIR ?= /tmp/eden-distnoted-build

CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror -MMD -MP
LDFLAGS ?= -lpthread

LIB := $(BUILD_DIR)/libdistnoted_broker.a
BIN := $(BUILD_DIR)/distnoted
DEPS := $(BUILD_DIR)/broker.d $(BUILD_DIR)/main.d

.PHONY: all lib clean

all: $(LIB) $(BIN)

lib: $(LIB)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(BUILD_DIR)/broker.o
	$(AR) rcs $@ $<

$(BIN): $(BUILD_DIR)/main.o $(LIB)
	$(CC) $(CFLAGS) $(BUILD_DIR)/main.o $(LIB) $(LDFLAGS) -o $@

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
