#include "publish.hpp"
#include "publish/publishPackage.hpp"

namespace yogi::cli {

void publishCommand(const std::string& root, diagnostics::Logger& logger) {
  auto result = publish::publishPackage(root, logger);

  logger.info("Published " + result.metadata.name + "@" + result.metadata.version);
  logger.info("Repository: " + result.repositoryUrl);
  logger.info("Release: " + result.releaseUrl);
  logger.info("Asset: " + result.assetName);

  if (result.metadata.readme) {
    logger.info("Captured README (" + std::to_string(result.metadata.readme->size()) + " bytes)");
  }
  if (!result.metadata.collaborators.empty()) {
    logger.info("Captured " + std::to_string(result.metadata.collaborators.size()) + " collaborator(s)");
  }
  logger.info("Saved package metadata to local registry index");
}

} // namespace yogi::cli
