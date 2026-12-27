CC        := gcc
CXX       := g++
PKG_CONFIG?= pkg-config
BUILD_DIR := build
TARGET    := $(BUILD_DIR)/agent.exe

C_SRCS := main.c config.c \
	$(wildcard cli/*.c) \
	$(wildcard common/*.c) \
	$(wildcard daemon/*.c) \
	$(wildcard setup/tx/*.c) \
	$(wildcard setup/uninstall/*.c) \
	$(wildcard setup/utils/*.c)
CXX_SRCS := $(wildcard setup/widgets/*.cpp)
OBJS := $(patsubst %.c,$(BUILD_DIR)/%.o,$(C_SRCS)) \
	$(patsubst %.cpp,$(BUILD_DIR)/%.o,$(CXX_SRCS))
DEPS := $(OBJS:.o=.d)

CPPFLAGS += -I.
CFLAGS   += -Wall -Wextra -O2 -std=c11
CXXFLAGS += -Wall -Wextra -O2 -std=c++17
QT_CFLAGS := $(shell $(PKG_CONFIG) --cflags Qt6Widgets 2>/dev/null)
QT_LIBS   := $(shell $(PKG_CONFIG) --libs Qt6Widgets 2>/dev/null)
BOT_CFLAGS:= $(shell $(PKG_CONFIG) --cflags libcurl libcjson 2>/dev/null)
BOT_LIBS  := $(shell $(PKG_CONFIG) --libs libcurl libcjson 2>/dev/null)
LDLIBS += $(QT_LIBS) $(BOT_LIBS) -ladvapi32 -lshell32 -lbcrypt -luser32 -lgdi32

.PHONY: all clean run
all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(LDFLAGS) -o $@ $^ $(LDLIBS)

$(BUILD_DIR)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(BOT_CFLAGS) $(CFLAGS) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(QT_CFLAGS) $(CXXFLAGS) -MMD -MP -MF $(@:.o=.d) -MT $@ -c $< -o $@

run: $(TARGET)
	./$(TARGET)

clean:
	rm -rf $(BUILD_DIR)

-include $(DEPS)
