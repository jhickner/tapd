CC      = clang
# Universal so it runs on both Apple Silicon and Intel. System frameworks
# (including the private MultitouchSupport) ship both slices.
ARCHS   = -arch arm64 -arch x86_64
CFLAGS  = -Wall -Wextra -O2 -std=c11 $(ARCHS)
# ApplicationServices pulls in CoreGraphics (CGEvent*). MultitouchSupport is a
# private framework, hence the explicit -F search path.
FRAMEWORKS = -F/System/Library/PrivateFrameworks \
             -framework MultitouchSupport \
             -framework CoreFoundation \
             -framework ApplicationServices

SRC = src/main.c src/mt_input.c src/gesture.c src/zones.c \
      src/config.c src/keysynth.c src/action.c src/service.c src/knock.c \
      src/frontapp.c

SIGN_ID = tapd-dev
PREFIX  ?= /usr/local
BINDIR   = $(PREFIX)/bin
CONFDIR  = $(HOME)/.config/tapd

tapd: $(SRC)
	$(CC) $(CFLAGS) $(SRC) $(FRAMEWORKS) -o tapd
	@codesign --force --sign $(SIGN_ID) --identifier com.jhickner.tapd \
	          --timestamp=none tapd 2>/dev/null \
	  && echo "signed with $(SIGN_ID)" \
	  || echo "NOTE: '$(SIGN_ID)' identity not found — run ./sign/setup-signing.sh to enable a stable Accessibility grant"

# Installs the (signed) binary and a starter config. The embedded code signature
# survives the byte copy, so the installed binary keeps the tapd-dev identity
# — grant Accessibility to $(BINDIR)/tapd once and rebuilds won't disturb it.
install: tapd
	install -d "$(BINDIR)"
	install -m 755 tapd "$(BINDIR)/tapd"
	install -d "$(CONFDIR)"
	@if [ -f "$(CONFDIR)/tapd.conf" ]; then \
	  echo "kept existing $(CONFDIR)/tapd.conf"; \
	else \
	  install -m 644 tapd.conf "$(CONFDIR)/tapd.conf"; \
	  echo "installed starter config to $(CONFDIR)/tapd.conf"; \
	fi
	@# Under `sudo make install`, files in ~/.config land root-owned; hand them
	@# back to the real user so the config is editable without sudo.
	@if [ -n "$$SUDO_USER" ]; then chown -R "$$SUDO_USER" "$(CONFDIR)"; fi
	@echo "installed $(BINDIR)/tapd"

uninstall:
	rm -f "$(BINDIR)/tapd"

clean:
	rm -f tapd

.PHONY: clean install uninstall
