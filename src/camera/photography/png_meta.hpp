// PNG metadata. Photographs carry their capture settings as standard `tEXt` chunks, readable by any PNG tool
// (ExifTool, ImageMagick `identify -verbose`, Python PIL `Image.text`, browsers' file inspectors). Pure logic: no GL, no stb.
// Keywords are 1-79 Latin-1 characters; values here are plain ASCII.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace wl::photo {

using TextEntries = std::vector<std::pair<std::string, std::string>>;

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc = 0);   // the PNG / zlib CRC-32

// Returns a copy of `png` with one tEXt chunk per entry inserted right after IHDR. Entries whose keyword is empty or longer
// than 79 characters, or that contain a NUL, are skipped. Returns an empty vector if `png` is not a PNG.
std::vector<uint8_t> insertTextChunks(const std::vector<uint8_t>& png, const TextEntries& entries);

struct PngInfo {
    bool valid = false;        // signature, chunk framing and every chunk's CRC check out, IHDR first, IEND last
    int width = 0, height = 0, bitDepth = 0, colourType = 0;
    TextEntries text;          // the tEXt chunks, in file order
};
PngInfo inspectPng(const std::vector<uint8_t>& png);

// Text value for a key, or "" if absent.
std::string findText(const PngInfo& info, const std::string& key);

}  // namespace wl::photo
