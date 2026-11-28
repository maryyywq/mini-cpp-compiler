CXX      ?= g++
CXXFLAGS ?= -std=c++11 -Wall -Wextra -O2
CPPFLAGS += -Isrc -MMD -MP

BUILD    := build
TARGET   := compiler

# Everything except main.cpp is shared by the compiler and the test programs.
LIB_SRCS := src/Scanner.cpp src/Parser.cpp src/SemTree.cpp src/Interp.cpp
LIB_OBJS := $(LIB_SRCS:src/%.cpp=$(BUILD)/%.o)

TESTS     := syntax_tests semantic_tests interpreter_tests
TEST_BINS := $(TESTS:%=$(BUILD)/tests/%)

FILE ?= examples/classes.txt

.PHONY: all run test clean

# Keep the test object files between builds.
.SECONDARY:

all: $(TARGET)

$(TARGET): $(BUILD)/main.o $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(BUILD)/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BUILD)/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) -Itests $(CXXFLAGS) -c $< -o $@

$(BUILD)/tests/%: $(BUILD)/tests/%.o $(LIB_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

run: $(TARGET)
	./$(TARGET) $(FILE)

# Run every test program, even if an earlier one fails.
test: $(TEST_BINS)
	@status=0; \
	for t in $(TEST_BINS); do \
		echo "== $$t"; \
		./$$t tests/data || status=1; \
	done; \
	exit $$status

clean:
	rm -rf $(BUILD) $(TARGET)

-include $(wildcard $(BUILD)/*.d $(BUILD)/tests/*.d)
