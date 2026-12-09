# SPDX-License-Identifier: MIT
.PHONY: test
test: build/mock-bridge build/test-clipbridge-c build/test-clipbridge-cpp
	python3 run_tests.py build/mock-bridge build/test-clipbridge-c build/test-clipbridge-cpp

CFLAGS ?= -O2
CXXFLAGS ?= -O2
WARNINGS = -Wall -Wextra -Werror -pedantic
POSIX = -D_POSIX_C_SOURCE=200809L

build/mock-bridge: mock_bridge.c ../src/proto.c ../src/proto.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) $(POSIX) -std=c99 -o $@ mock_bridge.c ../src/proto.c

build/test-clipbridge-c: test_clipbridge.c ../sdk/clipbridge.h
	mkdir -p build
	$(CC) $(CPPFLAGS) $(CFLAGS) $(WARNINGS) $(POSIX) -std=c99 -o $@ test_clipbridge.c

build/test-clipbridge-cpp: test_clipbridge.c ../sdk/clipbridge.h
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(WARNINGS) $(POSIX) -std=c++11 -x c++ -o $@ test_clipbridge.c
