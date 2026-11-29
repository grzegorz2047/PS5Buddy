# SPDX-License-Identifier: MIT
# Build ps5_mic_bridge.elf using ps5-payload-dev/sdk (v0.50, pinned in TrinityXSX/pins.env)

ifndef PS5_PAYLOAD_SDK
$(error PS5_PAYLOAD_SDK is not set (e.g. export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk))
endif

CC      := $(PS5_PAYLOAD_SDK)/bin/prospero-clang
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -Werror
LDFLAGS := -lSceUserService -lSceAudioIn

TARGET  := ps5_mic_bridge.elf
SRCS    := ps5_mic_bridge.c

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CC) $(CFLAGS) $(SRCS) $(LDFLAGS) -o $(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all clean
