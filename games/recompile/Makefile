# SPDX-License-Identifier: GPL-3.0-only
UPSTREAM ?= ../upstream
GAMES ?= ..
ENIGMA ?= ../../enigma2
GAME ?= sf2
GEN = $(UPSTREAM)/work/$(GAME)/gen
OUT ?= build/$(GAME)
TARGET = $(OUT)/magicbox-game-recompile-$(GAME)
LAUNCHER = $(OUT)/launch

MACHINE = video/video.cpp video/native.cpp video/native_render.cpp \
          sound/z80.cpp sound/qsound.cpp sound/driver.cpp sound/okim6295.cpp third_party/ymfm_opm.cpp \
          machine/m68k.cpp machine/machine.cpp machine/cps1_sound.cpp machine/sound_board.cpp \
          machine/soundtrack.cpp machine/eeprom.cpp machine/romset.cpp machine/cps2crypt.cpp machine/kabuki.cpp \
          runtime/recomp.cpp runtime/recomp_z80.cpp
NATIVE = $(wildcard $(GEN)/native_*.cpp) $(wildcard $(GEN)/z80_*.cpp)
OBJECTS = $(addprefix $(OUT)/,$(MACHINE:.cpp=.o)) \
          $(patsubst $(GEN)/%.cpp,$(OUT)/generated/%.o,$(NATIVE)) \
          $(OUT)/arcade.o $(OUT)/frontend.o
CPPFLAGS += -I$(UPSTREAM) -I$(UPSTREAM)/runtime -I$(UPSTREAM)/recomp-common/include \
            -I$(GEN) -I$(GAMES) -I$(ENIGMA)/lib/magicbox
CXXFLAGS += -std=gnu++20 -O2 -DNDEBUG -ffunction-sections -fdata-sections -pthread -MMD -MP
ifeq ($(GAME),gigawing)
CPPFLAGS += -DMAGICBOX_GIGAWING
endif

.PHONY: all
all: $(TARGET) $(LAUNCHER)

$(OUT)/machine/m68k.o $(OUT)/sound/z80.o: CPPFLAGS += -DMAGICBOX_REQUIRE_RECOMPILED_CPU

$(LAUNCHER): launch.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) $< -lz -o $@

$(TARGET): $(OBJECTS)
	$(CXX) $(LDFLAGS) -Wl,--gc-sections -pthread $^ -ldl -lz -o $@

$(OUT)/generated/%.o: $(GEN)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/%.o: $(UPSTREAM)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/arcade.o: arcade.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(OUT)/frontend.o: $(GAMES)/cores/atari-frontend.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

-include $(OBJECTS:.o=.d)
