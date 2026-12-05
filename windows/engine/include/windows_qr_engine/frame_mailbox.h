#pragma once

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <utility>

#include "windows_qr_engine/types.h"

namespace windows_qr_scanner {

/// Thread-safe, latest-frame-wins mailbox decoupling camera capture from
/// asynchronous QR decoding.
///
/// If the decoder is still busy processing frame N, any newly published frames
/// overwrite the single staging slot in place instead of queuing up. Swapping
/// the staging slot with the worker's buffer keeps steady-state allocations at
/// zero once buffer capacity warms up.
class FrameMailbox {
 public:
  struct Stats {
    uint64_t publishedFrames = 0;
    uint64_t consumedFrames = 0;
    uint64_t droppedFrames = 0;
  };

  /// Publishes a new luma frame into the staging slot.
  /// Never blocks on the decoder; overwrites any unconsumed previous frame.
  void publish(const uint8_t* lumaData, int32_t width, int32_t height,
               int32_t stride, int64_t timestampMs) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (closed_) {
        return;
      }
      if (hasPendingFrame_) {
        ++droppedFrames_;
      }
      ++sequenceCounter_;
      stagingFrame_.copyFrom(lumaData, width, height, stride, timestampMs,
                             sequenceCounter_, PixelFormat::Grayscale8);
      hasPendingFrame_ = true;
      ++publishedFrames_;
    }
    cv_.notify_one();
  }

  /// Blocks until a new frame is available or the mailbox is closed.
  ///
  /// Swaps [outFrame] with the internal staging buffer to reuse allocated
  /// memory without copying. Returns `false` if closed with no frame to read.
  bool waitAndTake(PixelFrame& outFrame) {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [this]() { return closed_ || hasPendingFrame_; });
    if (closed_) {
      return false;
    }
    std::swap(outFrame, stagingFrame_);
    hasPendingFrame_ = false;
    ++consumedFrames_;
    return true;
  }

  /// Discards any currently staged unread frame without closing the mailbox.
  void clearPending() {
    std::lock_guard<std::mutex> lock(mutex_);
    hasPendingFrame_ = false;
  }

  /// Re-opens a previously closed mailbox for reuse across start/stop cycles.
  void reopen() {
    std::lock_guard<std::mutex> lock(mutex_);
    closed_ = false;
    hasPendingFrame_ = false;
  }

  /// Closes the mailbox and wakes any blocked consumer immediately.
  void close() {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      closed_ = true;
      hasPendingFrame_ = false;
    }
    cv_.notify_all();
  }

  Stats stats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return Stats{publishedFrames_, consumedFrames_, droppedFrames_};
  }

 private:
  mutable std::mutex mutex_;
  std::condition_variable cv_;
  PixelFrame stagingFrame_;
  bool hasPendingFrame_ = false;
  bool closed_ = false;
  uint64_t sequenceCounter_ = 0;
  uint64_t publishedFrames_ = 0;
  uint64_t consumedFrames_ = 0;
  uint64_t droppedFrames_ = 0;
};

}  // namespace windows_qr_scanner
