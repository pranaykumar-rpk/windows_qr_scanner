#include "windows_qr_engine/result_deduplicator.h"

namespace windows_qr_scanner {

std::vector<QrCode> ResultDeduplicator::filter(
    const std::vector<QrCode>& detected, const ScannerConfig& config,
    int64_t nowMs) {
  std::vector<QrCode> emitted;
  if (detected.empty()) {
    return emitted;
  }

  if (config.duplicateMode == DuplicateMode::Once && emittedOnce_) {
    return emitted;
  }

  emitted.reserve(detected.size());

  for (const auto& code : detected) {
    if (code.text.empty()) {
      continue;
    }

    switch (config.duplicateMode) {
      case DuplicateMode::Continuous:
        emitted.push_back(code);
        break;

      case DuplicateMode::Once:
        emitted.push_back(code);
        emittedOnce_ = true;
        if (!config.multiQr) {
          return emitted;
        }
        break;

      case DuplicateMode::UniqueWithCooldown: {
        const auto it = lastEmittedMs_.find(code.text);
        const bool expired =
            (it == lastEmittedMs_.end()) ||
            ((nowMs - it->second) >= config.duplicateCooldownMs);
        if (expired) {
          lastEmittedMs_[code.text] = nowMs;
          emitted.push_back(code);
          if (!config.multiQr) {
            return emitted;
          }
        }
        break;
      }
    }
  }

  return emitted;
}

void ResultDeduplicator::reset() {
  emittedOnce_ = false;
  lastEmittedMs_.clear();
}

}  // namespace windows_qr_scanner
