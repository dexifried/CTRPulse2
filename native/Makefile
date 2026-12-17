ifeq ($(strip $(DEVKITARM)),)
$(error Run from the devkitPro shell with DEVKITARM and DEVKITPRO set)
endif
include $(DEVKITARM)/base_tools

ARCH := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -marm
CCFLAGS := -Iport -Isource -Ivendor/infrared -fno-strict-aliasing -fwrapv  $(ARCH) -D__3DS__ -std=gnu11 -O2 -g -ffunction-sections -fdata-sections \
    -mword-relocations -Wall -Wextra -Werror -Wformat=2 \
    -fstack-usage -MMD -MP -isystem $(DEVKITPRO)/libctru/include
LIBPATH := -L$(DEVKITPRO)/libctru/lib
NAME := CTRPulse2
FILES := $(sort $(wildcard source/*.c))
IRFILES := $(sort $(wildcard vendor/infrared/*.c vendor/infrared/*/*.c))
IROBJS := $(patsubst vendor/infrared/%.c,build/fw/%.o,$(IRFILES))
OBJS := $(patsubst source/%.c,build/%.o,$(FILES)) $(IROBJS) build/assets.o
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

build/assets.o: source/assets.S font.bin $(wildcard vendor/assets/*.ir remotes/*.ir) | build
	@$(CC) $(ARCH) -c $< -o $@

$(NAME).elf: $(OBJS)
	@$(CC) $(ARCH) -specs=3dsx.specs -Wl,-Map,build/$(NAME).map -o $@ $(OBJS) $(LIBPATH) -lctru -lm
	$(PREFIX)size $@

build/$(NAME).smdh: $(ICON) Makefile | build
	smdhtool --create "CTR Pulse 2" "Learn, save and play infrared remotes" "CTR Pulse Project" $(ICON) $@

$(NAME).3dsx: $(NAME).elf build/$(NAME).smdh
	3dsxtool $< $@ --smdh=build/$(NAME).smdh

-include $(OBJS:.o=.d)
