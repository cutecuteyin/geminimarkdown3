CXX      := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2 -pthread -Iinclude

LIB_SRCS := \
	src/core/Json.cpp \
	src/document/Document.cpp \
	src/document/Command.cpp \
	src/document/Persistence.cpp \
	src/graph/KnowledgeGraph.cpp \
	src/graph/ForceLayout.cpp \
	src/whiteboard/Whiteboard.cpp \
	src/tools/ToolModules.cpp \
	src/app/Application.cpp

BUILD_DIR := build
LIB_OBJS  := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(LIB_SRCS))
APP_BIN   := $(BUILD_DIR)/graphboard
TEST_BIN  := $(BUILD_DIR)/test_graphboard

.PHONY: all test demo clean

all: $(APP_BIN) $(TEST_BIN)

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(APP_BIN): $(LIB_OBJS) $(BUILD_DIR)/src/main.o
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_BIN): $(LIB_OBJS) $(BUILD_DIR)/tests/test_graphboard.o
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

demo: $(APP_BIN)
	./$(APP_BIN) --demo

clean:
	rm -rf $(BUILD_DIR)
