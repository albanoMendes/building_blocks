CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -Iinclude -pthread

BIN_DIR := bin
SRC_DIR := src
TEST_DIR := tests

APP := $(BIN_DIR)/skate_node
APP_DEMO_FAILURE := $(BIN_DIR)/skate_node_demo_failure
TEST_MESSAGE := $(BIN_DIR)/test_message

APP_COMMON_SOURCES := \
	$(SRC_DIR)/app/node_logging.cpp \
	$(SRC_DIR)/app/node_runtime.cpp \
	$(SRC_DIR)/messaging/message.cpp \
	$(SRC_DIR)/network/tcp_transport.cpp \
	$(SRC_DIR)/node/node_config.cpp \
	$(SRC_DIR)/race/skater.cpp \
	$(SRC_DIR)/race/race_state.cpp \
	$(SRC_DIR)/race/race_state_print.cpp \
	$(SRC_DIR)/race/race_state_snapshot.cpp \
	$(SRC_DIR)/race/race_state_replication.cpp

APP_SOURCES := \
	$(SRC_DIR)/main.cpp \
	$(APP_COMMON_SOURCES)

APP_DEMO_FAILURE_SOURCES := \
	$(SRC_DIR)/main_demo_failure.cpp \
	$(APP_COMMON_SOURCES)

TEST_SOURCES := \
	$(TEST_DIR)/unit/test_message.cpp \
	$(SRC_DIR)/messaging/message.cpp

all: directories $(APP) $(APP_DEMO_FAILURE) $(TEST_MESSAGE)

directories:
	mkdir -p $(BIN_DIR) build logs

$(APP): $(APP_SOURCES)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(APP_DEMO_FAILURE): $(APP_DEMO_FAILURE_SOURCES)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_MESSAGE): $(TEST_SOURCES)
	$(CXX) $(CXXFLAGS) $^ -o $@

test: $(TEST_MESSAGE)
	./$(TEST_MESSAGE)

listen1: $(APP)
	./$(APP) listen 1 5001

listen2: $(APP)
	./$(APP) listen 2 5002

listen3: $(APP)
	./$(APP) listen 3 5003

send12: $(APP)
	./$(APP) send 1 5001 2 127.0.0.1 5002 hello_from_node_1

send23: $(APP)
	./$(APP) send 2 5002 3 127.0.0.1 5003 hello_from_node_2

send31: $(APP)
	./$(APP) send 3 5003 1 127.0.0.1 5001 hello_from_node_3

race1: $(APP)
	./$(APP) race 1 5001

race2: $(APP)
	./$(APP) race 2 5002

race3: $(APP)
	./$(APP) race 3 5003

demo_failure1: $(APP_DEMO_FAILURE)
	./$(APP_DEMO_FAILURE) 1

demo_failure2: $(APP_DEMO_FAILURE)
	./$(APP_DEMO_FAILURE) 2

demo_failure3: $(APP_DEMO_FAILURE)
	./$(APP_DEMO_FAILURE) 3

clean:
	rm -rf $(BIN_DIR) build logs

.PHONY: all directories test \
	listen1 listen2 listen3 \
	send12 send23 send31 \
	race1 race2 race3 \
	demo_failure1 demo_failure2 demo_failure3 \
	clean