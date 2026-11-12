
module;

#include <string>
#include <cstdint>

export module pak : structs;

namespace tire {

inline constexpr size_t pakMagicSize{ 4 };
inline constexpr size_t pakEntryNameSize{ 56 };
inline constexpr size_t pakEntrySize{ 64 };
inline constexpr const char* pakMagic{ "PACK" };

struct PakHeaderRaw {
    char _id[pakMagicSize]{};
    std::int32_t _offset{};
    std::int32_t _size{};
};

struct PakEntryRaw {
    char _name[pakEntryNameSize]{};
    std::int32_t _offset{};
    std::int32_t _size{};
};

export struct PakEntry {
    std::string _name{};
    std::uint32_t _offset{};
    std::uint32_t _size{};
};

}  // namespace tire
