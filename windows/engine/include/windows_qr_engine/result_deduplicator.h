#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "windows_qr_engine/types.h"

namespace windows_qr_scanner {

/// Filters decoded QR codes according to the configured [DuplicateMode] and
/// cooldown interval so the UI is not flooded with repeated emissions.
class ResultDeduplicator {
 public:
  /// Filters [detected] codes at [nowMs] according to [config] and returns the
  /// subset that should be emitted to listeners.
  std::vector<QrCode> filter(const std::vector<QrCode>& detected,
                             const ScannerConfig& config, int64_t nowMs);

  /// Clears all remembered QR code timestamps and resets `Once` state.
  void reset();

  /// Returns true if a code has already been emitted while in `Once` mode.
  bool hasEmittedOnce() const noexcept { return emittedOnce_; }

 private:
  bool emittedOnce_ = false;
  std::unordered_map<std::string, int64_t> lastEmittedMs_;
};

}  // namespace windows_qr_scanner
