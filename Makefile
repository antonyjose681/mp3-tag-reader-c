CC       ?= gcc
CFLAGS   ?= -std=c11 -Wall -Wextra -Wpedantic -Werror -O2
CPPFLAGS := -Iinclude
LDFLAGS  ?=
PYTHON   ?= python3

TARGET   := mp3_tag_reader
ifeq ($(OS),Windows_NT)
	TARGET := mp3_tag_reader.exe
	LDFLAGS += -lshell32
endif

BUILD_DIR := build
SRC_DIR   := src
SRCS      := $(SRC_DIR)/main.c $(SRC_DIR)/id3.c $(SRC_DIR)/view.c $(SRC_DIR)/edit.c
OBJS      := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS))

.PHONY: all debug asan sample test clean install

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $@ $(LDFLAGS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c include/id3.h include/view.h include/edit.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

debug: CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O0
debug: clean $(TARGET)

asan: CFLAGS := -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
asan: LDFLAGS := -fsanitize=address,undefined
asan: clean $(TARGET)

sample:
	$(PYTHON) tests/generate_samples.py samples/sample.mp3

test: $(TARGET)
	$(PYTHON) tests/run_tests.py ./$(TARGET)

install: $(TARGET)
	install -d $(DESTDIR)/usr/local/bin
	install -m 755 $(TARGET) $(DESTDIR)/usr/local/bin/$(TARGET)

clean:
	rm -rf $(BUILD_DIR) $(TARGET) mp3_tag_reader mp3_tag_reader.exe
