#include "publishPackage.hpp"
#include "createTarball.hpp"
#include "pushRepository.hpp"
#include "packageMetadata.hpp"
#include "manifest/readManifest.hpp"
#include "auth/tokenStore.hpp"
#include "auth/authConfig.hpp"
#include "github/githubClient.hpp"
#include "fs/paths.hpp"
#include "diagnostics/errors.hpp"
#include <algorithm>

namespace yogi::publish {

static github::GitHubRepository ensureRepository(github::GitHubClient& client,
                                                 const std::string& owner,
                                                 const std::string& repoName,
                                                 const std::optional<std::string>& description,
                                                 const std::string& accessToken) {
  auto existing = client.getRepository(owner, repoName, accessToken);
  if (existing) {
    if (existing->ownerLogin != owner) {
      throw diagnostics::repositoryNameTaken(repoName, existing->ownerLogin);
    }
    return *existing;
  }

  try {
    return client.createRepository(repoName, description, accessToken);
  } catch (const diagnostics::YogiError& e) {
    if (e.code == diagnostics::ErrorCode::PublishFailed) {
      throw diagnostics::repositoryNameTaken(repoName, owner);
    }
    throw;
  }
}

PublishResult publishPackage(const std::string& root, diagnostics::Logger& logger) {
  auto paths = fs::resolveProjectPaths(root);
  auto manifest = manifest::readManifest(paths.manifestPath);

  std::string configPath = auth::getAuthConfigPath();
  if (configPath.empty()) {
    throw diagnostics::tokenStoreReadFailed("", "could not determine config directory");
  }

  auth::FileTokenStore tokenStore(configPath);
  auto token = tokenStore.getToken();
  if (!token) {
    throw diagnostics::notAuthenticated();
  }

  std::string repoName = validateGitHubRepoName(manifest.name);
  std::string releaseTag = normalizeReleaseTag(manifest.version);
  std::string assetName = repoName + "-" + manifest.version + ".tar.gz";

  github::GitHubClient client;
  auto user = client.getAuthenticatedUser(token->accessToken);
  if (!user || user->login.empty()) {
    throw diagnostics::gitHubTokenInvalid("could not resolve authenticated GitHub user");
  }

  std::string owner = user->login;
  logger.info("Publishing " + manifest.name + "@" + manifest.version + " to GitHub as " + owner + "/" + repoName);

  auto existingRelease = client.getReleaseByTag(owner, repoName, releaseTag, token->accessToken);
  if (existingRelease) {
    throw diagnostics::publishFailed(
      "release " + releaseTag + " already exists at " + existingRelease->htmlUrl);
  }

  std::string tarPath = createProjectTarball(root, repoName, manifest.version);

  try {
    auto repository = ensureRepository(client, owner, repoName, manifest.description, token->accessToken);
    if (repository.name.empty()) {
      throw diagnostics::publishFailed("failed to resolve GitHub repository for " + repoName);
    }

    pushProjectToGitHub(root, owner, repoName, manifest.version, token->accessToken, logger);

    std::string releaseBody = "Yogi package release " + manifest.name + "@" + manifest.version;
    if (manifest.description && !manifest.description->empty()) {
      releaseBody += "\n\n" + *manifest.description;
    }

    auto release = client.createRelease(
      owner,
      repoName,
      releaseTag,
      manifest.version,
      releaseBody,
      token->accessToken);

    client.uploadReleaseAsset(release.uploadUrl, assetName, tarPath, token->accessToken);

    PackageMetadata metadata;
    metadata.name = manifest.name;
    metadata.version = manifest.version;
    metadata.description = manifest.description;
    metadata.owner = owner;
    metadata.repositoryUrl = repository.htmlUrl;
    metadata.releaseUrl = release.htmlUrl;
    metadata.publishedAt = currentTimestamp();

    auto localReadme = findLocalReadme(root);
    if (localReadme) {
      metadata.readme = localReadme;
    } else {
      metadata.readme = client.getReadme(owner, repoName, token->accessToken);
    }

    auto collaborators = client.getCollaborators(owner, repoName, token->accessToken);
    for (const auto& collaborator : collaborators) {
      metadata.collaborators.push_back(collaborator.login);
    }
    std::sort(metadata.collaborators.begin(), metadata.collaborators.end());
    metadata.collaborators.erase(
      std::unique(metadata.collaborators.begin(), metadata.collaborators.end()),
      metadata.collaborators.end());

    auto previous = loadPackageMetadata(manifest.name);
    if (previous) {
      metadata.releases = previous->releases;
    }

    PublishedRelease publishedRelease;
    publishedRelease.version = manifest.version;
    publishedRelease.tag = releaseTag;
    publishedRelease.assetName = assetName;
    publishedRelease.publishedAt = metadata.publishedAt;
    metadata.releases.push_back(publishedRelease);

    savePackageMetadata(metadata);

    PublishResult result;
    result.releaseUrl = release.htmlUrl;
    result.repositoryUrl = repository.htmlUrl;
    result.assetName = assetName;
    result.metadata = metadata;

    removeTarball(tarPath);
    return result;
  } catch (...) {
    removeTarball(tarPath);
    throw;
  }
}

} // namespace yogi::publish
