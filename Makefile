# FCP CORISTA
#   make          build/corista (riga di comando)
#   make test     prove del motore
#   make plugins / plugin-test / install-plugins (vedi plugin/plugin.mk)
UNAME := $(shell uname)
ifeq ($(UNAME),Darwin)
ARCHS ?= -arch arm64 -arch x86_64
MINOS ?= -mmacosx-version-min=11.0
endif
CXX      ?= clang++
CXXFLAGS := $(ARCHS) $(MINOS) -O3 -Wall -Wextra -std=c++17 -Iengine/include
BUILD    := build
ENGINE_SRC := $(wildcard engine/src/*.cpp)
ENGINE_HDR := $(wildcard engine/include/corista/*.h)

.PHONY: all test clean
all: $(BUILD)/corista
$(BUILD):
	mkdir -p $(BUILD)
$(BUILD)/corista: tools/corista.cpp $(ENGINE_SRC) $(ENGINE_HDR) | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ tools/corista.cpp $(ENGINE_SRC)
TESTS := corista_test accordi_test live_test strumenti_test
$(addprefix $(BUILD)/,$(TESTS)): $(BUILD)/%: tests/%.cpp tests/canto.h tests/corde.h $(ENGINE_SRC) $(ENGINE_HDR) | $(BUILD)
	$(CXX) $(CXXFLAGS) -Itests -o $@ $< $(ENGINE_SRC)
test: $(addprefix $(BUILD)/,$(TESTS))
	@for t in $(TESTS); do echo "== $$t"; ./$(BUILD)/$$t || exit 1; done
clean:
	rm -rf $(BUILD)

include plugin/plugin.mk
