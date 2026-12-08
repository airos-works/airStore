CXX ?= g++
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-multichar
sources := $(wildcard src/*.cpp)
assets := $(wildcard assets/*)

airStore: $(sources) $(wildcard src/*.h) $(assets)
	$(CXX) $(CXXFLAGS) $(sources) -lbe -ltranslation -o $@.new
	cd assets && rc -o ../airStore.rsrc airStore.rdef
	xres -o $@.new airStore.rsrc
	mimeset -f $@.new
	mv $@.new $@
