# Native Sega System 18 / Shadow Dancer. Uses the image toolchain.
FLAGS := -mno-shared -fno-pic -fno-PIE -mplt -O3 -flto -fno-semantic-interposition -fno-strict-aliasing -DNDEBUG -DBUILD_C68K -DMAGICBOX_SEGA_ONLY -D__LIBRETRO__ -D__LIBRETRO_OPTIMIZATIONS__ -DUSE_SPEEDHACKS -DFRONTEND_SUPPORTS_RGB565 -DEXTERNAL_ZLIB -DLSB_FIRST
INCLUDES := -I. -Isrc/burn -Isrc/burn/snd -Isrc/burn/devices -Isrc/cpu -Isrc/cpu/c68k -Isrc/cpu/cz80 -Isrc/cpu/i8039 -Isrc/burn/drv/sega -Isrc/burn/drv/megadrive -Isrc/burner -Isrc/burner/libretro -Isrc/burner/libretro/libretro-common/include -Isrc/dep/libs -Isrc/intf -Isrc/intf/input -Isrc/intf/cd -Isrc/dep/generated
COMMON := $(wildcard src/burn/*.cpp) $(filter-out src/burner/un7z.cpp,$(wildcard src/burner/*.cpp)) $(wildcard src/burn/snd/*.cpp)
SEGA := src/burn/drv/sega/d_sys18.cpp src/burn/drv/sega/sys16_run.cpp src/burn/drv/sega/sys16_gfx.cpp src/burn/drv/sega/sys16_fd1094.cpp src/burn/drv/sega/fd1089.cpp src/burn/drv/sega/fd1094.cpp src/burn/drv/sega/mc8123.cpp src/burn/drv/sega/genesis_vid.cpp
DEVICES := $(wildcard src/burn/devices/*.cpp)
CPU := src/cpu/m68000_intf.cpp src/cpu/z80_intf.cpp src/cpu/i8039/i8039.cpp
PORT := src/burner/libretro/libretro.cpp src/burner/libretro/retro_common.cpp src/burner/libretro/retro_input.cpp native-frontend.cpp
C_SOURCES := $(wildcard src/burn/snd/*.c) src/cpu/c68k/c68k.c src/cpu/cz80/cz80.c src/burner/unzip.c src/burner/ioapi.c
CPP_SOURCES := $(COMMON) $(SEGA) $(DEVICES) $(CPU) $(PORT) magicbox-sega-compat.cpp src/burn/drv/sega/d_sys16a.cpp src/burn/drv/sega/d_sys16b.cpp src/burn/drv/sega/d_hangon.cpp src/burn/drv/sega/d_outrun.cpp src/burn/drv/sega/d_xbrd.cpp src/burn/drv/sega/d_ybrd.cpp
OBJECTS := $(C_SOURCES:.c=.o) $(CPP_SOURCES:.cpp=.o)
all: magicbox-game-sega
src/dep/generated/driverlist.h: src/burn/drv/sega/d_sys18.cpp
	mkdir -p src/dep/generated
	perl src/dep/scripts/gamelist.pl -o $@ -l sega-gamelist.txt $<
$(OBJECTS): src/dep/generated/driverlist.h
%.o: %.cpp
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(FLAGS) $(INCLUDES) -std=gnu++17 -fpermissive -pthread -c $< -o $@
%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(FLAGS) $(INCLUDES) -std=gnu99 -c $< -o $@
magicbox-game-sega: $(OBJECTS)
	$(CXX) $(CXXFLAGS) $(FLAGS) $(LDFLAGS) -flto=1 -no-pie -pthread $(OBJECTS) -ldl -lz -o $@

# Pinned compiler and CPU control flow; no profile collection in the image.
src/cpu/c68k/c68k.o src/cpu/cz80/cz80.o: FLAGS += -fno-lto -fprofile-use -Werror=missing-profile -Werror=coverage-mismatch
