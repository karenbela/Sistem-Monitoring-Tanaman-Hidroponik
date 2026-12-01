#pragma once
// Float switch + tap-water solenoid (via relay) state machine for one NFT reservoir.
// Pure C++ (no Arduino dependency) so it can be unit-tested on a PC.
//
// Behaviour:
//  - The valve is CLOSED at boot and in every uncertain situation.
//  - Float NOT floating (debounced) -> open the valve (refill from tap).
//  - Float floating again (debounced) -> close the valve, emit SELESAI event with duration.
//  - Valve open longer than max_open_ms -> force close and latch GANGGUAN (fault) until reset():
//    protects against a stuck float / overflow. The float alone never clears a fault.
//  - After closing, wait min_closed_ms before opening again (prevents relay chatter).
//  - All time arithmetic is unsigned, so millis() wrap-around (~49.7 days) is safe.
#include <stdint.h>

struct PelampungConfig {
  uint32_t debounce_ms = 2000;
  uint32_t max_open_ms = 600000;    // 10 min; tune to reservoir size and tap flow
  uint32_t min_closed_ms = 60000;   // 1 min
};

enum class PelampungState : uint8_t { TERTUTUP, MENGISI, GANGGUAN };
enum class PelampungEventKind : uint8_t { SELESAI, BATAS_WAKTU };

struct PelampungEvent {
  PelampungEventKind kind = PelampungEventKind::SELESAI;
  uint32_t duration_ms = 0;
};

class PelampungKatup {
 public:
  explicit PelampungKatup(const PelampungConfig &c) : cfg_(c) {}

  // Call often (e.g. every loop) with millis() and the raw float reading (true = floating).
  void update(uint32_t now, bool floatingRaw) {
    if (!started_ || floatingRaw != raw_) {
      raw_ = floatingRaw;
      rawSince_ = now;
      started_ = true;
    }
    if (static_cast<uint32_t>(now - rawSince_) >= cfg_.debounce_ms) debounced_ = raw_ ? 1 : 0;

    switch (state_) {
      case PelampungState::TERTUTUP:
        if (debounced_ == 0 && (!hasClosed_ || static_cast<uint32_t>(now - closedAt_) >= cfg_.min_closed_ms)) {
          state_ = PelampungState::MENGISI;
          openedAt_ = now;
        }
        break;
      case PelampungState::MENGISI:
        if (static_cast<uint32_t>(now - openedAt_) >= cfg_.max_open_ms) {
          close(now, PelampungEventKind::BATAS_WAKTU);
          state_ = PelampungState::GANGGUAN;
        } else if (debounced_ == 1) {
          close(now, PelampungEventKind::SELESAI);
          state_ = PelampungState::TERTUTUP;
        }
        break;
      case PelampungState::GANGGUAN:
        break;  // valve stays closed until reset()
    }
  }

  // Clears a latched fault (e.g. after the operator checked the reservoir). Valve stays closed.
  void reset(uint32_t now) {
    state_ = PelampungState::TERTUTUP;
    hasClosed_ = true;
    closedAt_ = now;
  }

  // Restores a fault that was latched before a reboot (persisted by the caller). Valve stays closed.
  void latchFault() { state_ = PelampungState::GANGGUAN; }

  bool valveOpen() const { return state_ == PelampungState::MENGISI; }
  PelampungState state() const { return state_; }
  int floatDebounced() const { return debounced_; }     // -1 unknown, 1 floating, 0 low
  int valveReported() const { return valveOpen() ? 1 : 0; }

  bool takeEvent(PelampungEvent &out) {
    if (!eventPending_) return false;
    out = event_;
    eventPending_ = false;
    return true;
  }

 private:
  void close(uint32_t now, PelampungEventKind kind) {
    event_.kind = kind;
    event_.duration_ms = static_cast<uint32_t>(now - openedAt_);
    eventPending_ = true;
    hasClosed_ = true;
    closedAt_ = now;
  }

  PelampungConfig cfg_;
  PelampungState state_ = PelampungState::TERTUTUP;
  bool started_ = false;
  bool raw_ = true;
  uint32_t rawSince_ = 0;
  int debounced_ = -1;
  uint32_t openedAt_ = 0;
  bool hasClosed_ = false;
  uint32_t closedAt_ = 0;
  bool eventPending_ = false;
  PelampungEvent event_;
};
