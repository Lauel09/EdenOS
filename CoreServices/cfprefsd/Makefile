# SPDX-License-Identifier: BSD-2-Clause
# Portable build for EdenOS cfprefsd (arm64 + x86_64, host or cross).
# SRCS is the single list of cfprefsd sources; everything else derives from it.

CC ?= clang
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -O2 -fblocks -MMD -MP
LDFLAGS ?=

BUILD_DIR ?= /tmp/eden-cfprefsd-build

SRCS = bplist.c store.c main.c cfp_auth.c
OBJS = $(SRCS:.c=.o)
BIN := $(BUILD_DIR)/cfprefsd
OBJS := $(addprefix $(BUILD_DIR)/,$(OBJS))
DEPS = $(OBJS:.o=.d)

all: $(BIN)

$(BUILD_DIR):
	@mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BIN): $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

-include $(DEPS)

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all clean
