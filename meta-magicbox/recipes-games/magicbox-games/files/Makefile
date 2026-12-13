CXX ?= g++
GAME_PROTOCOL ?= ../enigma2/lib/magicbox/gameprotocol.h
CPPFLAGS += -I. -I../enigma2/lib/magicbox
CXXFLAGS += -std=gnu++17 -O2 -Wall -Wextra -Werror -pthread
LDLIBS += -ldl -pthread
all: magicbox-game
magicbox-game: frontend.cpp indexed.h core-video.h libretro.h $(GAME_PROTOCOL)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) frontend.cpp $(LDLIBS) -o $@
clean:
	rm -f magicbox-game
.PHONY: all clean
