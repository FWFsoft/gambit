#include "SoloLaunch.h"

#include <cstring>
#include <string>
#include <vector>

#include "AdminMode.h"
#include "HomeScreen.h"
#include "Logger.h"
#include "LobbyScreen.h"
#include "transport/PasswordAuth.h"

#ifdef _WIN32
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <spawn.h>
extern char** environ;
#endif

namespace {

// `password`: handed to the new client in its environment as
// GAMBIT_JOIN_PASSWORD (PasswordAuth::takeJoinPassword reads and removes it).
// Never in the arguments: a process list shows those.
bool startClientWith(const std::vector<std::string>& given,
                     const std::string& what,
                     const std::string& password = std::string()) {
  // Admin mode set with --admin (not in settings.ini) follows the relaunch.
  std::vector<std::string> arguments = given;
  if (AdminMode::enabled()) arguments.push_back("--admin");
#ifdef _WIN32
  // This executable's own path; the working directory is inherited, so
  // assets load the same way.
  std::wstring exe(32768, L'\0');
  const DWORD n = GetModuleFileNameW(nullptr, exe.data(),
                                     static_cast<DWORD>(exe.size()));
  if (n == 0 || n >= exe.size()) {
    Logger::error(what + ": could not find this program's path");
    return false;
  }
  exe.resize(n);
  std::string utf8Exe(static_cast<size_t>(
      WideCharToMultiByte(CP_UTF8, 0, exe.c_str(), -1, nullptr, 0, nullptr,
                          nullptr)),
                      '\0');
  WideCharToMultiByte(CP_UTF8, 0, exe.c_str(), -1, utf8Exe.data(),
                      static_cast<int>(utf8Exe.size()), nullptr, nullptr);
  utf8Exe.resize(utf8Exe.empty() ? 0 : utf8Exe.size() - 1);  // the NUL
  const std::string line = HomeScreen::windowsCommandLine(
      utf8Exe, arguments);
  std::wstring wline(static_cast<size_t>(MultiByteToWideChar(
                         CP_UTF8, 0, line.c_str(), -1, nullptr, 0)),
                     L'\0');
  MultiByteToWideChar(CP_UTF8, 0, line.c_str(), -1, wline.data(),
                      static_cast<int>(wline.size()));
  // The child inherits our environment: the password is in it only for the
  // moment CreateProcessW takes its copy.
  if (!password.empty()) {
    std::wstring wpw(static_cast<size_t>(MultiByteToWideChar(
                         CP_UTF8, 0, password.c_str(), -1, nullptr, 0)),
                     L'\0');
    MultiByteToWideChar(CP_UTF8, 0, password.c_str(), -1, wpw.data(),
                        static_cast<int>(wpw.size()));
    SetEnvironmentVariableW(L"GAMBIT_JOIN_PASSWORD", wpw.c_str());
    SecureZeroMemory(wpw.data(), wpw.size() * sizeof(wchar_t));
  }
  // CreateProcessW may write to the command line: a mutable buffer.
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  const BOOL created = CreateProcessW(exe.c_str(), wline.data(), nullptr,
                                      nullptr, FALSE, 0, nullptr, nullptr,
                                      &si, &pi);
  if (!password.empty()) {
    SetEnvironmentVariableW(L"GAMBIT_JOIN_PASSWORD", nullptr);
  }
  if (!created) {
    Logger::error(what + ": CreateProcessW failed, error " +
                  std::to_string(GetLastError()));
    return false;
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  Logger::info(what + ": started a new client");
  return true;
#else
  if (HomeScreen::selfPath.empty()) return false;
  std::vector<std::string> args = {HomeScreen::selfPath};
  for (const std::string& a : arguments) args.push_back(a);
  std::vector<char*> argv;
  for (std::string& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  // Our environment, with the password added for the new client only.
  std::vector<std::string> envStrings;
  std::vector<char*> envp;
  if (!password.empty()) {
    for (char** e = environ; e && *e; ++e) {
      if (std::strncmp(*e, "GAMBIT_JOIN_PASSWORD=", 21) != 0) {
        envStrings.push_back(*e);
      }
    }
    envStrings.push_back("GAMBIT_JOIN_PASSWORD=" + password);
    for (std::string& e : envStrings) envp.push_back(e.data());
    envp.push_back(nullptr);
  }
  pid_t pid = 0;
  const int rc = posix_spawn(&pid, argv[0], nullptr, nullptr, argv.data(),
                             password.empty() ? environ : envp.data());
  for (std::string& e : envStrings) PasswordAuth::wipe(e.data(), e.size());
  if (rc != 0) {
    Logger::error(what + ": could not start " + HomeScreen::selfPath);
    return false;
  }
  Logger::info(what + ": started a new client");
  return true;
#endif
}

}  // namespace

bool startSoloClient() {
  return startClientWith(HomeScreen::soloArguments(), "Solo with AI");
}

bool startTrainingClient() {
  return startClientWith(LobbyScreen::trainingArguments(), "Training");
}

bool startTutorialClient() {
  return startClientWith(LobbyScreen::tutorialArguments(), "Hero tutorial");
}

bool startDirectClient(const std::string& address,
                       const std::string& password) {
  return startClientWith(LobbyScreen::directArguments(address), "Direct",
                         password);
}
