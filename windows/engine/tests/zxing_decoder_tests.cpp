#include <iostream>
#include <string>
#include <vector>

#include "qr_test_fixtures.h"
#include "windows_qr_engine/cancellation_token.h"
#include "windows_qr_engine/metrics_collector.h"
#include "windows_qr_engine/zxing_cpp_decoder.h"

namespace {

using namespace windows_qr_scanner;
using namespace windows_qr_scanner::test_fixtures;

int g_failures = 0;

#define EXPECT_TRUE(cond)                                                   \
  do {                                                                      \
    if (!(cond)) {                                                          \
      std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " #cond \
                << "\n";                                                    \
      ++g_failures;                                                         \
    }                                                                       \
  } while (false)

#define EXPECT_EQ(a, b)                                                     \
  do {                                                                      \
    const auto _va = (a);                                                   \
    const auto _vb = (b);                                                   \
    if (!(_va == _vb)) {                                                    \
      std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " #a    \
                << " (" << _va << ") != " #b << " (" << _vb << ")\n";       \
      ++g_failures;                                                         \
    }                                                                       \
  } while (false)

void testNormalCenterRoiFastPath() {
  ZxingCppDecoder decoder;
  ScannerConfig cfg;
  cfg.profile = ScanProfile::Fast;
  cfg.regionMode = ScanRegionMode::Center;
  cfg.roiRatio = 0.75;

  const PixelFrame frame =
      renderQrFrame("WINDOWS-QR-FAST-720P", 1280, 720, 8, -1, -1);
  CancellationSource cancel;

  const DecodeResult res = decoder.decode(frame, cfg, cancel.token());
  EXPECT_TRUE(res.hasCodes());
  EXPECT_EQ(res.codes[0].text, std::string("WINDOWS-QR-FAST-720P"));
  EXPECT_TRUE(res.metrics.roiUsed);
  EXPECT_EQ(res.metrics.stageUsed, 0);
  EXPECT_TRUE(res.metrics.qrDecodingMs > 0.0);
  EXPECT_EQ(res.codes[0].corners.size(), 4u);
}

void testOffCenterAutomaticFullFrameFallback() {
  ZxingCppDecoder decoder;
  ScannerConfig cfg;
  cfg.profile = ScanProfile::Balanced;
  cfg.regionMode = ScanRegionMode::Center;
  cfg.roiRatio = 0.50;
  cfg.fallbackToFullFrame = true;

  const PixelFrame frame =
      renderQrFrame("CORNER-QR-FALLBACK", 1280, 720, 6, 20, 20);
  CancellationSource cancel;

  const DecodeResult res = decoder.decode(frame, cfg, cancel.token());
  EXPECT_TRUE(res.hasCodes());
  EXPECT_EQ(res.codes[0].text, std::string("CORNER-QR-FALLBACK"));
  EXPECT_TRUE(!res.metrics.roiUsed);
  EXPECT_EQ(res.metrics.stageUsed, 1);
}

void testInvertedQr() {
  ZxingCppDecoder decoder;
  ScannerConfig cfg;
  cfg.profile = ScanProfile::Balanced;
  cfg.tryInvert = true;

  const PixelFrame frame =
      renderQrFrame("INVERTED-CODE", 1280, 720, 8, -1, -1, 240, 15, 20);
  CancellationSource cancel;

  const DecodeResult res = decoder.decode(frame, cfg, cancel.token());
  EXPECT_TRUE(res.hasCodes());
  EXPECT_EQ(res.codes[0].text, std::string("INVERTED-CODE"));
  EXPECT_TRUE(res.codes[0].isInverted);
}

void testMultiQrDetection() {
  ZxingCppDecoder decoder;
  ScannerConfig cfg;
  cfg.profile = ScanProfile::Balanced;
  cfg.regionMode = ScanRegionMode::FullFrame;
  cfg.multiQr = true;

  const PixelFrame frame = renderMultiQrFrame("QR-LEFT-1", "QR-RIGHT-2");
  CancellationSource cancel;

  const DecodeResult res = decoder.decode(frame, cfg, cancel.token());
  EXPECT_EQ(res.codes.size(), 2u);
}

void testZeroFalsePositivesOnNoise() {
  ZxingCppDecoder decoder;
  ScannerConfig cfg;
  cfg.profile = ScanProfile::HighQuality;

  PixelFrame noise;
  noise.width = 640;
  noise.height = 480;
  noise.stride = 640;
  noise.data.assign(640 * 480, 128);
  noise = applyNoise(noise, 100);

  CancellationSource cancel;
  const DecodeResult res = decoder.decode(noise, cfg, cancel.token());
  EXPECT_TRUE(!res.hasCodes());
}

void testCancellationRespected() {
  ZxingCppDecoder decoder;
  ScannerConfig cfg;
  const PixelFrame frame = renderQrFrame("SHOULD-CANCEL", 640, 480, 6, -1, -1);

  CancellationSource cancel;
  cancel.cancel();

  const DecodeResult res = decoder.decode(frame, cfg, cancel.token());
  EXPECT_TRUE(res.metrics.cancelled);
  EXPECT_TRUE(!res.hasCodes());
}

void testMetricsCollectorPercentiles() {
  MetricsCollector collector;
  for (int i = 1; i <= 10; ++i) {
    DecodeMetrics m;
    m.qrDecodingMs = static_cast<double>(i * 10);
    m.totalPipelineMs = static_cast<double>(i * 10 + 2);
    collector.record(m, i <= 8);
  }
  const MetricsReport report = collector.summarize();
  EXPECT_EQ(report.totalFrames, 10u);
  EXPECT_EQ(report.detectedFrames, 8u);
  EXPECT_TRUE(report.detectionRatePct > 79.9 && report.detectionRatePct < 80.1);
  EXPECT_TRUE(report.qrDecoding.meanMs > 54.9 && report.qrDecoding.meanMs < 55.1);
  EXPECT_TRUE(report.qrDecoding.p50Ms > 54.9 && report.qrDecoding.p50Ms < 55.1);
  EXPECT_TRUE(report.qrDecoding.p95Ms > 95.0 && report.qrDecoding.p95Ms < 96.0);
  EXPECT_TRUE(report.qrDecoding.maxMs > 99.9 && report.qrDecoding.maxMs < 100.1);
}

}  // namespace

int main() {
  testNormalCenterRoiFastPath();
  testOffCenterAutomaticFullFrameFallback();
  testInvertedQr();
  testMultiQrDetection();
  testZeroFalsePositivesOnNoise();
  testCancellationRespected();
  testMetricsCollectorPercentiles();

  if (g_failures == 0) {
    std::cout << "[PASS] All Phase 2 ZXing-C++ decoder & metrics tests passed.\n";
    return 0;
  }
  std::cerr << "[FAIL] " << g_failures << " test assertion(s) failed.\n";
  return 1;
}
