CC        := gcc
NATIVE    ?= 0
ELEM_TYPE ?= int32

WARN_FLAGS := -Wall -Wextra -Wpedantic
DEPFLAGS   := -MMD -MP

ifeq ($(ELEM_TYPE),int32)
    ELEM_FLAGS  := -DELEM_TYPE_INT32
    ELEM_SUFFIX :=
else ifeq ($(ELEM_TYPE),pair64)
    ELEM_FLAGS  := -DELEM_TYPE_PAIR64
    ELEM_SUFFIX := -pair64
else ifeq ($(ELEM_TYPE),record64)
    ELEM_FLAGS  := -DELEM_TYPE_RECORD64
    ELEM_SUFFIX := -record64
else
    $(error Invalid ELEM_TYPE '$(ELEM_TYPE)'. Expected: int32, pair64, record64)
endif

ifeq ($(NATIVE),1)
    ARCH_FLAGS := -march=native
    BUILD      := build-native$(ELEM_SUFFIX)
else
    ARCH_FLAGS :=
    BUILD      := build$(ELEM_SUFFIX)
endif

CFLAGS       := $(WARN_FLAGS) -O3 -DNDEBUG $(ARCH_FLAGS) $(ELEM_FLAGS) -Iinclude
SAN_BUILD    := build-san$(ELEM_SUFFIX)
SAN_CFLAGS   := $(WARN_FLAGS) -g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined $(ELEM_FLAGS) -Iinclude
SAN_LD       := -fsanitize=address,undefined
COUNT_BUILD  := build-count$(ELEM_SUFFIX)
COUNT_CFLAGS := $(WARN_FLAGS) -O3 -DNDEBUG -DCOUNT_OPS $(ELEM_FLAGS) -Iinclude

TARGET     := $(BUILD)/mergesort
TEST_BIN   := $(BUILD)/test_sort
BENCH_BIN  := $(BUILD)/bench_runner
SAN_BIN    := $(SAN_BUILD)/test_sort
COUNT_BIN  := $(COUNT_BUILD)/count_runner

ALGO_SRCS  := $(wildcard src/algorithms/*.c)
CORE_SRCS  := src/utils.c $(ALGO_SRCS)
MAIN_SRCS  := src/main.c $(CORE_SRCS)
TEST_SRCS  := tests/test_sort.c $(CORE_SRCS)
BENCH_SRCS := $(wildcard benchmarks/*.c)

CORE_OBJS  := $(patsubst %.c,$(BUILD)/%.o,$(CORE_SRCS))
MAIN_OBJS  := $(patsubst %.c,$(BUILD)/%.o,$(MAIN_SRCS))
TEST_OBJS  := $(patsubst %.c,$(BUILD)/%.o,$(TEST_SRCS))
BENCH_OBJS := $(patsubst %.c,$(BUILD)/%.o,$(BENCH_SRCS))
SAN_OBJS   := $(patsubst %.c,$(SAN_BUILD)/%.o,$(TEST_SRCS))
COUNT_OBJS := $(patsubst %.c,$(COUNT_BUILD)/%.o,$(BENCH_SRCS) $(CORE_SRCS))

ALL_OBJS   := $(sort $(MAIN_OBJS) $(TEST_OBJS) $(BENCH_OBJS))
ALL_DEPS   := $(ALL_OBJS:.o=.d) $(SAN_OBJS:.o=.d) $(COUNT_OBJS:.o=.d)

.PHONY: all run test test-san bench sweep count count-sweep clean

all: $(TARGET)

$(TARGET): $(MAIN_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@

$(TEST_BIN): $(TEST_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@

$(BENCH_BIN): $(BENCH_OBJS) $(CORE_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $^ -o $@ -lm

$(SAN_BIN): $(SAN_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(SAN_CFLAGS) $^ -o $@ $(SAN_LD)

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(SAN_BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(SAN_CFLAGS) $(DEPFLAGS) -c $< -o $@

$(COUNT_BIN): $(COUNT_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(COUNT_CFLAGS) $^ -o $@ -lm

$(COUNT_BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(COUNT_CFLAGS) $(DEPFLAGS) -c $< -o $@

run: $(TARGET)
	./$(TARGET)

test: $(TEST_BIN)
	./$(TEST_BIN)

test-san: $(SAN_BIN)
	./$(SAN_BIN)

bench: $(BENCH_BIN)
	./$(BENCH_BIN) $(if $(BASE),--base $(BASE)) $(if $(SIZES),--sizes $(SIZES)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(WS),--ws $(WS)) $(if $(MAX_MEM),--max-mem $(MAX_MEM)) $(if $(CSV),--csv $(CSV)) $(ARGS)

sweep: $(BENCH_BIN)
	./$(BENCH_BIN) --sweep $(if $(SWEEP),$(SWEEP),all) $(if $(N),--n $(N)) $(if $(BASE),--base $(BASE)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(WS),--ws $(WS)) $(if $(CSV),--csv $(CSV)) $(ARGS)

count: $(COUNT_BIN)
	./$(COUNT_BIN) $(if $(BASE),--base $(BASE)) $(if $(SIZES),--sizes $(SIZES)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(MAX_MEM),--max-mem $(MAX_MEM)) $(if $(CSV),--csv $(CSV)) $(ARGS)

count-sweep: $(COUNT_BIN)
	./$(COUNT_BIN) --sweep $(if $(SWEEP),$(SWEEP),all) $(if $(N),--n $(N)) $(if $(BASE),--base $(BASE)) $(if $(SEEDS),--seeds $(SEEDS)) $(if $(CSV),--csv $(CSV)) $(ARGS)

clean:
	rm -rf build build-native build-san build-count \
	       build-pair64 build-native-pair64 build-san-pair64 build-count-pair64 \
	       build-record64 build-native-record64 build-san-record64 build-count-record64

-include $(ALL_DEPS)