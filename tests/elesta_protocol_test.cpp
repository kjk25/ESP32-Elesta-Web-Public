#include "../include/elesta_protocol.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>

int main(int argc, char **argv) {
  const std::array<uint8_t, 6> ww_points = {0x15,0xD8,0xFF,0xFF,0xFF,0xFF};
  const std::array<uint8_t, 20> ww_write = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x0B,0xF4,0xE0,0x00,0x21,
      0x15,0xD8,0xFF,0xFF,0xFF,0xFF,0x28,0x71,0x04};
  assert(elesta::ww_schedule_write_request(0, ww_points) == ww_write);
  assert(elesta::valid_schedule(ww_points));
  // User capture 583515: three WW windows on Monday.
  const std::array<uint8_t, 6> ww_three_points = {0x15,0x9C,0x22,0xCD,0x52,0xD6};
  const std::array<uint8_t, 20> ww_three_write = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x0B,0xF4,0xE0,0x00,0x21,
      0x15,0x9C,0x22,0xCD,0x52,0xD6,0x54,0x36,0x04};
  assert(elesta::valid_schedule(ww_three_points));
  assert(elesta::ww_schedule_write_request(0, ww_three_points) == ww_three_write);
  assert(elesta::valid_schedule({0x00,0xE0,0xFF,0xFF,0xFF,0xFF})); // 00:00–24:00
  assert(elesta::valid_schedule({0xFF,0xFF,0xFF,0xFF,0xFF,0xFF}));
  assert(!elesta::valid_schedule({0x15,0x14,0xFF,0xFF,0xFF,0xFF}));
  assert(!elesta::valid_schedule({0x15,0xD8,0x20,0xD9,0xFF,0xFF})); // overlap
  assert(!elesta::valid_schedule({0xFF,0xFF,0x15,0xD8,0xFF,0xFF}));
  elesta::Parser ww_parser;
  int ww_messages = 0;
  const std::array<uint8_t, 15> ww_ack = {
      0x01,0x35,0x00,0x01,0x00,0x34,0x06,0xF9,0xE0,0x00,0x21,0x00,0xAB,0xF6,0x04};
  for (uint8_t byte : ww_ack) ww_parser.feed_message(byte, [&](const elesta::Message &m) {
    assert(m.kind == elesta::MessageKind::ScheduleAck && m.schedule_day == 0 && m.schedule_status == 0);
    ++ww_messages;
  });
  const std::array<uint8_t, 20> ww_read = {
      0x01,0x35,0x00,0x01,0x00,0x34,0x0B,0xF4,0xE0,0x00,0x21,
      0x14,0xD8,0xFF,0xFF,0xFF,0xFF,0x6D,0xD1,0x04};
  for (uint8_t byte : ww_read) ww_parser.feed_message(byte, [&](const elesta::Message &m) {
    assert(m.kind == elesta::MessageKind::ScheduleDomain && m.schedule_day == 0);
    assert(m.schedule_points[0] == 0x14 && m.schedule_points[1] == 0xD8);
    ++ww_messages;
  });
  assert(ww_messages == 2);
  const std::array<uint8_t, 20> zone1_read = {
      0x01,0x35,0x00,0x01,0x01,0x35,0x0B,0xF4,0xE0,0x00,0x21,
      0x18,0xCC,0xFF,0xFF,0xFF,0xFF,0xEB,0x6E,0x04};
  int zone1_messages = 0;
  for (uint8_t byte : zone1_read) ww_parser.feed_message(byte, [&](const elesta::Message &m) {
    assert(m.kind == elesta::MessageKind::ScheduleDomain && m.schedule_channel == 1 && m.schedule_day == 0);
    assert(m.schedule_points[0] == 0x18 && m.schedule_points[1] == 0xCC);
    ++zone1_messages;
  });
  assert(zone1_messages == 1);
  const auto zone1_request = elesta::schedule_read_request(1, 0);
  assert(zone1_request[4] == 1 && zone1_request[5] == 0x0D);
  assert(zone1_request[11] == 0x77 && zone1_request[12] == 0xF3);
  const auto zone1_write = elesta::schedule_write_request(1, 0, ww_three_points);
  assert(zone1_write[4] == 1 && zone1_write[5] == 0x0D);
  // The header route is outside the CRC: payload and CRC equal the WW frame.
  for (size_t i = 6; i < zone1_write.size(); ++i) assert(zone1_write[i] == ww_three_write[i]);
  const std::array<uint8_t, 14> known_request = {
      0x01,0x35,0x38,0x01,0x0B,0x07,0x05,0xFA,0x32,0x00,0x29,0xCA,0x3F,0x04};
  assert(elesta::read_request(0x0029) == known_request);
  assert(elesta::header_checksum(0x38, 0x0B) == 0x07);
  assert(elesta::header_checksum(0x38, 0x00) == 0x0C);
  const std::array<uint8_t, 14> room_frost_request = {
      0x01,0x35,0x38,0x01,0x01,0x0D,0x05,0xFA,0x32,0x00,0x3C,0x88,0xAB,0x04};
  assert(elesta::read_request(0x003C) == room_frost_request);
  assert(elesta::read_request(0x003D)[4] == 0x01);
  assert(elesta::read_request(0x003E)[4] == 0x01);
  assert(elesta::write_float_request(0x003E, 24.0f)[4] == 0x01);
  elesta::Parser room_parser;
  int room_received = 0;
  const std::array<uint8_t, 19> room_normal_reply = {
      0x01,0x35,0x00,0x01,0x01,0x35,0x0A,0xF5,0x70,0x00,0x3E,
      0x41,0xC0,0x00,0x00,0x00,0xE0,0xDA,0x04};
  for (uint8_t byte : room_normal_reply) room_parser.feed(byte, [&](const elesta::Reading &r) {
    assert(r.reg == 0x003E && r.route == 0x01 && r.value == 24.0f);
    ++room_received;
  });
  assert(room_received == 1);
  const std::array<uint8_t, 14> ww_frost_request = {
      0x01,0x35,0x38,0x01,0x15,0x19,0x05,0xFA,0x32,0x00,0x46,0x57,0x76,0x04};
  assert(elesta::read_request(0x0046) == ww_frost_request);
  const std::array<uint8_t, 14> ww_active_request = {
      0x01,0x35,0x38,0x01,0x15,0x19,0x05,0xFA,0x32,0x00,0xCF,0x57,0xD7,0x04};
  assert(elesta::read_request(0x00CF) == ww_active_request);
  assert(elesta::read_request(0x0003)[4] == 0x15);
  assert(elesta::read_request(0x0004)[4] == 0x15);
  const std::array<uint8_t, 14> type_request = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x05,0xFA,0x32,0x00,0xCB,0x17,0x53,0x04};
  assert(elesta::read_request(0x00CB) == type_request);
  assert(elesta::read_request(0x00DB)[4] == 0);
  for (uint16_t reg = 0x0046; reg <= 0x0049; ++reg) {
    assert(elesta::read_request(reg)[4] == 0x15);
    assert(elesta::write_float_request(reg, 48.0f)[4] == 0x15);
  }
  const std::array<uint8_t, 19> ww_legionella_reply = {
      0x01,0x35,0x00,0x01,0x15,0x21,0x0A,0xF5,0x70,0x00,0x49,
      0x42,0x82,0x00,0x00,0x01,0x10,0x00,0x04};
  int ww_legionella_received = 0;
  for (uint8_t byte : ww_legionella_reply) room_parser.feed(byte, [&](const elesta::Reading &r) {
    assert(r.reg == 0x0049 && r.route == 0x15 && r.value == 65.0f && r.status == 1);
    assert(!elesta::is_unavailable_target_value(r));
    ++ww_legionella_received;
  });
  assert(ww_legionella_received == 1);
  const uint16_t registers[] = {0x000A,0x000E,0x0018,0x003C,0x0046};
  const uint16_t checksums[] = {0xDE3E,0x9EBA,0xEC4D,0x88AB,0x5776};
  for (size_t i = 0; i < 5; ++i) {
    const auto request = elesta::read_request(registers[i]);
    assert(request[9] == 0 && request[10] == registers[i]);
    assert(((uint16_t(request[11]) << 8) | request[12]) == checksums[i]);
  }
  const auto write_request = elesta::write_float_request(0x0001, 20.30f);
  assert(write_request[0] == 0x01 && write_request[1] == 0x35 && write_request[2] == 0x38);
  assert(write_request[5] == (write_request[1] ^ write_request[2] ^ write_request[3] ^ write_request[4]));
  assert(write_request[6] == 0x09 && write_request[7] == 0xF6 && write_request[8] == 0x33);
  assert(write_request[9] == 0x00 && write_request[10] == 0x01);
  assert(write_request[11] == 0x41 && write_request[12] == 0xA2 &&
         write_request[13] == 0x66 && write_request[14] == 0x66);
  assert(((uint16_t(write_request[15]) << 8) | write_request[16]) ==
         elesta::crc16(write_request.data() + 6, 9));
  assert(write_request[17] == 0x04);
  const std::array<uint8_t, 18> baud_write_request = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x09,0xF6,0x30,0x00,0x89,
      0x46,0x0F,0xC0,0x00,0xAF,0xDB,0x04};
  assert(elesta::write_parameter_request(0x0089, 9200.0f) == baud_write_request);
    const std::array<uint8_t, 18> select_error_clear = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x09,0xF6,0x30,0x01,0x2B,
      0x00,0x00,0x00,0x00,0xF7,0xFC,0x04};
    const std::array<uint8_t, 18> clear_error_memory = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x09,0xF6,0x30,0x00,0xC9,
      0x41,0x00,0x00,0x00,0xD5,0xFB,0x04};
    assert(elesta::write_parameter_request(0x012B, 0.0f) == select_error_clear);
    assert(elesta::write_parameter_request(0x00C9, 8.0f) == clear_error_memory);
  const std::array<uint8_t, 14> known_clock_read = {
      0x01,0x35,0x38,0x01,0x00,0x0C,0x05,0xFA,0xE1,0x00,0x0A,0xE2,0xFA,0x04};
  assert(elesta::clock_domain_read_request() == known_clock_read);
  const auto clock_write = elesta::clock_domain_write_request(2026, 10, 2, 20, 55, 5);
  assert(clock_write[0] == 0x01 && clock_write[1] == 0x35 && clock_write[2] == 0x38);
  assert(clock_write[4] == 0x00 && clock_write[5] == 0x0C);
  assert(clock_write[6] == 0x0D && clock_write[7] == 0xF2 && clock_write[8] == 0xE0);
  assert(clock_write[9] == 0x00 && clock_write[10] == 0x0A);
  assert(clock_write[13] == 0x1A && clock_write[14] == 0x0A && clock_write[15] == 0x02);
  assert(clock_write[16] == 0x14 && clock_write[17] == 0x37 && clock_write[18] == 0x05);
  assert(((uint16_t(clock_write[19]) << 8) | clock_write[20]) ==
         elesta::crc16(clock_write.data() + 6, 13));
  assert(clock_write[21] == 0x04);
  const std::vector<uint8_t> answer = {
      0x01,0x35,0x00,0x01,0x01,0x35,0x0A,0xF5,0x70,0x00,0x0A,
      0x41,0xB4,0x51,0xEC,0x00,0x7D,0x52,0x04};
  elesta::Parser parser;
  size_t count = 0;
  auto receive = [&](const elesta::Reading &r) {
    assert(r.reg == 0x000A && r.payload == 0x41B451EC && r.status == 0);
    assert(std::fabs(r.value - 22.54f) < 0.001f);
    ++count;
  };
  // Split input, no callback before completion.
  for (size_t i = 0; i < 9; ++i) parser.feed(answer[i], receive);
  assert(count == 0);
  for (size_t i = 9; i < answer.size(); ++i) parser.feed(answer[i], receive);
  assert(count == 1);
  // Noise, request echo, bad CRC, then two adjacent complete answers.
  for (uint8_t b : std::array<uint8_t, 5>{0xFF,0x04,0x01,0x00,0x35}) parser.feed(b, receive);
  for (auto b : known_request) parser.feed(b, receive);
  auto broken = answer;
  broken[12] ^= 1;
  for (auto b : broken) parser.feed(b, receive);
  assert(count == 1);
  for (int i = 0; i < 2; ++i) for (auto b : answer) parser.feed(b, receive);
  assert(count == 3);
  // Truncation followed by a valid telegram must resynchronize.
  for (size_t i = 0; i < 12; ++i) parser.feed(answer[i], receive);
  for (auto b : answer) parser.feed(b, receive);
  assert(count == 4);
  // Embedded 0x04 in CRC is data, not an end delimiter.
  const std::vector<uint8_t> embedded_end = {
      0x01,0x35,0x00,0x01,0x15,0x21,0x0A,0xF5,0x70,0x00,0x49,
      0x42,0x70,0x00,0x00,0x00,0x72,0x04,0x04};
  size_t embedded_count = 0;
  for (auto b : embedded_end) parser.feed(b, [&](const elesta::Reading &r) {
    assert(r.reg == 0x0049 && r.value == 60.0f);
    ++embedded_count;
  });
  assert(embedded_count == 1);

  std::vector<uint8_t> clock_domain = {
      0x01,0x35,0x00,0x01,0x00,0x34,0x0D,0xF2,0xE0,0x00,0x0A,
      0x00,0x00,0x26,0x0A,0x02,0x14,0x37,0x05,0x00,0x00,0x04};
  const uint16_t clock_crc = elesta::crc16(clock_domain.data() + 6, 13);
  clock_domain[19] = static_cast<uint8_t>(clock_crc >> 8);
  clock_domain[20] = static_cast<uint8_t>(clock_crc);
  size_t message_readings = 0;
  size_t message_clocks = 0;
  elesta::Parser message_parser;
  for (auto b : answer) message_parser.feed_message(b, [&](const elesta::Message &message) {
    assert(message.kind == elesta::MessageKind::DataPoint);
    assert(message.reading.reg == 0x000A);
    ++message_readings;
  });
  for (auto b : clock_domain) message_parser.feed_message(b, [&](const elesta::Message &message) {
    assert(message.kind == elesta::MessageKind::ClockDomain);
    assert(message.clock.year == 2038);
    assert(message.clock.month == 10);
    assert(message.clock.day == 2);
    assert(message.clock.hour == 20);
    assert(message.clock.minute == 55);
    assert(message.clock.second == 5);
    ++message_clocks;
  });
  assert(message_readings == 1);
  assert(message_clocks == 1);

  // Actual controller response: only this exact buffer-target combination is unavailable.
  const std::vector<uint8_t> unavailable_target = {
      0x01,0x35,0x00,0x01,0x0B,0x3F,0x0A,0xF5,0x70,0x00,0x19,
      0x43,0xA3,0xD5,0xC3,0x01,0x46,0x5C,0x04};
  size_t unavailable_count = 0;
  for (auto b : unavailable_target) parser.feed(b, [&](const elesta::Reading &r) {
    assert(std::fabs(r.value - 327.67f) < 0.001f);
    assert(elesta::is_unavailable_buffer_target(r));
    auto other = r;
    other.reg = 0x0018;
    assert(!elesta::is_unavailable_buffer_target(other));
    other = r;
    other.status = 0;
    assert(!elesta::is_unavailable_buffer_target(other));
    other = r;
    other.payload = 0x42340000;
    other.value = 45.0f;
    assert(!elesta::is_unavailable_buffer_target(other));
    auto generic = r;
    generic.payload = 0;
    generic.value = 327.67f;
    assert(elesta::is_unavailable_target_value(generic));
    generic.reg = 0x0018;
    assert(!elesta::is_unavailable_target_value(generic));
    ++unavailable_count;
  });
  assert(unavailable_count == 1);

  if (argc != 2) {
    std::cout << "PASS: request vectors, float decoding, split/adjacent frames, corruption, "
                 "resynchronization, embedded delimiter, unified messages, unavailable target; "
                 "replay skipped (pass .test-output/elesta-rx-test.bin to enable)\n";
    return 0;
  }

  // Replay all captured RX chunks as a continuous byte stream.
  std::ifstream input(argv[1], std::ios::binary);
  assert(input.good());
  elesta::Parser replay;
  size_t readings = 0;
  char byte;
  while (input.get(byte)) replay.feed(static_cast<uint8_t>(byte),
      [&](const elesta::Reading &) { ++readings; });
  assert(readings >= 2206);
  std::cout << "PASS: request vectors, float decoding, split/adjacent frames, corruption, "
               "resynchronization, embedded delimiter, unified messages, unavailable target; replay readings="
            << readings << '\n';
}
