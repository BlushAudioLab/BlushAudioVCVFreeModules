# Offline DSP tests (no Rack needed): make -C tests
CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

all: test_apc555 test_pll

test_apc555: test_apc555.cpp ../src/dsp/APC555Core.hpp
	$(CXX) $(CXXFLAGS) -o $@ test_apc555.cpp
	./$@

test_pll: test_pll.cpp ../src/dsp/PLLCore.hpp
	$(CXX) $(CXXFLAGS) -o $@ test_pll.cpp
	./$@

.PHONY: all clean
clean:
	rm -f test_apc555 test_pll
