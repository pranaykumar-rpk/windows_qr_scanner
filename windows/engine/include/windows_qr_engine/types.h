#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace windows_qr_scanner {

/// Performance vs. accuracy preset controlling which progressive stages run.
enum class ScanProfile {
  Fast,
  Balanced,
  HighQuality,
};

/// Duplicate QR result emission policy.
enum class DuplicateMode {
  Once,
  UniqueWithCooldown,
  Continuous,
};

/// Controls decoder aggressiveness within the selected profile.
enum class DetectionSensitivity {
  Low,
  Normal,
  High,
};

/// Controls which image region is scanned first.
enum class ScanRegionMode {
  Center,
  FullFrame,
  Custom,
};

/// Binarizer strategy for grayscale-to-binary QR conversion.
enum class BinarizerMode {
  LocalAverage,
  GlobalHistogram,
};

/// Pixel format of a raw frame buffer.
enum class PixelFormat {
  Grayscale8,
  Nv12,
  Rgba32,
  Bgra32,
};

/// Normalized [0.0, 1.0] rectangle for custom scan regions.
struct NormalizedRect {
  double left = 0.125;
  double top = 0.125;
  double width = 0.75;
  double height = 0.75;
};

/// Explicit ZXing-C++ configuration knobs used for profile tuning and
/// controlled A/B benchmarking.
struct ZxingDecodeOptions {
  BinarizerMode binarizer = BinarizerMode::LocalAverage;
  bool tryHarder = false;
  bool tryRotate = false;
  bool tryInvert = false;
  bool tryDownscale = true;
  bool tryDenoise = false;
  bool includeMicroQr = false;
  int32_t downscaleFactor = 3;
  int32_t downscaleThreshold = 500;
};

/// A 2D corner coordinate of a detected QR code in full-frame pixel space.
struct CornerPoint {
  int32_t x = 0;
  int32_t y = 0;
};

/// A single decoded QR code payload and metadata.
struct QrCode {
  std::string text;
  std::string format = "QR_CODE";
  std::vector<CornerPoint> corners;
  int32_t orientationDegrees = 0;
  bool isInverted = false;
};

/// Granular per-stage timing and diagnostic metrics emitted alongside decode
/// results so actual bottlenecks can be measured and logged.
struct DecodeMetrics {
  double cameraAcquisitionMs = 0.0;
  double frameTransferMs = 0.0;
  double preprocessingMs = 0.0;
  double qrDetectionMs = 0.0;
  double qrDecodingMs = 0.0;
  double deduplicationMs = 0.0;
  double nativeToFlutterMs = 0.0;
  double decodeTimeMs = 0.0;
  double totalPipelineMs = 0.0;

  int32_t stageUsed = -1;
  uint64_t frameSequenceId = 0;
  int32_t imageWidth = 0;
  int32_t imageHeight = 0;
  bool roiUsed = false;
  int32_t roiWidth = 0;
  int32_t roiHeight = 0;
  bool cancelled = false;
};

/// Result of attempting to decode a single frame.
struct DecodeResult {
  std::vector<QrCode> codes;
  DecodeMetrics metrics;

  bool hasCodes() const noexcept { return !codes.empty(); }
};

/// Range and capability descriptor for an optional hardware camera control.
struct CameraControlRange {
  bool supported = false;
  int32_t min = 0;
  int32_t max = 0;
  int32_t step = 0;
  int32_t defaultValue = 0;
  bool supportsAuto = false;
  bool supportsManual = false;
};

/// Hardware capabilities probed from the active Windows camera device.
/// Optional controls may be unsupported on fixed-focus or basic UVC webcams.
struct CameraCapabilities {
  CameraControlRange focus;
  CameraControlRange exposure;
  CameraControlRange brightness;
};

/// Runtime configuration for the QR decoding engine.
struct ScannerConfig {
  ScanProfile profile = ScanProfile::Balanced;
  DetectionSensitivity sensitivity = DetectionSensitivity::Normal;
  DuplicateMode duplicateMode = DuplicateMode::UniqueWithCooldown;
  int64_t duplicateCooldownMs = 2000;
  bool tryInvert = true;
  bool multiQr = false;

  ScanRegionMode regionMode = ScanRegionMode::Center;
  double roiRatio = 0.75;
  NormalizedRect customRegion{};
  bool fallbackToFullFrame = true;

  bool useExplicitZxingOptions = false;
  ZxingDecodeOptions explicitZxingOptions{};

  bool enableDiagnosticLogs = false;
};

/// Reusable grayscale (8-bit luma) frame container.
///
/// For NV12 camera frames, only the Y-plane (width * height bytes) is copied
/// into [data], avoiding any RGB conversion on the decoding path.
struct PixelFrame {
  int32_t width = 0;
  int32_t height = 0;
  int32_t stride = 0;
  PixelFormat format = PixelFormat::Grayscale8;
  int64_t timestampMs = 0;
  uint64_t sequenceId = 0;
  std::vector<uint8_t> data;

  bool isValid() const noexcept {
    return width > 0 && height > 0 && stride >= width &&
           data.size() >=
               static_cast<size_t>(stride) * static_cast<size_t>(height);
  }

  /// Copies raw luma bytes into this frame, reusing existing capacity when
  /// possible to avoid steady-state heap allocations.
  void copyFrom(const uint8_t* src, int32_t w, int32_t h, int32_t srcStride,
                int64_t tsMs, uint64_t seqId,
                PixelFormat fmt = PixelFormat::Grayscale8) {
    width = w;
    height = h;
    stride = w;
    format = fmt;
    timestampMs = tsMs;
    sequenceId = seqId;

    const size_t requiredBytes =
        static_cast<size_t>(w) * static_cast<size_t>(h);
    data.resize(requiredBytes);

    if (src == nullptr || requiredBytes == 0) {
      return;
    }

    if (srcStride == w) {
      std::copy(src, src + requiredBytes, data.begin());
    } else {
      for (int32_t row = 0; row < h; ++row) {
        const uint8_t* rowPtr =
            src + static_cast<size_t>(row) * static_cast<size_t>(srcStride);
        std::copy(rowPtr, rowPtr + w,
                  data.begin() +
                      static_cast<size_t>(row) * static_cast<size_t>(w));
      }
    }
  }
};

}  // namespace windows_qr_scanner
