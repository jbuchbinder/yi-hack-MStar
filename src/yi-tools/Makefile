CFLAGS = -std=gnu99 -Os -ffunction-sections -fdata-sections -Wall -Wextra -Werror -fPIC
LDFLAGS = -Wl,--gc-sections
CC ?= arm-linux-gnueabihf-gcc
STRIP ?= arm-linux-gnueabihf-strip

all: install

yi-conf: yi-conf.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
	$(STRIP) $@

yi-watchdog: yi-watchdog.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
	$(STRIP) $@

yi-conf.o: yi-conf.c
	$(CC) $(CFLAGS) -c -o $@ $<

yi-watchdog.o: yi-watchdog.c
	$(CC) $(CFLAGS) -c -o $@ $<

install: yi-conf yi-watchdog
	mkdir -p ./_install/bin
	cp yi-conf yi-watchdog ./_install/bin/

clean:
	rm -f yi-conf yi-watchdog yi-conf.o yi-watchdog.o
