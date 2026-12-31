#include "camera/photography/png_meta.hpp"

#include <cstring>

namespace wl::photo {

namespace {
const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};

struct CrcTable {
    uint32_t t[256];
    CrcTable() {
        for (uint32_t n = 0; n < 256; n++) {
            uint32_t c = n;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
    }
};

uint32_t be32(const uint8_t* p) { return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3]; }
void putBe32(std::vector<uint8_t>& v, uint32_t x) { v.push_back(uint8_t(x >> 24)); v.push_back(uint8_t(x >> 16)); v.push_back(uint8_t(x >> 8)); v.push_back(uint8_t(x)); }
}  // namespace

uint32_t crc32(const uint8_t* data, size_t n, uint32_t crc) {
    static const CrcTable table;
    uint32_t c = crc ^ 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++) c = table.t[(c ^ data[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

std::vector<uint8_t> insertTextChunks(const std::vector<uint8_t>& png, const TextEntries& entries) {
    // signature (8) + IHDR chunk (4 length + 4 type + 13 data + 4 crc = 25)
    if (png.size() < 33 || std::memcmp(png.data(), kSig, 8) != 0 || std::memcmp(png.data() + 12, "IHDR", 4) != 0) return {};
    std::vector<uint8_t> out(png.begin(), png.begin() + 33);
    for (auto& e : entries) {
        const std::string& k = e.first;
        if (k.empty() || k.size() > 79 || k.find('\0') != std::string::npos || e.second.find('\0') != std::string::npos) continue;
        std::vector<uint8_t> body;   // "tEXt" + keyword + NUL + text
        body.insert(body.end(), {'t', 'E', 'X', 't'});
        body.insert(body.end(), k.begin(), k.end());
        body.push_back(0);
        body.insert(body.end(), e.second.begin(), e.second.end());
        putBe32(out, uint32_t(body.size() - 4));
        out.insert(out.end(), body.begin(), body.end());
        putBe32(out, crc32(body.data(), body.size()));
    }
    out.insert(out.end(), png.begin() + 33, png.end());
    return out;
}

PngInfo inspectPng(const std::vector<uint8_t>& png) {
    PngInfo info;
    if (png.size() < 8 + 12 || std::memcmp(png.data(), kSig, 8) != 0) return info;
    size_t p = 8;
    bool first = true, sawEnd = false;
    while (p + 12 <= png.size()) {
        uint32_t len = be32(&png[p]);
        if (p + 12 + size_t(len) > png.size()) return info;
        const uint8_t* type = &png[p + 4];
        const uint8_t* data = &png[p + 8];
        if (crc32(type, size_t(len) + 4) != be32(data + len)) return info;
        if (first) {
            if (std::memcmp(type, "IHDR", 4) != 0 || len != 13) return info;
            info.width = int(be32(data));
            info.height = int(be32(data + 4));
            info.bitDepth = data[8];
            info.colourType = data[9];
            first = false;
        } else if (std::memcmp(type, "tEXt", 4) == 0) {
            size_t nul = 0;
            while (nul < len && data[nul] != 0) nul++;
            if (nul < len) info.text.emplace_back(std::string(reinterpret_cast<const char*>(data), nul), std::string(reinterpret_cast<const char*>(data) + nul + 1, len - nul - 1));
        }
        p += 12 + size_t(len);
        if (std::memcmp(type, "IEND", 4) == 0) { sawEnd = true; break; }
    }
    info.valid = !first && sawEnd && p == png.size();
    return info;
}

std::string findText(const PngInfo& info, const std::string& key) {
    for (auto& e : info.text) if (e.first == key) return e.second;
    return "";
}

}  // namespace wl::photo
