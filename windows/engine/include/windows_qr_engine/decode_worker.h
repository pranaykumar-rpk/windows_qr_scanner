#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

#include "windows_qr_engine/cancellation_token.h"
#include "windows_qr_engine/frame_mailbox.h"
#include "windows_qr_engine/qr_decoder.h"
#include "windows_qr_engine/result_deduplicator.h"
#include "windows_qr_engine/types.h"

namespace windows_qr_scanner {

/// Asynchronous worker thread that consumes luma frames from a [FrameMailbox],
/// runs an [IQrDecoder], applies [ResultDeduplicator], and emits results.
///
/// Guarantees:
/// - Never blocks the camera capture thread or Flutter UI thread.
/// - Safe to start/stop/pause/resume repeatedly.
/// - Once [stop] returns, the worker thread is joined and no further callbacks
///   will ever be invoked.
class DecodeWorker {
 public:
  using OnResultCallback = std::function<void(const DecodeResult&)>;
  using ClockFn = std::function<int64_t()>;

  struct Stats {
    uint64_t framesProcessed = 0;
    uint64_t codesEmitted = 0;
    FrameMailbox::Stats mailboxStats;
  };

  explicit DecodeWorker(std::shared_ptr<IQrDecoder> decoder,
                        ClockFn clock = nullptr);
  ~DecodeWorker();

  DecodeWorker(const DecodeWorker&) = delete;
  DecodeWorker& operator=(const DecodeWorker&) = delete;

  /// Starts the background decode thread with [config] and [onResult].
  /// If already running, safely stops the prior run before starting anew.
  void start(const ScannerConfig& config, OnResultCallback onResult);

  /// Cancels any in-flight decode, wakes the worker thread, and joins it.
  /// After this returns, [onResult] is guaranteed not to be called again.
  void stop();

  /// Pauses decoding while keeping the worker thread alive. Incoming frames
  /// are ignored while paused.
  void pause();

  /// Resumes decoding after [pause].
  void resume();

  /// Submits a raw luma frame from the camera capture path.
  /// Returns immediately without blocking; overwrites stale pending frames.
  void submitFrame(const uint8_t* lumaData, int32_t width, int32_t height,
                   int32_t stride, int64_t timestampMs);

  /// Updates scanner configuration safely while running.
  void updateConfig(const ScannerConfig& config);

  /// Resets duplicate-suppression state.
  void resetDeduplicator();

  bool isRunning() const noexcept {
    return running_.load(std::memory_order_acquire);
  }

  bool isPaused() const noexcept {
    return paused_.load(std::memory_order_acquire);
  }

  Stats stats() const;

 private:
  void workerLoop();
  int64_t nowMs() const;

  std::shared_ptr<IQrDecoder> decoder_;
  ClockFn clock_;

  FrameMailbox mailbox_;
  CancellationSource cancellation_;

  mutable std::mutex configMutex_;
  ScannerConfig config_;
  ResultDeduplicator deduplicator_;

  std::mutex callbackMutex_;
  OnResultCallback onResult_;

  std::atomic<bool> running_{false};
  std::atomic<bool> paused_{false};
  std::atomic<uint64_t> framesProcessed_{0};
  std::atomic<uint64_t> codesEmitted_{0};

  std::thread workerThread_;
};

}  // namespace windows_qr_scanner
