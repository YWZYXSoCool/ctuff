CC ?= clang
CFLAGS ?= -std=c23 -Wall -Wextra -D_GNU_SOURCE -DCJSON_HIDE_SYMBOLS
SRC := $(wildcard src/*.c src/*/*.c) vendor/cJSON/cJSON.c
INC := -Isrc -Ivendor/cJSON
ifeq ($(OS),Windows_NT)
SHELL := cmd.exe
MKDIR = if not exist $(subst /,\\,$(@D)) mkdir $(subst /,\\,$(@D))
CLEAN = if exist build rmdir /s /q build
else
MKDIR = mkdir -p $(dir $@)
CLEAN = rm -rf build
endif
ifeq ($(RELEASE),1)
OUT := build/release/ctuff
CFLAGS += -DNDEBUG
else
OUT := build/debug/ctuff
endif
all: $(OUT)
$(OUT): $(SRC)
	@$(MKDIR)
	$(CC) $(CFLAGS) $(INC) -o $@ $(SRC)
clean:
	$(CLEAN)
.PHONY: all clean
