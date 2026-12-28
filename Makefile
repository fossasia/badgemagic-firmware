######################################
# target
######################################
TARGET = badgemagic-ch582


######################################
# building variables
######################################
# Uncomment below line to enable debugging
# DEBUG = 1
# Uncomment below to build for USB-C version
# USBC_VERSION = 1
# Set to 2 to build for 2-key hardware (default: 4)
# KEY_COUNT = 2
# optimization for size
OPT = -Os


#######################################
# Get current version
#######################################
# Releases are tagged release-X.Y (older ones vX.Y). The firmware shows the
# version as vX.Y either way. --long keeps VERSION at least 9 characters long
# on a tagged commit too, which the USB serial string relies on. So does the
# fallback for a checkout without tags.
# A tag name ends up in compiler and shell command lines, so everything but
# letters, digits, '.', '_' and '-' is dropped from it.
GIT_DESCRIBE = git describe --tags --match 'release-*' --match 'v*'
VERSION_FILTER = sed 's/^release-/v/' | tr -cd 'A-Za-z0-9._-'
VERSION = $(shell ($(GIT_DESCRIBE) --long --dirty 2>/dev/null || echo "v0.0-0-unknown") | $(VERSION_FILTER))
VERSION_ABBR = $(shell ($(GIT_DESCRIBE) --abbrev=0 2>/dev/null || echo "unknown") | $(VERSION_FILTER))
ifeq ($(VERSION_ABBR),unknown)
  $(warning Unable to determine version from git tags)
endif

#######################################
# key count variant
#######################################
KEY_COUNT ?= 4

#######################################
# paths
#######################################
# Build path
BUILD_DIR ?= build

######################################
# source
######################################
# C sources
C_SOURCES = \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_i2c.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_timer2.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_spi0.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_gpio.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_pwr.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_uart3.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_uart2.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_sys.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_clk.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_uart0.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_timer1.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_pwm.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_adc.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_timer3.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_timer0.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_flash.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_uart1.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_usb2dev.c \
CH5xx_ble_firmware_library/StdPeriphDriver/CH58x_spi1.c \
CH5xx_ble_firmware_library/RVMSIS/core_riscv.c \
src/main.c \
src/debug.c \
src/leddrv.c \
src/button.c \
src/bmlist.c \
src/ble/profile/legacy.c \
src/ble/profile/batt.c \
src/ble/profile/devinfo.c \
src/ble/profile/ng.c \
src/config.c \
src/legacyctrl.c \
src/util/crc.c \
src/ngctrl.c \
src/ble/setup.c \
src/ble/peripheral.c \
src/data.c \
src/usb/utils.c \
src/usb/setup.c \
src/usb/ctrl.c \
src/usb/debug.c \
src/usb/dev.c \
src/usb/composite/hiddev.c \
src/usb/composite/cdc-serial.c \
src/xbm.c \
src/resource.c \
src/animation.c \
src/font.c \
src/font3x5.c \
src/power.c \
src/util.c \
src/game.c \
$(OTA_SOURCES) \
src/flappy.c \
src/pong.c \

# Aux buttons (KEY3/KEY4) only exist on 4-key hardware
ifeq ($(KEY_COUNT), 4)
C_SOURCES += src/auxbtn.c
endif


# ASM sources
ASM_SOURCES =  \
CH5xx_ble_firmware_library/Startup/startup_CH583.S

#######################################
# binaries
#######################################
PREFIX ?= riscv-none-embed-

CC = $(PREFIX)gcc
AS = $(PREFIX)gcc -x assembler-with-cpp
CP = $(PREFIX)objcopy
SZ = $(PREFIX)size

HEX = $(CP) -O ihex
BIN = $(CP) -O binary -S

#######################################
# CFLAGS
#######################################
# cpu
CPU = -march=rv32imac -mabi=ilp32 -msmall-data-limit=8 

# fpu
FPU = 

# float-abi
FLOAT-ABI =

# mcu
MCU = $(CPU) $(FPU) $(FLOAT-ABI)

# AS includes
AS_INCLUDES = 

# C includes
C_INCLUDES =  \
-ICH5xx_ble_firmware_library/StdPeriphDriver/inc \
-ICH5xx_ble_firmware_library/RVMSIS \
-ICH5xx_ble_firmware_library/Core \
-ICH5xx_ble_firmware_library/BLE \

# compile gcc flags
ASFLAGS = $(MCU) $(AS_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections

CFLAGS = $(MCU) $(C_INCLUDES) $(OPT) -Wall -fdata-sections -ffunction-sections
CFLAGS += -Werror=implicit-function-declaration

ifeq ($(DEBUG), 1)
CFLAGS += -g -gdwarf-2 -DDEBUG=$(DEBUG)
endif

ifeq ($(HARDWARE_REV1), 1)
CFLAGS += -DHARDWARE_REV1=$(HARDWARE_REV1)
endif
ifeq ($(HARDWARE_REV3), 1)
CFLAGS += -DHARDWARE_REV3=$(HARDWARE_REV3)
endif
# Second-gen board layout, but LED pin T on PB6 (as on third-gen) instead of PB23
ifeq ($(LED_T_PB6), 1)
CFLAGS += -DLED_T_PB6=1
endif
# KEY1 connects PA1 to GND when pressed (instead of to VCC)
ifeq ($(KEY1_ACTIVE_LOW), 1)
CFLAGS += -DKEY1_ACTIVE_LOW=1
endif
# Exchange the roles of KEY1 and KEY2
ifeq ($(SWAP_KEYS), 1)
CFLAGS += -DSWAP_KEYS=1
endif

CFLAGS += -DHW_KEY_COUNT=$(KEY_COUNT)

CFLAGS += -DVERSION='"$(VERSION)"' -DVERSION_ABBR='"$(VERSION_ABBR)"'
CFLAGS += -DCLK_OSC32K=2

# Generate dependency information
CFLAGS += -MMD -MP


#######################################
# LDFLAGS
#######################################
# link script
# Image layout, selected with SLOT:
#   (not set)  one self-contained image at 0x0 that can be flashed directly.
#              No wireless firmware update.
#   A or B     dual-boot slot image with wireless firmware update. Only boots
#              together with the bootloader, see bootloader/README.md.
ifeq ($(SLOT),)
  LDSCRIPT = CH5xx_ble_firmware_library/Ld/Link.ld
else ifeq ($(SLOT), A)
  LDSCRIPT = CH5xx_ble_firmware_library/Ld/Link_SlotA.ld
else ifeq ($(SLOT), B)
  LDSCRIPT = CH5xx_ble_firmware_library/Ld/Link_SlotB.ld
else
  $(error SLOT must be A, B or not set)
endif

# Only part of the dual-boot layouts
OTA_ONLY_SOURCES = src/ble/profile/OTAprofile.c

ifneq ($(SLOT),)
TARGET = badgemagic-ch582-slot$(SLOT)
CFLAGS += -DOTA_ENABLED -DTHIS_SLOT_$(SLOT)
OTA_SOURCES = $(OTA_ONLY_SOURCES)
endif

# libraries
LIBS = -lc -lm -lnosys \
	./CH5xx_ble_firmware_library/StdPeriphDriver/libISP583.a \
	./CH5xx_ble_firmware_library/BLE/LIBCH58xBLE.a \

LIBDIR = 
LDFLAGS = $(MCU) -mno-save-restore -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -T $(LDSCRIPT) -nostartfiles -Xlinker --gc-sections -Wl,-Map=$(BUILD_DIR)/$(TARGET).map --specs=nano.specs $(LIBS)

# default action: build all
all: $(BUILD_DIR)/$(TARGET).elf $(BUILD_DIR)/$(TARGET).hex $(BUILD_DIR)/$(TARGET).bin


#######################################
# build the application
#######################################
# list of objects
OBJECTS = $(addprefix $(BUILD_DIR)/, $(C_SOURCES:.c=.o))

# list of ASM program objects
OBJECTS += $(addprefix $(BUILD_DIR)/, $(ASM_SOURCES:.S=.o))

$(BUILD_DIR)/%.o: %.c Makefile
	@mkdir -pv $(dir $@)
	$(CC) -c $(CFLAGS) -Wa,-a,-ad,-alms=$(@:.o=.lst) $< -o $@

$(BUILD_DIR)/%.o: %.S Makefile
	@mkdir -pv $(dir $@)
	$(AS) -c $(CFLAGS) $< -o $@

$(BUILD_DIR)/$(TARGET).elf: $(OBJECTS) Makefile
	@mkdir -pv $(dir $@)
	$(CC) $(OBJECTS) $(LDFLAGS) -o $@
	$(SZ) $@

$(BUILD_DIR)/%.hex: $(BUILD_DIR)/%.elf
	@mkdir -pv $(dir $@)
	$(HEX) $< $@
	
$(BUILD_DIR)/%.bin: $(BUILD_DIR)/%.elf
	@mkdir -pv $(dir $@)
	$(BIN) $< $@	

#######################################
# Program
#######################################
program: $(BUILD_DIR)/$(TARGET).elf
	sudo wch-openocd -f /usr/share/wch-openocd/openocd/scripts/interface/wch-riscv.cfg -c 'init; halt; program $(BUILD_DIR)/$(TARGET).elf; reset; wlink_reset_resume; exit;'

isp: $(BUILD_DIR)/$(TARGET).bin
	wchisp flash $(BUILD_DIR)/$(TARGET).bin

#######################################
# clean up
#######################################
# Objects of the dual-boot layouts are removed in every layout, so that a
# build with another SLOT cannot pick up a stale one.
OTA_ONLY_OBJECTS = $(addprefix $(BUILD_DIR)/, $(OTA_ONLY_SOURCES:.c=.o))

# Print the version, for release tooling
print-version:
	@echo $(VERSION)

print-version-abbr:
	@echo $(VERSION_ABBR)

clean:
	rm -f $(OBJECTS) $(OTA_ONLY_OBJECTS)
	rm -f $(OBJECTS:%.o=%.d) $(OTA_ONLY_OBJECTS:%.o=%.d)
	rm -f $(OBJECTS:%.o=%.lst) $(OTA_ONLY_OBJECTS:%.o=%.lst)
	rm -f $(BUILD_DIR)/$(TARGET).*
	find $(BUILD_DIR) -type d -empty -delete 

#######################################
# dependencies
#######################################
-include $(OBJECTS:%.o=%.d)

# *** EOF ***