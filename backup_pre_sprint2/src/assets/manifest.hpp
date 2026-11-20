// Provenance ledger (assets/manifest.csv). Status values: approved | demo-only | rejected.
// demo-only = usable in the user's private college demo, not cleared for public distribution.
#pragma once
#include <string>
#include <vector>

namespace wl::assets {

struct ManifestEntry {
    std::string id, type, creator, source, licence, status, localPath;
};

// Returns false and fills `err` when the file is malformed or any row has an unknown status / empty required field.
bool loadManifest(const std::string& path, std::vector<ManifestEntry>& out, std::string& err);
bool parseManifest(const std::string& text, std::vector<ManifestEntry>& out, std::string& err);
const ManifestEntry* findEntry(const std::vector<ManifestEntry>& m, const std::string& id);

}  // namespace wl::assets
