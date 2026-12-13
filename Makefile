CC := xcrun clang
COMMON := -std=c17 -fno-modules -Wall -Wextra -Werror -Isrc -mmacosx-version-min=12.0
CORE := src/firmware.c src/recovery.c src/transport.c
FRAMEWORKS := -framework IOUSBHost -framework IOKit -framework Foundation
ARCHS := -arch arm64 -arch x86_64

.PHONY: all test verify
all: build/rtl9201

build:
	mkdir -p $@

build/rtl9201: src/main.m $(CORE) src/rtl.h Makefile | build
	$(CC) $(COMMON) $(ARCHS) -Os -fobjc-arc -fobjc-arc-exceptions -Wl,-dead_strip src/main.m $(CORE) $(FRAMEWORKS) -o $@.new
	codesign --force --sign - --timestamp=none --options runtime --identifier rtl9201 $@.new
	codesign --verify --strict --all-architectures $@.new
	lipo $@.new -verify_arch arm64
	lipo $@.new -verify_arch x86_64
	mv -f $@.new $@

build/tests: tests/test.c $(CORE) src/rtl.h Makefile | build
	$(CC) $(COMMON) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer tests/test.c $(CORE) -o $@

test: build/tests
	./build/tests

verify: build/rtl9201
	codesign --verify --strict --all-architectures $<
	lipo $< -verify_arch arm64
	lipo $< -verify_arch x86_64
	./$< --help
	@./$< led blink >/dev/null 2>&1; test $$? -eq 64
	@./$< led off --force >/dev/null 2>&1; test $$? -eq 64
