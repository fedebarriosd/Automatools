# SPDX-License-Identifier: AGPL-3.0-only
#
# Automatools - build with `make`, run the tests with `make test`.
# Binaries end up in build/ (the tool directories have the same names as the tools).

CC      ?= gcc
CFLAGS  ?= -O2
override CFLAGS += -std=c11 -Wall -Wextra -Wpedantic -Icommon
PREFIX  ?= /usr/local

BUILD   := build
TOOLS   := nfa2dfa nfa2dot dfa2dot
BINS    := $(addprefix $(BUILD)/,$(TOOLS))
COMMON  := common/automata.c common/automata.h

.PHONY: all test install uninstall clean

all: $(BINS)

# build/<tool> is built from <tool>/<tool>.c plus the shared code
define TOOL_RULE
$(BUILD)/$(1): $(1)/$(1).c $(COMMON) | $(BUILD)
	$$(CC) $$(CFLAGS) $$(LDFLAGS) $$< common/automata.c -o $$@
endef
$(foreach t,$(TOOLS),$(eval $(call TOOL_RULE,$(t))))

$(BUILD):
	mkdir -p $(BUILD)

test: all
	bash tests/run_tests.sh $(BUILD)

install: all
	install -d $(DESTDIR)$(PREFIX)/bin
	install -m 755 $(BINS) $(DESTDIR)$(PREFIX)/bin

uninstall:
	rm -f $(addprefix $(DESTDIR)$(PREFIX)/bin/,$(TOOLS))

clean:
	rm -rf $(BUILD)
