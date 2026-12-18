XBE_TITLE = dvd2xiso
SRCS = $(wildcard $(CURDIR)/src/*.c)
NXDK_DIR ?= $(CURDIR)/../nxdk
NXDK_SDL = y

include $(NXDK_DIR)/Makefile

TITLE_ID = 0x44580001
TITLE_IMAGE_STAMP = .title_image.stamp

all: $(TITLE_IMAGE_STAMP)

# Rebuilding default.xbe from main.exe keeps the in-place edits repeatable.
$(TITLE_IMAGE_STAMP): main.exe assets/title_image.xpr tools/add_title_image.py tools/set_title_id.py
	rm -f $(OUTPUT_DIR)/default.xbe
	$(MAKE) $(OUTPUT_DIR)/default.xbe
	python3 -I tools/add_title_image.py $(OUTPUT_DIR)/default.xbe assets/title_image.xpr
	python3 -I tools/set_title_id.py $(OUTPUT_DIR)/default.xbe $(TITLE_ID)
	touch $@

assets/title_image.xpr: tools/make_icon.py
	python3 -I tools/make_icon.py $(NXDK_DIR)/lib/hal/font_unscii_16.h $@ assets/title_image.png

.PHONY: test
test:
	$(MAKE) -C tests
