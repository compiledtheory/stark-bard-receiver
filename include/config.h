#pragma once

#include <IPAddress.h>
#include <cstddef>
#include <cstdint>

namespace config {

constexpr uint32_t SERIAL_BAUD = 115200;

const IPAddress LOCAL_IP(192, 168, 0, 50);
const IPAddress GATEWAY(192, 168, 0, 1);
const IPAddress SUBNET(255, 255, 255, 0);
const IPAddress DNS(192, 168, 0, 1);

constexpr uint16_t SERVER_PORT = 7878;
constexpr uint32_t TCP_TOTAL_TIMEOUT_MS = 5000;
constexpr uint32_t TCP_IDLE_TIMEOUT_MS = 2000;
constexpr uint32_t LIVE_WATCHDOG_MS = 1500;
constexpr size_t TCP_CHUNK_SIZE = 512;

} // namespace config