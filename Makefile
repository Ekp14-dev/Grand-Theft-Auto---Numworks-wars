CC = arm-none-eabi-gcc
BUILD_DIR = output
NWLINK = npx --yes -- nwlink@0.0.19

CFLAGS = -std=c99 $(shell $(NWLINK) eadk-cflags-device) -O3 -Wall -fdata-sections -ffunction-sections
LDFLAGS = -Wl,--relocatable -nostartfiles --specs=nano.specs -Wl,-e,main -Wl,-u,eadk_app_name -Wl,-u,eadk_app_icon -Wl,-u,eadk_api_level -Wl,--gc-sections

all: $(BUILD_DIR)/NumGTA_CW.nwa

$(BUILD_DIR)/NumGTA_CW.nwa: $(BUILD_DIR)/main.o $(BUILD_DIR)/icon.o
	$(CC) $(CFLAGS) $(LDFLAGS) $^ -lm -o $@
	$(NWLINK) nwa-bin $@ $(BUILD_DIR)/NumGTA_CW.bin
	@ls -lh $@

$(BUILD_DIR)/main.o: src/main.c src/map_liberty.h | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR)/icon.o: src/icon.png | $(BUILD_DIR)
	$(NWLINK) png-icon-o $< $@

$(BUILD_DIR):
	mkdir -p $@

clean:
	rm -rf $(BUILD_DIR)
