
module;

#include <string>
#include <cstdint>

export module pak : structs;

namespace tire {

constexpr auto d_pakMagicSize = size_t{ 4 };
constexpr auto d_pakEntryNameSize = size_t{ 56 };
constexpr auto d_pakEntrySize = size_t{ 64 };
inline constexpr const char* pakMagic{ "PACK" };

struct PakHeaderRaw {
    char _id[d_pakMagicSize]{};
    std::int32_t _offset{};
    std::int32_t _size{};
};

struct PakEntryRaw {
    char _name[d_pakEntryNameSize]{};
    std::int32_t _offset{};
    std::int32_t _size{};
};

export struct PakEntry {
    std::string _name{};
    std::uint32_t _offset{};
    std::uint32_t _size{};
};

}  // namespace tire
