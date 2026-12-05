#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "../tests/qr_test_fixtures.h"
#include "windows_qr_engine/cancellation_token.h"
#include "windows_qr_engine/metrics_collector.h"
#include "windows_qr_engine/zxing_cpp_decoder.h"

namespace {

using namespace windows_qr_scanner;
using namespace windows_qr_scanner::test_fixtures;

struct BenchConfig {
  std::string label;
  ScannerConfig config;
};

void runBenchmarkConfig(const BenchConfig& bc,
                        const std::vector<QrTestCase>& dataset,
                        int iterations) {
  ZxingCppDecoder decoder;
  CancellationSource cancel;
  MetricsCollector collector;

  std::vector<std::string> missedCases;

  for (const auto& tc : dataset) {
    bool caseDetected = false;
    for (int iter = 0; iter < iterations; ++iter) {
      const DecodeResult res =
          decoder.decode(tc.frame, bc.config, cancel.token());
      const bool ok =
          res.hasCodes() && (res.codes[0].text == tc.expectedText);
      if (iter == 0) {
        caseDetected = ok;
      }
      collector.record(res.metrics, ok);
    }
    if (!caseDetected) {
      missedCases.push_back(tc.name);
    }
  }

  std::cout << collector.formatReport(bc.label) << "\n";
  if (!missedCases.empty()) {
    std::cout << "    missed: ";
    for (size_t i = 0; i < missedCases.size(); ++i) {
      if (i > 0) std::cout << ", ";
      std::cout << missedCases[i];
    }
    std::cout << "\n";
  }
}

}  // namespace

int main() {
  const auto dataset = buildStandardDataset();
  constexpr int kIterations = 5;

  std::cout << "=== Phase 2: Vendored ZXing-C++ v2.3.0 Configuration Matrix Benchmark ===\n";
  std::cout << "Dataset size: " << dataset.size()
            << " conditions x " << kIterations << " iterations each\n\n";

  std::vector<BenchConfig> matrix;

  // 1. Profile presets (with Center ROI + Full-Frame fallback).
  {
    ScannerConfig c;
    c.profile = ScanProfile::Fast;
    c.regionMode = ScanRegionMode::Center;
    matrix.push_back({"Profile: Fast (Center ROI + Fallback)", c});
  }
  {
    ScannerConfig c;
    c.profile = ScanProfile::Balanced;
    c.regionMode = ScanRegionMode::Center;
    matrix.push_back({"Profile: Balanced (Center ROI + Fallback)", c});
  }
  {
    ScannerConfig c;
    c.profile = ScanProfile::HighQuality;
    c.regionMode = ScanRegionMode::Center;
    matrix.push_back({"Profile: HighQuality (Center ROI + Fallback)", c});
  }

  // 2. Center ROI vs Full Frame comparison (Balanced).
  {
    ScannerConfig c;
    c.profile = ScanProfile::Balanced;
    c.regionMode = ScanRegionMode::FullFrame;
    matrix.push_back({"Profile: Balanced (FullFrame only)", c});
  }

  // 3. Binarizer A/B: LocalAverage vs GlobalHistogram.
  {
    ScannerConfig c;
    c.regionMode = ScanRegionMode::FullFrame;
    c.useExplicitZxingOptions = true;
    c.explicitZxingOptions.binarizer = BinarizerMode::LocalAverage;
    c.explicitZxingOptions.tryInvert = true;
    c.explicitZxingOptions.tryRotate = true;
    matrix.push_back({"Binarizer: LocalAverage (tryInvert+tryRotate)", c});
  }
  {
    ScannerConfig c;
    c.regionMode = ScanRegionMode::FullFrame;
    c.useExplicitZxingOptions = true;
    c.explicitZxingOptions.binarizer = BinarizerMode::GlobalHistogram;
    c.explicitZxingOptions.tryInvert = true;
    c.explicitZxingOptions.tryRotate = true;
    matrix.push_back({"Binarizer: GlobalHistogram (tryInvert+tryRotate)", c});
  }

  // 4. Individual option cost comparison.
  {
    ScannerConfig c;
    c.regionMode = ScanRegionMode::FullFrame;
    c.useExplicitZxingOptions = true;
    c.explicitZxingOptions.binarizer = BinarizerMode::LocalAverage;
    c.explicitZxingOptions.tryHarder = false;
    c.explicitZxingOptions.tryRotate = false;
    c.explicitZxingOptions.tryInvert = false;
    c.explicitZxingOptions.tryDownscale = false;
    c.explicitZxingOptions.tryDenoise = false;
    matrix.push_back({"Flags: Minimal (all off)", c});
  }
  {
    ScannerConfig c;
    c.regionMode = ScanRegionMode::FullFrame;
    c.useExplicitZxingOptions = true;
    c.explicitZxingOptions.binarizer = BinarizerMode::LocalAverage;
    c.explicitZxingOptions.tryHarder = true;
    c.explicitZxingOptions.tryRotate = true;
    c.explicitZxingOptions.tryInvert = true;
    c.explicitZxingOptions.tryDownscale = true;
    c.explicitZxingOptions.tryDenoise = true;
    matrix.push_back({"Flags: All ON (Harder+Rotate+Invert+Downscale+Denoise)", c});
  }

  for (const auto& bc : matrix) {
    runBenchmarkConfig(bc, dataset, kIterations);
  }

  // 5. Per-condition latency breakdown under Balanced profile.
  std::cout << "\n=== Per-Condition Breakdown (Profile: Balanced, Center ROI + Fallback) ===\n";
  ZxingCppDecoder decoder;
  CancellationSource cancel;
  ScannerConfig balanced;
  balanced.profile = ScanProfile::Balanced;
  balanced.regionMode = ScanRegionMode::Center;

  for (const auto& tc : dataset) {
    MetricsCollector perCase;
    int stageUsed = -1;
    bool roiUsed = false;
    for (int iter = 0; iter < kIterations; ++iter) {
      const DecodeResult res = decoder.decode(tc.frame, balanced, cancel.token());
      const bool ok = res.hasCodes() && (res.codes[0].text == tc.expectedText);
      stageUsed = res.metrics.stageUsed;
      roiUsed = res.metrics.roiUsed;
      perCase.record(res.metrics, ok);
    }
    const auto r = perCase.summarize();
    std::cout << std::left << std::setw(22) << tc.name
              << " | " << (r.detectionRatePct >= 100.0 ? "PASS" : "MISS")
              << " | mean=" << std::fixed << std::setprecision(2) << std::setw(6)
              << r.qrDecoding.meanMs << "ms"
              << " | p50=" << std::setw(6) << r.qrDecoding.p50Ms << "ms"
              << " | p95=" << std::setw(6) << r.qrDecoding.p95Ms << "ms"
              << " | stage=" << stageUsed
              << " | roi=" << (roiUsed ? "yes" : "no") << "\n";
  }

  return 0;
}
