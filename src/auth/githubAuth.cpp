#include "githubAuth.hpp"
#include "diagnostics/errors.hpp"
#include "auth/tokenStore.hpp"
#include "auth/authConfig.hpp"
#include "github/githubClient.hpp"
#include <iostream>
#include <string>
#include <optional>
#include <chrono>
#include <sstream>
#include <iomanip>

namespace yogi::auth {

LoginResult GitHubAuth::login(yogi::diagnostics::Logger& logger) {
  openBrowser(GITHUB_PAT_URL);
  printTokenInstructions();

  std::string token;
  std::cout << "Enter your GitHub Personal Access Token: ";
  std::getline(std::cin, token);

  if (token.empty()) {
    return {false, std::nullopt, "Token cannot be empty"};
  }

  std::optional<yogi::github::GitHubUser> user;
  try {
    user = client_.getAuthenticatedUser(token);
  } catch (const yogi::diagnostics::YogiError& e) {
    if (e.code == yogi::diagnostics::ErrorCode::GitHubTokenInvalid ||
        e.code == yogi::diagnostics::ErrorCode::NetworkRequestFailed) {
      return {false, std::nullopt, "Invalid GitHub token. Please check your token and try again."};
    }
    return {false, std::nullopt, e.what()};
  } catch (const std::exception& e) {
    return {false, std::nullopt, "Failed to validate token: " + std::string(e.what())};
  }

  if (!user) {
    return {false, std::nullopt, "Failed to get user information"};
  }

  AuthToken authToken;
  authToken.provider = "github";
  authToken.accessToken = token;
  authToken.username = user->login;

  auto now = std::chrono::system_clock::now();
  auto nowTimeT = std::chrono::system_clock::to_time_t(now);
  std::stringstream ss;
  std::tm* gmt = std::gmtime(&nowTimeT);
  ss << std::put_time(gmt, "%Y-%m-%dT%H:%M:%SZ");
  authToken.createdAt = ss.str();

  std::string configPath = getAuthConfigPath();
  if (configPath.empty()) {
    return {false, std::nullopt, "Could not determine config directory"};
  }

  try {
    FileTokenStore tokenStore(configPath);
    tokenStore.setToken(authToken);
  } catch (const yogi::diagnostics::YogiError& e) {
    return {false, std::nullopt, std::string("Failed to save token: ") + e.what()};
  }

  return {true, authToken, ""};
}

void GitHubAuth::openBrowser(const std::string& url) {
#if defined(__APPLE__)
  std::string cmd = "open '" + url + "' >/dev/null 2>&1 &";
#elif defined(_WIN32)
  std::string cmd = "start \"\" \"" + url + "\" >nul 2>&1";
#else
  std::string cmd = "xdg-open '" + url + "' >/dev/null 2>&1 &";
#endif
  std::system(cmd.c_str());
}

void GitHubAuth::printTokenInstructions() {
  std::cout << "\nOpening GitHub login in your browser...\n";
  std::cout << "\nIf the browser did not open, visit:\n";
  std::cout << GITHUB_PAT_URL << "\n\n";
  std::cout << "Generate a Personal Access Token (PAT) with at least 'repo' scope.\n";
  std::cout << "Paste the token when prompted.\n\n";
}

} // namespace yogi::auth