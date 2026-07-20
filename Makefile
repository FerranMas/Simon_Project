CC = g++
CFLAGS = -Wall -pthread
TARGET = simon_bin
SRC = simon.cpp
HDR = StateMonitor.hpp

all: $(TARGET)

$(TARGET): $(SRC) $(HDR)
	$(CC) $(CFLAGS) -o $(TARGET) $(SRC)

clean:
	rm -f $(TARGET)

run: all
	./$(TARGET)
