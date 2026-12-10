# PC unit tests for the hub's pure logic. Usage: make -C firmware/test_host
CXXFLAGS ?= -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter -fsanitize=address,undefined
test: test_logic
	./test_logic
test_logic: test_logic.cpp ../include/switch_logic.h ../include/voice_player.h ../include/solo.h ../include/voice_tokens.h
	$(CXX) $(CXXFLAGS) -o $@ test_logic.cpp -lm
clean:
	rm -f test_logic
.PHONY: test clean
