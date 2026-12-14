# The gpu module's smoke demo (src/cdom_gpu.h): 10,000 instanced anti-aliased rounded rectangles that move each
# frame, one draw call. make -C demo/gpu_quads builds build/index.html; it needs a browser with WebGPU.
CDOM ?= $(abspath ../..)
APP_WASM := build/app.wasm
APP_SRC := src/app.c
APP_PAGE := build/index.html
APP_TITLE := GPU quads
APP_MODULES := gpu
APP_CFLAGS := -Wall -Wextra -Werror
include $(CDOM)/cdom.mk

all: $(APP_PAGE)
.PHONY: all
