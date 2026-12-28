OPENCM3 ?= ../.deps/libopencm3
CROSS ?= arm-none-eabi-
CC := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
SIZE := $(CROSS)size
PYTHON ?= python3
BUILD := build
CPU := -mcpu=cortex-m4 -mthumb -mfloat-abi=hard -mfpu=fpv4-sp-d16
CFLAGS := $(CPU) -DSTM32F4 -std=c11 -Os -g -ffunction-sections -fdata-sections -Wall -Wextra -Werror -Iinclude -I$(OPENCM3)/include
LDFLAGS := $(CPU) -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -L$(OPENCM3)/lib
LIBS := -Wl,--start-group -lopencm3_stm32f4 -lc -lgcc -lnosys -Wl,--end-group
COMMON := src/layout.c src/storage.c src/board.c src/usb_console.c src/protocol.c src/main.c
BOOTOBJ := $(patsubst src/%.c,$(BUILD)/boot/%.o,$(COMMON))
APPOBJ := $(patsubst src/%.c,$(BUILD)/app/%.o,$(COMMON))

.PHONY: all clean test check-dep
all: check-dep $(BUILD)/factory-0.0.1-dev.1.bin $(BUILD)/update-0.0.1-dev.1.nvfw
check-dep:
	@test -f $(OPENCM3)/lib/libopencm3_stm32f4.a || (echo "Build pinned libopencm3 first; see README.md" && exit 1)
$(BUILD)/boot/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DNV_BOOT -MMD -MP -c $< -o $@
$(BUILD)/app/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@
$(BUILD)/boot.elf: $(BOOTOBJ) ld/boot.ld
	$(CC) $(LDFLAGS) -Tld/boot.ld -Wl,-Map,$(BUILD)/boot.map $(BOOTOBJ) $(LIBS) -o $@
	$(SIZE) $@
$(BUILD)/app.elf: $(APPOBJ) ld/app.ld
	$(CC) $(LDFLAGS) -Tld/app.ld -Wl,-Map,$(BUILD)/app.map $(APPOBJ) $(LIBS) -o $@
	$(SIZE) $@
$(BUILD)/%.bin: $(BUILD)/%.elf
	$(OBJCOPY) -O binary $< $@
$(BUILD)/%.hex: $(BUILD)/%.elf
	$(OBJCOPY) -O ihex $< $@
$(BUILD)/factory-0.0.1-dev.1.bin: $(BUILD)/boot.bin $(BUILD)/app.bin tools/image.py
	$(PYTHON) tools/image.py factory $(BUILD)/boot.bin $(BUILD)/app.bin $@
	$(OBJCOPY) -O ihex $(BUILD)/boot.elf $(BUILD)/boot.hex
	$(OBJCOPY) -O ihex $(BUILD)/app.elf $(BUILD)/app.hex
$(BUILD)/update-0.0.1-dev.1.nvfw: $(BUILD)/app.bin tools/image.py
	$(PYTHON) tools/image.py pack $< $@
test:
	$(PYTHON) -m unittest discover -s tests -v
	gcc -std=c11 -Wall -Wextra -Werror -Iinclude src/layout.c tests/test_layout.c -o /tmp/nv_test_layout
	/tmp/nv_test_layout
clean:
	rm -rf $(BUILD)
-include $(BOOTOBJ:.o=.d) $(APPOBJ:.o=.d)
test-storage:
	gcc -std=c11 -Wall -Wextra -Werror -DNV_HOST_TEST -Itests/mock -Iinclude src/layout.c src/storage.c tests/test_storage.c -o /tmp/nv_test_storage
	/tmp/nv_test_storage
