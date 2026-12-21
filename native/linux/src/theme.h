#pragma once

#include <QColor>
#include <QObject>
#include <QString>

class QApplication;

/** Theme modes, accent colours, and Qt widget style for a clean, simple look. */
namespace Theme {

enum class Mode { System, Light, Dark };
enum class Accent { Blue, Violet, Green, Amber };

struct Colors {
    QColor window;
    QColor surface;
    QColor surfaceAlt;
    QColor border;
    QColor text;
    QColor muted;
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor accentText;
    QColor danger;
};

class Notifier : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    void notify();

signals:
    void changed();
};

bool isDark();
const Colors &colors();

Mode modeFromKey(const QString &key);
Accent accentFromKey(const QString &key);
QString modeKey(Mode mode);
QString accentKey(Accent accent);

/** Applies the Fusion style, palette, and style sheet. Follows system changes in System mode. */
void apply(QApplication &app, Mode mode, Accent accent);
void setMode(Mode mode);
void setAccent(Accent accent);

/** Emits changed() when the effective colours change. */
Notifier *notifier();

/** Dark style sheet for the photo and video viewer. */
QString viewerStyleSheet();

} // namespace Theme
