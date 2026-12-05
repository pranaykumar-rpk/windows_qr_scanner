#include "windows_qr_engine/metrics_collector.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace windows_qr_scanner {

void MetricsCollector::record(const DecodeMetrics& metrics, bool detected) {
  ++totalFrames_;
  if (detected) {
    ++detectedFrames_;
  }
  cameraAcquisition_.push_back(metrics.cameraAcquisitionMs);
  frameTransfer_.push_back(metrics.frameTransferMs);
  preprocessing_.push_back(metrics.preprocessingMs);
  qrDecoding_.push_back(
      metrics.qrDecodingMs > 0.0 ? metrics.qrDecodingMs : metrics.decodeTimeMs);
  deduplication_.push_back(metrics.deduplicationMs);
  nativeToFlutter_.push_back(metrics.nativeToFlutterMs);
  totalPipeline_.push_back(
      metrics.totalPipelineMs > 0.0 ? metrics.totalPipelineMs : metrics.decodeTimeMs);
}

void MetricsCollector::reset() {
  totalFrames_ = 0;
  detectedFrames_ = 0;
  cameraAcquisition_.clear();
  frameTransfer_.clear();
  preprocessing_.clear();
  qrDecoding_.clear();
  deduplication_.clear();
  nativeToFlutter_.clear();
  totalPipeline_.clear();
}

LatencySummary MetricsCollector::computeSummary(std::vector<double> samples) {
  LatencySummary summary;
  summary.sampleCount = samples.size();
  if (samples.empty()) {
    return summary;
  }

  std::sort(samples.begin(), samples.end());
  const double sum = std::accumulate(samples.begin(), samples.end(), 0.0);
  summary.meanMs = sum / static_cast<double>(samples.size());
  summary.maxMs = samples.back();

  auto percentile = [&](double p) -> double {
    if (samples.size() == 1) {
      return samples[0];
    }
    const double idx = p * static_cast<double>(samples.size() - 1);
    const auto lo = static_cast<size_t>(std::floor(idx));
    const auto hi = static_cast<size_t>(std::ceil(idx));
    const double frac = idx - static_cast<double>(lo);
    return samples[lo] * (1.0 - frac) + samples[hi] * frac;
  };

  summary.p50Ms = percentile(0.50);
  summary.p95Ms = percentile(0.95);
  return summary;
}

MetricsReport MetricsCollector::summarize() const {
  MetricsReport report;
  report.totalFrames = totalFrames_;
  report.detectedFrames = detectedFrames_;
  report.detectionRatePct =
      totalFrames_ > 0
          ? (100.0 * static_cast<double>(detectedFrames_) /
             static_cast<double>(totalFrames_))
          : 0.0;

  report.cameraAcquisition = computeSummary(cameraAcquisition_);
  report.frameTransfer = computeSummary(frameTransfer_);
  report.preprocessing = computeSummary(preprocessing_);
  report.qrDecoding = computeSummary(qrDecoding_);
  report.deduplication = computeSummary(deduplication_);
  report.nativeToFlutter = computeSummary(nativeToFlutter_);
  report.totalPipeline = computeSummary(totalPipeline_);
  return report;
}

std::string MetricsCollector::formatReport(const std::string& label) const {
  const MetricsReport r = summarize();
  std::ostringstream out;
  out << std::fixed << std::setprecision(2);
  out << "[" << label << "] "
      << "detected=" << r.detectedFrames << "/" << r.totalFrames << " ("
      << r.detectionRatePct << "%)"
      << " | decode(mean=" << r.qrDecoding.meanMs
      << "ms, p50=" << r.qrDecoding.p50Ms
      << "ms, p95=" << r.qrDecoding.p95Ms
      << "ms, max=" << r.qrDecoding.maxMs << "ms)"
      << " | preproc(mean=" << r.preprocessing.meanMs << "ms)"
      << " | total(mean=" << r.totalPipeline.meanMs
      << "ms, p95=" << r.totalPipeline.p95Ms << "ms)";
  return out.str();
}

}  // namespace windows_qr_scanner
