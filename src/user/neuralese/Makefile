CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -O2 -Iinclude
SRC = src/fyd_jparse.c src/nrl_algebra.c src/nrl_parser.c src/nrl_json_bridge.c src/nrl_runtime.c src/main.c
LDFLAGS = -lm
TARGET = nrl

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) $(SRC) -o $(TARGET) $(LDFLAGS)

test: $(TARGET)
	python3 tests/test_neuralese.py

clean:
	rm -f $(TARGET)
