CC ?= cc
AR ?= ar
NVCC ?= nvcc
CUDA_ARCH ?= sm_89
CFLAGS ?= -O3 -Wall -Wextra
CPPFLAGS += -Iinclude
SOURCES := $(filter-out src/preview.c,$(wildcard src/*.c))
OBJECTS := $(patsubst src/%.c,build/%.o,$(SOURCES))
CUDA_OBJECTS := $(patsubst src/%.c,build/cuda/%.o,$(SOURCES) src/preview.c) build/cuda/preview_cuda.o

.PHONY: all cuda clean
all: build/libgobang.a
cuda: build/cuda/libgobang.a

build/libgobang.a: $(OBJECTS)
	$(AR) rcs $@ $^

build/cuda/libgobang.a: $(CUDA_OBJECTS)
	$(AR) rcs $@ $^

build/%.o: src/%.c
	@mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) -std=c17 -pthread -MMD -MP -c $< -o $@

build/cuda/%.o: src/%.c
	@mkdir -p build/cuda
	$(CC) $(CPPFLAGS) -DGOBANG_CUDA $(CFLAGS) -std=c17 -pthread -MMD -MP -c $< -o $@

build/cuda/preview_cuda.o: src/preview_cuda.cu include/preview.h include/preview_weights.h include/types.h
	@mkdir -p build/cuda
	$(NVCC) -std=c++17 -O3 -Iinclude -arch=$(CUDA_ARCH) -c $< -o $@

clean:
	rm -f $(OBJECTS) $(OBJECTS:.o=.d) build/libgobang.a
	rm -f $(CUDA_OBJECTS) $(CUDA_OBJECTS:.o=.d) build/cuda/libgobang.a

-include $(OBJECTS:.o=.d) $(CUDA_OBJECTS:.o=.d)
