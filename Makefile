CC ?= cc
PYTHON ?= python3
ZIG ?= zig
APP_VERSION := $(shell cat VERSION)
BUILD := build
DEPS := $(BUILD)/deps
SRC := src/server.c src/books.c $(DEPS)/picohttpparser.c
HEADERS := src/server.h src/books.h $(BUILD)/page.h $(DEPS)/picohttpparser.h
FLAGS := -std=c11 -D_GNU_SOURCE -D_FILE_OFFSET_BITS=64 -fsigned-char -Wall -Wextra -Werror -pthread -I$(BUILD) -I$(DEPS) -Isrc
QR := $(DEPS)/qrcodegen.c
MENU := src/launcher.c $(DEPS)/json.c
MENU_HEADERS := src/launcher.h $(BUILD)/logo.h $(DEPS)/json.h
MENU_FLAGS := -DJSON_MAXDEPTH=48 -ffunction-sections
B288 := $(DEPS)/6.10/B288
RK3566 := $(DEPS)/6.11/RK3566
SDK_FILES := include/inkview.h include/hwconfig.h lib/libinkview.so
APP := $(BUILD)/PocketDrop.app
APP_HF := $(BUILD)/armhf/PocketDrop.app

.PHONY: all device host test test-menu test-fat clean deps
all: device
device: $(APP) $(APP_HF)
host: $(BUILD)/pocketdrop

# Verify cached inputs once per invocation; missing files are fetched again.
deps:
	$(PYTHON) tools/deps.py $(DEPS)
$(QR) $(DEPS)/qrcodegen.h $(DEPS)/picohttpparser.c $(DEPS)/picohttpparser.h: | deps
$(DEPS)/json.c $(DEPS)/json.h $(DEPS)/LICENSE: | deps
$(addprefix $(B288)/,$(SDK_FILES)) $(addprefix $(RK3566)/,$(SDK_FILES)): | deps

$(BUILD)/page.h: web/index.html VERSION tools/embed.py $(QR) $(DEPS)/picohttpparser.c $(DEPS)/LICENSE
	@mkdir -p $(@D)
	$(PYTHON) tools/embed.py $< $@ '$(APP_VERSION)' $(QR) $(DEPS)/picohttpparser.c $(DEPS)/LICENSE

$(BUILD)/logo.h: web/index.html tools/logo.py
	@mkdir -p $(@D)
	$(PYTHON) tools/logo.py $< $@

$(APP): SDK := $(B288)
$(APP): TARGET := arm-linux-gnueabi.2.23
$(APP): $(addprefix $(B288)/,$(SDK_FILES))
$(APP_HF): SDK := $(RK3566)
$(APP_HF): TARGET := arm-linux-gnueabihf.2.23
$(APP_HF): $(addprefix $(RK3566)/,$(SDK_FILES))

$(APP) $(APP_HF): $(SRC) $(HEADERS) $(MENU) $(MENU_HEADERS) src/reader.c $(QR) $(DEPS)/qrcodegen.h tools/shim/zlib.h Makefile
	@mkdir -p $(@D)
	$(ZIG) cc -target $(TARGET) -mcpu=cortex_a7 -Os -s -I$(SDK)/include $(FLAGS) \
		$(MENU_FLAGS) -DPOCKETDROP_VERSION='"$(APP_VERSION)"' -Itools/shim $(SRC) $(MENU) src/reader.c $(QR) $(SDK)/lib/libinkview.so -o $@

$(BUILD)/pocketdrop: $(SRC) $(HEADERS) tests/host.c Makefile
	$(CC) $(FLAGS) $(CFLAGS) $(SRC) tests/host.c -o $@

$(BUILD)/idle-test: $(SRC) $(HEADERS) tests/host.c Makefile
	$(CC) $(FLAGS) $(CFLAGS) -DIDLE_SECONDS=3 $(SRC) tests/host.c -o $@

$(BUILD)/menu-test: $(MENU) $(MENU_HEADERS) tests/launcher.c Makefile
	$(CC) $(FLAGS) $(MENU_FLAGS) $(CFLAGS) $(MENU) tests/launcher.c -o $@

test-menu: $(BUILD)/menu-test
	$(PYTHON) tests/launcher.py

test: host $(BUILD)/idle-test test-menu
	DROP_HOST=$(BUILD)/pocketdrop DROP_IDLE_HOST=$(BUILD)/idle-test $(PYTHON) tests/transfer.py

$(BUILD)/fat-test: $(SRC) $(HEADERS) tests/host.c Makefile
	$(CC) $(FLAGS) $(CFLAGS) -DTEST_OLD_FAT $(SRC) tests/host.c -o $@

test-fat: $(BUILD)/fat-test $(BUILD)/idle-test
	DROP_HOST=$< DROP_IDLE_HOST=$(BUILD)/idle-test $(PYTHON) tests/transfer.py

clean:
	rm -rf $(BUILD)
