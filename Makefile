CC := xcrun clang
COMMON := -std=c17 -fno-modules -Wall -Wextra -Werror -Isrc -Ibuild -mmacosx-version-min=12.0
CORE := src/firmware.c src/recovery.c src/transport.c
FRAMEWORKS := -framework IOUSBHost -framework IOKit -framework Foundation
ARCHS := -arch arm64 -arch x86_64

.PHONY: all test verify
all: build/rtl9201

build:
	mkdir -p $@

build/steps.h: steps.md tools/steps.py src/messages.h | build
	python3 -B tools/steps.py steps.md > $@.new
	mv -f $@.new $@

build/rtl9201: build/steps.h src/main.m src/wizard.c src/wizard.h $(CORE) src/rtl.h Makefile | build
	$(CC) $(COMMON) $(ARCHS) -Os -fobjc-arc -fobjc-arc-exceptions -Wl,-dead_strip src/main.m src/wizard.c $(CORE) $(FRAMEWORKS) -o $@.new
	codesign --force --sign - --timestamp=none --options runtime --identifier rtl9201 $@.new
	codesign --verify --strict --all-architectures $@.new
	lipo $@.new -verify_arch arm64
	lipo $@.new -verify_arch x86_64
	mv -f $@.new $@

build/tests: build/steps.h tests/test.c $(CORE) src/rtl.h Makefile | build
	$(CC) $(COMMON) -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer tests/test.c $(CORE) -o $@

build/wizard-test: build/steps.h src/wizard.c src/wizard.h tests/wizard.c | build
	$(CC) $(COMMON) tests/wizard.c src/wizard.c -o $@

test: build/tests build/wizard-test
	./build/tests
	python3 -B tests/terminal.py

verify: build/rtl9201
	codesign --verify --strict --all-architectures $<
	lipo $< -verify_arch arm64
	lipo $< -verify_arch x86_64
	./$< --help
	@./$< led blink >/dev/null 2>&1; test $$? -eq 64
	@./$< led off --force >/dev/null 2>&1; test $$? -eq 64
