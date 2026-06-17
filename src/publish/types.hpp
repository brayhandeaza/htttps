#pragma once

#include <string>
#include <vector>
#include <optional>

namespace yogi::publish {

struct PublishedRelease {
  std::string version;
  std::string tag;
  std::string assetName;
  std::string publishedAt;
};

struct PackageMetadata {
  std::string name;
  std::string version;
  std::optional<std::string> description;
  std::string owner;
  std::string repositoryUrl;
  std::optional<std::string> releaseUrl;
  std::optional<std::string> readme;
  std::vector<std::string> collaborators;
  std::string publishedAt;
  std::vector<PublishedRelease> releases;
};

struct PublishResult {
  std::string releaseUrl;
  std::string repositoryUrl;
  std::string assetName;
  PackageMetadata metadata;
};

} // namespace yogi::publish
