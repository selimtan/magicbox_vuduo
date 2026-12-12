/* SPDX-License-Identifier: GPL-3.0-only */
#include "romset.h"
#include <algorithm>
#include <fstream>
#include <iostream>

namespace {
void write(const std::string &path, const std::vector<uint8_t> &data, size_t maximum) {
    std::ofstream output(path, std::ios::binary);
    output.exceptions(std::ios::badbit | std::ios::failbit);
    output.write(reinterpret_cast<const char *>(data.data()), std::min(maximum, data.size()));
}
}

int main(int argc, char **argv) {
    if (argc != 3) return 2;
    try {
        cps2recomp::RomSet roms;
        std::string error;
        if (!LoadRomSet(argv[1], MagicBoxRecompile::romList(), roms, error))
            throw std::runtime_error(error);
        const std::string output = argv[2];
        write(output, roms.opcodes, roms.opcodes.size());
        write(output + ".data", roms.program, roms.program.size());
        write(output + ".z80", roms.soundProgram, 0x8000);
        if (!roms.soundOpcodes.empty())
            write(output + ".z80ops", roms.soundOpcodes, roms.soundOpcodes.size());
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
