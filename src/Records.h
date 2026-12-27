#pragma once
// Records (2.0.3): the scripts attached to NPC base records, read from the plugin files. Plain C++ and zlib, no game
// calls: safe on any thread.

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Records
{
    struct Want
    {
        std::string origin;          // the plugin that first defines the base (its file name)
        std::uint32_t local = 0;     // its id without the load-order index (0xFFF for a light plugin's)
    };
    struct Scripts
    {
        bool known = false;              // the record was read
        std::vector<std::string> names;  // its scripts (none: no VMAD)
        std::string why;                 // why it is not known
    };
    // The NPC_ records' scripts in one plugin file (the winning one for each base), in a_wants' order.
    std::vector<Scripts> NpcScripts(const std::filesystem::path& file, const std::vector<Want>& wants);
}
