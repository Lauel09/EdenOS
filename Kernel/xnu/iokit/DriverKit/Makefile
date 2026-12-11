export MakeInc_cmd=${SRCROOT}/makedefs/MakeInc.cmd
export MakeInc_def=${SRCROOT}/makedefs/MakeInc.def
export MakeInc_rule=${SRCROOT}/makedefs/MakeInc.rule
export MakeInc_dir=${SRCROOT}/makedefs/MakeInc.dir

IIG_INCFLAGS = -I$(SRCROOT)/iokit -I$(SRCROOT)/osfmk -I$(SRCROOT)/bsd -I$(OBJROOT)/bsd $(INCFLAGS_EXTERN)
OTHER_IIG_CFLAGS = $(IIG_INCFLAGS) -isysroot $(SDKROOT) -x c++ -std=gnu++1z -D__IIG=1 -DDRIVERKIT_PRIVATE=1 $(DEPLOYMENT_TARGET_DEFINES)

INCDIR = $(FRAMEDIR)/$(DKIT_INCDIR)
DRIVERKITINCDIR = $(DRIVERKITFRAMEDIR)/$(DRIVERKIT_DKIT_INCDIR)
LCLDIR = $(FRAMEDIR)/$(DKIT_PINCDIR)

include $(MakeInc_cmd)
include $(MakeInc_def)

ALL_DEFS = $(notdir $(wildcard $(SOURCE)*.iig))
ALL_HDRS = $(notdir $(wildcard $(SOURCE)*.h))

EXPINC_SUBDIRS = ${INSTINC_SUBDIRS}

INSTALL_MI_DIR = .

EXPORT_MI_DIR = DriverKit

GENERATED_HEADERS = $(patsubst %.iig,%.h,$(ALL_DEFS))

GENERATED_IMPL = $(patsubst %.iig,%.iig.cpp,$(ALL_DEFS))

INSTALL_MI_LIST = $(ALL_DEFS)
INSTALL_DRIVERKIT_MI_LIST = $(ALL_DEFS)

OTHER_HEADERS = IOTypes.h IOReturn.h IORPC.h IOKitKeys.h

EXPORT_MI_GEN_LIST = $(GENERATED_HEADERS)  $(OTHER_HEADERS)
INSTALL_MI_GEN_LIST = $(GENERATED_HEADERS)  $(OTHER_HEADERS)
INSTALL_DRIVERKIT_MI_GEN_LIST = $(GENERATED_HEADERS)  $(OTHER_HEADERS)
INSTALL_KF_MI_GEN_LIST = $(GENERATED_HEADERS)  $(OTHER_HEADERS)

COMP_FILES = ${GENERATED_HEADERS} $(GENERATED_IMPL)

# ${IIG} must be a prerequisite: the header is a pure function of the tool and
# the .iig, but without it a rebuilt iig leaves the previous output in place.
# That is not theoretical.  The checked-in headers here are Apple's
# "iig(DriverKit-254)" output and carry eleven "class NATIVE KERNEL X" lines; on
# a fresh checkout they are as new as their .iig sources, so anything that
# copies source over object shortens the gap to seconds.  An iig-linux fix that
# is correct and still has no effect is the symptom to look for here.
$(GENERATED_HEADERS) : \
	%.h : %.iig ${IIG}
	$(IIG) --def $< --header $@ --impl $(patsubst %.h,%.iig.cpp,$@) --framework-name DriverKit ${OTHER_IIG_FLAGS} -- ${OTHER_IIG_CFLAGS}

$(GENERATED_IMPL) : $(GENERATED_HEADERS)

ifeq ($(REBUILD_IIG_CPP),1)
do_build_all:: $(COMP_FILES)
else
# The compile rules look for ./DriverKit/*.iig.cpp under
# <objdir>/iokit/$(CURRENT_KERNEL_CONFIG)/, where <objdir> is the build
# config's objdir (e.g. RELEASE_ARM64_T7000, RELEASE_X86_64). Deriving it
# from ${KERNEL_CONFIGS}_$(MACHINE) only matches when MACHINE happens to
# name the objdir (x86_64/NONE); on arm64 MACHINE=aarch64 lands in
# RELEASE_aarch64/, where nothing looks.
DK_DESTDIR = $(OBJROOT)/$(if $(CURRENT_BUILD_CONFIG),$(call function_convert_build_config_to_objdir,$(CURRENT_BUILD_CONFIG)),${KERNEL_CONFIGS}_$(MACHINE))/iokit/$(if $(CURRENT_KERNEL_CONFIG),$(CURRENT_KERNEL_CONFIG),${KERNEL_CONFIGS})/DriverKit
do_build_all::
	mkdir -pv $(DK_DESTDIR)
	cp -fv $(SRCROOT)/iokit/DriverKit/*.iig.cpp \
		$(DK_DESTDIR)/
endif

include $(MakeInc_rule)
include $(MakeInc_dir)
