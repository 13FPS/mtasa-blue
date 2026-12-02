/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Assemble the external audio chunks of a cooked DE SoundWave
 ****************************************************************************/
#pragma once
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace mta::game_de
{
    // tailOffset follows the last tagged property in the standalone .uexp.
    // The caller validates the assembled Ogg stream before publishing it.
    bool ReadCookedStreamedWaveDE(const std::filesystem::path& exportFile, std::uint64_t tailOffset, const std::vector<std::string>& names,
                                  std::unique_ptr<unsigned char[]>& payload, unsigned int& length);
}
