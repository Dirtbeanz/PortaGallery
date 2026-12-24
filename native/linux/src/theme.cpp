#include "theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyleHints>

namespace {

QApplication *g_app = nullptr;
Theme::Mode g_mode = Theme::Mode::System;
Theme::Accent g_accent = Theme::Accent::Blue;
bool g_systemDark = false;
bool g_dark = false;

struct AccentSet {
    QColor accent;
    QColor accentHover;
    QColor accentSoft;
    QColor accentText;
};

AccentSet makeAccent(bool dark, Theme::Accent accent)
{
    if (dark) {
        switch (accent) {
        case Theme::Accent::Violet:
            return {QColor(0xb1, 0x97, 0xfc), QColor(0xc4, 0xad, 0xff), QColor(0x2b, 0x22, 0x44),
                    QColor(0x16, 0x0b, 0x2e)};
        case Theme::Accent::Green:
            return {QColor(0x4a, 0xde, 0x80), QColor(0x6e, 0xe7, 0xa0), QColor(0x17, 0x33, 0x26),
                    QColor(0x05, 0x2e, 0x16)};
        case Theme::Accent::Amber:
            return {QColor(0xfb, 0xbf, 0x24), QColor(0xfc, 0xd3, 0x4d), QColor(0x3a, 0x2c, 0x12),
                    QColor(0x2a, 0x1a, 0x00)};
        case Theme::Accent::Blue:
            break;
        }
        return {QColor(0x7a, 0xa7, 0xff), QColor(0x93, 0xb4, 0xff), QColor(0x1e, 0x2a, 0x44),
                QColor(0x0b, 0x12, 0x20)};
    }
    switch (accent) {
    case Theme::Accent::Violet:
        return {QColor(0x7c, 0x3a, 0xed), QColor(0x6d, 0x28, 0xd9), QColor(0xf1, 0xea, 0xfe),
                QColor(0xff, 0xff, 0xff)};
    case Theme::Accent::Green:
        return {QColor(0x05, 0x96, 0x69), QColor(0x04, 0x78, 0x57), QColor(0xe3, 0xf6, 0xef),
                QColor(0xff, 0xff, 0xff)};
    case Theme::Accent::Amber:
        return {QColor(0xd9, 0x77, 0x06), QColor(0xb4, 0x53, 0x09), QColor(0xfd, 0xf0, 0xdd),
                QColor(0xff, 0xff, 0xff)};
    case Theme::Accent::Blue:
        break;
    }
    return {QColor(0x25, 0x63, 0xeb), QColor(0x1d, 0x4e, 0xd8), QColor(0xe8, 0xf0, 0xfe),
            QColor(0xff, 0xff, 0xff)};
}

Theme::Colors makeColors(bool dark, Theme::Accent accent)
{
    const AccentSet a = makeAccent(dark, accent);
    if (dark) {
        return {
            QColor(0x0f, 0x11, 0x15), // window
            QColor(0x17, 0x1a, 0x20), // surface
            QColor(0x21, 0x25, 0x2d), // surfaceAlt
            QColor(0x2b, 0x30, 0x38), // border
            QColor(0xf3, 0xf4, 0xf6), // text
            QColor(0x9c, 0xa3, 0xaf), // muted
            a.accent,
            a.accentHover,
            a.accentSoft,
            a.accentText,
            QColor(0xf8, 0x71, 0x71), // danger
        };
    }
    return {
        QColor(0xf5, 0xf6, 0xf8), // window
        QColor(0xff, 0xff, 0xff), // surface
        QColor(0xec, 0xee, 0xf2), // surfaceAlt
        QColor(0xdf, 0xe3, 0xea), // border
        QColor(0x14, 0x17, 0x1f), // text
        QColor(0x6b, 0x72, 0x80), // muted
        a.accent,
        a.accentHover,
        a.accentSoft,
        a.accentText,
        QColor(0xdc, 0x26, 0x26), // danger
    };
}

bool effectiveDark(Theme::Mode mode, bool systemDark)
{
    switch (mode) {
    case Theme::Mode::Light:
        return false;
    case Theme::Mode::Dark:
        return true;
    case Theme::Mode::System:
        break;
    }
    return systemDark;
}

bool detectDark(QApplication &app)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    const Qt::ColorScheme scheme = app.styleHints()->colorScheme();
    if (scheme == Qt::ColorScheme::Dark)
        return true;
    if (scheme == Qt::ColorScheme::Light)
        return false;
#endif
    return app.palette().color(QPalette::Window).lightness() < 128;
}

QString appStyleSheet(const Theme::Colors &c)
{
    QString qss = QStringLiteral(R"(
QMainWindow, QDialog { background: @window; }
QWidget { color: @text; }
QMenuBar { background: @window; color: @text; padding: 2px 6px; border: none; }
QMenuBar::item { padding: 5px 10px; border-radius: 6px; background: transparent; }
QMenuBar::item:selected { background: @surfaceAlt; }
QMenu { background: @surface; color: @text; border: 1px solid @border; border-radius: 8px; padding: 6px; }
QMenu::item { padding: 6px 24px 6px 10px; border-radius: 5px; background: transparent; }
QMenu::item:selected { background: @accentSoft; }
QMenu::separator { height: 1px; background: @border; margin: 4px 6px; }
QStatusBar { background: @window; color: @muted; border-top: 1px solid @border; }
QStatusBar::item { border: none; }
QStatusBar QLabel { color: @muted; font-size: 12px; padding: 2px 8px; }
QLabel#brandLabel { font-size: 17px; font-weight: bold; padding: 0 6px 0 2px; }
QLabel#pageTitle { font-size: 19px; font-weight: bold; }
QLabel#sectionHeader { color: @muted; font-size: 12px; font-weight: bold; padding: 14px 2px 4px 2px; }
QLabel[hint="true"] { color: @muted; font-size: 13px; padding: 0 0 2px 0; }
QLabel[muted="true"] { color: @muted; }
QLabel#selectionCount { color: @accent; font-weight: 600; padding: 0 4px; }

QTabBar#mainTabs { background: transparent; }
QTabBar#mainTabs::tab { background: transparent; color: @muted; padding: 8px 14px; margin: 2px; border: none; border-radius: 8px; }
QTabBar#mainTabs::tab:hover { background: @surfaceAlt; color: @text; }
QTabBar#mainTabs::tab:selected { background: @accentSoft; color: @accent; }

QPushButton { background: @surface; color: @text; border: 1px solid @border; border-radius: 8px; padding: 7px 12px; }
QPushButton:hover { background: @surfaceAlt; }
QPushButton:pressed { background: @accentSoft; }
QPushButton:focus { border-color: @accent; }
QPushButton:disabled { color: @muted; background: @surfaceAlt; border-color: @border; }
QPushButton:default { background: @accent; color: @accentText; border-color: @accent; }
QPushButton:default:hover { background: @accentHover; border-color: @accentHover; }
QPushButton[danger="true"] { color: @danger; }
QPushButton[flat="true"] { background: transparent; border: 1px solid transparent; padding: 7px 10px; }

QLineEdit, QPlainTextEdit, QTextEdit, QComboBox, QSpinBox, QDoubleSpinBox, QDateEdit {
    background: @surface; color: @text; border: 1px solid @border; border-radius: 8px;
    padding: 7px 10px; selection-background-color: @accent; selection-color: @accentText;
}
QLineEdit:focus, QPlainTextEdit:focus, QTextEdit:focus, QComboBox:focus, QSpinBox:focus,
QDoubleSpinBox:focus, QDateEdit:focus { border: 1px solid @accent; }
QLineEdit:disabled, QPlainTextEdit:disabled, QComboBox:disabled, QDateEdit:disabled {
    color: @muted; background: @surfaceAlt;
}
QComboBox::drop-down { border: none; width: 22px; }
QComboBox QAbstractItemView { background: @surface; color: @text; border: 1px solid @border; selection-background-color: @accentSoft; selection-color: @text; outline: none; }

QListWidget { background: @surface; color: @text; border: 1px solid @border; border-radius: 12px; padding: 6px; outline: none; }
QListWidget::item { padding: 9px 10px; border-radius: 7px; margin: 1px 0; }
QListWidget::item:hover { background: @surfaceAlt; }
QListWidget::item:selected { background: @accentSoft; color: @text; }

QScrollArea { background: transparent; border: none; }
QScrollArea > QWidget > QWidget { background: transparent; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: @border; border-radius: 4px; min-height: 28px; }
QScrollBar::handle:vertical:hover { background: @muted; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; background: none; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
QScrollBar:horizontal { background: transparent; height: 10px; margin: 2px; }
QScrollBar::handle:horizontal { background: @border; border-radius: 4px; min-width: 28px; }
QScrollBar::handle:horizontal:hover { background: @muted; }
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; background: none; }
QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: none; }

QPushButton#driveBanner { background: @danger; color: @accentText; text-align: left; padding: 9px 16px; border: none; border-radius: 0; }
QPushButton#driveBanner:hover { background: @danger; }

QSlider::groove:horizontal { height: 4px; background: @border; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @accent; width: 14px; margin: -5px 0; border-radius: 7px; }

QCheckBox { spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid @border; border-radius: 4px; background: @surface; }
QCheckBox::indicator:checked { background: @accent; border-color: @accent; }
QToolTip { background: @surface; color: @text; border: 1px solid @border; padding: 5px 7px; }
)");
    const auto put = [&qss](const char *token, const QColor &color) {
        qss.replace(QLatin1String(token), color.name());
    };
    put("@window", c.window);
    put("@surfaceAlt", c.surfaceAlt);
    put("@surface", c.surface);
    put("@border", c.border);
    put("@text", c.text);
    put("@muted", c.muted);
    put("@accentHover", c.accentHover);
    put("@accentSoft", c.accentSoft);
    put("@accentText", c.accentText);
    put("@accent", c.accent);
    put("@danger", c.danger);
    return qss;
}

void applyPaletteAndSheet(QApplication &app)
{
    const Theme::Colors &c = Theme::colors();
    QPalette pal;
    pal.setColor(QPalette::Window, c.window);
    pal.setColor(QPalette::WindowText, c.text);
    pal.setColor(QPalette::Base, c.surface);
    pal.setColor(QPalette::AlternateBase, c.surfaceAlt);
    pal.setColor(QPalette::Text, c.text);
    pal.setColor(QPalette::Button, c.surface);
    pal.setColor(QPalette::ButtonText, c.text);
    pal.setColor(QPalette::Highlight, c.accent);
    pal.setColor(QPalette::HighlightedText, c.accentText);
    pal.setColor(QPalette::ToolTipBase, c.surface);
    pal.setColor(QPalette::ToolTipText, c.text);
    pal.setColor(QPalette::PlaceholderText, c.muted);
    pal.setColor(QPalette::Mid, c.border);
    pal.setColor(QPalette::Dark, c.border);
    pal.setColor(QPalette::Light, c.surface);
    pal.setColor(QPalette::Disabled, QPalette::Text, c.muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, c.muted);
    pal.setColor(QPalette::Disabled, QPalette::ButtonText, c.muted);
    app.setPalette(pal);
    app.setStyleSheet(appStyleSheet(c));
}

void applyCurrent(QApplication &app)
{
    g_dark = effectiveDark(g_mode, g_systemDark);
    applyPaletteAndSheet(app);
}

} // namespace

void Theme::Notifier::notify()
{
    emit changed();
}

bool Theme::isDark()
{
    return g_dark;
}

const Theme::Colors &Theme::colors()
{
    static Colors cached;
    static int cacheKey = -1;
    const int key = (g_dark ? 1 : 0) * 4 + static_cast<int>(g_accent);
    if (key != cacheKey) {
        cached = makeColors(g_dark, g_accent);
        cacheKey = key;
    }
    return cached;
}

Theme::Mode Theme::modeFromKey(const QString &key)
{
    if (key == QLatin1String("light"))
        return Mode::Light;
    if (key == QLatin1String("dark"))
        return Mode::Dark;
    return Mode::System;
}

Theme::Accent Theme::accentFromKey(const QString &key)
{
    if (key == QLatin1String("violet"))
        return Accent::Violet;
    if (key == QLatin1String("green"))
        return Accent::Green;
    if (key == QLatin1String("amber"))
        return Accent::Amber;
    return Accent::Blue;
}

QString Theme::modeKey(Mode mode)
{
    switch (mode) {
    case Mode::Light:
        return QStringLiteral("light");
    case Mode::Dark:
        return QStringLiteral("dark");
    case Mode::System:
        break;
    }
    return QStringLiteral("system");
}

QString Theme::accentKey(Accent accent)
{
    switch (accent) {
    case Accent::Violet:
        return QStringLiteral("violet");
    case Accent::Green:
        return QStringLiteral("green");
    case Accent::Amber:
        return QStringLiteral("amber");
    case Accent::Blue:
        break;
    }
    return QStringLiteral("blue");
}

Theme::Notifier *Theme::notifier()
{
    static Notifier instance;
    return &instance;
}

void Theme::apply(QApplication &app, Mode mode, Accent accent)
{
    g_app = &app;
    g_mode = mode;
    g_accent = accent;
    g_systemDark = detectDark(app);
    app.setStyle(QStringLiteral("Fusion"));
    applyCurrent(app);
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    QObject::connect(app.styleHints(), &QStyleHints::colorSchemeChanged, &app,
                     [](Qt::ColorScheme scheme) {
                         if (scheme == Qt::ColorScheme::Unknown)
                             return;
                         g_systemDark = scheme == Qt::ColorScheme::Dark;
                         if (g_mode != Mode::System)
                             return;
                         if (g_app)
                             applyCurrent(*g_app);
                         notifier()->notify();
                     });
#endif
}

void Theme::setMode(Mode mode)
{
    g_mode = mode;
    if (g_app)
        applyCurrent(*g_app);
    notifier()->notify();
}

void Theme::setAccent(Accent accent)
{
    g_accent = accent;
    if (g_app)
        applyCurrent(*g_app);
    notifier()->notify();
}

QString Theme::viewerStyleSheet()
{
    const Colors c = makeColors(true, g_accent);
    const QColor bg(0x0c, 0x0d, 0x10);
    const QColor panel = c.surface;
    const QColor border = c.border;
    const QColor text = c.text;
    const QColor muted = c.muted;
    const QColor accent = c.accent;
    const QColor accentSoft = c.accentSoft;
    const QColor danger = c.danger;

    QString qss = QStringLiteral(R"(
QDialog { background: @bg; }
QLabel { color: @text; }
QPushButton { background: transparent; color: @text; border: 1px solid transparent; border-radius: 8px; padding: 6px 10px; }
QPushButton:hover { background: @panel; border-color: @border; }
QPushButton:pressed { background: @accentSoft; }
QPushButton:disabled { color: @muted; }
QPushButton[danger="true"] { color: @danger; }
QPushButton:default { background: @accent; color: @bg; border-color: @accent; }
QWidget#viewerPanel { background: @panel; border-left: 1px solid @border; }
QWidget#viewerPanel QPushButton { background: @panel; border: 1px solid @border; text-align: left; padding: 7px 10px; }
QWidget#viewerPanel QPushButton:hover { background: @bg; }
QLabel#viewerHint { color: @muted; font-size: 12px; padding: 6px 14px; background: @bg; border-top: 1px solid @border; }
QWidget#videoControls { background: @panel; border-top: 1px solid @border; }
QWidget#videoControls QLabel { color: @muted; font-size: 12px; }
QLineEdit, QPlainTextEdit, QTextEdit, QDateEdit, QComboBox {
    background: @panel; color: @text; border: 1px solid @border; border-radius: 8px; padding: 6px 8px;
    selection-background-color: @accent; selection-color: @bg;
}
QSlider::groove:horizontal { height: 4px; background: @border; border-radius: 2px; }
QSlider::sub-page:horizontal { background: @accent; border-radius: 2px; }
QSlider::handle:horizontal { background: @accent; width: 14px; margin: -5px 0; border-radius: 7px; }
QScrollBar:vertical { background: transparent; width: 8px; margin: 2px; }
QScrollBar::handle:vertical { background: @border; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; background: none; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
)");
    const auto put = [&qss](const char *token, const QColor &color) {
        qss.replace(QLatin1String(token), color.name());
    };
    put("@panel", panel);
    put("@border", border);
    put("@accentSoft", accentSoft);
    put("@accent", accent);
    put("@danger", danger);
    put("@muted", muted);
    put("@text", text);
    put("@bg", bg);
    return qss;
}
