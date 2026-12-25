CFLAGS = -std=gnu99 -Os -ffunction-sections -fdata-sections -Wall -Wextra -Werror -fPIC
LDFLAGS = -Wl,--gc-sections
CC ?= arm-linux-gnueabihf-gcc
STRIP ?= arm-linux-gnueabihf-strip

all: install

yi-conf: yi-conf.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $<
	$(STRIP) $@

yi-conf.o: yi-conf.c
	$(CC) $(CFLAGS) -c -o $@ $<

install: yi-conf
	mkdir -p ./_install/bin
	cp yi-conf ./_install/bin/

clean:
	rm -f yi-conf yi-conf.o
