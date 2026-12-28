# SPDX-License-Identifier: BSD-2-Clause
# Portable build for EdenOS cfprefsd (arm64 + x86_64, host or cross)

CC ?= clang
CFLAGS += -std=c11 -Wall -Wextra -Werror -O2 -fblocks -MMD -MP
LDFLAGS +=

SRCS = bplist.c store.c main.c cfp_auth.c
OBJS = $(SRCS:.c=.o)
DEPS = $(OBJS:.o=.d)

all: cfprefsd

cfprefsd: $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

-include $(DEPS)

clean:
	rm -f cfprefsd $(OBJS) $(DEPS)

.PHONY: all clean
