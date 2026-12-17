ifeq ($(strip $(DEVKITARM)),)
$(error Run from the devkitPro shell with DEVKITARM and DEVKITPRO set)
endif
include $(DEVKITARM)/base_tools

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -marm
CCFLAGS := -Iport -Isource -Ivendor/mbedtls/include -Ivendor/mbedtls/library -DMBEDTLS_CONFIG_FILE=\"pulse_tls.h\" -Ivendor/infrared -fno-strict-aliasing -fwrapv  $(ARCH) -D__3DS__ -std=gnu11 -O2 -g -ffunction-sections -fdata-sections \
    -mword-relocations -Wall -Wextra -Werror -Wformat=2 \
    -fstack-usage -MMD -MP -isystem $(DEVKITPRO)/libctru/include
LIBPATH := -L$(DEVKITPRO)/libctru/lib
NAME := CTRPulse22
FILES := $(sort $(wildcard source/*.c))
IRFILES := $(sort $(wildcard vendor/infrared/*.c vendor/infrared/*/*.c))
IROBJS := $(patsubst vendor/infrared/%.c,build/fw/%.o,$(IRFILES))
MBED := $(patsubst vendor/mbedtls/library/%.c,build/mbed/%.o,$(sort $(wildcard vendor/mbedtls/library/*.c)))
OBJS := $(MBED) $(patsubst source/%.c,build/%.o,$(FILES)) $(IROBJS) build/assets.o
ICON := icon.png

.PHONY: all
all: $(NAME).3dsx

build:
	mkdir -p build

build/%.o: source/%.c Makefile | build
	@$(CC) $(CCFLAGS) -c $< -o $@

build/fw/%.o: vendor/infrared/%.c Makefile | build
	@mkdir -p $(@D)
	@$(CC) $(CCFLAGS) -Dmalloc=codec_alloc -Dfree=codec_free -c $< -o $@

build/mbed/%.o: vendor/mbedtls/library/%.c Makefile | build
	@mkdir -p $(@D)
	@$(CC) $(CCFLAGS) -Wno-error -Os -c $< -o $@

build/assets.o: source/assets.S font.bin $(wildcard vendor/assets/*.ir remotes/*.ir) | build
	@$(CC) $(ARCH) -c $< -o $@

$(NAME).elf: $(OBJS)
	@$(CC) $(ARCH) -specs=3dsx.specs -Wl,--strip-debug,-Map,build/$(NAME).map -o $@ $(OBJS) $(LIBPATH) -lctru -lm
	$(PREFIX)size $@

build/$(NAME).smdh: $(ICON) Makefile | build
	smdhtool --create "CTR Pulse 2.2" "TV remotes, IR learning and Fire TV over Wi-Fi" "CTR Pulse Project" $(ICON) $@

$(NAME).3dsx: $(NAME).elf build/$(NAME).smdh
	3dsxtool $< $@ --smdh=build/$(NAME).smdh

-include $(OBJS:.o=.d)
