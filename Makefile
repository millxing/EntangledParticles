.DEFAULT_GOAL := all
RACK_DIR ?= $(HOME)/VCV/Rack-SDK
SOURCES += $(wildcard src/*.cpp)
DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

# Tests of the engines only (Hosking generator, SplineLab curve, Impulse envelope, Bounce, Quantizz scales, Fourier, Growl, Loupe geometry, Spin messages and rings, Haas delay). No Rack code is necessary.
.PHONY: test
test:
	mkdir -p build
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_hosking_core.cpp -o build/test_hosking_core
	./build/test_hosking_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_spline_core.cpp -o build/test_spline_core
	./build/test_spline_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_impulse_core.cpp -o build/test_impulse_core
	./build/test_impulse_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_bounce_core.cpp -o build/test_bounce_core
	./build/test_bounce_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_quantizz_core.cpp -o build/test_quantizz_core
	./build/test_quantizz_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -O3 -funsafe-math-optimizations -I src tests/test_fourier_core.cpp -o build/test_fourier_core
	./build/test_fourier_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -O2 -I src tests/test_growl_core.cpp -o build/test_growl_core
	./build/test_growl_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_loupe_core.cpp -o build/test_loupe_core
	./build/test_loupe_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_spin_core.cpp -o build/test_spin_core
	./build/test_spin_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_haas_core.cpp -o build/test_haas_core
	./build/test_haas_core
	$(CXX) -std=c++11 -Wall -Wextra -pedantic -I src tests/test_squish_core.cpp -o build/test_squish_core
	./build/test_squish_core

# Tests of the Rack modules (knobs, clock, outputs, patch save and load).
.PHONY: test-rack
test-rack:
	mkdir -p build
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_rack.cpp -L $(RACK_DIR) -lRack -o build/test_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_splinelab_rack.cpp -L $(RACK_DIR) -lRack -o build/test_splinelab_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_splinelab_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_impulse_rack.cpp -L $(RACK_DIR) -lRack -o build/test_impulse_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_impulse_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_bounce_rack.cpp -L $(RACK_DIR) -lRack -o build/test_bounce_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_bounce_rack
	$(CXX) -std=c++11 -O3 -funsafe-math-optimizations -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_quantizz_rack.cpp -L $(RACK_DIR) -lRack -o build/test_quantizz_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_quantizz_rack
	$(CXX) -std=c++11 -O3 -funsafe-math-optimizations -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_fourier_rack.cpp -L $(RACK_DIR) -lRack -o build/test_fourier_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_fourier_rack

	$(CXX) -std=c++11 -O3 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_ripple_rack.cpp -L $(RACK_DIR) -lRack -o build/test_ripple_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_ripple_rack
	$(CXX) -std=c++11 -O3 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_growl_rack.cpp -L $(RACK_DIR) -lRack -o build/test_growl_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_growl_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_spin_rack.cpp -L $(RACK_DIR) -lRack -o build/test_spin_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_spin_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_haas_rack.cpp -L $(RACK_DIR) -lRack -o build/test_haas_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_haas_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_nob_rack.cpp -L $(RACK_DIR) -lRack -o build/test_nob_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_nob_rack
	$(CXX) -std=c++11 -I $(RACK_DIR)/include -I $(RACK_DIR)/dep/include tests/test_squish_rack.cpp -L $(RACK_DIR) -lRack -o build/test_squish_rack
	DYLD_LIBRARY_PATH=$(RACK_DIR) ./build/test_squish_rack

ifeq ($(filter test test-rack,$(MAKECMDGOALS)),)
include $(RACK_DIR)/plugin.mk
endif
