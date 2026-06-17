#include "publish.hpp"
#include "auth/tokenStore.hpp"
#include "auth/authConfig.hpp"
#include "manifest/readManifest.hpp"
#include "fs/paths.hpp"
#include "fs/archive.hpp"
#include "github/githubClient.hpp"
#include "diagnostics/errors.hpp"
#include <filesystem>
#include <iostream>
#include <sstream>
#include <chrono>

namespace yogi::cli {
namespace fs = std::filesystem;

void publishCommand(const std::string& root, diagnostics::Logger& logger) {
  logger.info("Reading manifest...");
  auto manifest = manifest::readManifest(fs::resolveProjectPaths(root).manifestPath);

  std::string configPath = auth::getAuthConfigPath();
  if (configPath.empty()) {
    throw diagnostics::tokenStoreReadFailed("", "could not determine config directory");
  }

  auth::FileTokenStore tokenStore(configPath);
  std::optional<auth::AuthToken> token = tokenStore.getToken();

  if (!token) {
    throw diagnostics::gitHubTokenInvalid("not logged in. run 'yogi login' first");
  }

  logger.info("Publishing " + manifest.name + "@" + manifest.version + " to GitHub as " + token->username + "/" + manifest.name);

  auto paths = fs::resolveProjectPaths(root);

  std::string tag = "v" + manifest.version;
  std::string tagMsg = "Release " + manifest.version;

  logger.info("Creating git tag " + tag + "...");
  {
    std::ostringstream cmd;
    cmd << "cd " << root << " && git tag -a " << tag << " -m " << tagMsg;
    int result = std::system(cmd.str().c_str());
    if (result != 0) {
      throw diagnostics::fileSystemError(root, "failed to create git tag: " + tag);
    }
  }

  logger.info("Pushing tag to GitHub...");
  {
    std::ostringstream cmd;
    cmd << "cd " << root << " && git push origin " << tag;
    int result = std::system(cmd.str().c_str());
    if (result != 0) {
      throw diagnostics::fileSystemError(root, "failed to push tag to GitHub: " + tag);
    }
  }

  logger.info("Ensuring repository exists on GitHub...");
  github::GitHubClient client;
  std::optional<github::GitHubRepository> repo;
  try {
    repo = client.getRepository(token->username, manifest.name, token->accessToken);
  } catch (const diagnostics::YogiError&) {
    throw;
  }

  if (!repo) {
    logger.info("Repository not found, creating " + token->username + "/" + manifest.name + "...");
    try {
      repo = client.createRepository(manifest.name, manifest.description, token->accessToken);
      logger.info("Repository created: " + repo->htmlUrl);
    } catch (const diagnostics::YogiError& e) {
      throw diagnostics::publishFailed("failed to create repository: " + e.what());
    }

    logger.info("Setting up remote and pushing source...");
    {
      std::ostringstream cmd;
      cmd << "cd " << root << " && git remote add origin https://github.com/" << token->username << "/" << manifest.name << ".git";
      int result = std::system(cmd.str().c_str());
      if (result != 0) {
        throw diagnostics::fileSystemError(root, "failed to add remote origin");
      }
    }
    {
      std::ostringstream cmd;
      cmd << "cd " << root << " && git push -u origin main";
      int result = std::system(cmd.str().c_str());
      if (result != 0) {
        throw diagnostics::fileSystemError(root, "failed to push source to GitHub");
      }
    }
  } else {
    logger.info("Repository exists: " + repo->htmlUrl);
  }

  logger.info("Creating release " + tag + "...");
  std::string releaseTitle = "Release " + manifest.version;
  std::string releaseBody = "Release " + manifest.version + "\n\n" + (manifest.description.value_or(""));

  github::GitHubRelease release;
  try {
    release = client.createRelease(token->username, manifest.name, tag, releaseTitle, releaseBody, token->accessToken);
  } catch (const diagnostics::YogiError& e) {
    if (e.code == diagnostics::ErrorCode::PublishFailed && std::string(e.what()).find("already_exists") != std::string::npos) {
      logger.warn("Release already exists, skipping creation");
      auto existingRelease = client.getReleaseByTag(token->username, manifest.name, tag, token->accessToken);
      if (existingRelease) {
        release = *existingRelease;
      } else {
        throw;
      }
    } else {
      throw;
    }
  }

  logger.info("Release created: " + release.htmlUrl);

  std::string archiveName = manifest.name + "-" + manifest.version + ".tar.gz";
  std::string archivePath = paths.cacheDir + "/" + archiveName;

  logger.info("Creating archive " + archiveName + "...");
  std::vector<std::string> excludePatterns = {
    "packages/",
    "dist/",
    ".git/",
    ".DS_Store",
    "*.tar.gz"
  };
  try {
    fs::createTarGz(root, archivePath, excludePatterns);
  } catch (const diagnostics::YogiError& e) {
    throw diagnostics::fileSystemError(root, "failed to create archive: " + e.what());
  }

  logger.info("Uploading archive as release asset...");
  try {
    client.uploadReleaseAsset(release.uploadUrl, archiveName, archivePath, token->accessToken);
  } catch (const diagnostics::YogiError& e) {
    throw diagnostics::publishFailed("failed to upload asset: " + e.what());
  }

  logger.info("Asset uploaded successfully!");

  std::error_code ec;
  fs::remove(archivePath, ec);

  logger.info("Published " + manifest.name + "@" + manifest.version + " to " + token->username + "/" + manifest.name);
  logger.info("Release URL: " + release.htmlUrl);
}

} // namespace yogi::cli