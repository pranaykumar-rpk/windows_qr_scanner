## 1.0.1

- Updated `pubspec.yaml` repository, homepage, and issue tracker URLs to point to `windows_qr_scanner`.
- Replaced `package:flutter/material.dart` import in `WindowsQrScannerView` with `package:flutter/widgets.dart` to resolve Flutter 3.47+ deprecation lints.
- Widened `camera` (`>=0.10.6 <0.13.0`) and `camera_windows` (`>=0.2.6 <0.4.0`) dependency constraints to support the latest stable releases.

## 1.0.0

- First stable release of `windows_qr_scanner`.
- Added full Dartdoc documentation across the public API and internal services.
- Exported `WindowsQrScannerState` and `WindowsQrScannerStatus` from the package entrypoint.

## 0.1.0

- Initial release of `windows_qr_scanner`.
- Added Windows-only QR scanning controller API.
- Added optional `WindowsQrScannerView` preview widget.
- Added frame throttling and duplicate prevention.
- Added clean architecture services for camera, frame processing, and ZXing decoding.
