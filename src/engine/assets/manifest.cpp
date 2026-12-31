#include "engine/assets/manifest.hpp"

#include <fstream>
#include <sstream>

namespace wl::assets {

static std::vector<std::string> splitCsv(const std::string& line) {
    std::vector<std::string> f;
    std::string cur;
    bool q = false;
    for (char c : line) {
        if (c == '"') q = !q;
        else if (c == ',' && !q) { f.push_back(cur); cur.clear(); }
        else if (c != '\r') cur.push_back(c);
    }
    f.push_back(cur);
    return f;
}

bool parseManifest(const std::string& text, std::vector<ManifestEntry>& out, std::string& err) {
    std::istringstream in(text);
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        n++;
        if (n == 1 || line.empty() || line[0] == '#') continue;
        auto f = splitCsv(line);
        if (f.size() != 7) { err = "line " + std::to_string(n) + ": expected 7 fields"; return false; }
        ManifestEntry e{f[0], f[1], f[2], f[3], f[4], f[5], f[6]};
        if (e.id.empty() || e.licence.empty() || e.source.empty()) { err = "line " + std::to_string(n) + ": empty id/licence/source"; return false; }
        if (e.status != "approved" && e.status != "demo-only" && e.status != "rejected") { err = "line " + std::to_string(n) + ": unknown status " + e.status; return false; }
        out.push_back(e);
    }
    if (out.empty()) { err = "manifest is empty"; return false; }
    return true;
}

bool loadManifest(const std::string& path, std::vector<ManifestEntry>& out, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "cannot open " + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    return parseManifest(ss.str(), out, err);
}

const ManifestEntry* findEntry(const std::vector<ManifestEntry>& m, const std::string& id) {
    for (auto& e : m) if (e.id == id) return &e;
    return nullptr;
}

}  // namespace wl::assets
