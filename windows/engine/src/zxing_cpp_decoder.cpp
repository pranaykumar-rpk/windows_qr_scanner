#include "windows_qr_engine/zxing_cpp_decoder.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <vector>

#include "ReadBarcode.h"

namespace windows_qr_scanner {

namespace {

struct PixelRect {
  int32_t x = 0;
  int32_t y = 0;
  int32_t width = 0;
  int32_t height = 0;
};

PixelRect computeRoiRect(const PixelFrame& frame, const ScannerConfig& config) {
  PixelRect full{0, 0, frame.width, frame.height};
  if (config.regionMode == ScanRegionMode::FullFrame) {
    return full;
  }

  if (config.regionMode == ScanRegionMode::Custom) {
    const double l = std::clamp(config.customRegion.left, 0.0, 0.95);
    const double t = std::clamp(config.customRegion.top, 0.0, 0.95);
    const double w = std::clamp(config.customRegion.width, 0.05, 1.0 - l);
    const double h = std::clamp(config.customRegion.height, 0.05, 1.0 - t);

    PixelRect r;
    r.x = static_cast<int32_t>(std::floor(l * frame.width));
    r.y = static_cast<int32_t>(std::floor(t * frame.height));
    r.width = std::max(16, static_cast<int32_t>(std::round(w * frame.width)));
    r.height = std::max(16, static_cast<int32_t>(std::round(h * frame.height)));
    r.width = std::min(r.width, frame.width - r.x);
    r.height = std::min(r.height, frame.height - r.y);
    return r;
  }

  // Center ROI based on roiRatio.
  const double ratio = std::clamp(config.roiRatio, 0.25, 1.0);
  if (ratio >= 0.99) {
    return full;
  }

  const int32_t roiW =
      std::max(16, static_cast<int32_t>(std::round(frame.width * ratio)));
  const int32_t roiH =
      std::max(16, static_cast<int32_t>(std::round(frame.height * ratio)));
  const int32_t roiX = (frame.width - roiW) / 2;
  const int32_t roiY = (frame.height - roiH) / 2;
  return PixelRect{roiX, roiY, roiW, roiH};
}

ZXing::ReaderOptions buildZxingReaderOptions(const ZxingDecodeOptions& opts,
                                             bool multiQr) {
  ZXing::BarcodeFormats formats = ZXing::BarcodeFormat::QRCode;
  if (opts.includeMicroQr) {
    formats |= ZXing::BarcodeFormat::MicroQRCode;
  }

  ZXing::ReaderOptions ro;
  ro.setFormats(formats);
  ro.setBinarizer(opts.binarizer == BinarizerMode::GlobalHistogram
                      ? ZXing::Binarizer::GlobalHistogram
                      : ZXing::Binarizer::LocalAverage);
  ro.setTryHarder(opts.tryHarder);
  ro.setTryRotate(opts.tryRotate);
  ro.setTryInvert(opts.tryInvert);
  ro.setTryDownscale(opts.tryDownscale);
#ifdef ZXING_EXPERIMENTAL_API
  ro.setTryDenoise(opts.tryDenoise);
#endif
  ro.setDownscaleFactor(static_cast<uint8_t>(std::clamp(opts.downscaleFactor, 2, 4)));
  ro.setDownscaleThreshold(
      static_cast<uint16_t>(std::clamp(opts.downscaleThreshold, 100, 2000)));
  ro.setMaxNumberOfSymbols(multiQr ? 16 : 1);
  return ro;
}

std::vector<QrCode> runZxingPass(const PixelFrame& frame, const PixelRect& rect,
                                 const ZXing::ReaderOptions& readerOptions) {
  const uint8_t* ptr =
      frame.data.data() +
      static_cast<size_t>(rect.y) * static_cast<size_t>(frame.stride) +
      static_cast<size_t>(rect.x);

  // Zero-copy strided view directly into the luma plane.
  ZXing::ImageView view(ptr, rect.width, rect.height, ZXing::ImageFormat::Lum,
                        frame.stride, 1);

  const ZXing::Barcodes barcodes = ZXing::ReadBarcodes(view, readerOptions);
  std::vector<QrCode> results;
  results.reserve(barcodes.size());

  for (const auto& b : barcodes) {
    if (!b.isValid()) {
      continue;
    }
    QrCode code;
    code.text = b.text();
    code.format = ZXing::ToString(b.format());
    code.orientationDegrees = b.orientation();
    code.isInverted = b.isInverted();

    const auto pos = b.position();
    code.corners = {
        CornerPoint{pos.topLeft().x + rect.x, pos.topLeft().y + rect.y},
        CornerPoint{pos.topRight().x + rect.x, pos.topRight().y + rect.y},
        CornerPoint{pos.bottomRight().x + rect.x, pos.bottomRight().y + rect.y},
        CornerPoint{pos.bottomLeft().x + rect.x, pos.bottomLeft().y + rect.y},
    };
    results.push_back(std::move(code));
  }

  return results;
}

}  // namespace

ZxingDecodeOptions ZxingCppDecoder::resolveOptions(
    const ScannerConfig& config) {
  if (config.useExplicitZxingOptions) {
    return config.explicitZxingOptions;
  }

  ZxingDecodeOptions opts;
  opts.binarizer = BinarizerMode::LocalAverage;
  opts.tryInvert = config.tryInvert;
  opts.tryDownscale = true;

  switch (config.profile) {
    case ScanProfile::Fast:
      opts.tryHarder = false;
      opts.tryRotate = false;
      opts.tryDenoise = false;
      opts.includeMicroQr = false;
      break;

    case ScanProfile::Balanced:
      opts.tryHarder = (config.sensitivity == DetectionSensitivity::High);
      opts.tryRotate = true;
      opts.tryDenoise = false;
      opts.includeMicroQr = false;
      break;

    case ScanProfile::HighQuality:
      opts.tryHarder = true;
      opts.tryRotate = true;
      opts.tryDenoise = true;
      opts.includeMicroQr = true;
      break;
  }

  if (config.sensitivity == DetectionSensitivity::Low) {
    opts.tryHarder = false;
    opts.tryDenoise = false;
  }

  return opts;
}

DecodeResult ZxingCppDecoder::decode(const PixelFrame& frame,
                                     const ScannerConfig& config,
                                     const CancellationToken& cancelToken) {
  DecodeResult result;
  result.metrics.frameSequenceId = frame.sequenceId;
  result.metrics.imageWidth = frame.width;
  result.metrics.imageHeight = frame.height;

  if (!frame.isValid()) {
    return result;
  }

  if (cancelToken.isCancelled()) {
    result.metrics.cancelled = true;
    return result;
  }

  const auto startTime = std::chrono::steady_clock::now();
  const ZxingDecodeOptions opts = resolveOptions(config);
  const ZXing::ReaderOptions readerOptions =
      buildZxingReaderOptions(opts, config.multiQr);

  const PixelRect roi = computeRoiRect(frame, config);
  const bool isSubRegion =
      (roi.width < frame.width || roi.height < frame.height);

  // Pass 0: Prioritize configured ROI (zero-copy strided slice) or full frame.
  result.codes = runZxingPass(frame, roi, readerOptions);
  result.metrics.roiUsed = isSubRegion;
  result.metrics.roiWidth = roi.width;
  result.metrics.roiHeight = roi.height;
  result.metrics.stageUsed = 0;

  // Automatic fallback to full frame if ROI missed, so off-center QR codes are
  // never permanently excluded.
  if (result.codes.empty() && isSubRegion && config.fallbackToFullFrame &&
      !cancelToken.isCancelled()) {
    const PixelRect full{0, 0, frame.width, frame.height};
    result.codes = runZxingPass(frame, full, readerOptions);
    result.metrics.roiUsed = false;
    result.metrics.roiWidth = frame.width;
    result.metrics.roiHeight = frame.height;
    result.metrics.stageUsed = 1;
  }

  if (cancelToken.isCancelled()) {
    result.metrics.cancelled = true;
  }

  const auto endTime = std::chrono::steady_clock::now();
  const double elapsedMs =
      std::chrono::duration<double, std::milli>(endTime - startTime).count();
  result.metrics.qrDecodingMs = elapsedMs;
  result.metrics.decodeTimeMs = elapsedMs;
  result.metrics.totalPipelineMs = elapsedMs;
  return result;
}

}  // namespace windows_qr_scanner
