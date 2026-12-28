#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace elesta {

enum class Route : uint8_t {
  DataPoint = 0x0B,
  Domain = 0x00,
};

enum class Command : uint8_t {
  ReadDataPoint = 0x32,
  WriteDataPoint = 0x33,
  DomainWrite = 0xE0,
  DomainRead = 0xE1,
};

// Verified against archiv/mitschnitte/log-esp.txt: CRC-16/XMODEM over length through payload.
inline uint16_t crc16(const uint8_t *data, size_t size) {
  uint16_t crc = 0;
  for (size_t i = 0; i < size; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (uint8_t bit = 0; bit < 8; ++bit)
      crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1;
  }
  return crc;
}

inline uint8_t header_checksum(uint8_t type, uint8_t route) {
  return static_cast<uint8_t>(0x35 ^ type ^ 0x01 ^ route);
}

template<size_t PayloadSize>
inline std::array<uint8_t, PayloadSize + 11> request_frame(Route route,
                                                           const std::array<uint8_t, PayloadSize> &payload) {
  std::array<uint8_t, PayloadSize + 11> frame = {};
  const uint8_t route_byte = static_cast<uint8_t>(route);
  frame[0] = 0x01;
  frame[1] = 0x35;
  frame[2] = 0x38;
  frame[3] = 0x01;
  frame[4] = route_byte;
  frame[5] = header_checksum(frame[2], route_byte);
  frame[6] = static_cast<uint8_t>(PayloadSize + 2);
  frame[7] = static_cast<uint8_t>(~frame[6]);
  for (size_t i = 0; i < PayloadSize; ++i) frame[8 + i] = payload[i];
  const uint16_t crc = crc16(frame.data() + 6, PayloadSize + 2);
  frame[8 + PayloadSize] = static_cast<uint8_t>(crc >> 8);
  frame[9 + PayloadSize] = static_cast<uint8_t>(crc);
  frame[10 + PayloadSize] = 0x04;
  return frame;
}

inline Route register_route(uint16_t reg) {
  // Type and application are read on route 00 in the system capture.
  if (reg == 0x00CB || reg == 0x00DB) return Route::Domain;
  if (reg == 0x0296) return Route::Domain;
  if (reg == 0x003B || reg == 0x00CD) return static_cast<Route>(0x01);
  // Room frost/reduced/normal belong to Zone 1, verified from PC capture.
  if (reg >= 0x003C && reg <= 0x003E) return static_cast<Route>(0x01);
  // WW frost/reduced/normal/Legionella use route 0x15, not schedule route 0x00.
  if ((reg >= 0x0046 && reg <= 0x0049) || reg == 0x0003 || reg == 0x0004 || reg == 0x00CF)
    return static_cast<Route>(0x15);
  return Route::DataPoint;
}

inline std::array<uint8_t, 14> read_request(uint16_t reg) {
  return request_frame(register_route(reg), std::array<uint8_t, 3>{
      static_cast<uint8_t>(Command::ReadDataPoint),
      static_cast<uint8_t>(reg >> 8),
      static_cast<uint8_t>(reg)});
}

inline std::array<uint8_t, 18> write_float_request(uint16_t reg, float value) {
  uint32_t payload = 0;
  static_assert(sizeof(float) == sizeof(uint32_t), "Requires 32-bit float");
  std::memcpy(&payload, &value, sizeof(payload));
  return request_frame(register_route(reg), std::array<uint8_t, 7>{
      static_cast<uint8_t>(Command::WriteDataPoint),
      static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg),
      static_cast<uint8_t>(payload >> 24), static_cast<uint8_t>(payload >> 16),
      static_cast<uint8_t>(payload >> 8), static_cast<uint8_t>(payload)});
}

inline std::array<uint8_t, 18> write_parameter_request(uint16_t reg, float value) {
  uint32_t payload = 0;
  static_assert(sizeof(float) == sizeof(uint32_t), "Requires 32-bit float");
  std::memcpy(&payload, &value, sizeof(payload));
  return request_frame(Route::Domain, std::array<uint8_t, 7>{
      0x30, static_cast<uint8_t>(reg >> 8), static_cast<uint8_t>(reg),
      static_cast<uint8_t>(payload >> 24), static_cast<uint8_t>(payload >> 16),
      static_cast<uint8_t>(payload >> 8), static_cast<uint8_t>(payload)});
}

inline std::array<uint8_t, 22> clock_domain_write_request(uint16_t year, uint8_t month,
                                                          uint8_t day, uint8_t hour,
                                                          uint8_t minute, uint8_t second) {
  // RDO-com domain 0x000A carries yy mm dd hh mm ss on this controller.
  return request_frame(Route::Domain, std::array<uint8_t, 11>{
      static_cast<uint8_t>(Command::DomainWrite), 0x00, 0x0A,
      0x00, 0x00, static_cast<uint8_t>(year % 100), month, day, hour, minute, second,
  });
}

inline std::array<uint8_t, 14> clock_domain_read_request() {
  return request_frame(Route::Domain, std::array<uint8_t, 3>{
      static_cast<uint8_t>(Command::DomainRead), 0x00, 0x0A});
}

struct Reading {
  uint16_t reg;
  uint32_t payload;
  float value;
  uint8_t status;  // Meaning not yet established; included in CRC and logs.
  uint8_t route;
};

struct ClockDomain {
  uint16_t year;
  uint8_t month;
  uint8_t day;
  uint8_t hour;
  uint8_t minute;
  uint8_t second;
};

inline std::array<uint8_t, 14> schedule_read_request(uint8_t channel, uint8_t day) {
  return request_frame(static_cast<Route>(channel), std::array<uint8_t, 3>{0xE1, 0x00, static_cast<uint8_t>(0x21 + day)});
}

inline std::array<uint8_t, 20> schedule_write_request(uint8_t channel, uint8_t day, const std::array<uint8_t, 6> &points) {
  return request_frame(static_cast<Route>(channel), std::array<uint8_t, 9>{0xE0, 0x00,
      static_cast<uint8_t>(0x21 + day), points[0], points[1], points[2], points[3], points[4], points[5]});
}

inline std::array<uint8_t, 14> ww_schedule_read_request(uint8_t day) {
  return schedule_read_request(0, day);
}
inline std::array<uint8_t, 20> ww_schedule_write_request(uint8_t day, const std::array<uint8_t, 6> &points) {
  return schedule_write_request(0, day, points);
}

inline bool valid_schedule(const std::array<uint8_t, 6> &points) {
  int previous = -1;
  bool ended = false;
  for (size_t i = 0; i < points.size(); i += 2) {
    if (points[i] == 0xFF && points[i + 1] == 0xFF) { ended = true; continue; }
    const int start = points[i], end = points[i + 1] & 0x7F;
    if (ended || start > 95 || points[i + 1] == 0xFF || !(points[i + 1] & 0x80) ||
        end > 96 || start >= end || start < previous) return false;
    previous = end;
  }
  return true;
}

enum class MessageKind {
  DataPoint,
  ShortReply,
  ClockDomain,
  ScheduleDomain,
  ScheduleAck,
};

struct Message {
  MessageKind kind;
  Reading reading;
  ClockDomain clock;
  uint8_t schedule_day;
  uint8_t schedule_channel;
  std::array<uint8_t, 6> schedule_points;
  uint8_t schedule_status;
};

inline bool is_unavailable_target_value(const Reading &reading) {
  // Observed on this controller: a 32-bit float value of 327.67 with status 1 means
  // "no valid value" for the selected target register. The raw payload is not the
  // only reliable signal because some firmware paths produce the same value without
  // preserving the original payload bytes.
  const bool value_matches = std::isfinite(reading.value) &&
                             std::fabs(reading.value - 327.67f) < 0.01f;
  const bool payload_matches = reading.payload == 0x43A3D5C3;

  return reading.status == 0x01 &&
         ((value_matches && (reading.reg == 0x0004 || reading.reg == 0x0019)) ||
          (payload_matches && (reading.reg == 0x0004 || reading.reg == 0x0019)));
}

inline bool is_unavailable_buffer_target(const Reading &reading) {
  return is_unavailable_target_value(reading);
}

class Parser {
 public:
  // Feed a continuous stream. UART debug chunks are not telegram boundaries.
  template<typename Callback> void feed(uint8_t byte, Callback on_reading) {
    feed_message(byte, [&](const Message &message) {
      if (message.kind == MessageKind::DataPoint || message.kind == MessageKind::ShortReply) {
        on_reading(message.reading);
      }
    });
  }

  template<typename Callback> void feed_clock(uint8_t byte, Callback on_clock) {
    feed_message(byte, [&](const Message &message) {
      if (message.kind == MessageKind::ClockDomain) {
        on_clock(message.clock);
      }
    });
  }

  template<typename Callback> void feed_message(uint8_t byte, Callback on_message) {
    buffer_.push_back(byte);
    while (!buffer_.empty()) {
      if (buffer_[0] != 0x01) { discard_byte_(); continue; }
      if (buffer_.size() < 6) return;
      if (buffer_[1] != 0x35 || (buffer_[2] != 0x00 && buffer_[2] != 0x38) ||
          buffer_[3] != 0x01 ||
          buffer_[5] != (buffer_[1] ^ buffer_[2] ^ buffer_[3] ^ buffer_[4])) {
        discard_byte_();
        continue;
      }
      if (buffer_.size() < 8) return;
      if (buffer_[6] < 3 || buffer_[7] != static_cast<uint8_t>(~buffer_[6])) {
        discard_byte_();
        continue;
      }
      const size_t length = static_cast<size_t>(buffer_[6]) + 9;
      if (buffer_.size() < length) return;
      const uint16_t expected = (uint16_t(buffer_[length - 3]) << 8) |
                                buffer_[length - 2];
      if (buffer_[length - 1] != 0x04 ||
          crc16(buffer_.data() + 6, length - 9) != expected) {
        discard_byte_();
        continue;
      }
      Message message{};
      bool has_message = false;
      if (length == 19 && buffer_[2] == 0x00 && buffer_[8] == 0x70) {
        message.kind = MessageKind::DataPoint;
        message.reading.reg = (uint16_t(buffer_[9]) << 8) | buffer_[10];
        message.reading.route = buffer_[4];
        message.reading.payload = (uint32_t(buffer_[11]) << 24) | (uint32_t(buffer_[12]) << 16) |
                                  (uint32_t(buffer_[13]) << 8) | buffer_[14];
        static_assert(sizeof(float) == sizeof(uint32_t), "Requires 32-bit float");
        std::memcpy(&message.reading.value, &message.reading.payload, sizeof(message.reading.value));
        message.reading.status = buffer_[15];
        has_message = true;
      } else if (length == 15 && buffer_[2] == 0x00 && buffer_[8] == 0x14) {
        message.kind = MessageKind::ShortReply;
        message.reading.reg = (uint16_t(buffer_[9]) << 8) | buffer_[10];
        message.reading.payload = 0;
        message.reading.value = NAN;
        message.reading.route = buffer_[4];
        message.reading.status = buffer_[11];
        has_message = true;
      } else if ((length == 20 || length == 15) && buffer_[2] == 0x00 &&
                 buffer_[4] <= 0x01 && buffer_[8] == 0xE0 && buffer_[9] == 0x00 &&
                 buffer_[10] >= 0x21 && buffer_[10] <= 0x27) {
        message.schedule_day = buffer_[10] - 0x21;
        message.schedule_channel = buffer_[4];
        message.kind = length == 20 ? MessageKind::ScheduleDomain : MessageKind::ScheduleAck;
        if (length == 20) {
          for (size_t i = 0; i < 6; ++i) message.schedule_points[i] = buffer_[11 + i];
        } else message.schedule_status = buffer_[11];
        has_message = true;
      } else if (length == 22 && buffer_[2] == 0x00 && buffer_[8] == 0xE0 &&
                 buffer_[9] == 0x00 && buffer_[10] == 0x0A) {
        message.kind = MessageKind::ClockDomain;
        message.clock.year = 2000 + buffer_[13];
        message.clock.month = buffer_[14];
        message.clock.day = buffer_[15];
        message.clock.hour = buffer_[16];
        message.clock.minute = buffer_[17];
        message.clock.second = buffer_[18];
        has_message = true;
      }
      buffer_.erase(buffer_.begin(), buffer_.begin() + length);
      if (has_message) on_message(message);
    }
  }

 private:
  void discard_byte_() { buffer_.erase(buffer_.begin()); }
  // Length is one byte: at most 264 bytes retained, even for malformed input.
  std::vector<uint8_t> buffer_;
};

}  // namespace elesta
