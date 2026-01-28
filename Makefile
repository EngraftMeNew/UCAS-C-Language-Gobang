CC = gcc

CFLAGS = -g -Wall -Wextra -O2 -fexec-charset=UTF-8 -finput-charset=UTF-8

BUILD_DIR = build
SRCS = $(wildcard *.c)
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

# 注意：PowerShell/cmd 都能执行 chcp；加 >nul 让它不输出那句提示
run:
	@powershell -NoProfile -Command "chcp 65001 *> $$null; [Console]::OutputEncoding=[Text.UTF8Encoding]::new(); [Console]::InputEncoding=[Text.UTF8Encoding]::new(); .\$(TARGET)"


rerun: all run

selftest: CFLAGS += -DAI_SELFTEST
selftest: clean $(TARGET)
	@.\$(TARGET)
