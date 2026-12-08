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

OUT_FILE  := ass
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

CCFLAGS := -g -O2 -Wall -Wextra -Werror -std=gnu11 -Iinclude $(DEP_INC) -MMD -MP

rwildcard = $(foreach d,$(wildcard $1*),$(call rwildcard,$d/,$2) $(filter $(subst *,%,$2),$d))

SOURCES := $(call rwildcard,$(SRC_DIR)/,*.c)
OBJECTS := $(SOURCES:$(SRC_DIR)/%.c=$(OBJ_DIR)/%.o)
DEPS    := $(OBJECTS:.o=.d)
TARGET  := $(BUILD_DIR)/$(OUT_FILE)$(EXE)

.PHONY: all run qr tests clean vars FORCE

all: $(TARGET)

$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@$(call MKDIR,$(dir $@))
	$(CC) $(CCFLAGS) -c $< -o $@

# Build each dep with its own Makefile
$(DEP_LIBS): FORCE
	$(MAKE) -C $(@:%/build/$(PLATFORM)/lib.a=%) lib PLATFORM=$(PLATFORM) CC="$(CC)"

$(TARGET): $(OBJECTS) $(DEP_LIBS)
	@$(call MKDIR,$(dir $@))
	$(CC) $(OBJECTS) $(DEP_LIBS) $(LDFLAGS) $(LDLIBS) -o $@

run: $(TARGET)
	$(call RUN,$(TARGET)) $(ARGS)

qr: $(TARGET)
	$(call RUN,$(TARGET)) run tests/src/sample.ass

tests: $(TARGET)
	$(MAKE) run ARGS="tests"

vars:
	@echo Platform: $(PLATFORM), host: $(HOST)
	@echo $(DEP_INC)
	@echo $(DEP_LIBS)

clean:
	-$(call RMDIR,build)
	-$(call RMDIR,obj)
	$(foreach d,$(DEP_DIRS),$(MAKE) -C $(d) clean &&) cd .

FORCE:

-include $(DEPS)
