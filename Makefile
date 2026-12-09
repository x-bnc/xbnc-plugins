# Builds every plugin into dist/<id>.wasm with its manifest embedded.
# Needs clang and wasm-ld (LLVM 15 or newer) and xbncd (for `plugin pack`
# and `plugin check`): the one in your PATH, or set XBNCD=/path/to/xbncd.
# `make tools` downloads xbncd 1.1.4 for Linux into .tools/ and checks it.

ifeq ($(origin CC),default)
CC = clang
endif
XBNCD ?= $(shell command -v xbncd 2>/dev/null || echo .tools/xbncd)

# -mcpu=mvp: the baseline instruction set (the xBNC sandbox keeps the newer
# ones off). Same flags as the official plugins.
CFLAGS = --target=wasm32 -mcpu=mvp -O2 -nostdlib -fno-builtin -Wall -Wextra -Werror -Wno-unused-function \
         -Wl,--no-entry -Wl,--export-dynamic -Wl,--strip-debug -Wl,-z,stack-size=65536

PLUGINS = $(notdir $(wildcard plugins/*))
WASM = $(patsubst %,dist/%.wasm,$(PLUGINS))
HEADERS = sdk/xbnc_plugin.h sdk/xbnc_util.h common/xp.h

all: $(WASM)

.SECONDEXPANSION:
dist/%.wasm: plugins/$$*/$$*.c plugins/$$*/$$*.json $(HEADERS)
	@mkdir -p dist
	$(CC) $(CFLAGS) -o dist/$*.raw.wasm plugins/$*/$*.c
	$(XBNCD) plugin pack dist/$*.raw.wasm plugins/$*/$*.json -o $@
	@rm -f dist/$*.raw.wasm

# Every plugin loads in the xBNC sandbox and its manifest is valid.
check: all
	@for w in $(WASM); do echo "== $$w"; $(XBNCD) plugin check $$w || exit 1; done

tools:
	scripts/get-xbncd.sh

clean:
	rm -rf dist

.PHONY: all check tools clean
