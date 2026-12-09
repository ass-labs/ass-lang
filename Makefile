ifeq ($(OS),Windows_NT)
    HOST := win
else
    HOST := $(if $(filter Darwin,$(shell uname -s)),mac,linux)
endif

PLATFORM ?= $(HOST)

ifeq ($(origin CC),default)
    CC := gcc
endif

ifeq ($(OS),Windows_NT)
    ifeq ($(origin CMD_SHELL),undefined)
        ifeq ($(MSYSTEM),)
            CMD_SHELL := 1
        endif
    endif
endif

ifdef CMD_SHELL
    SHELL := cmd.exe
    winpath = $(subst /,\,$(patsubst %/,%,$1))
    MKDIR = if not exist "$(call winpath,$1)" mkdir "$(call winpath,$1)"
    RMDIR = if exist "$(call winpath,$1)" rmdir /s /q "$(call winpath,$1)"
    RUN = $(call winpath,$1)
else
    MKDIR = mkdir -p $1
    RMDIR = rm -rf $1
    RUN = ./$1
endif

LDLIBS := -lm
EXE :=

ifeq ($(PLATFORM),win)
    EXE := .exe
    LDFLAGS += -static
    LDLIBS += -lshlwapi
endif

OUT_FILE  := lang
SRC_DIR   := src
BUILD_DIR := build/$(PLATFORM)
OBJ_DIR   := obj/$(PLATFORM)

DEPS_DIR := deps

# Fetch submodules automatically if deps/ is empty
ifeq ($(wildcard $(DEPS_DIR)/*/Makefile),)
    $(shell git submodule update --init --recursive)
endif

# Every folder in deps/ that has a Makefile is a dependency
DEP_DIRS := $(patsubst %/Makefile,%,$(wildcard $(DEPS_DIR)/*/Makefile))
DEP_LIBS := $(foreach d,$(DEP_DIRS),$(d)/build/$(PLATFORM)/lib.a)
DEP_INC  := $(foreach d,$(DEP_DIRS),-I$(d)/include)
DEP_CLEAN := $(addprefix clean-,$(DEP_DIRS))

# Passed to EVERY dep's Makefile. DEPS_ROOT is what makes them use our shared copies.
DEP_MAKE_FLAGS := PLATFORM=$(PLATFORM) CC="$(CC)" DEPS_ROOT=$(abspath $(DEPS_DIR))

CCFLAGS := -g -O2 -Wall -Wextra -Werror -std=gnu11 -Iinclude $(DEP_INC) -MMD -MP

rwildcard = $(foreach d,$(wildcard $1*),$(call rwildcard,$d/,$2) $(filter $(subst *,%,$2),$d))

SOURCES := $(call rwildcard,$(SRC_DIR)/,*.c)
OBJECTS := $(SOURCES:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)
DEPS    := $(OBJECTS:.o=.d)
TARGET  := $(BUILD_DIR)/$(OUT_FILE)$(EXE)

.PHONY: all run qr clean clean-deps vars FORCE $(DEP_CLEAN)

all: $(TARGET)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@$(call MKDIR,$(dir $@))
	$(CC) $(CCFLAGS) -c $< -o $@

# Build each dep with its own Makefile
$(DEP_LIBS): FORCE
	$(MAKE) -C $(@:%/build/$(PLATFORM)/lib.a=%) lib $(DEP_MAKE_FLAGS)

# Your objects first, then the libs (group = order-independent on Linux/MinGW)
$(TARGET): $(OBJECTS) $(DEP_LIBS)
	@$(call MKDIR,$(dir $@))
	$(CC) $(OBJECTS) -Wl,--start-group $(DEP_LIBS) -Wl,--end-group $(LDFLAGS) $(LDLIBS) -o $@

run: $(TARGET)
	$(call RUN,$(TARGET)) $(ARGS)

qr: $(TARGET)
	$(call RUN,$(TARGET)) run tests/src/sample.ass

vars:
	@echo Platform: $(PLATFORM), host: $(HOST)
	@echo $(DEP_INC)
	@echo $(DEP_LIBS)

clean: clean-deps
	-$(call RMDIR,build)
	-$(call RMDIR,obj)

clean-deps: $(DEP_CLEAN)

$(DEP_CLEAN): clean-%:
	$(MAKE) -C $* clean $(DEP_MAKE_FLAGS)

FORCE:

-include $(DEPS)
