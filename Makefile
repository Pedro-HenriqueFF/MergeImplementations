CC      := gcc
CFLAGS  := -Wall -Wextra -Wpedantic -O3 -Iinclude
BUILD   := build
TARGET  := $(BUILD)/mergesort

ALGO_SRCS  := $(wildcard src/algorithms/*.c)
CORE_SRCS  := src/utils.c $(ALGO_SRCS)
MAIN_SRCS  := src/main.c $(CORE_SRCS)
BENCH_SRCS := $(wildcard benchmarks/*.c)
BENCH_HDRS := $(wildcard benchmarks/*.h)

CORE_OBJS  := $(patsubst %.c, $(BUILD)/%.o, $(CORE_SRCS))
MAIN_OBJS  := $(patsubst %.c, $(BUILD)/%.o, $(MAIN_SRCS))
BENCH_OBJS := $(patsubst %.c, $(BUILD)/%.o, $(BENCH_SRCS))

TEST_BIN  := $(BUILD)/test_sort
BENCH_BIN := $(BUILD)/bench_runner

.PHONY: all run test bench sweep clean

all: $(TARGET)

$(TARGET): $(MAIN_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BENCH_OBJS): $(BENCH_HDRS)

run: $(TARGET)
	./$(TARGET)

test: $(TEST_BIN)
	./$(TEST_BIN)

$(TEST_BIN): tests/test_sort.c $(CORE_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@

bench: $(BENCH_BIN)
	./$(BENCH_BIN) $(if $(BASE),--base $(BASE)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(WS),--ws $(WS)) $(if $(CSV),--csv $(CSV))

$(BENCH_BIN): $(BENCH_OBJS) $(CORE_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ -lm

sweep: $(BENCH_BIN)
	./$(BENCH_BIN) --sweep $(if $(SWEEP),$(SWEEP),all) $(if $(N),--n $(N)) $(if $(BASE),--base $(BASE)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(WS),--ws $(WS)) $(if $(CSV),--csv $(CSV))

clean:
	rm -rf $(BUILD)