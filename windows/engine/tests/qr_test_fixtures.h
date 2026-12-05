#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "qrcode/QREncodeResult.h"
#include "qrcode/QREncoder.h"
#include "qrcode/QRErrorCorrectionLevel.h"
#include "windows_qr_engine/types.h"

namespace windows_qr_scanner::test_fixtures {

struct QrTestCase {
  std::string name;
  std::string category;
  std::string expectedText;
  PixelFrame frame;
};

inline PixelFrame renderQrFrame(const std::string& text, int32_t frameW,
                                int32_t frameH, int32_t modulePx,
                                int32_t offsetX, int32_t offsetY,
                                uint8_t darkLuma = 15, uint8_t lightLuma = 240,
                                uint8_t bgLuma = 235) {
  std::wstring wtext(text.begin(), text.end());
  const auto encoded = ZXing::QRCode::Encode(
      wtext, ZXing::QRCode::ErrorCorrectionLevel::Medium,
      ZXing::CharacterSet::UTF8, 0, false);
  const auto& matrix = encoded.matrix;
  const int32_t matW = matrix.width();
  const int32_t matH = matrix.height();

  const int32_t quietZone = 4;
  const int32_t qrPxW = (matW + 2 * quietZone) * modulePx;
  const int32_t qrPxH = (matH + 2 * quietZone) * modulePx;

  PixelFrame frame;
  frame.width = frameW;
  frame.height = frameH;
  frame.stride = frameW;
  frame.format = PixelFormat::Grayscale8;
  frame.data.assign(static_cast<size_t>(frameW) * static_cast<size_t>(frameH),
                    bgLuma);

  const int32_t originX =
      (offsetX < 0) ? (frameW - qrPxW) / 2 : offsetX;
  const int32_t originY =
      (offsetY < 0) ? (frameH - qrPxH) / 2 : offsetY;

  for (int32_t py = 0; py < qrPxH; ++py) {
    const int32_t fy = originY + py;
    if (fy < 0 || fy >= frameH) continue;
    const int32_t my = py / modulePx - quietZone;
    for (int32_t px = 0; px < qrPxW; ++px) {
      const int32_t fx = originX + px;
      if (fx < 0 || fx >= frameW) continue;
      const int32_t mx = px / modulePx - quietZone;
      const bool isDark =
          (mx >= 0 && mx < matW && my >= 0 && my < matH && matrix.get(mx, my));
      frame.data[static_cast<size_t>(fy) * frameW + fx] =
          isDark ? darkLuma : lightLuma;
    }
  }
  return frame;
}

inline PixelFrame applyBoxBlur(const PixelFrame& src, int32_t radius) {
  PixelFrame dst = src;
  const int32_t w = src.width;
  const int32_t h = src.height;
  for (int32_t y = 0; y < h; ++y) {
    for (int32_t x = 0; x < w; ++x) {
      int32_t sum = 0;
      int32_t count = 0;
      for (int32_t dy = -radius; dy <= radius; ++dy) {
        const int32_t sy = std::clamp(y + dy, 0, h - 1);
        for (int32_t dx = -radius; dx <= radius; ++dx) {
          const int32_t sx = std::clamp(x + dx, 0, w - 1);
          sum += src.data[static_cast<size_t>(sy) * w + sx];
          ++count;
        }
      }
      dst.data[static_cast<size_t>(y) * w + x] =
          static_cast<uint8_t>(sum / count);
    }
  }
  return dst;
}

inline PixelFrame applyRotationDegrees(const PixelFrame& src, double degrees,
                                       uint8_t fill = 235) {
  PixelFrame dst = src;
  std::fill(dst.data.begin(), dst.data.end(), fill);
  const double rad = degrees * 3.14159265358979323846 / 180.0;
  const double cosA = std::cos(-rad);
  const double sinA = std::sin(-rad);
  const double cx = src.width * 0.5;
  const double cy = src.height * 0.5;

  for (int32_t y = 0; y < src.height; ++y) {
    for (int32_t x = 0; x < src.width; ++x) {
      const double dx = x - cx;
      const double dy = y - cy;
      const double sx = dx * cosA - dy * sinA + cx;
      const double sy = dx * sinA + dy * cosA + cy;
      const int32_t x0 = static_cast<int32_t>(std::floor(sx));
      const int32_t y0 = static_cast<int32_t>(std::floor(sy));
      if (x0 >= 0 && x0 + 1 < src.width && y0 >= 0 && y0 + 1 < src.height) {
        const double fx = sx - x0;
        const double fy = sy - y0;
        const uint8_t p00 = src.data[static_cast<size_t>(y0) * src.width + x0];
        const uint8_t p10 =
            src.data[static_cast<size_t>(y0) * src.width + x0 + 1];
        const uint8_t p01 =
            src.data[static_cast<size_t>(y0 + 1) * src.width + x0];
        const uint8_t p11 =
            src.data[static_cast<size_t>(y0 + 1) * src.width + x0 + 1];
        const double top = p00 * (1.0 - fx) + p10 * fx;
        const double bot = p01 * (1.0 - fx) + p11 * fx;
        dst.data[static_cast<size_t>(y) * src.width + x] =
            static_cast<uint8_t>(std::clamp(top * (1.0 - fy) + bot * fy, 0.0, 255.0));
      }
    }
  }
  return dst;
}

inline PixelFrame applyNoise(const PixelFrame& src, int32_t amplitude) {
  PixelFrame dst = src;
  uint32_t seed = 0x12345678u;
  for (auto& px : dst.data) {
    seed = seed * 1664525u + 1013904223u;
    const int32_t delta =
        static_cast<int32_t>((seed >> 16) % static_cast<uint32_t>(2 * amplitude + 1)) -
        amplitude;
    px = static_cast<uint8_t>(std::clamp(static_cast<int32_t>(px) + delta, 0, 255));
  }
  return dst;
}

inline PixelFrame renderMultiQrFrame(const std::string& leftText,
                                     const std::string& rightText,
                                     int32_t frameW = 1280,
                                     int32_t frameH = 720,
                                     int32_t modulePx = 6) {
  PixelFrame left = renderQrFrame(leftText, frameW, frameH, modulePx, 120, 180);
  PixelFrame right =
      renderQrFrame(rightText, frameW, frameH, modulePx, frameW / 2 + 100, 180);

  for (size_t i = 0; i < left.data.size(); ++i) {
    left.data[i] = std::min(left.data[i], right.data[i]);
  }
  return left;
}

inline std::vector<QrTestCase> buildStandardDataset() {
  std::vector<QrTestCase> cases;

  cases.push_back({"normal_480p", "normal", "https://pub.dev/packages/windows_qr_scanner",
                   renderQrFrame("https://pub.dev/packages/windows_qr_scanner", 640, 480, 6, -1, -1)});
  cases.push_back({"normal_720p", "normal", "https://pub.dev/packages/windows_qr_scanner",
                   renderQrFrame("https://pub.dev/packages/windows_qr_scanner", 1280, 720, 8, -1, -1)});
  cases.push_back({"normal_1080p", "normal", "https://pub.dev/packages/windows_qr_scanner",
                   renderQrFrame("https://pub.dev/packages/windows_qr_scanner", 1920, 1080, 10, -1, -1)});

  cases.push_back({"off_center_tl_720p", "off_center", "OFF-CENTER-QR-001",
                   renderQrFrame("OFF-CENTER-QR-001", 1280, 720, 6, 24, 24)});

  cases.push_back({"small_qr_720p", "small", "SMALL-QR-2PX",
                   renderQrFrame("SMALL-QR-2PX", 1280, 720, 2, -1, -1)});

  cases.push_back({"inverted_720p", "inverted", "INVERTED-WHITE-ON-BLACK",
                   renderQrFrame("INVERTED-WHITE-ON-BLACK", 1280, 720, 8, -1, -1, 240, 15, 20)});

  const auto baseRot = renderQrFrame("ROTATED-QR-TEST", 1280, 720, 8, -1, -1);
  cases.push_back({"rotated_15deg", "rotated", "ROTATED-QR-TEST",
                   applyRotationDegrees(baseRot, 15.0)});
  cases.push_back({"rotated_30deg", "rotated", "ROTATED-QR-TEST",
                   applyRotationDegrees(baseRot, 30.0)});
  cases.push_back({"rotated_45deg", "rotated", "ROTATED-QR-TEST",
                   applyRotationDegrees(baseRot, 45.0)});
  cases.push_back({"rotated_90deg", "rotated", "ROTATED-QR-TEST",
                   applyRotationDegrees(baseRot, 90.0)});

  const auto baseBlur = renderQrFrame("BLURRY-QR-TEST", 1280, 720, 8, -1, -1);
  cases.push_back({"blur_radius2_720p", "blurry", "BLURRY-QR-TEST",
                   applyBoxBlur(baseBlur, 2)});
  cases.push_back({"blur_radius4_720p", "blurry", "BLURRY-QR-TEST",
                   applyBoxBlur(baseBlur, 4)});

  cases.push_back({"low_contrast_720p", "low_contrast", "LOW-CONTRAST-QR",
                   renderQrFrame("LOW-CONTRAST-QR", 1280, 720, 8, -1, -1, 110, 145, 140)});
  cases.push_back({"low_light_720p", "low_light", "LOW-LIGHT-QR",
                   renderQrFrame("LOW-LIGHT-QR", 1280, 720, 8, -1, -1, 8, 42, 35)});
  cases.push_back({"overexposed_720p", "overexposed", "OVEREXPOSED-QR",
                   renderQrFrame("OVEREXPOSED-QR", 1280, 720, 8, -1, -1, 205, 250, 248)});

  const auto baseNoise = renderQrFrame("NOISY-QR-TEST", 1280, 720, 8, -1, -1);
  cases.push_back({"noisy_amp40_720p", "noisy", "NOISY-QR-TEST",
                   applyNoise(baseNoise, 40)});
  cases.push_back({"noisy_amp70_720p", "noisy", "NOISY-QR-TEST",
                   applyNoise(baseNoise, 70)});

  return cases;
}

}  // namespace windows_qr_scanner::test_fixtures
