# Offline DSP tests (no Rack needed): make -C tests
CXX ?= c++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra

test_steptone: test_steptone.cpp ../src/dsp/StepToneCore.hpp
	$(CXX) $(CXXFLAGS) -o $@ test_steptone.cpp
	./$@

.PHONY: clean
clean:
	rm -f test_steptone
