import 'dart:io';
import 'dart:typed_data';

import 'package:path/path.dart' as p;

import '../models/photo_item.dart';

class PhotoService {
  static final Set<String> imageExtensions = {
    '.jpg', '.jpeg', '.jpe', '.png', '.gif', '.bmp', '.webp',
    '.heic', '.heif', '.avif', '.tif', '.tiff', '.jfif',
    '.jp2', '.j2k', '.jxl', '.svg', '.ico', '.cur',
    '.psd', '.psb', '.mpo', '.insp',
    // Camera RAW formats (embedded preview used for thumbnails).
    '.raw', '.dng', '.cr2', '.cr3', '.crw', '.nef', '.nrw', '.arw',
    '.srf', '.sr2', '.orf', '.rw2', '.pef', '.raf', '.3fr', '.fff',
    '.mef', '.mos', '.mrw', '.x3f', '.erf', '.rwl', '.kdc', '.dcr',
    '.ari', '.srw', '.iiq', '.r3d', '.ptx', '.cap', '.rwz',
  };

  static final Set<String> videoExtensions = {
    '.mp4', '.mov', '.avi', '.mkv', '.webm', '.m4v', '.3gp', '.3gpp',
    '.wmv', '.flv', '.f4v', '.mpg', '.mpeg', '.m2ts', '.mts', '.ts',
    '.ogv', '.ogg', '.vob', '.asf', '.rm', '.rmvb',
  };

  static bool isSupported(String path) {
    final ext = p.extension(path).toLowerCase();
    return imageExtensions.contains(ext) || videoExtensions.contains(ext);
  }

  static bool isVideoPath(String path) =>
      videoExtensions.contains(p.extension(path).toLowerCase());

  static bool isRawPath(String path) {
    const raw = {
      '.raw', '.dng', '.cr2', '.cr3', '.crw', '.nef', '.nrw', '.arw',
      '.srf', '.sr2', '.orf', '.rw2', '.pef', '.raf', '.3fr', '.fff',
      '.mef', '.mos', '.mrw', '.x3f', '.erf', '.rwl', '.kdc', '.dcr',
      '.ari', '.srw', '.iiq', '.r3d', '.ptx', '.cap', '.rwz',
    };
    return raw.contains(p.extension(path).toLowerCase());
  }

  static Future<List<PhotoItem>> scanDirectory(String rootPath,
      {bool showHidden = false}) async {
    final photos = <PhotoItem>[];
    final directories = <Directory>[Directory(p.absolute(rootPath))];
    while (directories.isNotEmpty) {
      final dir = directories.removeLast();
      await _scan(dir, photos, rootPath, directories, showHidden: showHidden);
    }
    photos.sort((a, b) => b.modifiedAt.compareTo(a.modifiedAt));
    return photos;
  }

  static Future<void> _scan(Directory dir, List<PhotoItem> out,
      String rootPath, List<Directory> subdirs, {bool showHidden = false}) async {
    List<FileSystemEntity> entries;
    try {
      entries = await dir.list(followLinks: false).toList();
    } catch (_) {
      return;
    }

    if (!showHidden) {
      for (final entry in entries) {
        final name = p.basename(entry.path).toLowerCase();
        if (name == '.nomedia' && entry is File) {
          return;
        }
      }
    }

    final rootAbs = p.absolute(rootPath);
    final files = <File>[];

    for (final entry in entries) {
      final name = p.basename(entry.path);
      if (!showHidden && name.startsWith('.')) continue;
      if (entry is Directory) {
        subdirs.add(entry);
      } else if (entry is File && isSupported(entry.path)) {
        files.add(entry);
      }
    }

    const batchSize = 24;
    for (var i = 0; i < files.length; i += batchSize) {
      final batch = files.sublist(
          i, i + batchSize > files.length ? files.length : i + batchSize);
      await Future.wait(batch.map((file) async {
        try {
          final stat = await file.stat();
          if (stat.type != FileSystemEntityType.file) return;
          final parent = p.dirname(file.path);
          final relative =
              parent == rootAbs ? '' : p.relative(parent, from: rootAbs);

          out.add(PhotoItem(
            path: file.path,
            name: p.basename(file.path),
            album: relative,
            sizeBytes: stat.size,
            modifiedAt: stat.modified,
            isVideo: isVideoPath(file.path),
          ));
        } catch (_) {}
      }));
    }
  }

  /// Lightweight EXIF date reader — only reads first 64KB of the file.
  /// Much faster than the full `exif` package which reads the entire file.
  static Future<DateTime?> readExifDateQuick(String path) async {
    RandomAccessFile? raf;
    try {
      final file = File(path);
      raf = await file.open();
      final header = await raf.read(65536);

      if (header.length < 12) return null;
      // Only works for JPEG (starts with FF D8).
      if (header[0] != 0xFF || header[1] != 0xD8) return null;

      var off = 2;
      while (off + 9 < header.length) {
        if (header[off] != 0xFF) { off++; continue; }
        final marker = header[off + 1];
        if (marker == 0xD8 || marker == 0xD9) { off += 2; continue; }
        if (marker >= 0xD0 && marker <= 0xDA) { off += 2; continue; }
        if (off + 3 >= header.length) break;
        final len = (header[off + 2] << 8) + header[off + 3];
        if (len < 2) break;

        // APP1 (EXIF) marker.
        if (marker == 0xE1) {
          final exifDate = _parseExifDate(header, off + 4, len - 2);
          if (exifDate != null) return exifDate;
        }
        off += 2 + len;
      }
      return null;
    } catch (_) {
      return null;
    } finally {
      try {
        await raf?.close();
      } catch (_) {}
    }
  }

  static DateTime? _parseExifDate(List<int> data, int start, int length) {
    try {
      if (length < 14 || start + 14 > data.length) return null;
      if (!(data[start] == 0x45 &&
          data[start + 1] == 0x78 &&
          data[start + 2] == 0x69 &&
          data[start + 3] == 0x66)) {
        return null;
      }
      return _parseTiffDate(data, start + 6);
    } catch (_) {
      return null;
    }
  }

  /// Parses `DateTimeOriginal` (0x9003), `DateTimeDigitized` (0x9004), then
  /// the file `DateTime` (0x0132) from a TIFF/EXIF block at [tiff].
  static DateTime? _parseTiffDate(List<int> data, int tiff) {
    try {
      if (tiff + 8 > data.length) return null;
      final little = data[tiff] == 0x49;
      if (u16(data, tiff + 2, little) != 0x002A) return null;
      final ifd0 = tiff + u32(data, tiff + 4, little);
      if (ifd0 + 2 > data.length) return null;
      final count0 = u16(data, ifd0, little);
      var entry = ifd0 + 2;
      DateTime? modification;
      int? exifIfdOffset;
      for (var i = 0; i < count0 && entry + 12 <= data.length; i++) {
        final tag = u16(data, entry, little);
        if (tag == 0x0132) {
          modification ??= _exifDateValue(data, tiff, entry, little);
        } else if (tag == 0x8769) {
          exifIfdOffset = u32(data, entry + 8, little);
        }
        entry += 12;
      }
      if (exifIfdOffset != null) {
        final exifIfd = tiff + exifIfdOffset;
        if (exifIfd + 2 <= data.length) {
          final countE = u16(data, exifIfd, little);
          var e = exifIfd + 2;
          DateTime? original;
          DateTime? digitized;
          for (var i = 0; i < countE && e + 12 <= data.length; i++) {
            final tag = u16(data, e, little);
            if (tag == 0x9003) {
              original ??= _exifDateValue(data, tiff, e, little);
            } else if (tag == 0x9004) {
              digitized ??= _exifDateValue(data, tiff, e, little);
            }
            e += 12;
          }
          if (original != null) return original;
          if (digitized != null) return digitized;
        }
      }
      return modification;
    } catch (_) {
      return null;
    }
  }

  static DateTime? _exifDateValue(
      List<int> b, int tiff, int entry, bool little) {
    try {
      final type = u16(b, entry + 2, little);
      final count = u32(b, entry + 4, little);
      if (type != 2 || count < 19 || count > 128) return null;
      final offset = count > 4 ? tiff + u32(b, entry + 8, little) : entry + 8;
      if (offset < 0 || offset + 19 > b.length) return null;
      final str = String.fromCharCodes(b.sublist(offset, offset + 19));
      final datePart = str.substring(0, 10).replaceAll(':', '-');
      final result = DateTime.tryParse('$datePart${str.substring(10)}');
      if (result != null && result.year > 1900 && result.year < 2100) {
        return result;
      }
    } catch (_) {}
    return null;
  }

  static int _u32be(List<int> b, int p) =>
      ((b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3]) &
      0xFFFFFFFF;

  static int? _readSizedInt(List<int> b, int p, int size) {
    if (size == 0) return 0;
    if (p + size > b.length) return null;
    var value = 0;
    for (var i = 0; i < size; i++) {
      value = (value << 8) | b[p + i];
    }
    return value;
  }

  static ({String type, int start, int end})? _nextBox(
      List<int> b, int off, int limit) {
    if (off + 8 > limit) return null;
    var size = _u32be(b, off);
    final type = String.fromCharCodes(b.sublist(off + 4, off + 8));
    var contentStart = off + 8;
    if (size == 1) {
      if (off + 16 > limit) return null;
      final hi = _u32be(b, off + 8);
      final lo = _u32be(b, off + 12);
      size = (hi << 32) | lo;
      contentStart = off + 16;
    } else if (size == 0) {
      size = limit - off;
    }
    if (size < 8 || off + size > limit) return null;
    return (type: type, start: contentStart, end: off + size);
  }

  static ({int start, int end})? _findBox(
      List<int> b, int start, int end, String type) {
    var off = start;
    while (off < end) {
      final box = _nextBox(b, off, end);
      if (box == null) return null;
      if (box.type == type) return (start: box.start, end: box.end);
      off = box.end;
    }
    return null;
  }

  static bool _isHeicMagic(List<int> b) {
    if (b.length < 12) return false;
    if (String.fromCharCodes(b.sublist(4, 8)) != 'ftyp') return false;
    final major = String.fromCharCodes(b.sublist(8, 12));
    return major == 'heic' ||
        major == 'heix' ||
        major == 'mif1' ||
        major == 'msf1' ||
        major == 'heif' ||
        major == 'hevc' ||
        major == 'hevx';
  }

  /// Reads the EXIF date from a HEIC/HEIF file by locating the `Exif` item
  /// through the `meta`/`iinf`/`iloc` boxes. Returns null for other formats
  /// or when no Exif item is present.
  static Future<DateTime?> readHeicDateQuick(String path) async {
    RandomAccessFile? raf;
    try {
      final file = File(path);
      final fileLength = await file.length();
      raf = await file.open();
      final prefix = await raf.read(1024 * 1024);
      if (!_isHeicMagic(prefix)) return null;

      final meta = _findBox(prefix, 0, prefix.length, 'meta');
      if (meta == null) return null;
      final metaStart = meta.start + 4; // skip version + flags
      final iinf = _findBox(prefix, metaStart, meta.end, 'iinf');
      final iloc = _findBox(prefix, metaStart, meta.end, 'iloc');
      if (iinf == null || iloc == null) return null;

      final itemId = _heicExifItemId(prefix, iinf.start, iinf.end);
      if (itemId == null) return null;
      final extent = _heicItemExtent(prefix, iloc.start, iloc.end, itemId);
      if (extent == null) return null;

      final offset = extent.$1;
      final length = extent.$2;
      if (offset < 0 || length <= 0 || offset + length > fileLength) return null;

      List<int> payload;
      if (offset + length <= prefix.length) {
        payload = prefix.sublist(offset, offset + length);
      } else {
        await raf.setPosition(offset);
        final readLength = length > 262144 ? 262144 : length;
        payload = await raf.read(readLength);
      }

      // The payload starts with a 4-byte offset to the TIFF header; search a
      // small window in case of padding.
      var tiff = -1;
      final searchEnd = payload.length < 64 ? payload.length : 64;
      for (var i = 0; i + 4 <= payload.length && i < searchEnd; i++) {
        if ((payload[i] == 0x49 &&
                payload[i + 1] == 0x49 &&
                payload[i + 2] == 0x2A &&
                payload[i + 3] == 0x00) ||
            (payload[i] == 0x4D &&
                payload[i + 1] == 0x4D &&
                payload[i + 2] == 0x00 &&
                payload[i + 3] == 0x2A)) {
          tiff = i;
          break;
        }
      }
      if (tiff < 0) return null;
      return _parseTiffDate(payload, tiff);
    } catch (_) {
      return null;
    } finally {
      try {
        await raf?.close();
      } catch (_) {}
    }
  }

  static int? _heicExifItemId(List<int> b, int iinfStart, int iinfEnd) {
    try {
      if (iinfStart + 4 > iinfEnd) return null;
      final version = b[iinfStart];
      var p = iinfStart + 4;
      int count;
      if (version == 0) {
        if (p + 2 > iinfEnd) return null;
        count = (b[p] << 8) | b[p + 1];
        p += 2;
      } else {
        if (p + 4 > iinfEnd) return null;
        count = _u32be(b, p);
        p += 4;
      }
      for (var i = 0; i < count && p < iinfEnd; i++) {
        final box = _nextBox(b, p, iinfEnd);
        if (box == null) return null;
        if (box.type == 'infe' && box.start + 12 <= box.end) {
          final infeVersion = b[box.start];
          if (infeVersion >= 2) {
            final itemId = (b[box.start + 4] << 8) | b[box.start + 5];
            final itemType =
                String.fromCharCodes(b.sublist(box.start + 8, box.start + 12));
            if (itemType == 'Exif') return itemId;
          }
        }
        p = box.end;
      }
    } catch (_) {}
    return null;
  }

  static (int, int)? _heicItemExtent(
      List<int> b, int ilocStart, int ilocEnd, int itemId) {
    try {
      if (ilocStart + 8 > ilocEnd) return null;
      final version = b[ilocStart];
      var p = ilocStart + 4;
      final sizes = b[p];
      final sizes2 = b[p + 1];
      p += 2;
      final offsetSize = sizes >> 4;
      final lengthSize = sizes & 0x0F;
      final baseOffsetSize = sizes2 >> 4;
      final indexSize = version >= 1 ? (sizes2 & 0x0F) : 0;

      int itemCount;
      if (version < 2) {
        if (p + 2 > ilocEnd) return null;
        itemCount = (b[p] << 8) | b[p + 1];
        p += 2;
      } else {
        if (p + 4 > ilocEnd) return null;
        itemCount = _u32be(b, p);
        p += 4;
      }

      for (var i = 0; i < itemCount && p < ilocEnd; i++) {
        int id;
        if (version < 2) {
          if (p + 2 > ilocEnd) return null;
          id = (b[p] << 8) | b[p + 1];
          p += 2;
        } else {
          if (p + 4 > ilocEnd) return null;
          id = _u32be(b, p);
          p += 4;
        }
        if (version >= 1) p += 2; // construction method + reserved
        if (p + 2 > ilocEnd) return null;
        p += 2; // data reference index
        final baseOffset = _readSizedInt(b, p, baseOffsetSize);
        p += baseOffsetSize;
        if (baseOffset == null || p + 2 > ilocEnd) return null;
        final extentCount = (b[p] << 8) | b[p + 1];
        p += 2;
        for (var e = 0; e < extentCount && p < ilocEnd; e++) {
          if (version >= 1 && indexSize > 0) p += indexSize;
          final extentOffset = _readSizedInt(b, p, offsetSize);
          p += offsetSize;
          final extentLength = _readSizedInt(b, p, lengthSize);
          p += lengthSize;
          if (extentOffset == null || extentLength == null) return null;
          if (id == itemId) {
            return (baseOffset + extentOffset, extentLength);
          }
        }
      }
    } catch (_) {}
    return null;
  }

  /// Reads a capture date from any supported file: JPEG EXIF or HEIC/HEIF.
  static Future<DateTime?> readDateQuick(String path) async {
    final exif = await readExifDateQuick(path);
    if (exif != null) return exif;
    return readHeicDateQuick(path);
  }

  /// Lightweight GPS reader — reads only the first 128KB for the EXIF APP1
  /// header and parses the GPS IFD. Much faster than reading whole files.
  static Future<(double, double)?> readGpsQuick(String path) async {
    RandomAccessFile? raf;
    try {
      final file = File(path);
      raf = await file.open();
      final header = await raf.read(131072);
      if (header.length < 12 || header[0] != 0xFF || header[1] != 0xD8) {
        return null;
      }
      var off = 2;
      while (off + 9 < header.length) {
        if (header[off] != 0xFF) {
          off++;
          continue;
        }
        final marker = header[off + 1];
        if (marker == 0xD8 || marker == 0xD9) {
          off += 2;
          continue;
        }
        if (marker >= 0xD0 && marker <= 0xDA) {
          off += 2;
          continue;
        }
        if (off + 3 >= header.length) break;
        final len = (header[off + 2] << 8) + header[off + 3];
        if (len < 2) break;
        if (marker == 0xE1) {
          final gps = _parseGps(header, off + 4, len - 2);
          if (gps != null) return gps;
        }
        off += 2 + len;
      }
      return null;
    } catch (_) {
      return null;
    } finally {
      try {
        await raf?.close();
      } catch (_) {}
    }
  }

  static (double, double)? _parseGps(List<int> b, int start, int length) {
    try {
      if (length < 14 || start + 8 > b.length) return null;
      // "Exif\0\0"
      if (!(b[start] == 0x45 && b[start + 1] == 0x78 &&
          b[start + 2] == 0x69 && b[start + 3] == 0x66)) {
        return null;
      }
      final tiff = start + 6;
      final little = b[tiff] == 0x49;
      final tag = u16(b, tiff + 2, little);
      if (!(tag == 0x002A || tag == 0x2A00)) return null;
      final ifd0 = tiff + u32(b, tiff + 4, little);
      if (ifd0 + 2 > b.length) return null;
      var entry = ifd0 + 2;
      final count = u16(b, ifd0, little);
      int? gpsIfdOffset;
      for (var i = 0; i < count && entry + 12 <= b.length; i++) {
        if (u16(b, entry, little) == 0x8825) {
          gpsIfdOffset = u32(b, entry + 8, little);
          break;
        }
        entry += 12;
      }
      if (gpsIfdOffset == null) return null;
      final gpsIfd = tiff + gpsIfdOffset;
      if (gpsIfd + 2 > b.length) return null;
      final gpsCount = u16(b, gpsIfd, little);
      var e = gpsIfd + 2;
      double? lat;
      double? lon;
      var latSouth = false;
      var lonWest = false;
      for (var i = 0; i < gpsCount && e + 12 <= b.length; i++) {
        final eTag = u16(b, e, little);
        final type = u16(b, e + 2, little);
        final cnt = u32(b, e + 4, little);
        if (eTag == 0x0001 && type == 2) {
          latSouth = b[e + 8] == 0x53; // 'S'
        } else if (eTag == 0x0003 && type == 2) {
          lonWest = b[e + 8] == 0x57; // 'W'
        } else if (eTag == 0x0002 && type == 5 && cnt >= 3) {
          lat = _gpsRationals(b, tiff + u32(b, e + 8, little), little, 3);
        } else if (eTag == 0x0004 && type == 5 && cnt >= 3) {
          lon = _gpsRationals(b, tiff + u32(b, e + 8, little), little, 3);
        }
        e += 12;
      }
      if (lat == null || lon == null) return null;
      if (latSouth) lat = -lat;
      if (lonWest) lon = -lon;
      if (lat == 0 && lon == 0) return null;
      if (lat.abs() > 90 || lon.abs() > 180) return null;
      return (lat, lon);
    } catch (_) {
      return null;
    }
  }

  static double? _gpsRationals(
      List<int> b, int offset, bool little, int count) {
    if (offset + count * 8 > b.length) return null;
    var value = 0.0;
    var divisor = 1.0;
    for (var i = 0; i < count; i++) {
      final numerator = u32(b, offset + i * 8, little);
      final denominator = u32(b, offset + i * 8 + 4, little);
      if (denominator == 0) return null;
      value += (numerator / denominator) / divisor;
      divisor *= 60;
    }
    return value;
  }

  static Future<Map<String, DateTime>> readExifDatesBulk(
      List<String> paths) async {
    final out = <String, DateTime>{};
    for (final path in paths) {
      final d = await readExifDateQuick(path);
      if (d != null) out[path] = d;
    }
    return out;
  }

  static String uniqueTargetPath(String directory, String fileName,
      {String? excludePath}) {
    var target = p.join(directory, fileName);
    if (target == excludePath || !File(target).existsSync()) return target;
    final ext = p.extension(fileName);
    final base = p.basenameWithoutExtension(fileName);
    var counter = 1;
    while (File(target).existsSync() && target != excludePath) {
      target = p.join(directory, '${base}_$counter$ext');
      counter++;
    }
    return target;
  }

  static Future<void> importFile(String sourcePath, String libraryPath,
      {String? subFolder}) async {
    final fileName = p.basename(sourcePath);
    var targetDir = libraryPath;
    if (subFolder != null && subFolder.isNotEmpty) {
      targetDir = p.join(libraryPath, subFolder);
      await Directory(targetDir).create(recursive: true);
    }

    final targetPath = uniqueTargetPath(targetDir, fileName);

    await File(sourcePath).copy(targetPath);

    // Stamp the copy with the photo's real capture date so imports do not
    // all group under the day they were imported. Falls back to the source
    // file's modified time when no embedded date is available.
    DateTime? stamp;
    try {
      stamp = isVideoPath(sourcePath)
          ? await readVideoDateQuick(sourcePath)
          : await readDateQuick(sourcePath);
    } catch (_) {}
    if (stamp == null) {
      try {
        stamp = (await File(sourcePath).stat()).modified;
      } catch (_) {}
    }
    if (stamp != null) {
      try {
        await File(targetPath).setLastModified(stamp);
      } catch (_) {}
    }
  }

  static Future<String> exportFile(String sourcePath, String targetPath) async {
    await File(sourcePath).copy(targetPath);
    return targetPath;
  }

  static (int, int)? readDimensions(String path) {
    RandomAccessFile? raf;
    try {
      final file = File(path);
      raf = file.openSync();
      final header = raf.readSync(65536);
      final bytes = header;
      if (bytes.length < 24) return null;

      if (bytes[0] == 0xFF && bytes[1] == 0xD8) {
        return _jpegSize(bytes);
      }

      if (bytes[0] == 0x89 && bytes[1] == 0x50) {
        final w = (bytes[16] << 24) | (bytes[17] << 16) | (bytes[18] << 8) | bytes[19];
        final h = (bytes[20] << 24) | (bytes[21] << 16) | (bytes[22] << 8) | bytes[23];
        if (h > 0) return (w, h);
      }

      if (bytes[0] == 0x47 && bytes[1] == 0x49) {
        final w = bytes[6] | (bytes[7] << 8);
        final h = bytes[8] | (bytes[9] << 8);
        if (h > 0) return (w, h);
      }

      if (bytes[0] == 0x42 && bytes[1] == 0x4D) {
        final w = bytes[18] | (bytes[19] << 8) | (bytes[20] << 16) | (bytes[21] << 24);
        final h = bytes[22] | (bytes[23] << 8) | (bytes[24] << 16) | (bytes[25] << 24);
        if (h > 0) return (w, h);
      }

      if (bytes.length >= 30 && bytes[0] == 0x52 && bytes[1] == 0x49 &&
          String.fromCharCodes(bytes.sublist(8, 12)) == 'WEBP') {
        if (bytes.length >= 30 &&
            String.fromCharCodes(bytes.sublist(12, 16)) == 'VP8X') {
          final w = 1 + (bytes[24] | (bytes[25] << 8) | (bytes[26] << 16));
          final h = 1 + (bytes[27] | (bytes[28] << 8) | (bytes[29] << 16));
          if (h > 0) return (w, h);
        }
      }
    } catch (_) {
    } finally {
      try {
        raf?.closeSync();
      } catch (_) {}
    }

    return null;
  }

  static (int, int)? _jpegSize(List<int> bytes) {
    var off = 2;
    var orientation = 1;
    var w = 0;
    var h = 0;
    while (off + 9 < bytes.length) {
      if (bytes[off] != 0xFF) {
        off++;
        continue;
      }
      final m = bytes[off + 1];
      if (m == 0xD8 || m == 0xD9) {
        off += 2;
        continue;
      }
      if (m >= 0xD0 && m <= 0xDA) {
        off += 2;
        continue;
      }
      final len = (bytes[off + 2] << 8) + bytes[off + 3];
      if (m == 0xE1 && off + 2 + len <= bytes.length) {
        orientation = exifOrientation(bytes, off + 4, len - 2);
      }
      if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
        h = (bytes[off + 5] << 8) + bytes[off + 6];
        w = (bytes[off + 7] << 8) + bytes[off + 8];
        if (h > 0 && w > 0) {
          if (orientation >= 5 && orientation <= 8) {
            final t = w;
            w = h;
            h = t;
          }
          return (w, h);
        }
        break;
      }
      off += 2 + len;
    }
    return null;
  }

  static Future<int> readExifOrientation(String path) async {
    RandomAccessFile? raf;
    try {
      raf = await File(path).open();
      final header = await raf.read(65536);
      if (header.length < 12 || header[0] != 0xFF || header[1] != 0xD8) {
        return 1;
      }
      var off = 2;
      while (off + 9 < header.length) {
        if (header[off] != 0xFF) {
          off++;
          continue;
        }
        final marker = header[off + 1];
        if (marker == 0xD8 || marker == 0xD9) {
          off += 2;
          continue;
        }
        if (marker >= 0xD0 && marker <= 0xDA) {
          off += 2;
          continue;
        }
        if (off + 3 >= header.length) break;
        final len = (header[off + 2] << 8) + header[off + 3];
        if (len < 2) break;
        if (marker == 0xE1) {
          final orientation = exifOrientation(header, off + 4, len - 2);
          if (orientation != 1) return orientation;
        }
        off += 2 + len;
      }
    } catch (_) {
    } finally {
      try {
        await raf?.close();
      } catch (_) {}
    }
    return 1;
  }

  /// Reads the embedded EXIF thumbnail (IFD1 JPEG) from a JPEG file.
  /// Reads only a small prefix of the file instead of decoding the whole
  /// original, which makes thumbnail generation far cheaper on slow drives.
  /// Also returns the image's EXIF orientation so callers can rotate the
  /// thumbnail correctly.
  static Future<(Uint8List, int, int, int)?> readExifThumbnail(
      String path) async {
    final small = await _readPrefix(path, 65536);
    if (small == null) return null;
    final quick = _scanThumb(small);
    if (quick.thumb != null) return quick.thumb;
    if (!quick.needMore) return null;
    final large = await _readPrefix(path, 262144);
    if (large == null) return null;
    return _scanThumb(large).thumb;
  }

  static Future<Uint8List?> _readPrefix(String path, int size) async {
    RandomAccessFile? raf;
    try {
      raf = await File(path).open();
      return await raf.read(size);
    } catch (_) {
      return null;
    } finally {
      try {
        await raf?.close();
      } catch (_) {}
    }
  }

  static ({(Uint8List, int, int, int)? thumb, bool needMore}) _scanThumb(
      Uint8List header) {
    if (header.length < 16 || header[0] != 0xFF || header[1] != 0xD8) {
      return (thumb: null, needMore: false);
    }
    var off = 2;
    while (off + 9 < header.length) {
      if (header[off] != 0xFF) {
        off++;
        continue;
      }
      final marker = header[off + 1];
      if (marker == 0xD8 || marker == 0xD9) {
        off += 2;
        continue;
      }
      if (marker >= 0xD0 && marker <= 0xDA) {
        off += 2;
        continue;
      }
      if (off + 3 >= header.length) break;
      final len = (header[off + 2] << 8) + header[off + 3];
      if (len < 2) break;
      final segmentEnd = off + 2 + len;
      if (marker == 0xE1) {
        if (segmentEnd > header.length) {
          return (thumb: null, needMore: true);
        }
        final (thumb, needMore) = _thumbFromApp1(header, off + 4, len - 2);
        if (thumb != null) return (thumb: thumb, needMore: false);
        if (needMore) return (thumb: null, needMore: true);
      }
      if (marker >= 0xC0 &&
          marker <= 0xCF &&
          marker != 0xC4 &&
          marker != 0xC8 &&
          marker != 0xCC) {
        break;
      }
      off = segmentEnd;
    }
    return (thumb: null, needMore: false);
  }

  static ((Uint8List, int, int, int)?, bool) _thumbFromApp1(
      List<int> b, int start, int length) {
    try {
      if (length < 14 || start + 8 > b.length) return (null, false);
      if (!(b[start] == 0x45 &&
          b[start + 1] == 0x78 &&
          b[start + 2] == 0x69 &&
          b[start + 3] == 0x66)) {
        return (null, false);
      }
      final tiff = start + 6;
      final little = b[tiff] == 0x49;
      final tag = u16(b, tiff + 2, little);
      if (!(tag == 0x002A || tag == 0x2A00)) return (null, false);
      final ifd0 = tiff + u32(b, tiff + 4, little);
      if (ifd0 + 2 > b.length) return (null, false);
      final count0 = u16(b, ifd0, little);
      final nextOffset = ifd0 + 2 + count0 * 12;
      if (nextOffset + 4 > b.length) return (null, false);
      final ifd1Offset = u32(b, nextOffset, little);
      if (ifd1Offset == 0) return (null, false);
      final ifd1 = tiff + ifd1Offset;
      if (ifd1 + 2 > b.length) return (null, false);
      final count1 = u16(b, ifd1, little);
      var entry = ifd1 + 2;
      int? thumbOffset;
      int? thumbLength;
      for (var i = 0; i < count1 && entry + 12 <= b.length; i++) {
        final t = u16(b, entry, little);
        if (t == 0x0201) thumbOffset = u32(b, entry + 8, little);
        if (t == 0x0202) thumbLength = u32(b, entry + 8, little);
        entry += 12;
      }
      if (thumbOffset == null || thumbLength == null) return (null, false);
      final begin = tiff + thumbOffset;
      final end = begin + thumbLength;
      if (end > b.length) return (null, true);
      if (thumbLength < 100 || begin < 0) return (null, false);
      final bytes = Uint8List.fromList(b.sublist(begin, end));
      if (bytes.length < 4 || bytes[0] != 0xFF || bytes[1] != 0xD8) {
        return (null, false);
      }
      final dims = _jpegSize(bytes);
      if (dims == null) return (null, false);
      final orientation = exifOrientation(b, start, length);
      return ((bytes, dims.$1, dims.$2, orientation), false);
    } catch (_) {
      return (null, false);
    }
  }

  /// Reads the EXIF date and display dimensions for each file in one pass.
  /// JPEG headers are parsed from a single 64KB read; other formats fall
  /// back to a header-only dimension read.
  static Future<List<(String, DateTime?, int?, int?)>> readHeadersBatch(
      List<String> paths) async {
    final out = <(String, DateTime?, int?, int?)>[];
    for (final path in paths) {
      DateTime? date;
      int? width;
      int? height;
      try {
        final file = File(path);
        final raf = await file.open();
        final header = await raf.read(65536);
        await raf.close();
        if (header.length >= 12 && header[0] == 0xFF && header[1] == 0xD8) {
          var off = 2;
          var orientation = 1;
          while (off + 9 < header.length) {
            if (header[off] != 0xFF) {
              off++;
              continue;
            }
            final marker = header[off + 1];
            if (marker == 0xD8 || marker == 0xD9) {
              off += 2;
              continue;
            }
            if (marker >= 0xD0 && marker <= 0xDA) {
              off += 2;
              continue;
            }
            if (off + 3 >= header.length) break;
            final len = (header[off + 2] << 8) + header[off + 3];
            if (len < 2) break;
            if (marker == 0xE1 && off + 2 + len <= header.length) {
              date ??= _parseExifDate(header, off + 4, len - 2);
              orientation = exifOrientation(header, off + 4, len - 2);
            }
            if (marker >= 0xC0 &&
                marker <= 0xCF &&
                marker != 0xC4 &&
                marker != 0xC8 &&
                marker != 0xCC) {
              final h = (header[off + 5] << 8) + header[off + 6];
              final w = (header[off + 7] << 8) + header[off + 8];
              if (h > 0 && w > 0) {
                if (orientation >= 5 && orientation <= 8) {
                  width = h;
                  height = w;
                } else {
                  width = w;
                  height = h;
                }
              }
              break;
            }
            off += 2 + len;
          }
        }
        if (width == null || height == null) {
          final dims = readDimensions(path);
          if (dims != null && dims.$1 > 0 && dims.$2 > 0) {
            width = dims.$1;
            height = dims.$2;
          }
        }
        if (date == null && _isHeicMagic(header)) {
          date = await readHeicDateQuick(path);
        }
      } catch (_) {}
      out.add((path, date, width, height));
    }
    return out;
  }

  /// Reads the creation date from an MP4/MOV `mvhd` box. Scans the first and
/// last 256KB so it works whether the metadata sits at the start or the end.
  static Future<DateTime?> readVideoDateQuick(String path) async {
    RandomAccessFile? raf;
    try {
      final file = File(path);
      final length = await file.length();
      raf = await file.open();

      DateTime? parse(List<int> b) {
        for (var i = 0; i + 20 <= b.length; i++) {
          if (b[i] == 0x6D &&
              b[i + 1] == 0x76 &&
              b[i + 2] == 0x68 &&
              b[i + 3] == 0x64) {
            final version = b[i + 4];
            int seconds;
            if (version == 1) {
              if (i + 16 > b.length) continue;
              final high = ((b[i + 8] << 24) |
                      (b[i + 9] << 16) |
                      (b[i + 10] << 8) |
                      b[i + 11]) &
                  0xFFFFFFFF;
              final low = ((b[i + 12] << 24) |
                      (b[i + 13] << 16) |
                      (b[i + 14] << 8) |
                      b[i + 15]) &
                  0xFFFFFFFF;
              if (high != 0) continue;
              seconds = low;
            } else {
              if (i + 12 > b.length) continue;
              seconds = ((b[i + 8] << 24) |
                      (b[i + 9] << 16) |
                      (b[i + 10] << 8) |
                      b[i + 11]) &
                  0xFFFFFFFF;
            }
            // MP4 times count seconds from 1904-01-01 UTC.
            final unix = seconds - 2082844800;
            if (unix <= 0) continue;
            final date =
                DateTime.fromMillisecondsSinceEpoch(unix * 1000, isUtc: true);
            if (date.year < 1990 || date.year > 2100) continue;
            return date.toLocal();
          }
        }
        return null;
      }

      final head = await raf.read(262144);
      var result = parse(head);
      if (result == null && length > 262144) {
        await raf.setPosition(length - 262144);
        final tail = await raf.read(262144);
        result = parse(tail);
      }
      return result;
    } catch (_) {
      return null;
    } finally {
      try {
        await raf?.close();
      } catch (_) {}
    }
  }

  static int exifOrientation(List<int> b, int start, int length) {
    try {
      if (start + 14 > b.length || length < 14) return 1;
      if (!(b[start] == 0x45 &&
          b[start + 1] == 0x78 &&
          b[start + 2] == 0x69 &&
          b[start + 3] == 0x66)) {
        return 1;
      }
      final tiff = start + 6;
      final little = b[tiff] == 0x49;
      if (u16(b, tiff + 2, little) != 0x002A) return 1;
      final ifd0 = tiff + u32(b, tiff + 4, little);
      if (ifd0 + 2 > b.length) return 1;
      final entryCount = u16(b, ifd0, little);
      var ifd = ifd0 + 2;
      for (var i = 0; i < entryCount && ifd + 12 <= b.length; i++) {
        final eTag = u16(b, ifd, little);
        final eType = u16(b, ifd + 2, little);
        final eCount = u32(b, ifd + 4, little);
        if (eTag == 0x0112 && eType == 3 && eCount == 1) {
          return u16(b, ifd + 8, little);
        }
        ifd += 12;
      }
    } catch (_) {}
    return 1;
  }

  static int u16(List<int> b, int p, bool little) {
    if (little) return b[p] | (b[p + 1] << 8);
    return (b[p] << 8) | b[p + 1];
  }

  static int u32(List<int> b, int p, bool little) {
    if (little) {
      return b[p] | (b[p + 1] << 8) | (b[p + 2] << 16) | (b[p + 3] << 24);
    }
    return (b[p] << 24) | (b[p + 1] << 16) | (b[p + 2] << 8) | b[p + 3];
  }
}