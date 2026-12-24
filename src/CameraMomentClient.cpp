#include "CameraMomentClient.h"

#include "ArenaClient.h"
#include "Camera.h"
#include "ClientPrediction.h"
#include "EventBus.h"
#include "NetworkProtocol.h"
#include "TiledMap.h"

namespace CameraMoments {

void setUpClient(Camera& camera, const TiledMap& map,
                 ClientPrediction& prediction, ArenaClient& arena) {
  loadGlobalOrDie("assets/camera_moments.csv",
                  [&map](const std::string& name, float& x, float& y) {
                    return map.findMarker(name, x, y);
                  });
  static Viewer viewer(&table());
  Viewer::installed = &viewer;

  EventBus::instance().subscribe<NetworkPacketReceivedEvent>(
      [](const NetworkPacketReceivedEvent& e) {
        if (e.size >= CAMERA_MOMENT_BYTES &&
            e.data[0] == static_cast<uint8_t>(PacketType::CameraMoment)) {
          const CameraMomentPacket p = deserializeCameraMoment(e.data, e.size);
          viewer.onPacket(p.index, p.elapsed);
        }
      });
  EventBus::instance().subscribe<UpdateEvent>([&](const UpdateEvent& e) {
    Resolver where;
    where.marker = [&map](const std::string& name, float& x, float& y) {
      return map.findMarker(name, x, y);
    };
    where.hero = [&](float& x, float& y) {
      const Player& me = prediction.getLocalPlayer();
      x = me.x;
      y = me.y - map.terrain().liftAt(me.x, me.y);
      return true;
    };
    where.boss = [&](float& x, float& y) {
      if (!arena.hasMatch() || arena.match().bossId == 0) return false;
      auto it = arena.enemies().find(arena.match().bossId);
      if (it == arena.enemies().end() || !it->second.hasPosition) return false;
      x = it->second.x;
      y = it->second.y;
      return true;
    };
    viewer.advance(e.deltaTime / 1000.0f);
    viewer.apply(camera, where);
  });
}

}  // namespace CameraMoments
