import 'dart:io';
import 'dart:typed_data';

import 'package:flutter_test/flutter_test.dart';
import 'package:path/path.dart' as p;
import 'package:photo_gallery/services/photo_service.dart';

List<int> _u16le(int v) => [v & 0xFF, (v >> 8) & 0xFF];
List<int> _u32le(int v) =>
    [v & 0xFF, (v >> 8) & 0xFF, (v >> 16) & 0xFF, (v >> 24) & 0xFF];
List<int> _u32be(int v) =>
    [(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF];

/// Builds a minimal HEIC container with a `meta`/`iinf`/`iloc` pointing at an
/// Exif item whose `DateTimeOriginal` is [date].
Uint8List _heicWithExifDate(String date) {
  final dateBytes = [
    ...date.codeUnits,
    0,
    ...List<int>.filled(19 - date.length, 0),
  ];
  const exifIfdOffset = 26;
  const dateOffset = 44;
  final tiff = <int>[
    0x49, 0x49,
    ..._u16le(0x002A),
    ..._u32le(8),
    ..._u16le(1),
    ..._u16le(0x8769), ..._u16le(4), ..._u32le(1), ..._u32le(exifIfdOffset),
    ..._u32le(0),
    ..._u16le(1),
    ..._u16le(0x9003), ..._u16le(2), ..._u32le(20), ..._u32le(dateOffset),
    ..._u32le(0),
    ...dateBytes,
  ];
  final exifItem = <int>[0, 0, 0, 6, ...tiff];

  final ftyp = <int>[
    0, 0, 0, 20,
    0x66, 0x74, 0x79, 0x70, // ftyp
    0x68, 0x65, 0x69, 0x63, // heic
    0, 0, 0, 0,
    0x6D, 0x69, 0x66, 0x31, // mif1
  ];
  final infe = <int>[
    0, 0, 0, 21,
    0x69, 0x6E, 0x66, 0x65, // infe
    2, 0, 0, 0,
    0, 1, // item id 1
    0, 0, // protection
    0x45, 0x78, 0x69, 0x66, // Exif
    0,
  ];
  final iinf = <int>[
    0, 0, 0, 35,
    0x69, 0x69, 0x6E, 0x66, // iinf
    0, 0, 0, 0,
    0, 1, // entry count
    ...infe,
  ];

  const exifItemOffset = 101; // ftyp (20) + meta (81)
  final iloc = <int>[
    0, 0, 0, 34,
    0x69, 0x6C, 0x6F, 0x63, // iloc
    0, 0, 0, 0,
    0x44, 0x40, // offset/length size 4, base offset size 4
    0, 1, // item count
    0, 1, // item id
    0, 0, // data reference index
    ..._u32be(exifItemOffset),
    0, 1, // extent count
    ..._u32be(0), // extent offset
    ..._u32be(exifItem.length),
  ];
  final meta = <int>[
    0, 0, 0, 81,
    0x6D, 0x65, 0x74, 0x61, // meta
    0, 0, 0, 0,
    ...iinf,
    ...iloc,
  ];

  return Uint8List.fromList([...ftyp, ...meta, ...exifItem]);
}

void main() {
  late Directory root;

  setUp(() {
    root = Directory.systemTemp.createTempSync('heic_date_test');
  });

  tearDown(() {
    if (root.existsSync()) root.deleteSync(recursive: true);
  });

  test('reads the Exif date from a HEIC container', () async {
    final file = File(p.join(root.path, 'photo.heic'))
      ..writeAsBytesSync(_heicWithExifDate('2019:07:04 12:34:56'));

    final date = await PhotoService.readHeicDateQuick(file.path);

    expect(date, DateTime(2019, 7, 4, 12, 34, 56));
  });

  test('returns null for a non-HEIC file', () async {
    final file = File(p.join(root.path, 'photo.jpg'))
      ..writeAsBytesSync([0xFF, 0xD8, 0xFF, 0xD9]);

    expect(await PhotoService.readHeicDateQuick(file.path), isNull);
  });

  test('readDateQuick handles both JPEG and HEIC', () async {
    final heic = File(p.join(root.path, 'a.heic'))
      ..writeAsBytesSync(_heicWithExifDate('2020:02:03 04:05:06'));

    final date = await PhotoService.readDateQuick(heic.path);

    expect(date, DateTime(2020, 2, 3, 4, 5, 6));
  });
}