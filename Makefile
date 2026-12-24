CC         := gcc
CXX        := g++
PKG_CONFIG ?= pkg-config
BUILD_DIR  := build
TARGET     := $(BUILD_DIR)/agent.exe

C_SRCS := \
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
	cli/cli.c \
	cli/value.c \
	log/log.c

CXX_SRCS := \
	wizard.cpp \
	wizardintro.cpp

OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS)) \
        $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CXX_SRCS))
DEPS := $(OBJS:.o=.d)

C_PKG_CFLAGS   := $(shell $(PKG_CONFIG) --cflags libcurl libcjson)
CXX_PKG_CFLAGS := $(shell $(PKG_CONFIG) --cflags Qt6Widgets)
PKG_LIBS       := $(shell $(PKG_CONFIG) --libs Qt6Widgets libcurl libcjson)

CPPFLAGS += -I.
CFLAGS   += -Wall -Wextra -O2 -std=c11
CXXFLAGS += -Wall -Wextra -O2 -std=c++17
LDLIBS   += $(PKG_LIBS) -ladvapi32 -lshell32 -lbcrypt

.PHONY: all clean run

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(C_PKG_CFLAGS) $(CFLAGS) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXX_PKG_CFLAGS) $(CXXFLAGS) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
