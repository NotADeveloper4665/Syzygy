#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace syzygy {
// Preserve GSO for small frames while limiting large-frame bursts. The shared
// sender retains its legacy batching when several sessions compete.
inline size_t udp_batch_packets(size_t packet_bytes, uint64_t frame_packets, bool shared) {
  if (!packet_bytes) return 1;
  const size_t budget = shared ? 64 * 1024 : frame_packets > 32 ? 12 * 1024 : 24 * 1024;
  return std::clamp<size_t>(budget / packet_bytes, 1, 64);
}

// Rebase the origin, not just the current deadline, so later batches cannot
// spend accumulated timing debt as an immediate catch-up burst.
inline bool rebase_udp_deadline(std::chrono::steady_clock::time_point& origin,
                                std::chrono::steady_clock::time_point due,
                                std::chrono::steady_clock::time_point now) {
  if (now - due <= std::chrono::milliseconds(1)) return false;
  origin += now - due;
  return true;
}

// Standard UDP pacing: reserve half a frame interval for capture/encode and
// other work, shorten the budget as queued work ages, and never deliberately
// slow a backlogged sender. Rates include all estimated wire bytes.
struct udp_frame_pacer {
  uint64_t packet_bytes;
  uint64_t wire_kbps;
  static constexpr uint64_t ceiling_kbps = 800000;
  udp_frame_pacer(int video_kbps, int fps, uint64_t wire_bytes,
                  uint64_t packet_size, std::chrono::microseconds queue_age,
                  bool shared):
      packet_bytes(packet_size), wire_kbps(ceiling_kbps) {
    if (shared || video_kbps <= 0 || fps <= 0 || !wire_bytes || !packet_size) return;
    const auto frame_us = std::max<int64_t>(1, 1000000 / fps);
    const auto budget_us = frame_us / 2 - std::max<int64_t>(0, queue_age.count());
    if (budget_us <= 0) return;
    // The larger of bitrate headroom and a per-frame deadline determines
    // the minimum useful rate; big IDRs may therefore run faster than P-frames.
    const auto nominal = static_cast<long double>(video_kbps) * 2.0L;
    const auto deadline_rate = static_cast<long double>(wire_bytes) * 8000.0L / budget_us;
    wire_kbps = static_cast<uint64_t>(std::ceil(std::clamp(
      std::max(nominal, deadline_rate), 25000.0L, static_cast<long double>(ceiling_kbps))));
  }
  std::chrono::nanoseconds offset(uint64_t packets) const {
    return std::chrono::nanoseconds(static_cast<int64_t>(std::ceil(
      static_cast<long double>(packets) * packet_bytes * 8000000.0L / wire_kbps)));
  }
};

inline size_t parity_shards(size_t data, size_t percentage, size_t minimum) {
  return percentage ? std::max((data * percentage + 99) / 100, minimum) : 0;
}

// Video kbps describes encoded payload, not the padded/FEC/encrypted wire bytes.
// Freeze the rate for each frame so telemetry cannot stretch an in-flight frame.
struct wan_frame_pacer {
  uint64_t packet_bytes;
  int64_t wire_kbps;
  wan_frame_pacer(int video_kbps, uint64_t video_bytes, uint64_t wire_bytes, uint64_t packet_size):
      packet_bytes(packet_size), wire_kbps(video_kbps > 0 && video_bytes && wire_bytes ?
        static_cast<int64_t>(std::ceil(static_cast<long double>(video_kbps) * wire_bytes * 1.10L / video_bytes)) : 0) {}
  std::chrono::microseconds offset(uint64_t packets) const {
    return wire_kbps > 0 ? std::chrono::microseconds((packets * packet_bytes * 8000 + wire_kbps - 1) / wire_kbps) :
                          std::chrono::microseconds::max();
  }
  bool fits_frame(uint64_t packets) const { return wire_kbps > 0 && offset(packets) <= std::chrono::milliseconds(50); }
  static bool backlog(std::chrono::steady_clock::time_point captured, std::chrono::steady_clock::time_point now) {
    return now - captured > std::chrono::milliseconds(100);
  }
};
}
