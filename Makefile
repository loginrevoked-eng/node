CC         := gcc
PKG_CONFIG ?= pkg-config
BUILD_DIR  := build
TARGET     := $(BUILD_DIR)/agent.exe

SRCS := \
	autorun.c \
	bot.c \
	cfg.c \
	daemon.c \
	main.c \
	runtime.c \
	setup.c \
	setup_apply.c \
	subp.c \
	uninstall.c \
	utils.c \
	wizard.c \
	cli/cli.c \
	cli/value.c \
	log/log.c

OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(SRCS))
DEPS := $(OBJS:.o=.d)

PKG_CFLAGS := $(shell $(PKG_CONFIG) --cflags gtk4 libcurl libcjson)
PKG_LIBS   := $(shell $(PKG_CONFIG) --libs gtk4 libcurl libcjson)

CFLAGS   += -Wall -Wextra -O2 -std=c11
LDLIBS   += $(PKG_LIBS) -ladvapi32 -lshell32 -lbcrypt

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(PKG_CFLAGS) $(CFLAGS) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
