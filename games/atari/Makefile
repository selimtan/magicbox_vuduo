# Built-in Atari Games Tetris, with the original board's dual POKEY sound.
FLAGS := -mno-shared -fno-pic -fno-PIE -mplt -O3 -flto -fno-semantic-interposition -fno-strict-aliasing -DNDEBUG -D__LIBRETRO__ -D__LIBRETRO_OPTIMIZATIONS__ -DFRONTEND_SUPPORTS_RGB565 -DEXTERNAL_ZLIB -DLSB_FIRST
INCLUDES := -I. -Isrc/burn -Isrc/burn/snd -Isrc/burn/devices -Isrc/cpu -Isrc/cpu/m6502 -Isrc/burner -Isrc/burner/libretro -Isrc/burner/libretro/libretro-common/include -Isrc/dep/libs -Isrc/intf -Isrc/intf/input -Isrc/intf/cd -Isrc/dep/generated
COMMON := $(filter-out src/burn/timer.cpp,$(wildcard src/burn/*.cpp)) $(filter-out src/burner/un7z.cpp,$(wildcard src/burner/*.cpp))
CPP_SOURCES := $(COMMON) src/burn/drv/pre90s/d_atetris.cpp src/burn/devices/slapstic.cpp src/burn/snd/sn76496.cpp src/burn/snd/pokey.cpp src/cpu/m6502_intf.cpp src/cpu/m6502/m6502.cpp src/burner/libretro/libretro.cpp src/burner/libretro/retro_common.cpp src/burner/libretro/retro_input.cpp native-frontend.cpp magicbox-atari-compat.cpp
C_SOURCES := src/burner/unzip.c src/burner/ioapi.c
OBJECTS := $(C_SOURCES:.c=.o) $(CPP_SOURCES:.cpp=.o)
all: magicbox-game-atari
src/dep/generated/driverlist.h: src/burn/drv/pre90s/d_atetris.cpp
	mkdir -p src/dep/generated
	perl src/dep/scripts/gamelist.pl -o $@ -l atari-gamelist.txt $<
$(OBJECTS): src/dep/generated/driverlist.h
%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(FLAGS) $(INCLUDES) -std=gnu++17 -fpermissive -pthread -c $< -o $@
%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(FLAGS) $(INCLUDES) -std=gnu99 -c $< -o $@
magicbox-game-atari: $(OBJECTS)
	$(CXX) $(CXXFLAGS) $(FLAGS) $(LDFLAGS) -flto=1 -no-pie -pthread $(OBJECTS) -ldl -lz -o $@
