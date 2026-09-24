import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;
import 'package:photo_gallery/services/photo_service.dart';

List<int> _u16le(int v) => [v & 0xFF, (v >> 8) & 0xFF];
List<int> _u16be(int v) => [(v >> 8) & 0xFF, v & 0xFF];
List<int> _u32le(int v) =>
    [v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, (v >> 24) & 0xFF];

List<int> _dateBytes(String value) {
  final bytes = value.codeUnits.toList();
  return [...bytes, 0, ...List<int>.filled(19 - bytes.length, 0)];
}

/// Builds a JPEG whose IFD0 `DateTime` (0x0132) differs from the Exif IFD's
/// `DateTimeOriginal` (0x9003).
Uint8List _jpegWithConflictingDates() {
  const exifIfdOffset = 38;
  const date1Offset = 56;
  const date2Offset = 76;

  final date1 = _dateBytes('2026:09:24 13:49:00');
  final date2 = _dateBytes('2022:05:10 15:46:43');

  final tiff = <int>[
    0x49, 0x49,
    ..._u16le(0x002A),
    ..._u32le(8),
    ..._u16le(2), // IFD0 entry count
    ..._u16le(0x0132), ..._u16le(2), ..._u32le(20), ..._u32le(date1Offset),
    ..._u16le(0x8769), ..._u16le(4), ..._u32le(1), ..._u32le(exifIfdOffset),
    ..._u32le(0), // no next IFD
    ..._u16le(1), // Exif IFD entry count
    ..._u16le(0x9003), ..._u16le(2), ..._u32le(20), ..._u32le(date2Offset),
    ..._u32le(0), // no next IFD
    ...date1,
    ...date2,
  ];

  final exifBody = <int>[0x45, 0x78, 0x69, 0x66, 0, 0, ...tiff];
  return Uint8List.fromList([
    0xFF, 0xD8,
    0xFF, 0xE1, ..._u16be(exifBody.length + 2), ...exifBody,
    0xFF, 0xD9,
  ]);
}

void main() {
  late Directory root;

  setUp(() {
    root = Directory.systemTemp.createTempSync('exif_date_test');
  });

  tearDown(() {
    if (root.existsSync()) root.deleteSync(recursive: true);
  });

  test('prefers DateTimeOriginal over the file DateTime tag', () async {
    final file = File(p.join(root.path, 'dates.jpg'))
      ..writeAsBytesSync(_jpegWithConflictingDates());

    final date = await PhotoService.readExifDateQuick(file.path);

    expect(date, DateTime(2022, 5, 10, 15, 46, 43));
  });

  test('falls back to DateTime when DateTimeOriginal is missing', () async {
    const ifd0DateOffset = 26;
    final date1 = _dateBytes('2021:01:02 03:04:05');
    final tiff = <int>[
      0x49, 0x49,
      ..._u16le(0x002A),
      ..._u32le(8),
      ..._u16le(1),
      ..._u16le(0x0132), ..._u16le(2), ..._u32le(20), ..._u32le(ifd0DateOffset),
      ..._u32le(0),
      ...date1,
    ];
    final exifBody = <int>[0x45, 0x78, 0x69, 0x66, 0, 0, ...tiff];
    final file = File(p.join(root.path, 'fallback.jpg'))
      ..writeAsBytesSync([
        0xFF, 0xD8,
        0xFF, 0xE1, ..._u16be(exifBody.length + 2), ...exifBody,
        0xFF, 0xD9,
      ]);

    final date = await PhotoService.readExifDateQuick(file.path);

    expect(date, DateTime(2021, 1, 2, 3, 4, 5));
  });
}