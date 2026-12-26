#include "TestInputReader.h"

#include <sstream>

#include "Logger.h"

// Key name to SDL scancode mapping
const std::unordered_map<std::string, SDL_Scancode> TestInputReader::keyMap = {
    {"W", SDL_SCANCODE_W},           {"A", SDL_SCANCODE_A},
    {"S", SDL_SCANCODE_S},           {"D", SDL_SCANCODE_D},
    {"Up", SDL_SCANCODE_UP},         {"Down", SDL_SCANCODE_DOWN},
    {"Left", SDL_SCANCODE_LEFT},     {"Right", SDL_SCANCODE_RIGHT},
    {"Space", SDL_SCANCODE_SPACE},   {"Enter", SDL_SCANCODE_RETURN},
    {"Escape", SDL_SCANCODE_ESCAPE}, {"E", SDL_SCANCODE_E},
    {"I", SDL_SCANCODE_I},           {"Tab", SDL_SCANCODE_TAB},
    {"F1", SDL_SCANCODE_F1},         {"Q", SDL_SCANCODE_Q},
    {"PageUp", SDL_SCANCODE_PAGEUP}, {"PageDown", SDL_SCANCODE_PAGEDOWN},
    {"F", SDL_SCANCODE_F},           {"R", SDL_SCANCODE_R},
    {"B", SDL_SCANCODE_B},           {"Shift", SDL_SCANCODE_LSHIFT},
    {"F5", SDL_SCANCODE_F5},         {"F6", SDL_SCANCODE_F6},
    {"F7", SDL_SCANCODE_F7},         {"F8", SDL_SCANCODE_F8},
    {"F9", SDL_SCANCODE_F9},         {"F10", SDL_SCANCODE_F10},
    {"F11", SDL_SCANCODE_F11},       {"F12", SDL_SCANCODE_F12},
    {"1", SDL_SCANCODE_1},           {"2", SDL_SCANCODE_2},
    {"3", SDL_SCANCODE_3},           {"4", SDL_SCANCODE_4},
    {"5", SDL_SCANCODE_5},           {"6", SDL_SCANCODE_6},
    {"7", SDL_SCANCODE_7},           {"8", SDL_SCANCODE_8},
    {"9", SDL_SCANCODE_9},           {"0", SDL_SCANCODE_0},
    {"Minus", SDL_SCANCODE_MINUS},   {"Equals", SDL_SCANCODE_EQUALS},
    {"F2", SDL_SCANCODE_F2},         {"U", SDL_SCANCODE_U},
    {"F3", SDL_SCANCODE_F3},         {"N", SDL_SCANCODE_N},
    {"Y", SDL_SCANCODE_Y},           {"C", SDL_SCANCODE_C},
    {"G", SDL_SCANCODE_G},           {"Backspace", SDL_SCANCODE_BACKSPACE},
    {"H", SDL_SCANCODE_H},           {"J", SDL_SCANCODE_J},
    {"K", SDL_SCANCODE_K},           {"L", SDL_SCANCODE_L},
    {"M", SDL_SCANCODE_M},           {"O", SDL_SCANCODE_O},
    {"P", SDL_SCANCODE_P},           {"T", SDL_SCANCODE_T},
    {"V", SDL_SCANCODE_V},           {"X", SDL_SCANCODE_X},
    {"Z", SDL_SCANCODE_Z},           {"Slash", SDL_SCANCODE_SLASH},
};

TestInputReader::TestInputReader(const std::string& commandFilePath)
    : filePath(commandFilePath) {
  Logger::info("TestInputReader initialized with file: " + filePath);
}

void TestInputReader::reopenFile() {
  if (file.is_open()) {
    file.close();
  }
  file.open(filePath);
  if (!file.is_open()) {
    // The file is reopened every frame (live editing), so a run without a
    // script would log this ~60 times a second: say it once, and again
    // only after the file has come and gone.
    if (!reportedMissing) {
      Logger::info("No test input file (" + filePath +
                   "): no scripted input until one appears");
      reportedMissing = true;
    }
    return;
  }
  reportedMissing = false;
  // Don't reset lineNumber - we need to continue from where we left off
}

std::optional<TestInputReader::Command> TestInputReader::readNextCommand() {
  // If we're waiting, don't read new commands
  if (waitFramesRemaining > 0) {
    return std::nullopt;
  }

  // Reopen file to get latest commands (allows live editing)
  reopenFile();

  // Skip to current line
  std::string line;
  int currentLine = 0;
  while (currentLine < lineNumber && std::getline(file, line)) {
    currentLine++;
  }

  // Read next line
  while (std::getline(file, line)) {
    lineNumber++;

    // Skip empty lines and comments
    if (line.empty() || line[0] == '#') {
      continue;
    }

    auto command = parseLine(line);
    if (command) {
      // If it's a WAIT command, set wait counter
      if (command->type == CommandType::WAIT) {
        waitFramesRemaining = command->intArg;
        Logger::info("TestInput: Waiting " + std::to_string(command->intArg) +
                     " frames");
      }
      return command;
    }
  }

  return std::nullopt;
}

void TestInputReader::tick() {
  if (waitFramesRemaining > 0) {
    waitFramesRemaining--;
  }
}

std::optional<TestInputReader::Command> TestInputReader::parseLine(
    const std::string& line) {
  std::istringstream iss(line);
  std::string commandStr;
  iss >> commandStr;

  Command cmd;

  if (commandStr == "WAIT") {
    cmd.type = CommandType::WAIT;
    iss >> cmd.intArg;
    if (cmd.intArg <= 0) {
      Logger::error("TestInput: Invalid WAIT value on line " +
                    std::to_string(lineNumber));
      return std::nullopt;
    }
    return cmd;
  } else if (commandStr == "KEY_DOWN") {
    cmd.type = CommandType::KEY_DOWN;
    iss >> cmd.stringArg;
    if (cmd.stringArg.empty()) {
      Logger::error("TestInput: Missing key name for KEY_DOWN on line " +
                    std::to_string(lineNumber));
      return std::nullopt;
    }
    Logger::info("TestInput: KEY_DOWN " + cmd.stringArg);
    return cmd;
  } else if (commandStr == "KEY_UP") {
    cmd.type = CommandType::KEY_UP;
    iss >> cmd.stringArg;
    if (cmd.stringArg.empty()) {
      Logger::error("TestInput: Missing key name for KEY_UP on line " +
                    std::to_string(lineNumber));
      return std::nullopt;
    }
    Logger::info("TestInput: KEY_UP " + cmd.stringArg);
    return cmd;
  } else if (commandStr == "SCREENSHOT") {
    cmd.type = CommandType::SCREENSHOT;
    iss >> cmd.stringArg;
    if (cmd.stringArg.empty()) {
      cmd.stringArg = "screenshot";
    }
    Logger::info("TestInput: SCREENSHOT " + cmd.stringArg);
    return cmd;
  } else if (commandStr == "TEXT") {
    // Everything after "TEXT ": a field's text may hold any character but a
    // line break.
    cmd.type = CommandType::TEXT;
    std::getline(iss >> std::ws, cmd.stringArg);
    Logger::info("TestInput: TEXT " + cmd.stringArg);
    return cmd;
  } else if (commandStr == "MOUSE_MOVE") {
    cmd.type = CommandType::MOUSE_MOVE;
    iss >> cmd.intArg >> cmd.intArg2;
    if (iss.fail()) {
      Logger::error("TestInput: Invalid MOUSE_MOVE coordinates on line " +
                    std::to_string(lineNumber));
      return std::nullopt;
    }
    Logger::info("TestInput: MOUSE_MOVE " + std::to_string(cmd.intArg) + " " +
                 std::to_string(cmd.intArg2));
    return cmd;
  } else if (commandStr == "MOUSE_CLICK") {
    cmd.type = CommandType::MOUSE_CLICK;
    iss >> cmd.stringArg;
    if (cmd.stringArg.empty()) {
      cmd.stringArg = "left";  // Default to left click
    }
    Logger::info("TestInput: MOUSE_CLICK " + cmd.stringArg);
    return cmd;
  } else if (commandStr == "MOUSE_DOWN" || commandStr == "MOUSE_UP") {
    cmd.type = commandStr == "MOUSE_DOWN" ? CommandType::MOUSE_DOWN
                                          : CommandType::MOUSE_UP;
    iss >> cmd.stringArg;
    if (cmd.stringArg.empty()) {
      cmd.stringArg = "left";
    }
    return cmd;
  }

  Logger::error("TestInput: Unknown command '" + commandStr + "' on line " +
                std::to_string(lineNumber));
  return std::nullopt;
}

SDL_Scancode TestInputReader::stringToScancode(const std::string& keyName) {
  auto it = keyMap.find(keyName);
  if (it != keyMap.end()) {
    return it->second;
  }
  Logger::error("TestInput: Unknown key name '" + keyName + "'");
  return SDL_SCANCODE_UNKNOWN;
}
