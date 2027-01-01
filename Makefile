VERSION := $(shell cat VERSION)
PREFIX ?= /usr/local
DESTDIR ?=
BINDIR ?= $(PREFIX)/sbin
BIN := oneplus7-exporter
SAN_BIN := oneplus7-exporter-sanitize
TEST := python3 tests/test_oneplus7_exporter.py

CPPFLAGS += -DVERSION=\"$(VERSION)\"
CFLAGS := -std=gnu11 -O2 -Wall -Wextra -Wformat=2 \
	-fstack-protector-strong -D_FORTIFY_SOURCE=2 -fPIE
LDFLAGS := -pie -Wl,-z,relro,-z,now
LDLIBS := -lm
SAN_FLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Wformat=2 \
	-fno-omit-frame-pointer -fsanitize=address,undefined -D_FORTIFY_SOURCE=2

all: $(BIN)

$(BIN): src/oneplus7-exporter.c VERSION
	$(CC) $(CPPFLAGS) $(CFLAGS) -o $@ $< $(LDFLAGS) $(LDLIBS)

test: $(BIN)
	$(TEST) ./$(BIN)

$(SAN_BIN): src/oneplus7-exporter.c VERSION
	$(CC) $(CPPFLAGS) $(SAN_FLAGS) -o $@ $< -fsanitize=address,undefined -pie $(LDLIBS)

sanitize: $(SAN_BIN)
	ASAN_OPTIONS=halt_on_error=1:detect_leaks=1 \
	UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
	$(TEST) ./$(SAN_BIN)

lint:
	@if command -v cppcheck >/dev/null 2>&1; then \
		cppcheck --enable=warning,performance,portability \
			--error-exitcode=1 --std=c11 src/oneplus7-exporter.c; \
	else \
		echo "cppcheck not found; skipping lint"; \
	fi

install: $(BIN)
	install -d -m 0755 "$(DESTDIR)$(BINDIR)"
	install -m 0755 "$(BIN)" "$(DESTDIR)$(BINDIR)/$(BIN)"
	chmod 0755 "$(DESTDIR)$(BINDIR)/$(BIN)"

uninstall:
	rm -f "$(DESTDIR)$(BINDIR)/$(BIN)"

clean:
	rm -f "$(BIN)" "$(SAN_BIN)"

.PHONY: all test lint sanitize install uninstall clean
