# PC renderer for the firmware's LVGL screens (see README.md).
#   make [-j8]                                   build
#   make run SCRIPT=scripts/site_en.txt OUT=dir  build, run a script, write PNGs to OUT
# Variables: SRC_ROOT (repository, default two levels up), LVGL_DIR (LVGL 9.1.0
# sources, default the PlatformIO download), OUT, SCRIPT, RUNFLAGS, M32=1.
HERE      := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
SRC_ROOT  ?= $(abspath $(HERE)/../..)
LVGL_DIR  ?= $(SRC_ROOT)/.pio/libdeps/esp32s3/lvgl
LVGL_WANT := 9.1.0
LV_CONF   := $(abspath $(SRC_ROOT)/include/lv_conf.h)
# M32=1: build as a 32-bit program (gcc-multilib), so pointers and LVGL
# object sizes match the ESP32-S3 and the lv_mem pool numbers are realistic.
ifeq ($(M32),1)
ARCH      := -m32
BUILD     ?= $(HERE)/build/m32
# shim.cpp needs only C headers: no 32-bit libstdc++ (g++-multilib) needed
CXXARCH   := -nostdinc++
else
ARCH      :=
CXXARCH   :=
BUILD     ?= $(HERE)/build/native
endif
SCRIPT    ?= $(HERE)/scripts/site_en.txt
OUT       ?=

# LVGL's version, read from its own lvgl.h
LVGL_VER  := $(shell sed -n 's/^\#define LVGL_VERSION_\(MAJOR\|MINOR\|PATCH\) \([0-9]*\).*/\2/p' $(LVGL_DIR)/lvgl.h 2>/dev/null | paste -sd. -)

CC        ?= cc
CXX       ?= g++
OPT       ?= -O2 -g
# The only lv_conf.h-related setting: point LVGL at the repository's own
# lv_conf.h (as -D LV_CONF_PATH in platformio.ini). LVGL and the UI sources
# are not ours to fix, so their warnings are off (-w); harness.c and shim.cpp
# are built with -Wall -Wextra.
COMMON    := $(ARCH) $(OPT) -DLV_CONF_PATH=$(LV_CONF) -I$(LVGL_DIR) -I$(HERE)/stubs -I$(SRC_ROOT)/src/ui -MMD -MP
CFLAGS    := $(COMMON) -std=gnu11

# LVGL objects are keyed by lv_conf.h content, so a changed lv_conf.h
# rebuilds them.
LVCONF_KEY := $(shell md5sum $(LV_CONF) 2>/dev/null | cut -c1-10)
LVGL_SRCS := $(shell find $(LVGL_DIR)/src -name '*.c' 2>/dev/null)
LVGL_OBJS := $(patsubst $(LVGL_DIR)/%.c,$(BUILD)/lvgl-$(LVCONF_KEY)/%.o,$(LVGL_SRCS))
LVGL_LIB  := $(BUILD)/lvgl-$(LVCONF_KEY)/liblvgl.a

# Every .c under src/ui (GUI.c, Behaviour/*.c, Content/screens/*.c, fonts,
# images, i18n, ...), by glob: new files are picked up on their own.
UI_DIR    := $(abspath $(SRC_ROOT))/src/ui
UI_SRCS   := $(shell find $(UI_DIR) -name '*.c' | sort)
UI_OBJS   := $(patsubst $(UI_DIR)/%.c,$(BUILD)/ui/%.o,$(UI_SRCS))
H_OBJS    := $(BUILD)/harness/harness.o $(BUILD)/harness/shim.o
BIN       := $(BUILD)/render

all: check $(BIN)

check:
	@test -f $(LV_CONF) || { echo "screen-render: no lv_conf.h at $(LV_CONF) (SRC_ROOT=$(SRC_ROOT))"; exit 1; }
	@test -f $(LVGL_DIR)/lvgl.h || { echo "screen-render: no LVGL sources at $(LVGL_DIR)."; \
	  echo "  Run 'pio run' once in the repository (PlatformIO downloads lvgl/lvgl @ $(LVGL_WANT)),"; \
	  echo "  or pass LVGL_DIR=<folder with lvgl.h and src/>."; exit 1; }
	@test "$(LVGL_VER)" = "$(LVGL_WANT)" || { echo "screen-render: LVGL at $(LVGL_DIR) is version '$(LVGL_VER)', the firmware uses $(LVGL_WANT)"; exit 1; }

# Nothing is compiled before the checks passed (also with -j)
$(H_OBJS) $(UI_OBJS) $(LVGL_OBJS): | check

$(BIN): $(H_OBJS) $(UI_OBJS) $(LVGL_LIB)
	@$(CC) $(ARCH) -o $@ $(H_OBJS) $(UI_OBJS) $(LVGL_LIB) -lm
	@echo "built $@ ($(words $(UI_SRCS)) UI sources, LVGL $(LVGL_VER))"

$(LVGL_LIB): $(LVGL_OBJS)
	@rm -f $@
	@ar rcs $@ $^

$(BUILD)/lvgl-$(LVCONF_KEY)/%.o: $(LVGL_DIR)/%.c
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -w -c $< -o $@

$(BUILD)/ui/%.o: $(UI_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "CC $<"; $(CC) $(CFLAGS) -w -c $< -o $@

$(BUILD)/harness/harness.o: $(HERE)/harness.c
	@mkdir -p $(dir $@)
	@echo "CC $<"; $(CC) $(CFLAGS) -Wall -Wextra -c $< -o $@

# C++ without the runtime: links with $(CC), also for M32=1 (no 32-bit libstdc++)
$(BUILD)/harness/shim.o: $(HERE)/shim.cpp
	@mkdir -p $(dir $@)
	@echo "CXX $<"; $(CXX) $(COMMON) -std=c++11 $(CXXARCH) -fno-exceptions -fno-rtti -Wall -Wextra -c $< -o $@

# Shots are written as .ppm and converted to .png by topng.py.
RUNFLAGS  ?=
run: all
	@test -n "$(OUT)" || { echo "screen-render: give OUT=<folder for the pictures>"; exit 1; }
	@mkdir -p $(OUT)
	$(BIN) $(SCRIPT) $(OUT) $(RUNFLAGS)
	@python3 $(HERE)/topng.py $(OUT)

clean:
	rm -rf $(HERE)/build

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
.PHONY: all check run clean
