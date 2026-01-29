CC = gcc

CFLAGS = -g -Wall -Wextra -O2 -fexec-charset=UTF-8 -finput-charset=UTF-8

BUILD_DIR = build
SRCS = ai.c board.c check.c display.c input.c main.c mode.c movegen.c pattern.c
OBJS = $(SRCS:%.c=$(BUILD_DIR)/%.o)
TARGET = gobang.exe

all: clean $(TARGET)

preclean:
	-@taskkill /IM $(TARGET) /F >nul 2>nul || exit 0
	-@if exist $(TARGET) del /F /Q $(TARGET)
	-@if exist $(BUILD_DIR)\*.o del /F /Q $(BUILD_DIR)\*.o
	
$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(TARGET)

$(BUILD_DIR):
	@if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)

$(BUILD_DIR)/%.o: %.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	@if exist $(TARGET) del $(TARGET)
	@if exist $(BUILD_DIR) rmdir /S /Q $(BUILD_DIR)

run: preclean clean $(TARGET)
	@powershell -NoProfile -Command "chcp 65001 *> $$null; [Console]::OutputEncoding=[Text.UTF8Encoding]::new(); [Console]::InputEncoding=[Text.UTF8Encoding]::new(); .\$(TARGET)"


rerun: all run

selftest: CFLAGS += -DAI_SELFTEST
selftest: clean $(TARGET)
	@.\$(TARGET)
