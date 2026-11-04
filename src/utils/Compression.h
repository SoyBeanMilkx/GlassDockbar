#pragma once
#include "FileHash.h"
#include <vector>

namespace glass {

inline constexpr size_t MaxUnpackedSize = 64 * 1024 * 1024;

HRESULT PackData(std::span<const BYTE> bytes, std::vector<BYTE>& packed);
HRESULT UnpackData(std::span<const BYTE> packed, std::vector<BYTE>& bytes);
// Reads the original content hash without allocating or decompressing the payload.
HRESULT PackedDataDigest(std::span<const BYTE> packed, FileDigest& digest);

}
