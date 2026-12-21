# EdenOS Libraries/ggml wrapper Makefile
# Delegates to tools/build-ggml.sh so all build artifacts remain out-of-tree in ../build/ggml-build-{arm64,amd64}.

ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))/../..)
ARCH ?= both

.PHONY: all arm64 amd64 clean

all:
	@$(ROOT)/tools/build-ggml.sh --arch $(ARCH)

arm64:
	@$(ROOT)/tools/build-ggml.sh --arch arm64

amd64:
	@$(ROOT)/tools/build-ggml.sh --arch amd64

clean:
	@rm -rf $(ROOT)/../build/ggml-build-arm64 $(ROOT)/../build/ggml-build-amd64 $(ROOT)/../build/ggml-host-tools
