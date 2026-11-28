# Firmware for the rev.4 Electrostatic Level Meter (CH552E)
#
#   src/    C sources
#   build/  intermediates and the final .bin/.hex (not tracked)
#
# Requires SDCC and the Blinkinlabs ch554_sdcc tree (headers + debug.c).
# Point CH554_SDCC at it if it is not at the default location below.

TARGET = staticmeter

CH554_SDCC ?= $(HOME)/repo/Blinkinlabs/ch554_sdcc

SRC_DIR   = src
BUILD_DIR = build

# XRAM layout (the USB DMA buffers live below XRAM_LOC):
#   0x0000 Ep0Buffer[8]
#   0x0040 Ep1Buffer[8]
#   0x0080 Ep2Buffer[2*64]
XRAM_SIZE = 0x0300
XRAM_LOC  = 0x0100
CODE_SIZE = 0x3800

FREQ_SYS = 24000000

SRCS = \
	$(SRC_DIR)/main.c \
	$(SRC_DIR)/usb_cdc.c \
	$(CH554_SDCC)/include/debug.c

# ---------------------------------------------------------------------------

CC       = sdcc
OBJCOPY  = objcopy
PACK_HEX = packihx

CFLAGS = -mmcs51 --model-small \
	--xram-size $(XRAM_SIZE) --xram-loc $(XRAM_LOC) \
	--code-size $(CODE_SIZE) \
	-I$(CH554_SDCC)/include -I$(SRC_DIR) -DFREQ_SYS=$(FREQ_SYS)

HDRS = $(wildcard $(SRC_DIR)/*.h)
RELS = $(addprefix $(BUILD_DIR)/,$(notdir $(SRCS:.c=.rel)))

IHX = $(BUILD_DIR)/$(TARGET).ihx
HEX = $(BUILD_DIR)/$(TARGET).hex
BIN = $(BUILD_DIR)/$(TARGET).bin

.DEFAULT_GOAL := all
all: $(BIN) $(HEX)

# sdcc puts every intermediate next to the output given with -o, so a
# trailing slash on the directory keeps them all in build/.
$(BUILD_DIR)/%.rel: $(SRC_DIR)/%.c $(HDRS) | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) -o $(BUILD_DIR)/ $<

$(BUILD_DIR)/%.rel: $(CH554_SDCC)/include/%.c | $(BUILD_DIR)
	$(CC) -c $(CFLAGS) -o $(BUILD_DIR)/ $<

$(IHX): $(RELS)
	$(CC) $(CFLAGS) $(RELS) -o $(IHX)

$(HEX): $(IHX)
	$(PACK_HEX) $(IHX) > $(HEX)

$(BIN): $(IHX)
	$(OBJCOPY) -I ihex -O binary $(IHX) $(BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# ---------------------------------------------------------------------------
# Flashing: wchisp (https://github.com/ch32-rs/wchisp). The board must be in
# the bootloader (hold Boot/SW5 while plugging in USB, or `make boot`).

WCHISP ?= wchisp

# Serial port used by `make boot` (1200 bps touch -> jump to bootloader).
PORT ?= /dev/ttyACM0

flash: $(BIN)
	$(WCHISP) flash $(BIN)

boot:
	@echo "Requesting bootloader via 1200 bps touch on $(PORT)"
	-stty -F $(PORT) 1200 hupcl
	@sleep 1

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all flash boot clean
