CFLAGS = -std=gnu99 -Os -ffunction-sections -fdata-sections -Wall -Wextra -Werror -fPIC
LDFLAGS = -Wl,--gc-sections
CC ?= arm-linux-gnueabihf-gcc
STRIP ?= arm-linux-gnueabihf-strip

all: install

yi-conf: yi-conf.o yi_conf.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^
	$(STRIP) $@

yi-cgi: yi-cgi.o yi_conf.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^
	$(STRIP) $@

yi-watchdog: yi-watchdog.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
	$(STRIP) $@

yi-conf.o: yi-conf.c yi_conf.h
	$(CC) $(CFLAGS) -c -o $@ $<

yi_conf.o: yi_conf.c yi_conf.h
	$(CC) $(CFLAGS) -c -o $@ $<

yi-cgi.o: yi-cgi.c yi_conf.h
	$(CC) $(CFLAGS) -c -o $@ $<

yi-watchdog.o: yi-watchdog.c
	$(CC) $(CFLAGS) -c -o $@ $<

install: yi-conf yi-watchdog yi-cgi
	mkdir -p ./_install/bin
	cp yi-conf yi-watchdog ./_install/bin/
	mkdir -p ./_install/www/cgi-bin
	cp yi-cgi ./_install/www/cgi-bin/get_configs.sh
	cp yi-cgi ./_install/www/cgi-bin/links.sh
	cp yi-cgi ./_install/www/cgi-bin/service.sh
	cp yi-cgi ./_install/www/cgi-bin/camera_settings.sh
	cp yi-cgi ./_install/www/cgi-bin/snapshot.sh

clean:
	rm -f yi-conf yi-cgi yi-watchdog yi-conf.o yi_conf.o yi-cgi.o yi-watchdog.o
