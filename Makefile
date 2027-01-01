# KaiHEN Reload: an Ultrahand overlay that reloads kaiHEN on Switch 2.
#   make ounce   lays the SD card files out in out/
# Modified from AudioSwitch's Makefile (GPL-2.0), 2026-12-31.
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)
include ${TOPDIR}/lib/libultrahand/ultrahand_rules.mk

ifneq ($(SWITCH2),1)
ifeq ($(filter clean,$(MAKECMDGOALS)),)
$(error kaiHEN only exists on Switch 2: use make ounce)
endif
endif

# libultrahand needs newer kaiHEN headers than the devkit installs. CPPFLAGS comes before the
# other include paths, and names the devkit's own copy, so ours goes in front of it.
ifeq ($(SWITCH2),1)
CPPFLAGS := -I${TOPDIR}/lib/kaihen/include $(CPPFLAGS)
endif

APP_TITLE   := KaiHEN Reload
APP_AUTHOR  := stevSTANY
APP_VERSION := 0.3.0
TARGET      := kaihen-reload
BUILD       := build
SOURCES     := source
INCLUDES    := source
NO_ICON     := 1

include ${TOPDIR}/lib/libultrahand/ultrahand.mk

ARCH := -march=armv8-a+simd+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS := -g -Wall -Os -ffunction-sections -fdata-sections -flto \
          -fuse-linker-plugin -fomit-frame-pointer -finline-small-functions \
          -fno-strict-aliasing -frename-registers -falign-functions=16 \
          $(ARCH) $(DEFINES)
CFLAGS += $(INCLUDE) -D__SWITCH__ -DAPP_VERSION="\"$(APP_VERSION)\"" -D_FORTIFY_SOURCE=2
CFLAGS += -DUSING_WIDGET_DIRECTIVE=1
CFLAGS += -DUSE_EXCEPTION_WRAP=1

CXXFLAGS := $(CFLAGS) -std=c++23 -Wno-dangling-else -ffast-math -fno-finite-math-only \
            -fno-unwind-tables -fno-asynchronous-unwind-tables \
            -fno-exceptions -fno-rtti -flto=$(ULTRA_NPROC)

ASFLAGS := $(ARCH)
LDFLAGS += -Wl,-wrap,__cxa_throw -Wl,-wrap,_Unwind_Resume -Wl,-wrap,__gxx_personality_v0
LDFLAGS += -specs=$(DEVKITPRO)/libnx/switch.specs $(ARCH) -Wl,-Map,$(notdir $*.map)
LDFLAGS += -Wl,--as-needed -Wl,--gc-sections -flto=$(ULTRA_NPROC)

LIBS := -lcurl -lz -lminizip -lmbedtls -lmbedx509 -lmbedcrypto -lnx

include ${TOPDIR}/lib/libultrahand/ultrahand_switch2.mk

LIBDIRS := $(PORTLIBS) $(LIBNX)

include ${TOPDIR}/lib/libultrahand/ultrahand_overlay.mk
