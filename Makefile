CC ?= cc
AR ?= ar
CFLAGS ?= -O3 -Wall -Wextra
CPPFLAGS += -Iinclude
OBJECTS := $(patsubst src/%.c,build/%.o,$(wildcard src/*.c))

.PHONY: all clean
all: build/libgobang.a

build/libgobang.a: $(OBJECTS)
	$(AR) rcs $@ $^

build/%.o: src/%.c
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -pthread -MMD -MP -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) build/libgobang.a

-include $(OBJECTS:.o=.d)
