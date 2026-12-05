#include "windows_qr_engine/decode_worker.h"

#include <chrono>
#include <utility>

namespace windows_qr_scanner {

namespace {

int64_t defaultNowMs() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch();
  return std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
}

}  // namespace

DecodeWorker::DecodeWorker(std::shared_ptr<IQrDecoder> decoder, ClockFn clock)
    : decoder_(std::move(decoder)),
      clock_(clock ? std::move(clock) : ClockFn(defaultNowMs)) {}

DecodeWorker::~DecodeWorker() { stop(); }

void DecodeWorker::start(const ScannerConfig& config,
                         OnResultCallback onResult) {
  stop();

  {
    std::lock_guard<std::mutex> lock(configMutex_);
    config_ = config;
    deduplicator_.reset();
  }
  {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    onResult_ = std::move(onResult);
  }

  cancellation_.reset();
  mailbox_.reopen();
  paused_.store(false, std::memory_order_release);
  running_.store(true, std::memory_order_release);

  workerThread_ = std::thread(&DecodeWorker::workerLoop, this);
}

void DecodeWorker::stop() {
  if (!running_.exchange(false, std::memory_order_acq_rel)) {
    if (workerThread_.joinable()) {
      workerThread_.join();
    }
    return;
  }

  // Signal cancellation and wake the worker before clearing the callback.
  cancellation_.cancel();
  mailbox_.close();

  if (workerThread_.joinable()) {
    workerThread_.join();
  }

  {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    onResult_ = nullptr;
  }
}

void DecodeWorker::pause() {
  paused_.store(true, std::memory_order_release);
  mailbox_.clearPending();
}

void DecodeWorker::resume() {
  paused_.store(false, std::memory_order_release);
}

void DecodeWorker::submitFrame(const uint8_t* lumaData, int32_t width,
                               int32_t height, int32_t stride,
                               int64_t timestampMs) {
  if (!running_.load(std::memory_order_acquire) ||
      paused_.load(std::memory_order_acquire)) {
    return;
  }
  if (lumaData == nullptr || width <= 0 || height <= 0 || stride < width) {
    return;
  }
  mailbox_.publish(lumaData, width, height, stride, timestampMs);
}

void DecodeWorker::updateConfig(const ScannerConfig& config) {
  std::lock_guard<std::mutex> lock(configMutex_);
  config_ = config;
}

void DecodeWorker::resetDeduplicator() {
  std::lock_guard<std::mutex> lock(configMutex_);
  deduplicator_.reset();
}

DecodeWorker::Stats DecodeWorker::stats() const {
  return Stats{
      framesProcessed_.load(std::memory_order_acquire),
      codesEmitted_.load(std::memory_order_acquire),
      mailbox_.stats(),
  };
}

void DecodeWorker::workerLoop() {
  PixelFrame workingFrame;

  while (running_.load(std::memory_order_acquire)) {
    if (!mailbox_.waitAndTake(workingFrame)) {
      break;
    }

    if (paused_.load(std::memory_order_acquire) ||
        !running_.load(std::memory_order_acquire)) {
      continue;
    }

    if (!decoder_ || !workingFrame.isValid()) {
      continue;
    }

    ScannerConfig activeConfig;
    {
      std::lock_guard<std::mutex> lock(configMutex_);
      activeConfig = config_;
    }

    const auto decodeStart = std::chrono::steady_clock::now();
    DecodeResult result =
        decoder_->decode(workingFrame, activeConfig, cancellation_.token());
    const auto decodeEnd = std::chrono::steady_clock::now();

    framesProcessed_.fetch_add(1, std::memory_order_acq_rel);

    if (result.metrics.cancelled ||
        !running_.load(std::memory_order_acquire) ||
        paused_.load(std::memory_order_acquire)) {
      continue;
    }

    result.metrics.frameSequenceId = workingFrame.sequenceId;
    result.metrics.imageWidth = workingFrame.width;
    result.metrics.imageHeight = workingFrame.height;
    const double measuredDecodeMs =
        std::chrono::duration<double, std::milli>(decodeEnd - decodeStart)
            .count();
    if (result.metrics.decodeTimeMs <= 0.0) {
      result.metrics.decodeTimeMs = measuredDecodeMs;
    }
    if (result.metrics.qrDecodingMs <= 0.0) {
      result.metrics.qrDecodingMs = result.metrics.decodeTimeMs;
    }

    if (!result.hasCodes()) {
      continue;
    }

    const auto dedupStart = std::chrono::steady_clock::now();
    std::vector<QrCode> filtered;
    {
      std::lock_guard<std::mutex> lock(configMutex_);
      filtered = deduplicator_.filter(result.codes, activeConfig, nowMs());
    }
    const auto dedupEnd = std::chrono::steady_clock::now();
    result.metrics.deduplicationMs =
        std::chrono::duration<double, std::milli>(dedupEnd - dedupStart)
            .count();
    result.metrics.totalPipelineMs =
        result.metrics.cameraAcquisitionMs + result.metrics.frameTransferMs +
        result.metrics.preprocessingMs + result.metrics.qrDecodingMs +
        result.metrics.deduplicationMs;

    if (filtered.empty()) {
      continue;
    }

    result.codes = std::move(filtered);
    codesEmitted_.fetch_add(result.codes.size(), std::memory_order_acq_rel);

    OnResultCallback callbackCopy;
    {
      std::lock_guard<std::mutex> lock(callbackMutex_);
      callbackCopy = onResult_;
    }

    if (callbackCopy && running_.load(std::memory_order_acquire)) {
      callbackCopy(result);
    }

    if (activeConfig.duplicateMode == DuplicateMode::Once) {
      paused_.store(true, std::memory_order_release);
      mailbox_.clearPending();
    }
  }
}

int64_t DecodeWorker::nowMs() const { return clock_(); }

}  // namespace windows_qr_scanner
