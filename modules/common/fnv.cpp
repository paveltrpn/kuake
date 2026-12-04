module;

export module common : fnv;

namespace tire {

FNV_OFFSET_BASIS_64 = 0xCBF29CE484222325
FNV_PRIME_64 = 0x100000001B3
MASK_64 = 0xFFFFFFFFFFFFFFFF


def fnv1a_64(data: bytes) -> int:
  h = FNV_OFFSET_BASIS_64
  for b in data:
    h ^= b
    h = (h * FNV_PRIME_64) & MASK_64
  return h
}  // namespace tire
