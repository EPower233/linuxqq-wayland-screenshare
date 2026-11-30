PREFIX      ?= /usr/local
LIBDIR      ?= $(PREFIX)/lib64
BINDIR      ?= $(PREFIX)/bin
CC          ?= gcc
CFLAGS      ?= -O2 -fPIC -Wall -Wextra -Wno-nonnull-compare
LDFLAGS     ?= -shared -ldl

BUILD_DIR   := build
HOOK_SO     := $(BUILD_DIR)/libqq_share_hook.so

.PHONY: all clean install uninstall

all: $(HOOK_SO)

$(HOOK_SO): src/qq_share_hook.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -DHOOK_SO_PATH=\"$(LIBDIR)/libqq_share_hook.so\" -DBRIDGE_BIN=\"$(BINDIR)/qq-share-bridge\" -o $@ $< $(LDFLAGS)

clean:
	rm -rf $(BUILD_DIR)

install: all
	./install.sh

uninstall:
	./uninstall.sh
