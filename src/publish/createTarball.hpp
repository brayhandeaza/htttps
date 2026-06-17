#pragma once

#include <string>

namespace yogi::publish {

std::string createProjectTarball(const std::string& root, const std::string& packageName, const std::string& version);
void removeTarball(const std::string& tarPath);

} // namespace yogi::publish
