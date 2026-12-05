#pragma once

#include "windows_qr_engine/cancellation_token.h"
#include "windows_qr_engine/types.h"

namespace windows_qr_scanner {

/// Abstract interface for QR code decoders (e.g., ZXing-C++ raw or progressive
/// decoders, or mock decoders for deterministic unit tests).
class IQrDecoder {
 public:
  virtual ~IQrDecoder() = default;

  /// Attempts to decode one or more QR codes from [frame] using [config].
  /// Implementations should periodically check [cancelToken.isCancelled()]
  /// before starting expensive stages.
  virtual DecodeResult decode(const PixelFrame& frame,
                              const ScannerConfig& config,
                              const CancellationToken& cancelToken) = 0;
};

}  // namespace windows_qr_scanner
