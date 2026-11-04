#include "Compression.h"
#include <compressapi.h>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <type_traits>

namespace glass {
namespace {

// GDB1 stores XPRESS Huffman buffer-mode data with its original size and SHA-256.
struct Header {
    uint32_t magic = 0x31424447;
    uint32_t originalSize = 0;
    uint32_t packedSize = 0;
    FileDigest digest{};
};
static_assert(sizeof(Header) == 44);

HRESULT ReadHeader(std::span<const BYTE> packed, Header& header) {
    if (packed.size() < sizeof(Header))
        return HRESULT_FROM_WIN32(ERROR_BAD_FORMAT);
    std::memcpy(&header, packed.data(), sizeof(header));
    if (header.magic != Header{}.magic || !header.originalSize || header.originalSize > MaxUnpackedSize ||
        !header.packedSize || header.packedSize > MaxUnpackedSize * 2 ||
        header.packedSize != packed.size() - sizeof(Header))
        return HRESULT_FROM_WIN32(ERROR_BAD_FORMAT);
    return S_OK;
}

}

HRESULT PackData(std::span<const BYTE> bytes, std::vector<BYTE>& packed) {
    packed.clear();
    if (bytes.empty() || bytes.size() > MaxUnpackedSize)
        return E_INVALIDARG;
    COMPRESSOR_HANDLE handle = nullptr;
    if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &handle))
        return HRESULT_FROM_WIN32(GetLastError());
    std::unique_ptr<std::remove_pointer_t<COMPRESSOR_HANDLE>, decltype(&CloseCompressor)> compressor(
        handle, CloseCompressor);
    SIZE_T size = 0;
    if (Compress(handle, const_cast<BYTE*>(bytes.data()), bytes.size(), nullptr, 0, &size))
        return E_UNEXPECTED;
    DWORD error = GetLastError();
    if (error != ERROR_INSUFFICIENT_BUFFER)
        return HRESULT_FROM_WIN32(error);
    if (!size || size > MaxUnpackedSize * 2)
        return HRESULT_FROM_WIN32(ERROR_BAD_LENGTH);
    try {
        std::vector<BYTE> output(sizeof(Header) + size);
        if (!Compress(handle, const_cast<BYTE*>(bytes.data()), bytes.size(), output.data() + sizeof(Header),
                      size, &size))
            return HRESULT_FROM_WIN32(GetLastError());
        Header header;
        header.originalSize = static_cast<uint32_t>(bytes.size());
        header.packedSize = static_cast<uint32_t>(size);
        HRESULT hr = HashBytes(bytes, header.digest);
        if (FAILED(hr))
            return hr;
        std::memcpy(output.data(), &header, sizeof(header));
        output.resize(sizeof(Header) + size);
        packed = std::move(output);
        return S_OK;
    } catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}

HRESULT UnpackData(std::span<const BYTE> packed, std::vector<BYTE>& bytes) {
    bytes.clear();
    Header header;
    HRESULT hr = ReadHeader(packed, header);
    if (FAILED(hr))
        return hr;
    DECOMPRESSOR_HANDLE handle = nullptr;
    if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF, nullptr, &handle))
        return HRESULT_FROM_WIN32(GetLastError());
    std::unique_ptr<std::remove_pointer_t<DECOMPRESSOR_HANDLE>, decltype(&CloseDecompressor)> decompressor(
        handle, CloseDecompressor);
    auto* payload = const_cast<BYTE*>(packed.data() + sizeof(Header));
    SIZE_T size = 0;
    if (Decompress(handle, payload, header.packedSize, nullptr, 0, &size))
        return HRESULT_FROM_WIN32(ERROR_BAD_FORMAT);
    DWORD error = GetLastError();
    if (error != ERROR_INSUFFICIENT_BUFFER)
        return HRESULT_FROM_WIN32(error);
    if (size != header.originalSize)
        return HRESULT_FROM_WIN32(ERROR_BAD_FORMAT);
    try {
        std::vector<BYTE> output(size);
        if (!Decompress(handle, payload, header.packedSize, output.data(), output.size(), &size))
            return HRESULT_FROM_WIN32(GetLastError());
        FileDigest digest{};
        hr = HashBytes(output, digest);
        if (FAILED(hr))
            return hr;
        if (size != header.originalSize || digest != header.digest)
            return HRESULT_FROM_WIN32(ERROR_FILE_CORRUPT);
        bytes = std::move(output);
        return S_OK;
    } catch (const std::bad_alloc&) {
        return E_OUTOFMEMORY;
    }
}

HRESULT PackedDataDigest(std::span<const BYTE> packed, FileDigest& digest) {
    digest = {};
    Header header;
    HRESULT hr = ReadHeader(packed, header);
    if (SUCCEEDED(hr))
        digest = header.digest;
    return hr;
}

}
