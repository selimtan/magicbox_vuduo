/* Select the verified Mega Drive playback profile by cartridge hash. SPDX-License-Identifier: GPL-2.0-or-later */
#include "quickstart.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <unistd.h>

int main(int argc, char **argv) {
    int romArgument = 0;
    int coreArgument = 0;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string_view argument = argv[i];
        if (argument == "--rom") romArgument = i + 1;
        if (argument == "--core") coreArgument = i + 1;
    }

    std::error_code error;
    if (!romArgument || !coreArgument || !std::filesystem::is_regular_file(argv[romArgument], error)) {
        std::fputs("Oyun dosyası bulunamadı.\n", stderr);
        return 2;
    }
    const auto directory = std::filesystem::read_symlink("/proc/self/exe", error).parent_path();
    if (error || directory.empty()) {
        std::fputs("Mega Drive çalıştırıcısının yolu bulunamadı.\n", stderr);
        return 2;
    }

    const auto hash = MagicBoxStart::fileHash(argv[romArgument]);
    const bool useSkidmarks = hash == "78705e4d3c91c8dc078fb61a08bf37c9c8e2f7ee9e9b13ddfe8279e54e6e9c6b";
    const bool useOldTowersProfile = hash == "39cd650d9225785e9c93d3beb8ba95334eb16077ab930cbfe5f75d9999991576";
    const bool useFloorProfile =
        hash == "4f865447149219673e0c5630f37028461c6de05016d34fa17a67d8577da82259" ||
        hash == "b9113891fa93857965303915b8dd05539b5c249c4d854dc11415d241d83fed9b" ||
        hash == "193bc4064ce0daf27ea9e908ed246d87ec576cc294833badebb590b6ad8e8f6b" ||
        hash == "1d36e581171c29cae09457954589916d9e0cfeee193a049f358be428fc7c6421" ||
        hash == "cc4c9a0ce4a3e792eb22f24f6faf1857712ad59313860026d085459bb017b056" ||
        hash == "f185a304522cb3dddb7459c85d429d61ac15f11760fa057d3f8857b717164df7" ||
        hash == "b71858f50eb126d96fc702cc48c1f9f7ae1b2404a61a7e8960fe3fcb5b58fc63" ||
        hash == "fbb8a9b5d79b0402e58fcbb3a4b7921209f8edcf319b53222ad4942e764045bc" ||
        hash == "64efb1d013f5fcd8616dcc0b9d1cca245053b9b85988a8ae9112804211706cbe" ||
        hash == "1dfb0b32ee112eff3135163fa9595c088e1ad35358518f068088699c6b185b7a" ||
        hash == "565e6c4aa4ffea8b5fb96067b901efb554863d8d5ddd9c1f359cdeb2d34d9d24" ||
        hash == "ce761cd9a714f59ee535bdedfc5503e536d23f16011a91fc738abaee8a4c17af" ||
        hash == "30bb09be17b15c9b86683967459fe3b9162f4d77dafab466b39c1b86254ee58f";
    const bool useIndexedFloorProfile =
        hash == "6b0b00905ee519bf5ad04d6ab598190a7c9c140fffbffb8ae0ed54eca2d1cdf0" ||
        hash == "bd8be8b1f881db0c89fb95cc74ee8cfcef807239a05f19b5678adddea1915161";
    const bool usePeteProfile =
        hash == "6e21848dd36d9a5843c73875f0a3eb59a23981d3d31a17c824664dc963ed7fa8" ||
        hash == "533b0fbd59f720d4a8db17fe80887730d2a3d8e32751236dc2953958619b41b9";
    const bool useFrameLease = usePeteProfile ||
        hash == "473f66ab64bdcf4a3460c583cdc06c473d0a47a47f28091809225852cd9653b2";
    const char *profiledRunner = nullptr;
    if (useSkidmarks) profiledRunner = "magicbox-game-megadrive-lease-pcm22";
    else if (useFrameLease) profiledRunner = "magicbox-game-megadrive-lease";
    else if (useOldTowersProfile) profiledRunner = "magicbox-game-megadrive-paced";
    else if (useIndexedFloorProfile) profiledRunner = "magicbox-game-megadrive-floor-indexed";
    else if (useFloorProfile) profiledRunner = "magicbox-game-megadrive-floor";

    auto engine = directory / "magicbox-game-megadrive-default";
    const char *coreName = "megadrive-paced_libretro.so";
    if (useSkidmarks) coreName = "megadrive-skidmarks_libretro.so";
    else if (usePeteProfile) coreName = "megadrive-pete_libretro.so";
    else if (useFrameLease) coreName = "megadrive-frame-lease_libretro.so";
    auto profiledCore = (directory / coreName).string();
    std::vector<char *> arguments(argv, argv + argc);
    if (profiledRunner) {
        const auto candidate = directory / profiledRunner;
        if (access(candidate.c_str(), X_OK) == 0 && access(profiledCore.c_str(), R_OK) == 0) {
            engine = candidate;
            arguments[coreArgument] = profiledCore.data();
        }
    }
    arguments.push_back(nullptr);
    execv(engine.c_str(), arguments.data());
    std::perror("Mega Drive motoru başlatılamadı");
    return 1;
}
