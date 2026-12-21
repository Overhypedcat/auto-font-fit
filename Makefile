CFLAGS ?= -O2 -g
CFLAGS += -std=gnu17 -Wall -Wextra -Wno-unused-parameter $(shell pkg-config --cflags gio-2.0)
LDLIBS = $(shell pkg-config --libs gio-2.0) -lm

BIN_DIR = $(HOME)/.local/bin
UNIT_DIR = $(HOME)/.config/systemd/user

build/auto-font-fit: src/main.c src/displays.c src/displays.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ src/main.c src/displays.c $(LDLIBS)

build/test_displays: tests/test_displays.c src/displays.c src/displays.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_displays.c src/displays.c $(LDLIBS)

build/test_service: tests/test_service.c src/displays.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tests/test_service.c $(LDLIBS)

test: test-displays test-service

test-displays: build/test_displays
	timeout 30 build/test_displays

test-service: build/auto-font-fit build/test_service
	timeout 120 build/test_service

install: build/auto-font-fit
	install -Dm755 build/auto-font-fit $(BIN_DIR)/auto-font-fit
	install -Dm644 packaging/auto-font-fit.service $(UNIT_DIR)/auto-font-fit.service
	systemctl --user daemon-reload
	systemctl --user enable auto-font-fit.service
	systemctl --user restart auto-font-fit.service

uninstall:
	-systemctl --user disable --now auto-font-fit.service
	rm -f $(BIN_DIR)/auto-font-fit $(UNIT_DIR)/auto-font-fit.service
	systemctl --user daemon-reload
	gsettings set org.gnome.desktop.interface text-scaling-factor 1.0

clean:
	rm -rf build

.PHONY: test test-displays test-service install uninstall clean
