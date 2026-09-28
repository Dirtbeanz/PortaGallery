import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';
import 'package:provider/provider.dart';
import 'package:photo_gallery/models/photo_item.dart';
import 'package:photo_gallery/providers/gallery_provider.dart';
import 'package:photo_gallery/screens/photo_grid.dart';

class _NoThumbProvider extends GalleryProvider {
  @override
  void requestThumbnails(List<PhotoItem> photos) {}

  @override
  String? thumbPathOrNull(PhotoItem photo) => null;

  @override
  double getAspectRatio(PhotoItem photo) => photo.aspectRatio;
}

void main() {
  testWidgets('zooming keeps the same region of the timeline visible',
      (tester) async {
    final provider = _NoThumbProvider();
    final sections = List.generate(100, (s) {
      return (
        header: 'Day $s',
        photos: [
          PhotoItem(
            path: '/fixture/$s.jpg',
            name: '$s.jpg',
            album: '',
            sizeBytes: 1,
            modifiedAt: DateTime(2026),
            isVideo: true,
            aspectRatio: 1.0,
          ),
        ],
      );
    });

    Future<void> pumpGrid(double rowHeight) async {
      await tester.pumpWidget(
        ChangeNotifierProvider<GalleryProvider>.value(
          value: provider,
          child: MaterialApp(
            home: Scaffold(
              body: PhotoGrid(
                sections: sections,
                targetRowHeight: rowHeight,
              ),
            ),
          ),
        ),
      );
      await tester.pump();
    }

    Set<String> builtDayHeaders() => tester
        .widgetList<Text>(find.byType(Text))
        .map((t) => t.data)
        .whereType<String>()
        .where((s) => s.startsWith('Day '))
        .toSet();

    try {
      await tester.binding.setSurfaceSize(const Size(400, 800));
      await pumpGrid(200);

      final controller =
          tester.widget<CustomScrollView>(find.byType(CustomScrollView))
              .controller!;
      // Scroll so section 50 is the anchored region.
      controller.jumpTo(50 * (46 + 200 + 2) + 150);
      await tester.pump();

      // Zoom in: rows get much smaller. The same region of the timeline
      // should stay in view instead of the list jumping to the top.
      await pumpGrid(80);
      await tester.pumpAndSettle();

      final built = builtDayHeaders();
      expect(
        built.intersection({'Day 49', 'Day 50', 'Day 51', 'Day 52'}),
        isNotEmpty,
        reason: 'nearby date headers should remain built after zooming',
      );
      expect(built.contains('Day 0'), isFalse,
          reason: 'the list should not jump to the top');
      expect(controller.offset, greaterThan(4000));
      expect(tester.takeException(), isNull);
    } finally {
      await tester.pumpWidget(const SizedBox.shrink());
      await tester.binding.setSurfaceSize(null);
      provider.dispose();
    }
  });
}
