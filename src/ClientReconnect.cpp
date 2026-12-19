#include "ClientReconnect.h"

#include "Logger.h"

ClientReconnect::ClientReconnect(NetworkClient& client, Settings settings,
                                 uint64_t token,
                                 std::function<void(uint64_t)> saveToken)
    : client_(client),
      settings_(std::move(settings)),
      token_(token),
      saveToken_(std::move(saveToken)) {}

void ClientReconnect::failed(int64_t nowMs) {
  policy_.onAttemptFailed(nowMs);
  if (policy_.state() == ReconnectPolicy::State::GaveUp) {
    Logger::info("Reconnect: giving up");
    phase_ = Phase::GaveUp;
  }
}

void ClientReconnect::tick(int64_t nowMs) {
  if (phase_ == Phase::Online) {
    if (!client_.connectionLost()) return;
    Logger::info("Connection to the server lost: trying to reconnect");
    policy_.onLost(nowMs);
    phase_ = Phase::Retrying;
    return;
  }
  if (phase_ != Phase::Retrying) return;

  if (!connecting_) {
    if (!policy_.shouldTry(nowMs)) return;
    Logger::info("Reconnect: try " + std::to_string(policy_.attempts() + 1) +
                 " of " + std::to_string(ReconnectPolicy::MAX_ATTEMPTS));
    if (!client_.beginReopen(settings_.host, settings_.port,
                             settings_.waitMs)) {
      failed(nowMs);
      return;
    }
    connecting_ = true;
  }
  // Waiting for the server: the frame goes on, and the panel with it.
  const auto status = client_.connectStatus();
  if (status == INetworkTransport::ConnectStatus::Pending) return;
  connecting_ = false;
  if (status == INetworkTransport::ConnectStatus::Failed) {
    failed(nowMs);
    return;
  }

  NetworkClient::Greeting greeting;
  const uint64_t token = token_;
  bool ok = client_.finishReopen(token, settings_.waitMs, greeting);
  if (ok && !greeting.rejoined && token != 0 && expectRejoin &&
      expectRejoin() && nowMs - policy_.lostAt() < settings_.patienceMs) {
    // The server answered with a new player: it may not know yet that the
    // old connection is gone. Leave, and ask again in a while.
    Logger::info("Reconnect: the server has not released the hero yet");
    client_.disconnect();
    ok = false;
  }
  if (!ok) {
    failed(nowMs);
    return;
  }
  token_ = greeting.token;
  if (saveToken_) saveToken_(greeting.token);
  if (onReset) onReset();
  policy_.onConnected();
  phase_ = Phase::Online;
  Logger::info(greeting.rejoined
                   ? "Reconnected: back on hero " + std::to_string(greeting.heroId)
                   : std::string("Reconnected as a new player"));
  if (onBack) onBack(greeting.rejoined, greeting.heroId, greeting.characterId);
}
