#pragma once

#include "BundleResources.h"
#include "utils/FileHash.h"
#include <restartmanager.h>
#include <vector>

namespace glass {
using ModuleDigests = std::array<FileDigest, std::size(BundledModules)>;
HRESULT FindOutdatedModuleHosts(const ModuleDigests& expected, std::vector<RM_UNIQUE_PROCESS>& hosts);
}
