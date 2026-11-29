# SPDX-License-Identifier: MIT
# Build ps5_mic_bridge.elf using ps5-payload-dev/sdk (v0.50, pinned in TrinityXSX/pins.env)

ifndef PS5_PAYLOAD_SDK
$(error PS5_PAYLOAD_SDK is not set (e.g. export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk))
endif

CC      := $(PS5_PAYLOAD_SDK)/bin/prospero-clang
LD      := $(PS5_PAYLOAD_SDK)/bin/prospero-lld
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -Werror
LDFLAGS := -L. -lSceUserService -lSceAudioIn

TARGET  := ps5_mic_bridge.elf
SRCS    := ps5_mic_bridge.c
STUB_SO := libSceAudioIn.so

all: $(TARGET)

$(STUB_SO): libSceAudioIn_stub.c
	$(CC) -std=gnu11 -O2 -fPIC -c libSceAudioIn_stub.c -o libSceAudioIn_stub.o
	$(LD) --shared -soname libSceAudioIn.sprx -o $(STUB_SO) libSceAudioIn_stub.o

$(TARGET): $(SRCS) $(STUB_SO)
	$(CC) $(CFLAGS) $(SRCS) $(LDFLAGS) -o $(TARGET)

clean:
	rm -f $(TARGET) $(STUB_SO) libSceAudioIn_stub.o

.PHONY: all clean
