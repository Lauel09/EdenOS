# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# Build apptrace synthetic fault test binaries for host, arm64, or amd64.
# Usage:
#   gmake -C tools/tests/unittests/apptrace TARGET=host OUTDIR=/tmp/apptrace-tests
#   gmake -C tools/tests/unittests/apptrace TARGET=arm64
#   gmake -C tools/tests/unittests/apptrace TARGET=amd64

TARGET ?= host
EDEN_ROOT := $(abspath $(CURDIR)/../../../..)

ifeq ($(TARGET),host)
  CC := clang
  CFLAGS := -std=c11 -O2 -Wall -Wextra -I$(EDEN_ROOT)/Libraries/Libsystem
  OBJC_FLAGS := -O2 -Wall -Wextra -fobjc-arc -framework Foundation
  LDFLAGS :=
  DYLIB_FLAGS := -dynamiclib
  OUTDIR ?= /tmp/apptrace-host-tests/bin
else
  EDEN_ARCH := $(TARGET)
  include $(EDEN_ROOT)/tools/build/eden-toolchain.mk
  ifneq ($(wildcard $(EDEN_BUILD_DIR)/sdk-edenos-$(EDEN_ARCH)/usr/include/stdio.h),)
    EDEN_SDKROOT := $(EDEN_BUILD_DIR)/sdk-edenos-$(EDEN_ARCH)
  endif
  CC := $(EDEN_CC)
  CFLAGS := -target $(EDEN_TRIPLE) -arch $(EDEN_CLANG_ARCH) $(EDEN_CPU_FLAGS) \
            -mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
            -isysroot $(EDEN_SDKROOT) -I$(EDEN_ROOT)/include \
            -std=c11 -O2 -Wall -Wextra -I$(EDEN_ROOT)/Libraries/Libsystem
  OBJC_FLAGS := -target $(EDEN_TRIPLE) -arch $(EDEN_CLANG_ARCH) $(EDEN_CPU_FLAGS) \
                -mmacosx-version-min=$(EDEN_MACOS_VERSION_MIN) \
                -isysroot $(EDEN_SDKROOT) -I$(EDEN_ROOT)/include \
                -O2 -Wall -Wextra -fobjc-arc \
                -F$(EDEN_SYSROOT)/System/Library/Frameworks \
                -L$(EDEN_SYSROOT)/usr/lib -framework Foundation -lobjc
  LDFLAGS := -target $(EDEN_TRIPLE) -arch $(EDEN_CLANG_ARCH) \
             -isysroot $(EDEN_SDKROOT) \
             -L$(EDEN_SYSROOT)/usr/lib -F$(EDEN_SYSROOT)/System/Library/Frameworks
  DYLIB_FLAGS := $(LDFLAGS) -dynamiclib
  OUTDIR ?= $(EDEN_BUILD_DIR)/apptrace-tests-$(EDEN_ARCH)
endif

C_CASES := \
	t_normal_exit:CASE_NORMAL_EXIT \
	t_error_exit:CASE_ERROR_EXIT \
	t_abort:CASE_ABORT \
	t_segfault:CASE_SEGFAULT \
	t_unimpl:CASE_UNIMPL \
	t_hang:CASE_HANG \
	t_child_crash:CASE_CHILD_CRASH \
	t_output_50mb:CASE_OUTPUT_50MB \
	t_generic_error_exit0:CASE_GENERIC_ERROR_EXIT0

.PHONY: all clean

all: $(OUTDIR)/t_normal_exit \
     $(OUTDIR)/t_error_exit \
     $(OUTDIR)/t_abort \
     $(OUTDIR)/t_segfault \
     $(OUTDIR)/t_unimpl \
     $(OUTDIR)/t_hang \
     $(OUTDIR)/t_child_crash \
     $(OUTDIR)/t_output_50mb \
     $(OUTDIR)/t_generic_error_exit0 \
     $(OUTDIR)/t_objc_exception \
     $(OUTDIR)/t_unrecognized_selector \
     $(OUTDIR)/t_missing_symbol \
     $(OUTDIR)/t_missing_library

$(OUTDIR):
	mkdir -p $(OUTDIR)

define BUILD_C_CASE
$(OUTDIR)/$(1): fault_c_cases.c | $(OUTDIR)
	$(CC) $(CFLAGS) -D$(2) $$< $(LDFLAGS) -o $$@
endef

$(foreach pair,$(C_CASES),$(eval $(call BUILD_C_CASE,$(word 1,$(subst :, ,$(pair))),$(word 2,$(subst :, ,$(pair))))))

$(OUTDIR)/t_objc_exception: fault_objc_cases.m | $(OUTDIR)
	$(CC) $(OBJC_FLAGS) -DCASE_OBJC_EXCEPTION $< -o $@

$(OUTDIR)/t_unrecognized_selector: fault_objc_cases.m | $(OUTDIR)
	$(CC) $(OBJC_FLAGS) -DCASE_UNRECOGNIZED_SELECTOR $< -o $@

# Link against a dylib exporting the symbol, then overwrite the dylib with an empty one
# so dyld reports a real "Symbol not found: _apptrace_missing_test_symbol" at launch.
$(OUTDIR)/t_missing_symbol: fault_c_cases.c fault_lib_helper.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(DYLIB_FLAGS) -DLIB_WITH_SYMBOL -install_name @rpath/libapptrace_sym.dylib \
		fault_lib_helper.c -o $(OUTDIR)/libapptrace_sym.dylib
	$(CC) $(CFLAGS) -DCASE_MISSING_SYMBOL fault_c_cases.c $(LDFLAGS) \
		-L$(OUTDIR) -lapptrace_sym -Wl,-rpath,@executable_path -o $@
	$(CC) $(CFLAGS) $(DYLIB_FLAGS) -DLIB_EMPTY -install_name @rpath/libapptrace_sym.dylib \
		fault_lib_helper.c -o $(OUTDIR)/libapptrace_sym.dylib

# Link against a dylib that is then removed so dyld reports a real "Library not loaded:".
$(OUTDIR)/t_missing_library: fault_c_cases.c fault_lib_helper.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(DYLIB_FLAGS) -DLIB_REMOVED -install_name @rpath/libapptrace_missing.dylib \
		fault_lib_helper.c -o $(OUTDIR)/libapptrace_missing.dylib
	$(CC) $(CFLAGS) -DCASE_MISSING_LIBRARY fault_c_cases.c $(LDFLAGS) \
		-L$(OUTDIR) -lapptrace_missing -Wl,-rpath,@executable_path -o $@
	rm -f $(OUTDIR)/libapptrace_missing.dylib

clean:
	rm -rf $(OUTDIR)
