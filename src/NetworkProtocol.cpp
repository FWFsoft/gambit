#include "NetworkProtocol.h"

#include <cstring>

// Helper functions for binary I/O (little-endian)

void writeUint32(std::vector<uint8_t>& buffer, uint32_t value) {
  buffer.push_back(value & 0xFF);
  buffer.push_back((value >> 8) & 0xFF);
  buffer.push_back((value >> 16) & 0xFF);
  buffer.push_back((value >> 24) & 0xFF);
}

void writeUint16(std::vector<uint8_t>& buffer, uint16_t value) {
  buffer.push_back(value & 0xFF);
  buffer.push_back((value >> 8) & 0xFF);
}

void writeFloat(std::vector<uint8_t>& buffer, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(float));
  writeUint32(buffer, bits);
}

void writeInt32(std::vector<uint8_t>& buffer, int32_t value) {
  uint32_t uvalue;
  std::memcpy(&uvalue, &value, sizeof(int32_t));
  writeUint32(buffer, uvalue);
}

void writeUint8(std::vector<uint8_t>& buffer, uint8_t value) {
  buffer.push_back(value);
}

uint32_t readUint32(const uint8_t* data) {
  return static_cast<uint32_t>(data[0]) |
         (static_cast<uint32_t>(data[1]) << 8) |
         (static_cast<uint32_t>(data[2]) << 16) |
         (static_cast<uint32_t>(data[3]) << 24);
}

int32_t readInt32(const uint8_t* data) {
  uint32_t uvalue = readUint32(data);
  int32_t value;
  std::memcpy(&value, &uvalue, sizeof(int32_t));
  return value;
}

uint16_t readUint16(const uint8_t* data) {
  return static_cast<uint16_t>(data[0]) | (static_cast<uint16_t>(data[1]) << 8);
}

float readFloat(const uint8_t* data) {
  uint32_t bits = readUint32(data);
  float value;
  std::memcpy(&value, &bits, sizeof(float));
  return value;
}

uint8_t readUint8(const uint8_t* data) { return data[0]; }

// Serialization

std::vector<uint8_t> serialize(const ClientInputPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.inputSequence);

  // Pack movement flags into single byte
  uint8_t flags = 0;
  if (packet.moveLeft) flags |= 0x01;
  if (packet.moveRight) flags |= 0x02;
  if (packet.moveUp) flags |= 0x04;
  if (packet.moveDown) flags |= 0x08;
  writeUint8(buffer, flags);
  writeUint8(buffer, packet.buttons);
  writeFloat(buffer, packet.aimX);
  writeFloat(buffer, packet.aimY);
  writeUint8(buffer, static_cast<uint8_t>(packet.moveX));
  writeUint8(buffer, static_cast<uint8_t>(packet.moveY));
  writeUint32(buffer, packet.attackTargetId);
  writeUint8(buffer, packet.controlFlags);
  writeUint32(buffer, packet.hoverAllyId);
  writeUint32(buffer, packet.selectedEnemyId);

  assert(buffer.size() == CLIENT_INPUT_BYTES);
  return buffer;
}

std::vector<uint8_t> serialize(const StateUpdatePacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.serverTick);
  writeUint16(buffer, static_cast<uint16_t>(packet.players.size()));

  for (const auto& player : packet.players) {
    writeUint32(buffer, player.playerId);
    writeFloat(buffer, player.x);
    writeFloat(buffer, player.y);
    writeFloat(buffer, player.vx);
    writeFloat(buffer, player.vy);
    writeFloat(buffer, player.health);
    writeUint8(buffer, player.r);
    writeUint8(buffer, player.g);
    writeUint8(buffer, player.b);
    writeUint32(buffer, player.lastInputSequence);
    writeFloat(buffer, player.maxHealth);
    writeFloat(buffer, player.shield);
    writeUint8(buffer, player.characterId);
    writeUint8(buffer, player.flags);
    writeFloat(buffer, player.speedMult);
    writeFloat(buffer, player.aimX);
    writeFloat(buffer, player.aimY);
    writeUint8(buffer, player.charge);
    writeUint8(buffer, player.chargeSlot);
    writeUint8(buffer, player.gcd);
    for (uint16_t cooldown : player.cooldowns) {
      writeUint16(buffer, cooldown);
    }
    writeUint8(buffer, player.resource);
    writeFloat(buffer, player.kitX);
    writeFloat(buffer, player.kitY);
    writeFloat(buffer, player.propX);
    writeFloat(buffer, player.propY);
    writeUint8(buffer, player.kitMode);
    writeUint8(buffer, player.kitMeter);
    writeUint32(buffer, player.linkId);
    writeUint8(buffer, player.hellbrand);
    writeUint8(buffer, player.hellbrandSecs);
    writeUint16(buffer, player.kitDetail);
  }

  assert(buffer.size() == 7 + packet.players.size() * PLAYER_STATE_BYTES);
  return buffer;
}

std::vector<uint8_t> serialize(const PlayerJoinedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);
  writeUint8(buffer, packet.r);
  writeUint8(buffer, packet.g);
  writeUint8(buffer, packet.b);

  assert(buffer.size() == 8);  // 1 + 4 + 1 + 1 + 1 = 8 bytes
  return buffer;
}

std::vector<uint8_t> serialize(const PlayerLeftPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);

  assert(buffer.size() == 5);  // 1 + 4 = 5 bytes
  return buffer;
}

std::vector<uint8_t> serialize(const PlayerDiedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);

  assert(buffer.size() == 5);  // 1 + 4 = 5 bytes
  return buffer;
}

std::vector<uint8_t> serialize(const PlayerRespawnedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);
  writeFloat(buffer, packet.x);
  writeFloat(buffer, packet.y);

  assert(buffer.size() == 13);  // 1 + 4 + 4 + 4 = 13 bytes
  return buffer;
}

// Deserialization

ClientInputPacket deserializeClientInput(const uint8_t* data, size_t size) {
  assert(size >= CLIENT_INPUT_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::ClientInput));

  ClientInputPacket packet;
  packet.inputSequence = readUint32(data + 1);

  uint8_t flags = readUint8(data + 5);
  packet.moveLeft = (flags & 0x01) != 0;
  packet.moveRight = (flags & 0x02) != 0;
  packet.moveUp = (flags & 0x04) != 0;
  packet.moveDown = (flags & 0x08) != 0;
  packet.buttons = readUint8(data + 6);
  packet.aimX = readFloat(data + 7);
  packet.aimY = readFloat(data + 11);
  packet.moveX = static_cast<int8_t>(readUint8(data + 15));
  packet.moveY = static_cast<int8_t>(readUint8(data + 16));
  packet.attackTargetId = readUint32(data + 17);
  packet.controlFlags = readUint8(data + 21);
  packet.hoverAllyId = readUint32(data + 22);
  packet.selectedEnemyId = readUint32(data + 26);

  return packet;
}

StateUpdatePacket deserializeStateUpdate(const uint8_t* data, size_t size) {
  assert(size >= 7);  // 1 + 4 + 2 = 7 bytes minimum
  assert(data[0] == static_cast<uint8_t>(PacketType::StateUpdate));

  StateUpdatePacket packet;
  packet.serverTick = readUint32(data + 1);
  uint16_t playerCount = readUint16(data + 5);

  assert(size >= 7 + (playerCount * PLAYER_STATE_BYTES));

  size_t offset = 7;
  for (uint16_t i = 0; i < playerCount; ++i) {
    PlayerState player;
    player.playerId = readUint32(data + offset);
    offset += 4;
    player.x = readFloat(data + offset);
    offset += 4;
    player.y = readFloat(data + offset);
    offset += 4;
    player.vx = readFloat(data + offset);
    offset += 4;
    player.vy = readFloat(data + offset);
    offset += 4;
    player.health = readFloat(data + offset);
    offset += 4;
    player.r = readUint8(data + offset);
    offset += 1;
    player.g = readUint8(data + offset);
    offset += 1;
    player.b = readUint8(data + offset);
    offset += 1;
    player.lastInputSequence = readUint32(data + offset);
    offset += 4;
    player.maxHealth = readFloat(data + offset);
    offset += 4;
    player.shield = readFloat(data + offset);
    offset += 4;
    player.characterId = readUint8(data + offset);
    offset += 1;
    player.flags = readUint8(data + offset);
    offset += 1;
    player.speedMult = readFloat(data + offset);
    offset += 4;
    player.aimX = readFloat(data + offset);
    offset += 4;
    player.aimY = readFloat(data + offset);
    offset += 4;
    player.charge = readUint8(data + offset);
    offset += 1;
    player.chargeSlot = readUint8(data + offset);
    offset += 1;
    player.gcd = readUint8(data + offset);
    offset += 1;
    for (uint16_t& cooldown : player.cooldowns) {
      cooldown = readUint16(data + offset);
      offset += 2;
    }
    player.resource = readUint8(data + offset);
    offset += 1;
    player.kitX = readFloat(data + offset);
    offset += 4;
    player.kitY = readFloat(data + offset);
    offset += 4;
    player.propX = readFloat(data + offset);
    offset += 4;
    player.propY = readFloat(data + offset);
    offset += 4;
    player.kitMode = readUint8(data + offset);
    offset += 1;
    player.kitMeter = readUint8(data + offset);
    offset += 1;
    player.linkId = readUint32(data + offset);
    offset += 4;
    player.hellbrand = readUint8(data + offset);
    offset += 1;
    player.hellbrandSecs = readUint8(data + offset);
    offset += 1;
    player.kitDetail = readUint16(data + offset);
    offset += 2;

    packet.players.push_back(player);
  }

  return packet;
}

PlayerJoinedPacket deserializePlayerJoined(const uint8_t* data, size_t size) {
  assert(size >= 8);
  assert(data[0] == static_cast<uint8_t>(PacketType::PlayerJoined));

  PlayerJoinedPacket packet;
  packet.playerId = readUint32(data + 1);
  packet.r = readUint8(data + 5);
  packet.g = readUint8(data + 6);
  packet.b = readUint8(data + 7);

  return packet;
}

PlayerLeftPacket deserializePlayerLeft(const uint8_t* data, size_t size) {
  assert(size >= 5);
  assert(data[0] == static_cast<uint8_t>(PacketType::PlayerLeft));

  PlayerLeftPacket packet;
  packet.playerId = readUint32(data + 1);

  return packet;
}

PlayerDiedPacket deserializePlayerDied(const uint8_t* data, size_t size) {
  assert(size >= 5);
  assert(data[0] == static_cast<uint8_t>(PacketType::PlayerDied));

  PlayerDiedPacket packet;
  packet.playerId = readUint32(data + 1);

  return packet;
}

PlayerRespawnedPacket deserializePlayerRespawned(const uint8_t* data,
                                                 size_t size) {
  assert(size >= 13);
  assert(data[0] == static_cast<uint8_t>(PacketType::PlayerRespawned));

  PlayerRespawnedPacket packet;
  packet.playerId = readUint32(data + 1);
  packet.x = readFloat(data + 5);
  packet.y = readFloat(data + 9);

  return packet;
}

// Enemy packet serialization

std::vector<uint8_t> serialize(const EnemyStateUpdatePacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint16(buffer, static_cast<uint16_t>(packet.enemies.size()));

  size_t threatEntries = 0;
  for (const auto& enemy : packet.enemies) {
    writeUint32(buffer, enemy.id);
    writeUint8(buffer, enemy.type);
    writeUint8(buffer, enemy.state);
    writeFloat(buffer, enemy.x);
    writeFloat(buffer, enemy.y);
    writeFloat(buffer, enemy.vx);
    writeFloat(buffer, enemy.vy);
    writeFloat(buffer, enemy.health);
    writeFloat(buffer, enemy.maxHealth);
    writeUint8(buffer, enemy.flags);
    writeUint8(buffer, enemy.windup);
    writeUint8(buffer, enemy.flags2);
    writeUint8(buffer, enemy.dummy);
    writeUint8(buffer, enemy.poise);
    writeUint8(buffer, enemy.flags3);
    writeUint8(buffer, enemy.storm);
    writeUint8(buffer, enemy.mob);
    writeUint8(buffer, enemy.worn);
    writeUint32(buffer, enemy.targetId);
    assert(enemy.threatCount <= NetworkEnemyState::NET_THREAT_SLOTS);
    writeUint8(buffer, enemy.threatCount);
    for (int i = 0; i < enemy.threatCount; i++) {
      writeUint32(buffer, enemy.threatPlayer[i]);
      writeUint16(buffer, enemy.threat[i]);
    }
    threatEntries += enemy.threatCount;
  }

  assert(buffer.size() == 3 + packet.enemies.size() * ENEMY_STATE_BYTES +
                              threatEntries * ENEMY_THREAT_BYTES);
  return buffer;
}

std::vector<uint8_t> serialize(const AttackEnemyPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.enemyId);
  writeFloat(buffer, packet.damage);

  assert(buffer.size() == 9);  // 1 + 4 + 4 = 9 bytes
  return buffer;
}

// Dead code - EnemyDamagedPacket is never used
// TODO: Remove entirely if combat damage system doesn't need it
// std::vector<uint8_t> serialize(const EnemyDamagedPacket& packet) {
//   std::vector<uint8_t> buffer;
//
//   writeUint8(buffer, static_cast<uint8_t>(packet.type));
//   writeUint32(buffer, packet.enemyId);
//   writeFloat(buffer, packet.newHealth);
//   writeUint32(buffer, packet.attackerId);
//
//   assert(buffer.size() == 13);  // 1 + 4 + 4 + 4 = 13 bytes
//   return buffer;
// }

std::vector<uint8_t> serialize(const EnemyDiedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.enemyId);
  writeUint32(buffer, packet.killerId);

  assert(buffer.size() == 9);  // 1 + 4 + 4 = 9 bytes
  return buffer;
}

// Enemy packet deserialization

EnemyStateUpdatePacket deserializeEnemyStateUpdate(const uint8_t* data,
                                                   size_t size) {
  assert(size >= 3);  // 1 + 2 = 3 bytes minimum
  assert(data[0] == static_cast<uint8_t>(PacketType::EnemyStateUpdate));

  EnemyStateUpdatePacket packet;
  uint16_t enemyCount = readUint16(data + 1);

  assert(size >= 3 + (enemyCount * ENEMY_STATE_BYTES));

  size_t offset = 3;
  for (uint16_t i = 0; i < enemyCount; ++i) {
    assert(size >= offset + ENEMY_STATE_BYTES);
    NetworkEnemyState enemy;
    enemy.id = readUint32(data + offset);
    offset += 4;
    enemy.type = readUint8(data + offset);
    offset += 1;
    enemy.state = readUint8(data + offset);
    offset += 1;
    enemy.x = readFloat(data + offset);
    offset += 4;
    enemy.y = readFloat(data + offset);
    offset += 4;
    enemy.vx = readFloat(data + offset);
    offset += 4;
    enemy.vy = readFloat(data + offset);
    offset += 4;
    enemy.health = readFloat(data + offset);
    offset += 4;
    enemy.maxHealth = readFloat(data + offset);
    offset += 4;
    enemy.flags = readUint8(data + offset);
    offset += 1;
    enemy.windup = readUint8(data + offset);
    offset += 1;
    enemy.flags2 = readUint8(data + offset);
    offset += 1;
    enemy.dummy = readUint8(data + offset);
    offset += 1;
    enemy.poise = readUint8(data + offset);
    offset += 1;
    enemy.flags3 = readUint8(data + offset);
    offset += 1;
    enemy.storm = readUint8(data + offset);
    offset += 1;
    enemy.mob = readUint8(data + offset);
    offset += 1;
    enemy.worn = readUint8(data + offset);
    offset += 1;
    enemy.targetId = readUint32(data + offset);
    offset += 4;
    enemy.threatCount = readUint8(data + offset);
    offset += 1;
    assert(enemy.threatCount <= NetworkEnemyState::NET_THREAT_SLOTS);
    assert(size >= offset + enemy.threatCount * ENEMY_THREAT_BYTES);
    for (int t = 0; t < enemy.threatCount; t++) {
      enemy.threatPlayer[t] = readUint32(data + offset);
      offset += 4;
      enemy.threat[t] = readUint16(data + offset);
      offset += 2;
    }

    packet.enemies.push_back(enemy);
  }

  return packet;
}

AttackEnemyPacket deserializeAttackEnemy(const uint8_t* data, size_t size) {
  assert(size >= 9);
  assert(data[0] == static_cast<uint8_t>(PacketType::AttackEnemy));

  AttackEnemyPacket packet;
  packet.enemyId = readUint32(data + 1);
  packet.damage = readFloat(data + 5);

  return packet;
}

// Dead code - EnemyDamagedPacket is never used
// TODO: Remove entirely if combat damage system doesn't need it
// EnemyDamagedPacket deserializeEnemyDamaged(const uint8_t* data, size_t size)
// {
//   assert(size >= 13);
//   assert(data[0] == static_cast<uint8_t>(PacketType::EnemyDamaged));
//
//   EnemyDamagedPacket packet;
//   packet.enemyId = readUint32(data + 1);
//   packet.newHealth = readFloat(data + 5);
//   packet.attackerId = readUint32(data + 9);
//
//   return packet;
// }

EnemyDiedPacket deserializeEnemyDied(const uint8_t* data, size_t size) {
  assert(size >= 9);
  assert(data[0] == static_cast<uint8_t>(PacketType::EnemyDied));

  EnemyDiedPacket packet;
  packet.enemyId = readUint32(data + 1);
  packet.killerId = readUint32(data + 5);

  return packet;
}

// Inventory packet serialization

std::vector<uint8_t> serialize(const InventoryUpdatePacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);

  // Serialize inventory (20 slots)
  for (int i = 0; i < 20; i++) {
    writeUint32(buffer, packet.inventory[i].itemId);
    writeInt32(buffer, packet.inventory[i].quantity);
  }

  // Serialize equipment (2 slots)
  for (int i = 0; i < 2; i++) {
    writeUint32(buffer, packet.equipment[i].itemId);
    writeInt32(buffer, packet.equipment[i].quantity);
  }

  // 1 + 4 + (20 * 8) + (2 * 8) = 181 bytes
  assert(buffer.size() == 181);
  return buffer;
}

std::vector<uint8_t> serialize(const UseItemPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.slotIndex);

  assert(buffer.size() == 2);
  return buffer;
}

std::vector<uint8_t> serialize(const EquipItemPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.inventorySlot);
  writeUint8(buffer, packet.equipmentSlot);

  assert(buffer.size() == 3);
  return buffer;
}

// Inventory packet deserialization

InventoryUpdatePacket deserializeInventoryUpdate(const uint8_t* data,
                                                 size_t size) {
  assert(size >= 181);
  assert(data[0] == static_cast<uint8_t>(PacketType::InventoryUpdate));

  InventoryUpdatePacket packet;
  size_t offset = 1;

  packet.playerId = readUint32(data + offset);
  offset += 4;

  // Deserialize inventory (20 slots)
  for (int i = 0; i < 20; i++) {
    packet.inventory[i].itemId = readUint32(data + offset);
    offset += 4;
    packet.inventory[i].quantity = readInt32(data + offset);
    offset += 4;
  }

  // Deserialize equipment (2 slots)
  for (int i = 0; i < 2; i++) {
    packet.equipment[i].itemId = readUint32(data + offset);
    offset += 4;
    packet.equipment[i].quantity = readInt32(data + offset);
    offset += 4;
  }

  return packet;
}

UseItemPacket deserializeUseItem(const uint8_t* data, size_t size) {
  assert(size >= 2);
  assert(data[0] == static_cast<uint8_t>(PacketType::UseItem));

  UseItemPacket packet;
  packet.slotIndex = readUint8(data + 1);

  return packet;
}

EquipItemPacket deserializeEquipItem(const uint8_t* data, size_t size) {
  assert(size >= 3);
  assert(data[0] == static_cast<uint8_t>(PacketType::EquipItem));

  EquipItemPacket packet;
  packet.inventorySlot = readUint8(data + 1);
  packet.equipmentSlot = readUint8(data + 2);

  return packet;
}

// World item packet serialization

std::vector<uint8_t> serialize(const ItemSpawnedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.worldItemId);
  writeUint32(buffer, packet.itemId);
  writeFloat(buffer, packet.x);
  writeFloat(buffer, packet.y);

  assert(buffer.size() == 17);
  return buffer;
}

std::vector<uint8_t> serialize(const ItemPickupRequestPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.worldItemId);

  assert(buffer.size() == 5);
  return buffer;
}

std::vector<uint8_t> serialize(const ItemPickedUpPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.worldItemId);
  writeUint32(buffer, packet.playerId);

  assert(buffer.size() == 9);
  return buffer;
}

// World item packet deserialization

ItemSpawnedPacket deserializeItemSpawned(const uint8_t* data, size_t size) {
  assert(size >= 17);
  assert(data[0] == static_cast<uint8_t>(PacketType::ItemSpawned));

  ItemSpawnedPacket packet;
  size_t offset = 1;

  packet.worldItemId = readUint32(data + offset);
  offset += 4;
  packet.itemId = readUint32(data + offset);
  offset += 4;
  packet.x = readFloat(data + offset);
  offset += 4;
  packet.y = readFloat(data + offset);

  return packet;
}

ItemPickupRequestPacket deserializeItemPickupRequest(const uint8_t* data,
                                                     size_t size) {
  assert(size >= 5);
  assert(data[0] == static_cast<uint8_t>(PacketType::ItemPickupRequest));

  ItemPickupRequestPacket packet;
  packet.worldItemId = readUint32(data + 1);

  return packet;
}

ItemPickedUpPacket deserializeItemPickedUp(const uint8_t* data, size_t size) {
  assert(size >= 9);
  assert(data[0] == static_cast<uint8_t>(PacketType::ItemPickedUp));

  ItemPickedUpPacket packet;
  size_t offset = 1;

  packet.worldItemId = readUint32(data + offset);
  offset += 4;
  packet.playerId = readUint32(data + offset);

  return packet;
}

// Effect packet serialization

std::vector<uint8_t> serialize(const EffectAppliedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.targetId);
  writeUint8(buffer, packet.isEnemy ? 1 : 0);
  writeUint8(buffer, packet.effectType);
  writeUint8(buffer, packet.stacks);
  writeFloat(buffer, packet.remainingDuration);
  writeUint32(buffer, packet.sourceId);

  assert(buffer.size() == 16);  // 1 + 4 + 1 + 1 + 1 + 4 + 4
  return buffer;
}

std::vector<uint8_t> serialize(const EffectRemovedPacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.targetId);
  writeUint8(buffer, packet.isEnemy ? 1 : 0);
  writeUint8(buffer, packet.effectType);

  assert(buffer.size() == 7);  // 1 + 4 + 1 + 1
  return buffer;
}

std::vector<uint8_t> serialize(const EffectUpdatePacket& packet) {
  std::vector<uint8_t> buffer;

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.targetId);
  writeUint8(buffer, packet.isEnemy ? 1 : 0);
  writeUint16(buffer, static_cast<uint16_t>(packet.effects.size()));

  for (const auto& effect : packet.effects) {
    writeUint8(buffer, effect.effectType);
    writeUint8(buffer, effect.stacks);
    writeFloat(buffer, effect.remainingDuration);
    writeUint8(buffer, effect.mark);
    writeUint16(buffer, effect.markMs);
  }

  assert(buffer.size() ==
         8 + packet.effects.size() * 9);  // 1 + 4 + 1 + 2 + (count * 9)
  return buffer;
}

// Effect packet deserialization

EffectAppliedPacket deserializeEffectApplied(const uint8_t* data, size_t size) {
  assert(size >= 16);
  assert(data[0] == static_cast<uint8_t>(PacketType::EffectApplied));

  EffectAppliedPacket packet;
  size_t offset = 1;

  packet.targetId = readUint32(data + offset);
  offset += 4;
  packet.isEnemy = readUint8(data + offset) != 0;
  offset += 1;
  packet.effectType = readUint8(data + offset);
  offset += 1;
  packet.stacks = readUint8(data + offset);
  offset += 1;
  packet.remainingDuration = readFloat(data + offset);
  offset += 4;
  packet.sourceId = readUint32(data + offset);

  return packet;
}

EffectRemovedPacket deserializeEffectRemoved(const uint8_t* data, size_t size) {
  assert(size >= 7);
  assert(data[0] == static_cast<uint8_t>(PacketType::EffectRemoved));

  EffectRemovedPacket packet;
  size_t offset = 1;

  packet.targetId = readUint32(data + offset);
  offset += 4;
  packet.isEnemy = readUint8(data + offset) != 0;
  offset += 1;
  packet.effectType = readUint8(data + offset);

  return packet;
}

EffectUpdatePacket deserializeEffectUpdate(const uint8_t* data, size_t size) {
  assert(size >= 8);
  assert(data[0] == static_cast<uint8_t>(PacketType::EffectUpdate));

  EffectUpdatePacket packet;
  size_t offset = 1;

  packet.targetId = readUint32(data + offset);
  offset += 4;
  packet.isEnemy = readUint8(data + offset) != 0;
  offset += 1;
  uint16_t effectCount = readUint16(data + offset);
  offset += 2;

  assert(size >= 8 + effectCount * 9);

  for (uint16_t i = 0; i < effectCount; i++) {
    NetworkEffect effect;
    effect.effectType = readUint8(data + offset);
    offset += 1;
    effect.stacks = readUint8(data + offset);
    offset += 1;
    effect.remainingDuration = readFloat(data + offset);
    offset += 4;
    effect.mark = readUint8(data + offset);
    offset += 1;
    effect.markMs = readUint16(data + offset);
    offset += 2;

    packet.effects.push_back(effect);
  }

  return packet;
}

// CharacterSelected packet serialization
std::vector<uint8_t> serialize(const CharacterSelectedPacket& packet) {
  std::vector<uint8_t> buffer;
  buffer.reserve(5);  // 1 (type) + 4 (characterId)

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.characterId);

  assert(buffer.size() == 5 && "CharacterSelectedPacket size mismatch");
  return buffer;
}

CharacterSelectedPacket deserializeCharacterSelected(const uint8_t* data,
                                                     size_t size) {
  assert(size >= 5 && "CharacterSelectedPacket too small");

  CharacterSelectedPacket packet;
  packet.characterId = readUint32(data + 1);

  return packet;
}

// Objective packet serialization

std::vector<uint8_t> serialize(const ObjectiveStatePacket& packet) {
  std::vector<uint8_t> buffer;
  buffer.reserve(39);

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.objectiveId);
  writeUint8(buffer, packet.objectiveType);
  writeUint8(buffer, packet.objectiveState);
  writeFloat(buffer, packet.x);
  writeFloat(buffer, packet.y);
  writeFloat(buffer, packet.radius);
  writeFloat(buffer, packet.progress);
  writeInt32(buffer, packet.enemiesRequired);
  writeInt32(buffer, packet.enemiesKilled);
  writeFloat(buffer, packet.depositX);
  writeFloat(buffer, packet.depositY);

  assert(buffer.size() == 39);  // 1 + 4 + 1 + 1 + 4*6 + 4*2
  return buffer;
}

std::vector<uint8_t> serialize(const ObjectiveInteractPacket& packet) {
  std::vector<uint8_t> buffer;
  buffer.reserve(5);

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.objectiveId);

  assert(buffer.size() == 5);  // 1 + 4
  return buffer;
}

// Objective packet deserialization

ObjectiveStatePacket deserializeObjectiveState(const uint8_t* data,
                                               size_t size) {
  assert(size >= 39 && "ObjectiveStatePacket too small");
  assert(data[0] == static_cast<uint8_t>(PacketType::ObjectiveState));

  ObjectiveStatePacket packet;
  size_t offset = 1;

  packet.objectiveId = readUint32(data + offset);
  offset += 4;
  packet.objectiveType = readUint8(data + offset);
  offset += 1;
  packet.objectiveState = readUint8(data + offset);
  offset += 1;
  packet.x = readFloat(data + offset);
  offset += 4;
  packet.y = readFloat(data + offset);
  offset += 4;
  packet.radius = readFloat(data + offset);
  offset += 4;
  packet.progress = readFloat(data + offset);
  offset += 4;
  packet.enemiesRequired = readInt32(data + offset);
  offset += 4;
  packet.enemiesKilled = readInt32(data + offset);
  offset += 4;
  packet.depositX = readFloat(data + offset);
  offset += 4;
  packet.depositY = readFloat(data + offset);

  return packet;
}

ObjectiveInteractPacket deserializeObjectiveInteract(const uint8_t* data,
                                                     size_t size) {
  assert(size >= 5 && "ObjectiveInteractPacket too small");
  assert(data[0] == static_cast<uint8_t>(PacketType::ObjectiveInteract));

  ObjectiveInteractPacket packet;
  packet.objectiveId = readUint32(data + 1);

  return packet;
}

std::vector<uint8_t> serialize(const ShipLocationPacket& packet) {
  std::vector<uint8_t> buffer;
  buffer.reserve(9);

  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeFloat(buffer, packet.x);
  writeFloat(buffer, packet.y);

  assert(buffer.size() == 9);  // 1 + 4 + 4
  return buffer;
}

ShipLocationPacket deserializeShipLocation(const uint8_t* data, size_t size) {
  assert(size >= 9 && "ShipLocationPacket too small");
  assert(data[0] == static_cast<uint8_t>(PacketType::ShipLocation));

  ShipLocationPacket packet;
  packet.x = readFloat(data + 1);
  packet.y = readFloat(data + 5);

  return packet;
}

// ---------------------------------------------------------------------------
// Arena packets
// ---------------------------------------------------------------------------

std::vector<uint8_t> serialize(const GameEventPacket& packet) {
  std::vector<uint8_t> buffer;
  buffer.reserve(37);
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, static_cast<uint8_t>(packet.kind));
  writeUint32(buffer, packet.sourceId);
  writeUint8(buffer, packet.sourceIsEnemy ? 1 : 0);
  writeFloat(buffer, packet.x);
  writeFloat(buffer, packet.y);
  writeFloat(buffer, packet.x2);
  writeFloat(buffer, packet.y2);
  writeFloat(buffer, packet.value);
  writeFloat(buffer, packet.value2);
  writeUint8(buffer, packet.param);
  writeUint8(buffer, packet.param2);
  writeUint32(buffer, packet.extraId);
  assert(buffer.size() == 37);
  return buffer;
}

GameEventPacket deserializeGameEvent(const uint8_t* data, size_t size) {
  assert(size >= 37);
  assert(data[0] == static_cast<uint8_t>(PacketType::GameEvent));
  GameEventPacket packet;
  packet.kind = static_cast<GameEventKind>(readUint8(data + 1));
  packet.sourceId = readUint32(data + 2);
  packet.sourceIsEnemy = readUint8(data + 6) != 0;
  packet.x = readFloat(data + 7);
  packet.y = readFloat(data + 11);
  packet.x2 = readFloat(data + 15);
  packet.y2 = readFloat(data + 19);
  packet.value = readFloat(data + 23);
  packet.value2 = readFloat(data + 27);
  packet.param = readUint8(data + 31);
  packet.param2 = readUint8(data + 32);
  packet.extraId = readUint32(data + 33);
  return packet;
}

static constexpr size_t MATCH_REGION_OFFSET =
    36 + 2 * Arena::Tuning::ROOF_TURRET_COUNT;
static constexpr size_t MATCH_HEADER_BYTES =
    MATCH_REGION_OFFSET + Arena::REGION_SLOTS / 2 + 1;
// Fixed part of a player entry; then 3 bytes per filled suit node.
static constexpr size_t MATCH_PLAYER_BYTES =
    4 + 1 + 4 + 2 + 1 + 1 + 1 + 1 + 1 +
    Arena::GENUS_COUNT * Arena::PART_COUNT * Arena::GRADE_COUNT + 1 + 1 + 4 + 4 + 2 + 2;

std::vector<uint8_t> serialize(const MatchStatePacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.phase);
  writeUint8(buffer, packet.round);
  writeUint8(buffer, packet.roundCount);
  writeFloat(buffer, packet.timeRemaining);
  writeFloat(buffer, packet.shipHealth);
  writeFloat(buffer, packet.shipMaxHealth);
  writeFloat(buffer, packet.shipX);
  writeFloat(buffer, packet.shipY);
  writeFloat(buffer, packet.zoneRadius);
  writeUint16(buffer, packet.scrapBanked);
  writeUint8(buffer, packet.shipTier);
  writeUint32(buffer, packet.bossId);
  writeUint8(buffer, packet.roofTurrets);
  for (int i = 0; i < Arena::Tuning::ROOF_TURRET_COUNT; i++) {
    writeUint8(buffer, packet.roofAim[i]);
    writeUint8(buffer, packet.roofRecoil[i]);
  }
  assert(buffer.size() == MATCH_REGION_OFFSET);
  for (int i = 0; i < Arena::REGION_SLOTS; i += 2) {
    assert(packet.regionGenus[i] < 16 && packet.regionGenus[i + 1] < 16);
    writeUint8(buffer, static_cast<uint8_t>((packet.regionGenus[i] << 4) |
                                            packet.regionGenus[i + 1]));
  }
  assert(packet.players.size() <= 255);
  writeUint8(buffer, static_cast<uint8_t>(packet.players.size()));
  assert(buffer.size() == MATCH_HEADER_BYTES);

  for (const auto& p : packet.players) {
    writeUint32(buffer, p.playerId);
    writeUint8(buffer, p.characterId);
    writeInt32(buffer, p.score);
    writeUint16(buffer, p.kills);
    writeUint8(buffer, p.deaths);
    writeUint8(buffer, p.ready);
    writeUint8(buffer, p.coreGenus);
    writeUint8(buffer, p.corePart);
    writeUint8(buffer, p.coreGrade);
    for (const auto& genusRow : p.inventory) {
      for (const auto& partRow : genusRow) {
        for (uint8_t v : partRow) writeUint8(buffer, v);
      }
    }
    // Filled nodes only: index, genus (high nibble) and part (low), grade.
    uint8_t filled = 0;
    for (uint8_t g : p.nodeGenus) filled += g != 0 ? 1 : 0;
    writeUint8(buffer, filled);
    for (int i = 0; i < Arena::MAX_SUIT_NODES; i++) {
      if (p.nodeGenus[i] == 0) continue;
      assert(p.nodeGenus[i] < 16 && p.nodePart[i] < 16);
      writeUint8(buffer, static_cast<uint8_t>(i));
      writeUint8(buffer,
                 static_cast<uint8_t>((p.nodeGenus[i] << 4) | p.nodePart[i]));
      writeUint8(buffer, p.nodeGrade[i]);
    }
    writeUint8(buffer, p.scrapCarried);
    writeFloat(buffer, p.reviveProgress);
    writeInt32(buffer, p.setupScore);
    writeUint16(buffer, p.plays);
    writeUint32(buffer, p.damageDone);
    writeUint32(buffer, p.healingDone);
    writeInt32(buffer, p.preventedScore);
    writeUint16(buffer, p.saves);
    writeUint16(buffer, p.rating);
  }
  assert(packet.stations.size() <= 255);
  writeUint8(buffer, static_cast<uint8_t>(packet.stations.size()));
  for (const FieldStationState& s : packet.stations) {
    writeFloat(buffer, s.x);
    writeFloat(buffer, s.y);
    writeUint32(buffer, s.builderId);
  }
  // The instance block: always written (14 bytes).
  writeUint8(buffer, packet.instance);
  writeUint16(buffer, packet.forces);
  writeUint16(buffer, packet.forcesRequired);
  writeFloat(buffer, packet.runClock);
  writeUint8(buffer, packet.doorsOpen);
  writeUint16(buffer, packet.deaths);
  writeUint8(buffer, packet.finished);
  writeUint8(buffer, packet.restartIn);
  writeUint32(buffer, packet.hostId);
  // The exit block: always written (12 bytes).
  writeUint8(buffer, packet.exitStage);
  writeUint8(buffer, packet.exitCountdown);
  writeUint8(buffer, packet.exitHere);
  writeUint8(buffer, packet.exitCounted);
  writeFloat(buffer, packet.exitX);
  writeFloat(buffer, packet.exitY);
  writeUint8(buffer, packet.crewNeeded);
  return buffer;
}

MatchStatePacket deserializeMatchState(const uint8_t* data, size_t size) {
  assert(size >= MATCH_HEADER_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::MatchState));
  MatchStatePacket packet;
  packet.phase = readUint8(data + 1);
  packet.round = readUint8(data + 2);
  packet.roundCount = readUint8(data + 3);
  packet.timeRemaining = readFloat(data + 4);
  packet.shipHealth = readFloat(data + 8);
  packet.shipMaxHealth = readFloat(data + 12);
  packet.shipX = readFloat(data + 16);
  packet.shipY = readFloat(data + 20);
  packet.zoneRadius = readFloat(data + 24);
  packet.scrapBanked = readUint16(data + 28);
  packet.shipTier = readUint8(data + 30);
  packet.bossId = readUint32(data + 31);
  packet.roofTurrets = readUint8(data + 35);
  for (int i = 0; i < Arena::Tuning::ROOF_TURRET_COUNT; i++) {
    packet.roofAim[i] = readUint8(data + 36 + 2 * i);
    packet.roofRecoil[i] = readUint8(data + 37 + 2 * i);
  }
  for (int i = 0; i < Arena::REGION_SLOTS; i += 2) {
    uint8_t pair = readUint8(data + MATCH_REGION_OFFSET + i / 2);
    packet.regionGenus[i] = pair >> 4;
    packet.regionGenus[i + 1] = pair & 15;
  }
  uint8_t count = readUint8(data + MATCH_HEADER_BYTES - 1);
  assert(size >= MATCH_HEADER_BYTES + count * MATCH_PLAYER_BYTES);
  (void)size;

  size_t offset = MATCH_HEADER_BYTES;
  for (uint8_t i = 0; i < count; ++i) {
    MatchPlayerState p;
    p.playerId = readUint32(data + offset);
    offset += 4;
    p.characterId = readUint8(data + offset);
    offset += 1;
    p.score = readInt32(data + offset);
    offset += 4;
    p.kills = readUint16(data + offset);
    offset += 2;
    p.deaths = readUint8(data + offset);
    offset += 1;
    p.ready = readUint8(data + offset);
    offset += 1;
    p.coreGenus = readUint8(data + offset++);
    p.corePart = readUint8(data + offset++);
    p.coreGrade = readUint8(data + offset++);
    for (auto& genusRow : p.inventory) {
      for (auto& partRow : genusRow) {
        for (uint8_t& v : partRow) v = readUint8(data + offset++);
      }
    }
    uint8_t filled = readUint8(data + offset++);
    assert(size >= offset + filled * 3u);
    for (uint8_t n = 0; n < filled; n++) {
      uint8_t index = readUint8(data + offset++);
      uint8_t item = readUint8(data + offset++);
      assert(index < Arena::MAX_SUIT_NODES);
      p.nodeGenus[index] = static_cast<uint8_t>(item >> 4);
      p.nodePart[index] = static_cast<uint8_t>(item & 0x0F);
      p.nodeGrade[index] = readUint8(data + offset++);
    }
    assert(size >= offset + 1 + 4 + 4 + 2 + 4 + 4 + 4 + 2 + 2);
    p.scrapCarried = readUint8(data + offset);
    offset += 1;
    p.reviveProgress = readFloat(data + offset);
    offset += 4;
    p.setupScore = readInt32(data + offset);
    offset += 4;
    p.plays = readUint16(data + offset);
    offset += 2;
    p.damageDone = readUint32(data + offset);
    offset += 4;
    p.healingDone = readUint32(data + offset);
    offset += 4;
    p.preventedScore = readInt32(data + offset);
    offset += 4;
    p.saves = readUint16(data + offset);
    offset += 2;
    p.rating = readUint16(data + offset);
    offset += 2;
    packet.players.push_back(p);
  }
  assert(size >= offset + 1);
  uint8_t stations = readUint8(data + offset++);
  assert(size >= offset + stations * 12u);
  for (uint8_t i = 0; i < stations; i++) {
    FieldStationState s;
    s.x = readFloat(data + offset);
    s.y = readFloat(data + offset + 4);
    s.builderId = readUint32(data + offset + 8);
    offset += 12;
    packet.stations.push_back(s);
  }
  assert(size >= offset + 14);
  packet.instance = readUint8(data + offset);
  packet.forces = readUint16(data + offset + 1);
  packet.forcesRequired = readUint16(data + offset + 3);
  packet.runClock = readFloat(data + offset + 5);
  packet.doorsOpen = readUint8(data + offset + 9);
  packet.deaths = readUint16(data + offset + 10);
  packet.finished = readUint8(data + offset + 12);
  packet.restartIn = readUint8(data + offset + 13);
  offset += 14;
  assert(size >= offset + 17);
  packet.hostId = readUint32(data + offset);
  offset += 4;
  packet.exitStage = readUint8(data + offset);
  packet.exitCountdown = readUint8(data + offset + 1);
  packet.exitHere = readUint8(data + offset + 2);
  packet.exitCounted = readUint8(data + offset + 3);
  packet.exitX = readFloat(data + offset + 4);
  packet.exitY = readFloat(data + offset + 8);
  offset += 12;
  packet.crewNeeded = readUint8(data + offset);
  offset += 1;
  return packet;
}

std::vector<uint8_t> serialize(const InfusionSlotPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.genus);
  writeUint8(buffer, packet.part);
  writeUint8(buffer, packet.node);
  writeUint8(buffer, packet.grade);
  return buffer;
}

InfusionSlotPacket deserializeInfusionSlot(const uint8_t* data, size_t size) {
  assert(size >= 5);
  assert(data[0] == static_cast<uint8_t>(PacketType::InfusionSlot));
  InfusionSlotPacket packet;
  packet.genus = readUint8(data + 1);
  packet.part = readUint8(data + 2);
  packet.node = readUint8(data + 3);
  packet.grade = readUint8(data + 4);
  return packet;
}

std::vector<uint8_t> serialize(const InfusionCombinePacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.genus);
  writeUint8(buffer, packet.grade);
  writeUint8(buffer, packet.targetPart);
  writeUint8(buffer, packet.otherPart);
  return buffer;
}

InfusionCombinePacket deserializeInfusionCombine(const uint8_t* data,
                                                 size_t size) {
  assert(size >= 5);
  assert(data[0] == static_cast<uint8_t>(PacketType::InfusionCombine));
  (void)size;
  InfusionCombinePacket packet;
  packet.genus = readUint8(data + 1);
  packet.grade = readUint8(data + 2);
  packet.targetPart = readUint8(data + 3);
  packet.otherPart = readUint8(data + 4);
  return packet;
}

std::vector<uint8_t> serialize(const PlayerReadyPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.ready);
  writeUint8(buffer, packet.admin);
  assert(buffer.size() == PLAYER_READY_BYTES);
  return buffer;
}

PlayerReadyPacket deserializePlayerReady(const uint8_t* data, size_t size) {
  assert(size >= PLAYER_READY_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::PlayerReady));
  PlayerReadyPacket packet;
  packet.ready = readUint8(data + 1);
  packet.admin = readUint8(data + 2);
  return packet;
}

std::vector<uint8_t> serialize(const ShipUpgradePacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  return buffer;
}

ShipUpgradePacket deserializeShipUpgrade(const uint8_t* data, size_t size) {
  assert(size >= 1);
  assert(data[0] == static_cast<uint8_t>(PacketType::ShipUpgrade));
  (void)size;
  return ShipUpgradePacket();
}

std::vector<uint8_t> serialize(const AbandonMatchPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  return buffer;
}

AbandonMatchPacket deserializeAbandonMatch(const uint8_t* data, size_t size) {
  assert(size >= 1);
  assert(data[0] == static_cast<uint8_t>(PacketType::AbandonMatch));
  (void)size;
  return AbandonMatchPacket();
}

std::vector<uint8_t> serialize(const CameraMomentPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.index);
  writeFloat(buffer, packet.elapsed);
  assert(buffer.size() == CAMERA_MOMENT_BYTES);
  return buffer;
}

CameraMomentPacket deserializeCameraMoment(const uint8_t* data, size_t size) {
  assert(size >= CAMERA_MOMENT_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::CameraMoment));
  CameraMomentPacket packet;
  packet.index = readUint8(data + 1);
  packet.elapsed = readFloat(data + 2);
  return packet;
}

std::vector<uint8_t> serialize(const RunRecapPacket& packet) {
  assert(packet.rows.size() <= static_cast<size_t>(RUN_RECAP_MAX_ROWS));
  assert(packet.moments.size() <= static_cast<size_t>(RUN_RECAP_MAX_MOMENTS));
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint16(buffer, packet.run);
  writeUint32(buffer, packet.epoch);
  writeFloat(buffer, packet.clock);
  writeUint16(buffer, packet.deaths);
  writeUint32(buffer, packet.crewDamage);
  writeUint32(buffer, packet.crewHealing);
  writeUint8(buffer, packet.more);
  writeUint8(buffer, static_cast<uint8_t>(packet.rows.size()));
  writeUint8(buffer, static_cast<uint8_t>(packet.moments.size()));
  for (const RunRecapRow& r : packet.rows) {
    writeUint32(buffer, r.playerId);
    writeUint8(buffer, r.characterId);
    writeUint8(buffer, r.cpu);
    writeUint8(buffer, r.deaths);
    writeUint32(buffer, r.damage);
    writeUint32(buffer, r.healing);
  }
  for (const RunRecapMoment& m : packet.moments) {
    writeUint8(buffer, m.kind);
    writeUint32(buffer, m.heroId);
    writeUint16(buffer, m.count);
    writeUint16(buffer, m.value);
    writeUint16(buffer, m.tenths);
  }
  assert(buffer.size() == RUN_RECAP_HEAD +
                              packet.rows.size() * RUN_RECAP_ROW +
                              packet.moments.size() * RUN_RECAP_MOMENT);
  assert(buffer.size() <= RUN_RECAP_MAX_BYTES);
  return buffer;
}

RunRecapPacket deserializeRunRecap(const uint8_t* data, size_t size) {
  assert(size >= RUN_RECAP_HEAD);
  assert(data[0] == static_cast<uint8_t>(PacketType::RunRecap));
  RunRecapPacket packet;
  packet.run = readUint16(data + 1);
  packet.epoch = readUint32(data + 3);
  packet.clock = readFloat(data + 7);
  packet.deaths = readUint16(data + 11);
  packet.crewDamage = readUint32(data + 13);
  packet.crewHealing = readUint32(data + 17);
  packet.more = readUint8(data + 21);
  const size_t rows = readUint8(data + 22);
  const size_t moments = readUint8(data + 23);
  assert(rows <= static_cast<size_t>(RUN_RECAP_MAX_ROWS));
  assert(moments <= static_cast<size_t>(RUN_RECAP_MAX_MOMENTS));
  assert(size == RUN_RECAP_HEAD + rows * RUN_RECAP_ROW +
                     moments * RUN_RECAP_MOMENT);
  size_t at = RUN_RECAP_HEAD;
  for (size_t i = 0; i < rows; i++, at += RUN_RECAP_ROW) {
    RunRecapRow r;
    r.playerId = readUint32(data + at);
    r.characterId = readUint8(data + at + 4);
    r.cpu = readUint8(data + at + 5);
    r.deaths = readUint8(data + at + 6);
    r.damage = readUint32(data + at + 7);
    r.healing = readUint32(data + at + 11);
    packet.rows.push_back(r);
  }
  for (size_t i = 0; i < moments; i++, at += RUN_RECAP_MOMENT) {
    RunRecapMoment m;
    m.kind = readUint8(data + at);
    m.heroId = readUint32(data + at + 1);
    m.count = readUint16(data + at + 5);
    m.value = readUint16(data + at + 7);
    m.tenths = readUint16(data + at + 9);
    packet.moments.push_back(m);
  }
  return packet;
}

std::vector<uint8_t> serialize(const RestartRunPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  return buffer;
}

RestartRunPacket deserializeRestartRun(const uint8_t* data, size_t size) {
  assert(size >= 1);
  assert(data[0] == static_cast<uint8_t>(PacketType::RestartRun));
  (void)size;
  return RestartRunPacket();
}

std::vector<uint8_t> serialize(const HelpPingPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);
  writeFloat(buffer, packet.x);
  writeFloat(buffer, packet.y);
  assert(buffer.size() == HELP_PING_BYTES);
  return buffer;
}

HelpPingPacket deserializeHelpPing(const uint8_t* data, size_t size) {
  assert(size >= HELP_PING_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::HelpPing));
  (void)size;
  HelpPingPacket packet;
  packet.playerId = readUint32(data + 1);
  packet.x = readFloat(data + 5);
  packet.y = readFloat(data + 9);
  return packet;
}

std::vector<uint8_t> serialize(const TerminalKeyPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.key);
  writeUint8(buffer, packet.walkKeys);
  writeUint32(buffer, packet.sequence);
  writeUint32(buffer, packet.hoverAllyId);
  assert(buffer.size() == TERMINAL_KEY_BYTES);
  return buffer;
}

TerminalKeyPacket deserializeTerminalKey(const uint8_t* data, size_t size) {
  assert(size >= TERMINAL_KEY_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::TerminalKey));
  (void)size;
  TerminalKeyPacket packet;
  packet.key = data[1];
  packet.walkKeys = data[2];
  packet.sequence = readUint32(data + 3);
  packet.hoverAllyId = readUint32(data + 7);
  return packet;
}

namespace {
void writeText(std::vector<uint8_t>& buffer, const std::string& text) {
  assert(text.size() <= TERMINAL_TEXT_MAX);
  writeUint8(buffer, static_cast<uint8_t>(text.size()));
  buffer.insert(buffer.end(), text.begin(), text.end());
}
// Reads forward through a message; `ok` goes false at the first thing that
// is not there, and stays false.
struct TextReader {
  const uint8_t* data;
  size_t size;
  size_t at = 1;
  bool ok = true;
  bool has(size_t n) { return ok = ok && at + n <= size; }
  uint8_t u8() { return has(1) ? data[at++] : 0; }
  uint32_t u32() {
    if (!has(4)) return 0;
    at += 4;
    return readUint32(data + at - 4);
  }
  std::string text() {
    const size_t n = u8();
    if (n > TERMINAL_TEXT_MAX) ok = false;
    if (!has(n)) return "";
    at += n;
    return std::string(reinterpret_cast<const char*>(data + at - n), n);
  }
};
}  // namespace

std::vector<uint8_t> serialize(const TerminalStatePacket& packet) {
  assert(packet.firewalls.size() <= TERMINAL_FIREWALLS_MAX);
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);
  writeUint32(buffer, packet.ackSequence);
  for (uint8_t v : {packet.open, packet.channel, packet.flags, packet.searching,
                    packet.fizzled, packet.offGhost, packet.validLength,
                    packet.outOfRange}) {
    writeUint8(buffer, v);
  }
  writeUint8(buffer, static_cast<uint8_t>(packet.streak & 0xFF));
  writeUint8(buffer, static_cast<uint8_t>(packet.streak >> 8));
  for (const std::string* text :
       {&packet.target, &packet.body, &packet.ghost, &packet.goesTo,
        &packet.message, &packet.query}) {
    writeText(buffer, *text);
  }
  writeUint8(buffer, static_cast<uint8_t>(packet.firewalls.size()));
  for (uint32_t id : packet.firewalls) writeUint32(buffer, id);
  return buffer;
}

bool deserialize(const uint8_t* data, size_t size, TerminalStatePacket& out) {
  if (size < 1 || data[0] != static_cast<uint8_t>(PacketType::TerminalState)) {
    return false;
  }
  TextReader in{data, size};
  out.playerId = in.u32();
  out.ackSequence = in.u32();
  for (uint8_t* v :
       {&out.open, &out.channel, &out.flags, &out.searching, &out.fizzled,
        &out.offGhost, &out.validLength, &out.outOfRange}) {
    *v = in.u8();
  }
  out.streak = in.u8();
  out.streak = static_cast<uint16_t>(out.streak | in.u8() << 8);
  for (std::string* text : {&out.target, &out.body, &out.ghost, &out.goesTo,
                            &out.message, &out.query}) {
    *text = in.text();
  }
  const size_t count = in.u8();
  out.firewalls.clear();
  for (size_t i = 0; in.ok && i < count; i++) out.firewalls.push_back(in.u32());
  return in.ok && in.at == size && count <= TERMINAL_FIREWALLS_MAX &&
         out.validLength <= out.body.size();
}

std::vector<uint8_t> serialize(const TerminalNamesPacket& packet) {
  assert(packet.names.size() <= TERMINAL_NAMES_MAX);
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, static_cast<uint8_t>(packet.names.size()));
  for (const auto& n : packet.names) {
    writeUint32(buffer, n.id);
    writeUint8(buffer, n.enemy);
    writeText(buffer, n.name);
  }
  return buffer;
}

bool deserialize(const uint8_t* data, size_t size, TerminalNamesPacket& out) {
  if (size < 1 || data[0] != static_cast<uint8_t>(PacketType::TerminalNames)) {
    return false;
  }
  TextReader in{data, size};
  const size_t count = in.u8();
  if (count > TERMINAL_NAMES_MAX) return false;
  out.names.clear();
  for (size_t i = 0; in.ok && i < count; i++) {
    TerminalNamesPacket::Name n;
    n.id = in.u32();
    n.enemy = in.u8();
    n.name = in.text();
    out.names.push_back(std::move(n));
  }
  return in.ok && in.at == size;
}

std::vector<uint8_t> serialize(const CombatLogPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.kind);
  writeUint32(buffer, packet.heroId);
  writeUint32(buffer, packet.sourceId);
  writeFloat(buffer, packet.amount);
  writeFloat(buffer, packet.healthAfter);
  for (char c : packet.who) writeUint8(buffer, static_cast<uint8_t>(c));
  for (char c : packet.what) writeUint8(buffer, static_cast<uint8_t>(c));
  assert(buffer.size() == COMBAT_LOG_BYTES);
  return buffer;
}

CombatLogPacket deserializeCombatLog(const uint8_t* data, size_t size) {
  assert(size >= COMBAT_LOG_BYTES);
  assert(data[0] == static_cast<uint8_t>(PacketType::CombatLog));
  (void)size;
  CombatLogPacket packet;
  packet.kind = data[1];
  packet.heroId = readUint32(data + 2);
  packet.sourceId = readUint32(data + 6);
  packet.amount = readFloat(data + 10);
  packet.healthAfter = readFloat(data + 14);
  std::memcpy(packet.who, data + 18, COMBAT_LOG_NAME);
  std::memcpy(packet.what, data + 18 + COMBAT_LOG_NAME, COMBAT_LOG_NAME);
  packet.who[COMBAT_LOG_NAME - 1] = 0;  // a name always ends
  packet.what[COMBAT_LOG_NAME - 1] = 0;
  return packet;
}

std::vector<uint8_t> serialize(const BuildFieldStationPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  return buffer;
}

BuildFieldStationPacket deserializeBuildFieldStation(const uint8_t* data,
                                                     size_t size) {
  assert(size >= 1);
  assert(data[0] == static_cast<uint8_t>(PacketType::BuildFieldStation));
  (void)size;
  return BuildFieldStationPacket();
}

std::vector<uint8_t> serialize(const DebugCommandPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.command);
  writeUint8(buffer, packet.arg);
  return buffer;
}

DebugCommandPacket deserializeDebugCommand(const uint8_t* data, size_t size) {
  assert(size >= 3);
  assert(data[0] == static_cast<uint8_t>(PacketType::DebugCommand));
  DebugCommandPacket packet;
  packet.command = readUint8(data + 1);
  packet.arg = readUint8(data + 2);
  return packet;
}

std::vector<uint8_t> serialize(const MapInfoPacket& packet) {
  assert(!packet.path.empty() && packet.path.size() <= MAP_INFO_PATH_MAX);
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint8(buffer, packet.mode);
  writeUint8(buffer, static_cast<uint8_t>(packet.path.size()));
  buffer.insert(buffer.end(), packet.path.begin(), packet.path.end());
  return buffer;
}

MapInfoPacket deserializeMapInfo(const uint8_t* data, size_t size) {
  assert(size >= 3);
  assert(data[0] == static_cast<uint8_t>(PacketType::MapInfo));
  MapInfoPacket packet;
  packet.mode = data[1];
  const size_t length = data[2];
  assert(length > 0 && length <= MAP_INFO_PATH_MAX && size >= 3 + length);
  packet.path.assign(reinterpret_cast<const char*>(data + 3), length);
  return packet;
}

std::vector<uint8_t> serialize(const LobbyCursorPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);
  writeUint8(buffer, packet.hoverId);
  writeUint8(buffer, packet.pickId);
  assert(buffer.size() == LOBBY_CURSOR_SIZE);
  return buffer;
}

LobbyCursorPacket deserializeLobbyCursor(const uint8_t* data, size_t size) {
  assert(size == LOBBY_CURSOR_SIZE);
  assert(data[0] == static_cast<uint8_t>(PacketType::LobbyCursor));
  LobbyCursorPacket packet;
  packet.playerId = readUint32(data + 1);
  packet.hoverId = readUint8(data + 5);
  packet.pickId = readUint8(data + 6);
  return packet;
}

std::vector<uint8_t> serialize(const MeterLedgerPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.heroId);
  writeUint16(buffer, packet.run);
  uint8_t count = 0;
  for (int i = 0; i < METER_SOURCES; i++) {
    if (packet.damage[i] || packet.healing[i] || packet.threat[i] ||
        packet.interrupts[i]) {
      count++;
    }
  }
  writeUint8(buffer, count);
  for (int i = 0; i < METER_SOURCES; i++) {
    if (!(packet.damage[i] || packet.healing[i] || packet.threat[i] ||
          packet.interrupts[i])) {
      continue;
    }
    writeUint8(buffer, static_cast<uint8_t>(i));
    writeUint32(buffer, packet.damage[i]);
    writeUint32(buffer, packet.healing[i]);
    writeUint32(buffer, packet.threat[i]);
    writeUint16(buffer, packet.interrupts[i]);
  }
  assert(buffer.size() == METER_LEDGER_HEAD + count * METER_LEDGER_ENTRY);
  return buffer;
}

MeterLedgerPacket deserializeMeterLedger(const uint8_t* data, size_t size) {
  assert(size >= METER_LEDGER_HEAD);
  assert(data[0] == static_cast<uint8_t>(PacketType::MeterLedger));
  MeterLedgerPacket packet;
  packet.heroId = readUint32(data + 1);
  packet.run = readUint16(data + 5);
  const size_t count = readUint8(data + 7);
  assert(count <= static_cast<size_t>(METER_SOURCES));
  assert(size == METER_LEDGER_HEAD + count * METER_LEDGER_ENTRY);
  size_t at = METER_LEDGER_HEAD;
  for (size_t n = 0; n < count; n++) {
    const int i = readUint8(data + at);
    assert(i < METER_SOURCES);
    packet.damage[i] = readUint32(data + at + 1);
    packet.healing[i] = readUint32(data + at + 5);
    packet.threat[i] = readUint32(data + at + 9);
    packet.interrupts[i] = readUint16(data + at + 13);
    at += METER_LEDGER_ENTRY;
  }
  return packet;
}

namespace {
void writeToken(std::vector<uint8_t>& buffer, uint64_t token) {
  writeUint32(buffer, static_cast<uint32_t>(token & 0xffffffffu));
  writeUint32(buffer, static_cast<uint32_t>(token >> 32));
}
uint64_t readToken(const uint8_t* data) {
  return static_cast<uint64_t>(readUint32(data)) |
         (static_cast<uint64_t>(readUint32(data + 4)) << 32);
}
}  // namespace

std::vector<uint8_t> serialize(const HelloPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeToken(buffer, packet.token);
  assert(buffer.size() == HELLO_SIZE);
  return buffer;
}

HelloPacket deserializeHello(const uint8_t* data, size_t size) {
  assert(size == HELLO_SIZE);
  assert(data[0] == static_cast<uint8_t>(PacketType::Hello));
  HelloPacket packet;
  packet.token = readToken(data + 1);
  return packet;
}

std::vector<uint8_t> serialize(const WelcomePacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeToken(buffer, packet.token);
  assert(buffer.size() == WELCOME_SIZE);
  return buffer;
}

WelcomePacket deserializeWelcome(const uint8_t* data, size_t size) {
  assert(size == WELCOME_SIZE);
  assert(data[0] == static_cast<uint8_t>(PacketType::Welcome));
  WelcomePacket packet;
  packet.token = readToken(data + 1);
  return packet;
}

std::vector<uint8_t> serialize(const RejoinedPacket& packet) {
  std::vector<uint8_t> buffer;
  writeUint8(buffer, static_cast<uint8_t>(packet.type));
  writeUint32(buffer, packet.playerId);
  writeUint8(buffer, packet.characterId);
  writeToken(buffer, packet.token);
  assert(buffer.size() == REJOINED_SIZE);
  return buffer;
}

RejoinedPacket deserializeRejoined(const uint8_t* data, size_t size) {
  assert(size == REJOINED_SIZE);
  assert(data[0] == static_cast<uint8_t>(PacketType::Rejoined));
  RejoinedPacket packet;
  packet.playerId = readUint32(data + 1);
  packet.characterId = readUint8(data + 5);
  packet.token = readToken(data + 6);
  return packet;
}
