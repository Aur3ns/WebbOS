CROSS_COMPILE ?= arm-linux-gnueabi-
CC = $(CROSS_COMPILE)gcc
STRIP = $(CROSS_COMPILE)strip

CFLAGS = -Wall -O2 -static -I include -I src
LDFLAGS = -static -lm

SRCS = src/wavk_gfx.c src/wavk_widgets.c src/wavk_main.c
OBJS = $(SRCS:.c=.o)
TARGET = webb_avkon

# Host build (for testing on PC with /dev/fb0 or virtual fb)
HOST_CC = gcc
HOST_CFLAGS = -Wall -O2 -g -I include -I src -DWAVK_HOST_BUILD
HOST_LDFLAGS = -lm
HOST_OBJS = $(SRCS:.c=.host.o)
HOST_TARGET = webb_avkon_host

all: $(TARGET)

host: $(HOST_TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)
	$(STRIP) $@
	@echo "Built: $@ ($$(stat -c%s $@) bytes)"

$(HOST_TARGET): $(HOST_OBJS)
	$(HOST_CC) $(HOST_CFLAGS) -o $@ $(HOST_OBJS) $(HOST_LDFLAGS)
	@echo "Built: $@ (host, $$(stat -c%s $@) bytes)"

%.o: %.c include/webb_avkon.h include/stb_truetype.h
	$(CC) $(CFLAGS) -c -o $@ $<

%.host.o: %.c include/webb_avkon.h include/stb_truetype.h
	$(HOST_CC) $(HOST_CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(HOST_OBJS) $(TARGET) $(HOST_TARGET)

# Copy Nokia S60 fonts from ROFS2 for bundling
fonts:
	mkdir -p assets/fonts
	@for f in nosnr60.ttf nstsb60.ttf verdana.ttf verdanab.ttf; do \
		src="../../Build-Artifacts/n8-firmware/rofs2/resource/Fonts/$$f"; \
		if [ -f "$$src" ]; then \
			cp "$$src" assets/fonts/; \
			echo "Copied: $$f"; \
		else \
			echo "Missing: $$f"; \
		fi; \
	done

.PHONY: all host clean fonts
