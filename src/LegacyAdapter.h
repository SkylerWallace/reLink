#pragma once
#include "LegacyDiscovery.h"

namespace settings::mcm::legacy {
// A compatibility rule establishes an ABI, never player consent.
struct Adapter {
    fs::path binary;
    Rule rule;
};

std::vector<Adapter> Adapters(const fs::path& bin, const Vortex* receipts = nullptr,
                              std::vector<Finding>* findings = nullptr,
                              AdapterScan mode = AdapterScan::Standard);
bool HasCompilerEntry(const fs::path& file);
bool HasAsiEntry(const fs::path& file);
bool IsProxy(const std::wstring& name);
}
