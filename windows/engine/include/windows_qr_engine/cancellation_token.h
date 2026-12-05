#pragma once

#include <atomic>
#include <memory>

namespace windows_qr_scanner {

/// Lightweight, thread-safe cancellation token checked between decode stages
/// and during worker shutdown/reconfiguration.
class CancellationToken {
 public:
  CancellationToken() : state_(std::make_shared<std::atomic<bool>>(false)) {}

  explicit CancellationToken(std::shared_ptr<std::atomic<bool>> state)
      : state_(std::move(state)) {}

  bool isCancelled() const noexcept {
    return state_ && state_->load(std::memory_order_acquire);
  }

 private:
  std::shared_ptr<std::atomic<bool>> state_;
};

/// Owns and signals a [CancellationToken].
class CancellationSource {
 public:
  CancellationSource() : state_(std::make_shared<std::atomic<bool>>(false)) {}

  CancellationToken token() const noexcept { return CancellationToken(state_); }

  void cancel() noexcept { state_->store(true, std::memory_order_release); }

  void reset() noexcept { state_->store(false, std::memory_order_release); }

  bool isCancelled() const noexcept {
    return state_->load(std::memory_order_acquire);
  }

 private:
  std::shared_ptr<std::atomic<bool>> state_;
};

}  // namespace windows_qr_scanner
