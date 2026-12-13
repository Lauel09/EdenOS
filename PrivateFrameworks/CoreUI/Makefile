# SPDX-License-Identifier: BSD-2-Clause
# Clean-room CoreUI Assets.car runtime library Makefile for EdenOS.

CC ?= cc
AR ?= ar
BUILD_DIR ?= /tmp/eden-coreui-build

CFLAGS ?= -O2 -std=c11 -Wall -Wextra -Werror -MMD -MP
LDFLAGS ?= -lz

SRCS := bom.c lzfse.c deepmap2.c car.c
OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)
LIB  := $(BUILD_DIR)/libCoreUI_car.a

.PHONY: all clean

all: $(LIB)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(LIB): $(OBJS)
	$(AR) rcs $@ $(OBJS)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
