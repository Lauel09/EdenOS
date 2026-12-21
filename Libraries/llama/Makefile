# SPDX-License-Identifier: MPL-2.0
# Thin wrapper for building upstream llama.cpp against EdenOS shared libggml.

ARCH ?= both

.PHONY: all install clean

all install:
	bash ../../tools/build-llama.sh --arch $(ARCH)

clean:
	bash ../../tools/build-llama.sh --arch $(ARCH) --clean
