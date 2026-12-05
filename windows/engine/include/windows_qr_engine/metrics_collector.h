#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "windows_qr_engine/types.h"

namespace windows_qr_scanner {

/// Statistical latency summary (in milliseconds) for a single pipeline stage.
struct LatencySummary {
  size_t sampleCount = 0;
  double meanMs = 0.0;
  double p50Ms = 0.0;
  double p95Ms = 0.0;
  double maxMs = 0.0;
};

/// Aggregated metrics report across a batch of scanned frames.
struct MetricsReport {
  size_t totalFrames = 0;
  size_t detectedFrames = 0;
  double detectionRatePct = 0.0;

  LatencySummary cameraAcquisition;
  LatencySummary frameTransfer;
  LatencySummary preprocessing;
  LatencySummary qrDecoding;
  LatencySummary deduplication;
  LatencySummary nativeToFlutter;
  LatencySummary totalPipeline;
};

/// Collects per-frame [DecodeMetrics] and computes Mean, P50, P95, and Max
/// latencies per stage along with successful detection percentage.
class MetricsCollector {
 public:
  void record(const DecodeMetrics& metrics, bool detected);
  void reset();

  MetricsReport summarize() const;

  /// Formats a human-readable multi-line diagnostic log report.
  std::string formatReport(const std::string& label) const;

  static LatencySummary computeSummary(std::vector<double> samples);

 private:
  size_t totalFrames_ = 0;
  size_t detectedFrames_ = 0;

  std::vector<double> cameraAcquisition_;
  std::vector<double> frameTransfer_;
  std::vector<double> preprocessing_;
  std::vector<double> qrDecoding_;
  std::vector<double> deduplication_;
  std::vector<double> nativeToFlutter_;
  std::vector<double> totalPipeline_;
};

}  // namespace windows_qr_scanner
