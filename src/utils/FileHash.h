#pragma once
#include <array>
#include <filesystem>
#include <span>
#include <windows.h>

namespace glass {

using FileDigest = std::array<BYTE, 32>;
HRESULT HashOpenFile(HANDLE file, FileDigest& digest);
HRESULT HashBytes(std::span<const BYTE> bytes, FileDigest& digest);
HRESULT HashFile(const std::filesystem::path& path, FileDigest& digest);
std::wstring DigestText(const FileDigest& digest);

}
