// Torn analog frames are not shown (from fpvDROID's radio/frame_gate.h).
//
// Sits between the analog decoder and the screen. After a hole in the stream (a restart, a lost bank) the picture
// the decoder is in, and the next while it re-phases, are torn: those kFrames pictures go nowhere and the screen
// keeps the last whole one. At most once every kEveryMs, so a stream with holes several times a second shows torn
// pictures rather than a frozen one (at most 4 pictures a second are hidden). A picture that comes in strips
// (PictureOpts::strips) is hidden from the hole on: none of its strips goes on until kFrames pictures have
// finished (Frame::finished()).
//
// gap() and frame() come from the decode thread; the rest may be called from any thread.
#pragma once
#include <atomic>
#include <cstdint>
#include <limits>
#include <utility>

#include "video.h"

namespace kp {

class FrameGate {
public:
  static constexpr int kFrames = 2;
  static constexpr int64_t kEveryMs = 500;

  explicit FrameGate(FrameSink out) : _out(std::move(out)) {}

  void frame(const Frame &f) {
    if (_left.load(std::memory_order_relaxed) > 0) {  // in a picture that is hidden: counted once it has finished
      if (f.finished()) {
        _left--;
        _hidden++;
      }
      return;
    }
    _out(f);
  }
  // The block about to be decoded does not follow on from the one before it. now_ms: a steady clock.
  void gap(int64_t now_ms) {
    if (!_on || now_ms - _last_ms < kEveryMs) return;
    _left = kFrames;
    _last_ms = now_ms;
  }
  // Off: every picture is shown, torn or not. Pictures already marked stay hidden.
  void set_enabled(bool on) { _on = on; }
  // A new decoder: nothing waiting to be hidden.
  void clear() { _left = 0; }
  // Pictures hidden since reset_hidden().
  uint64_t hidden() const { return _hidden; }
  void reset_hidden() { _hidden = 0; }

private:
  FrameSink _out;
  std::atomic<bool> _on{true};
  std::atomic<int> _left{0};
  std::atomic<uint64_t> _hidden{0};
  int64_t _last_ms = std::numeric_limits<int64_t>::min() / 2;  // when pictures were last marked (decode thread)
};

}  // namespace kp
