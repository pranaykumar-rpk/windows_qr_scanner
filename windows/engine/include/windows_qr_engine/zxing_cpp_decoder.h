#pragma once

#include "windows_qr_engine/qr_decoder.h"

namespace windows_qr_scanner {

/// Native QR decoder backed by vendored ZXing-C++ (v2.3.0).
///
/// Key optimizations:
/// - Operates directly on 8-bit grayscale / NV12 Y-plane buffers using
///   `ZXing::ImageFormat::Lum` (zero RGB conversion).
/// - Zero-copy ROI slicing via strided `ZXing::ImageView` pointers.
/// - Prioritizes center/custom ROI for speed, with automatic full-frame
///   fallback so off-center QR codes are never permanently excluded.
/// - Records granular timing and ROI metadata in [DecodeMetrics].
class ZxingCppDecoder final : public IQrDecoder {
 public:
  DecodeResult decode(const PixelFrame& frame, const ScannerConfig& config,
                      const CancellationToken& cancelToken) override;

  /// Resolves the effective [ZxingDecodeOptions] for a given [ScannerConfig].
  static ZxingDecodeOptions resolveOptions(const ScannerConfig& config);
};

}  // namespace windows_qr_scanner
