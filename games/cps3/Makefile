# Native CPS III engine built from the pinned Final Burn Alpha sources.
CPU_FLAGS ?= -mno-shared -fno-pic -fno-PIE -mplt
FLAGS := -O3 -flto -fno-strict-aliasing -DNDEBUG -D__LIBRETRO__ -DCPS3_ONLY -DFRONTEND_SUPPORTS_RGB565 -DEXTERNAL_ZLIB -DLSB_FIRST
INCLUDES := -I. -Isrc/burn -Isrc/burn/snd -Isrc/burn/devices -Isrc/cpu -Isrc/burner -Isrc/burner/libretro -Isrc/burner/libretro/libretro-common/include -Isrc/dep/libs -Isrc/intf -Isrc/intf/input -Isrc/intf/cd -Isrc/dep/generated
CPS3 := src/burn/drv/cps3
PORT := src/burner/libretro
COMMON := $(filter-out src/burn/timer.cpp src/burn/hiscore.cpp src/burn/tiles_generic.cpp src/burn/burn_vector.cpp src/burn/burn_sound_c.cpp,$(wildcard src/burn/*.cpp)) $(filter-out src/burner/un7z.cpp,$(wildcard src/burner/*.cpp))
CPP_SOURCES := $(COMMON) $(CPS3)/d_cps3.cpp $(CPS3)/cps3run.cpp $(CPS3)/cps3snd.cpp src/cpu/sh2/sh2.cpp $(PORT)/libretro.cpp $(PORT)/retro_common.cpp $(PORT)/retro_input.cpp native-frontend.cpp magicbox-cps3-compat.cpp
C_SOURCES := src/burner/unzip.c src/burner/ioapi.c
OBJECTS := $(C_SOURCES:.c=.o) $(CPP_SOURCES:.cpp=.o)

all: magicbox-game-cps3

src/dep/generated/driverlist.h: $(CPS3)/d_cps3.cpp
	mkdir -p src/dep/generated
	perl src/dep/scripts/gamelist.pl -o $@ -l cps3-gamelist.txt $<

$(OBJECTS): src/dep/generated/driverlist.h

%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(CPU_FLAGS) $(FLAGS) $(INCLUDES) -std=gnu++17 -fpermissive -pthread -c $< -o $@

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(CPU_FLAGS) $(FLAGS) $(INCLUDES) -std=gnu99 -c $< -o $@

magicbox-game-cps3: $(OBJECTS)
	$(CXX) $(CXXFLAGS) $(CPU_FLAGS) $(FLAGS) $(LDFLAGS) -flto=1 -no-pie -pthread $(OBJECTS) -ldl -lz -o $@
