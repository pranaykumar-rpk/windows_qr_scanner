#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "windows_qr_engine/cancellation_token.h"
#include "windows_qr_engine/decode_worker.h"
#include "windows_qr_engine/frame_mailbox.h"
#include "windows_qr_engine/qr_decoder.h"
#include "windows_qr_engine/result_deduplicator.h"
#include "windows_qr_engine/types.h"

namespace {

using namespace windows_qr_scanner;

int g_failures = 0;

#define EXPECT_TRUE(cond)                                                     \
  do {                                                                        \
    if (!(cond)) {                                                            \
      std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " #cond   \
                << "\n";                                                      \
      ++g_failures;                                                           \
    }                                                                         \
  } while (false)

#define EXPECT_EQ(a, b)                                                       \
  do {                                                                        \
    const auto _va = (a);                                                     \
    const auto _vb = (b);                                                     \
    if (!(_va == _vb)) {                                                      \
      std::cerr << "[FAIL] " << __FILE__ << ":" << __LINE__ << " -> " #a      \
                << " (" << _va << ") != " #b << " (" << _vb << ")\n";         \
      ++g_failures;                                                           \
    }                                                                         \
  } while (false)

class FakeDecoder final : public IQrDecoder {
 public:
  std::atomic<int> delayMs{0};
  std::atomic<int> callCount{0};
  std::string codePrefix = "QR-";

  DecodeResult decode(const PixelFrame& frame, const ScannerConfig&,
                      const CancellationToken& cancelToken) override {
    callCount.fetch_add(1, std::memory_order_acq_rel);
    const int d = delayMs.load(std::memory_order_acquire);
    if (d > 0) {
      for (int i = 0; i < d; i += 2) {
        if (cancelToken.isCancelled()) {
          DecodeResult cancelled;
          cancelled.metrics.cancelled = true;
          return cancelled;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
    }

    DecodeResult res;
    res.metrics.stageUsed = 0;
    if (!frame.data.empty() && frame.data[0] > 0) {
      QrCode code;
      code.text = codePrefix + std::to_string(frame.data[0]);
      res.codes.push_back(std::move(code));
    }
    return res;
  }
};

void testFrameMailboxLatestFrameWins() {
  FrameMailbox mailbox;
  std::vector<uint8_t> f1(16, 1);
  std::vector<uint8_t> f2(16, 2);
  std::vector<uint8_t> f3(16, 3);

  mailbox.publish(f1.data(), 4, 4, 4, 100);
  mailbox.publish(f2.data(), 4, 4, 4, 110);
  mailbox.publish(f3.data(), 4, 4, 4, 120);

  PixelFrame out;
  EXPECT_TRUE(mailbox.waitAndTake(out));
  EXPECT_EQ(out.width, 4);
  EXPECT_EQ(out.height, 4);
  EXPECT_EQ(out.timestampMs, 120);
  EXPECT_EQ(out.data[0], static_cast<uint8_t>(3));

  const auto stats = mailbox.stats();
  EXPECT_EQ(stats.publishedFrames, 3u);
  EXPECT_EQ(stats.consumedFrames, 1u);
  EXPECT_EQ(stats.droppedFrames, 2u);

  mailbox.close();
  EXPECT_TRUE(!mailbox.waitAndTake(out));
}

void testPixelFrameStridedCopy() {
  // 3x2 image with stride 5 (2 padding bytes per row).
  const std::vector<uint8_t> src = {
      10, 11, 12, 99, 99,
      20, 21, 22, 99, 99,
  };
  PixelFrame frame;
  frame.copyFrom(src.data(), 3, 2, 5, 500, 1);
  EXPECT_TRUE(frame.isValid());
  EXPECT_EQ(frame.stride, 3);
  EXPECT_EQ(frame.data.size(), 6u);
  EXPECT_EQ(frame.data[0], static_cast<uint8_t>(10));
  EXPECT_EQ(frame.data[2], static_cast<uint8_t>(12));
  EXPECT_EQ(frame.data[3], static_cast<uint8_t>(20));
  EXPECT_EQ(frame.data[5], static_cast<uint8_t>(22));
}

void testDeduplicatorModes() {
  ResultDeduplicator dedup;
  ScannerConfig cfg;
  cfg.duplicateMode = DuplicateMode::UniqueWithCooldown;
  cfg.duplicateCooldownMs = 1000;

  QrCode hello;
  hello.text = "HELLO";
  std::vector<QrCode> codes = {hello};

  auto r1 = dedup.filter(codes, cfg, 1000);
  EXPECT_EQ(r1.size(), 1u);

  // Within cooldown -> suppressed.
  auto r2 = dedup.filter(codes, cfg, 1500);
  EXPECT_EQ(r2.size(), 0u);

  // After cooldown -> emitted again.
  auto r3 = dedup.filter(codes, cfg, 2000);
  EXPECT_EQ(r3.size(), 1u);

  // Once mode.
  dedup.reset();
  cfg.duplicateMode = DuplicateMode::Once;
  EXPECT_EQ(dedup.filter(codes, cfg, 3000).size(), 1u);
  EXPECT_EQ(dedup.filter(codes, cfg, 9000).size(), 0u);
  EXPECT_TRUE(dedup.hasEmittedOnce());

  // Continuous mode.
  dedup.reset();
  cfg.duplicateMode = DuplicateMode::Continuous;
  EXPECT_EQ(dedup.filter(codes, cfg, 3000).size(), 1u);
  EXPECT_EQ(dedup.filter(codes, cfg, 3001).size(), 1u);
}

void testDecodeWorkerAsyncAndSkipping() {
  auto decoder = std::make_shared<FakeDecoder>();
  decoder->delayMs.store(20);

  int64_t fakeClock = 1000;
  DecodeWorker worker(decoder, [&]() { return fakeClock; });

  std::mutex resultMutex;
  std::condition_variable resultCv;
  std::vector<std::string> emitted;

  ScannerConfig cfg;
  cfg.duplicateMode = DuplicateMode::Continuous;

  worker.start(cfg, [&](const DecodeResult& res) {
    std::lock_guard<std::mutex> lock(resultMutex);
    for (const auto& c : res.codes) {
      emitted.push_back(c.text);
    }
    resultCv.notify_all();
  });

  // Burst 20 frames rapidly while decoder takes 20ms per frame.
  for (uint8_t i = 1; i <= 20; ++i) {
    std::vector<uint8_t> frame(16, i);
    worker.submitFrame(frame.data(), 4, 4, 4, fakeClock + i);
  }

  {
    std::unique_lock<std::mutex> lock(resultMutex);
    resultCv.wait_for(lock, std::chrono::milliseconds(500),
                      [&]() { return !emitted.empty(); });
  }

  // Wait briefly for the last staged frame to finish.
  std::this_thread::sleep_for(std::chrono::milliseconds(60));
  worker.stop();

  const auto stats = worker.stats();
  EXPECT_TRUE(stats.mailboxStats.droppedFrames > 0);
  EXPECT_TRUE(stats.framesProcessed < 20);
  EXPECT_TRUE(!emitted.empty());
  EXPECT_TRUE(!worker.isRunning());
}

void testDecodeWorkerRepeatedLifecycleAndPauseResume() {
  auto decoder = std::make_shared<FakeDecoder>();
  DecodeWorker worker(decoder);

  ScannerConfig cfg;
  cfg.duplicateMode = DuplicateMode::Continuous;

  std::atomic<int> callbacksAfterStop{0};
  std::atomic<bool> stoppedFlag{false};

  for (int cycle = 0; cycle < 10; ++cycle) {
    stoppedFlag.store(false);
    worker.start(cfg, [&](const DecodeResult&) {
      if (stoppedFlag.load()) {
        callbacksAfterStop.fetch_add(1);
      }
    });

    worker.pause();
    EXPECT_TRUE(worker.isPaused());
    std::vector<uint8_t> ignored(16, 42);
    worker.submitFrame(ignored.data(), 4, 4, 4, 100);

    worker.resume();
    EXPECT_TRUE(!worker.isPaused());
    std::vector<uint8_t> active(16, 7);
    worker.submitFrame(active.data(), 4, 4, 4, 200);

    worker.stop();
    stoppedFlag.store(true);
  }

  EXPECT_EQ(callbacksAfterStop.load(), 0);
}

}  // namespace

int main() {
  testFrameMailboxLatestFrameWins();
  testPixelFrameStridedCopy();
  testDeduplicatorModes();
  testDecodeWorkerAsyncAndSkipping();
  testDecodeWorkerRepeatedLifecycleAndPauseResume();

  if (g_failures == 0) {
    std::cout << "[PASS] All Phase 1 C++17 engine core tests passed.\n";
    return 0;
  }
  std::cerr << "[FAIL] " << g_failures << " test assertion(s) failed.\n";
  return 1;
}
