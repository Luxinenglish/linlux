# linwm — make / make install / make test
PREFIX ?= /usr/local
PKGS    = x11 xft xinerama xrandr xcursor
CFLAGS += -std=c99 -Wall -Wextra -Wno-unused-parameter -O2 -D_DEFAULT_SOURCE \
          $(shell pkg-config --cflags $(PKGS))
LDLIBS += $(shell pkg-config --libs $(PKGS))

all: linwm linlux-ecrans-vbox

linwm: linwm.c config.h
	$(CC) $(CFLAGS) -o $@ linwm.c $(LDFLAGS) $(LDLIBS)

# Taille d'écran automatique sous VirtualBox (lancé par linlux-ecrans)
linlux-ecrans-vbox: linlux-ecrans-vbox.c
	$(CC) -std=c99 -Wall -Wextra -O2 -D_DEFAULT_SOURCE -o $@ linlux-ecrans-vbox.c $(LDFLAGS)

# Version de test : touche Alt + xterm (pour tester dans Xephyr sans
# entrer en conflit avec les raccourcis de ton bureau actuel)
linwm-test: linwm.c config.h
	$(CC) $(CFLAGS) -DMODKEY=Mod1Mask -DTERMINAL='"xterm"' -DTAPKEY=XK_Alt_L -o $@ linwm.c $(LDFLAGS) $(LDLIBS)

test: linwm-test
	./test-nested.sh

install: linwm linlux-ecrans-vbox
	install -Dm755 linwm          $(DESTDIR)$(PREFIX)/bin/linwm
	install -Dm755 linwm-session  $(DESTDIR)$(PREFIX)/bin/linwm-session
	install -Dm755 linlux-ecrans-vbox $(DESTDIR)$(PREFIX)/bin/linlux-ecrans-vbox
	install -Dm644 linwm.desktop  $(DESTDIR)/usr/share/xsessions/linwm.desktop
	install -Dm755 autostart      $(DESTDIR)/etc/xdg/linwm/autostart
	install -Dm644 Xresources     $(DESTDIR)/etc/X11/Xresources/linwm

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/linwm $(DESTDIR)$(PREFIX)/bin/linwm-session \
	      $(DESTDIR)$(PREFIX)/bin/linlux-ecrans-vbox \
	      $(DESTDIR)/usr/share/xsessions/linwm.desktop $(DESTDIR)/etc/xdg/linwm/autostart \
	      $(DESTDIR)/etc/X11/Xresources/linwm

clean:
	rm -f linwm linwm-test linlux-ecrans-vbox

.PHONY: all test install uninstall clean
