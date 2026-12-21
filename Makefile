CXX ?= g++
CXXFLAGS ?= -O2
CXXFLAGS += -std=c++17 -Wall -Wextra -Wno-multichar
sources := $(wildcard src/*.cpp)
assets := $(wildcard assets/*)

airStore: $(sources) $(wildcard src/*.h) $(assets) catalog.json
	$(CXX) $(CXXFLAGS) $(sources) -I/boot/system/develop/headers/private -I/boot/system/develop/headers/private/shared -lbe -ltranslation -lpackage -lshared -llocalestub -lcurl -lcrypto -o $@.new
	cd assets && rc -o ../airStore.rsrc app.rdef airStore.rdef
	xres -o $@.new airStore.rsrc
	mimeset -f $@.new
	mv $@.new $@
