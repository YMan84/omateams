// Copied from omaci (MIT, Copyright (c) 2026 Jankees van Woezik), by way of Omabraid; its theme
// watching follows Omacut (MIT, David Heinemeier Hansson). The MIT notice is in
// LICENSES/omaci-MIT.txt. OmaTeams' changes: no character grid; spacing, sizes and the colors a
// chat needs (bubbles, presence, links) derived from the palette.
#pragma once

#include <QColor>
#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// The Omarchy theme, followed live: its palette (colors.toml), the desktop's font and text size,
// and Hyprland's corner rounding. A theme switch recolors the window at once.
class Theme : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accentColor NOTIFY changed)
    Q_PROPERTY(QColor accentForeground READ accentForeground NOTIFY changed)
    Q_PROPERTY(QColor background READ backgroundColor NOTIFY changed)
    Q_PROPERTY(QColor foreground READ foregroundColor NOTIFY changed)
    Q_PROPERTY(bool light READ light NOTIFY changed)
    Q_PROPERTY(QVariantMap colors READ colors NOTIFY changed)
    // The desktop's font (the monospace one Omarchy's font setting writes) and the text size the
    // shell is set to.
    Q_PROPERTY(QString font READ font NOTIFY changed)
    Q_PROPERTY(int textSize READ textSize NOTIFY changed)
    Q_PROPERTY(int smallTextSize READ smallTextSize NOTIFY changed)
    Q_PROPERTY(int largeTextSize READ largeTextSize NOTIFY changed)
    // Hyprland's window rounding, so the window's frames have the corners the windows have; bubbles
    // are always a little rounder, so they stay bubbles when the windows are square.
    Q_PROPERTY(int radius READ radius NOTIFY changed)
    Q_PROPERTY(int bubbleRadius READ bubbleRadius NOTIFY changed)
    // Spacing and sizes, in pixels, all from the text size: a bigger text size makes the whole
    // window bigger, as Kirigami's units did.
    Q_PROPERTY(int smallSpacing READ smallSpacing NOTIFY changed)
    Q_PROPERTY(int spacing READ spacing NOTIFY changed)
    Q_PROPERTY(int largeSpacing READ largeSpacing NOTIFY changed)
    Q_PROPERTY(int iconSize READ iconSize NOTIFY changed)
    Q_PROPERTY(int avatarSize READ avatarSize NOTIFY changed)
    Q_PROPERTY(int controlHeight READ controlHeight NOTIFY changed)
    // The few colors the window is drawn in, mixed from the palette so they sit right on any
    // theme: surfaces a step away from the background, text in three strengths, and states.
    Q_PROPERTY(QColor panel READ panel NOTIFY changed)
    Q_PROPERTY(QColor chrome READ chrome NOTIFY changed)
    Q_PROPERTY(QColor raised READ raised NOTIFY changed)
    Q_PROPERTY(QColor hover READ hover NOTIFY changed)
    Q_PROPERTY(QColor line READ line NOTIFY changed)
    Q_PROPERTY(QColor text READ text NOTIFY changed)
    Q_PROPERTY(QColor dim READ dim NOTIFY changed)
    Q_PROPERTY(QColor faint READ faint NOTIFY changed)
    Q_PROPERTY(QColor ok READ ok NOTIFY changed)
    Q_PROPERTY(QColor bad READ bad NOTIFY changed)
    Q_PROPERTY(QColor warn READ warn NOTIFY changed)
    Q_PROPERTY(QColor info READ info NOTIFY changed)
    Q_PROPERTY(QColor badSoft READ badSoft NOTIFY changed)
    Q_PROPERTY(QColor warnSoft READ warnSoft NOTIFY changed)
    Q_PROPERTY(QColor accentSoft READ accentSoft NOTIFY changed)
    // A chat's colors: my bubbles a tint of the accent, others' a raised surface, links the accent.
    Q_PROPERTY(QColor mineBubble READ mineBubble NOTIFY changed)
    Q_PROPERTY(QColor otherBubble READ otherBubble NOTIFY changed)
    Q_PROPERTY(QColor link READ link NOTIFY changed)
    Q_PROPERTY(QColor selection READ selection NOTIFY changed)

public:
    // With a directory given, nothing outside it is asked: no shell configuration, no Hyprland.
    // That is what the tests use.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr);

    QString font() const { return m_font; }
    int textSize() const { return m_textSize; }
    int smallTextSize() const { return qMax(8, int(m_textSize * 0.85 + 0.5)); }
    int largeTextSize() const { return int(m_textSize * 1.3 + 0.5); }
    int radius() const { return m_radius; }
    int bubbleRadius() const { return m_radius + 4; }
    void setRadius(int radius);
    int smallSpacing() const { return qMax(2, int(m_textSize * 0.25 + 0.5)); }
    int spacing() const { return qMax(4, int(m_textSize * 0.5 + 0.5)); }
    int largeSpacing() const { return m_textSize; }
    int iconSize() const { return int(m_textSize * 1.25 + 0.5); }
    int avatarSize() const { return int(m_textSize * 2.6 + 0.5); }
    int controlHeight() const { return int(m_textSize * 2.3 + 0.5); }
    // The `base-size` under `[font]` in a shell.toml, or 0 when it has none.
    static int readBaseSize(const QString &path);

    QString accent() const { return m_colors.value("accent").toString(); }
    QString background() const { return m_colors.value("background").toString(); }
    QString foreground() const { return m_colors.value("foreground").toString(); }
    // Black or white, whichever reads on the accent.
    QColor accentForeground() const;
    bool light() const;
    QVariantMap colors() const { return m_colors; }

    QColor color(const QString &name) const { return QColor(m_colors.value(name).toString()); }
    QColor accentColor() const { return color("accent"); }
    QColor backgroundColor() const { return color("background"); }
    QColor foregroundColor() const { return color("foreground"); }
    // `amount` of the way from one color to the other.
    Q_INVOKABLE static QColor mix(const QColor &from, const QColor &to, double amount);
    QColor toward(double amount) const { return mix(color("background"), color("foreground"), amount); }
    QColor panel() const { return toward(.035); }
    // Sidebars (the left column): darker than the background, as Herdr's and omawarp's `chrome`
    // (WarpTheme): the background 32% of the way to black on a dark theme, 5% on a light one.
    QColor chrome() const { return mix(color("background"), Qt::black, light() ? .05 : .32); }
    // A shade of `base` toward the foreground, as panel (.035), hover (.06) and raised (.085) are of the
    // background: the same shades for parts drawn on another surface (palette.window, the sidebar's chrome).
    Q_INVOKABLE QColor over(const QColor &base, double amount) const { return mix(base, color("foreground"), amount); }
    QColor raised() const { return toward(.085); }
    QColor hover() const { return toward(.06); }
    QColor line() const { return toward(.13); }
    QColor text() const { return light() ? color("foreground") : mix(color("foreground"), Qt::white, .25); }
    QColor dim() const { return toward(.62); }
    QColor faint() const { return toward(.36); }
    QColor ok() const { return color("green"); }
    QColor bad() const { return color("red"); }
    QColor warn() const { return color("yellow"); }
    QColor info() const { return color("blue"); }
    QColor badSoft() const { return mix(color("background"), color("red"), .16); }
    QColor warnSoft() const { return mix(color("background"), color("yellow"), .16); }
    QColor accentSoft() const { return mix(color("background"), color("accent"), .16); }
    QColor mineBubble() const { return mix(color("background"), color("accent"), light() ? .14 : .2); }
    QColor otherBubble() const { return raised(); }
    QColor link() const { return color("accent"); }
    // The theme's own selection color when it has one, else a tint of the accent.
    QColor selection() const { return m_colors.contains("selection") ? color("selection") : mix(color("background"), color("accent"), .3); }

    // The color of a presence ("Available", "Busy", "Away"...): Teams' green, red or amber whatever
    // the theme (`fixed-presence-colors`), or the theme's faint gray for offline and unknown.
    Q_INVOKABLE QColor presenceColor(const QString &availability) const;
    // The symbol inside the availability dot, as Teams draws it (OST desktop/qml/PresenceBadge.qml):
    // an Icons.js name, "presence-available" (a check), "presence-away" (a clock), "presence-dnd" (a
    // bar), "presence-oof" (an arrow), "presence-offline" (an x), or "" (busy: a plain dot; unknown).
    Q_INVOKABLE static QString presenceSymbol(const QString &availability);
    // Offline and out of office are an outline in Teams, not a filled dot.
    Q_INVOKABLE static bool presenceOutlined(const QString &availability);
    // A color for a name: the same name is always the same hue; the saturation and lightness are
    // the theme's (lighter on dark themes, darker on light ones). Avatars without a picture use it.
    Q_INVOKABLE QColor person(const QString &name) const;
    Q_INVOKABLE static int hashHue(const QString &name);

    // Every `name = "#rrggbb"` in a theme's colors.toml, quoted or bare.
    static QVariantMap readColors(const QString &path);

signals:
    void changed();

private:
    void reload();
    void askRounding();

    QString m_directory;
    QVariantMap m_colors;
    bool m_desktop = false;
    QString m_font = "monospace";
    int m_textSize = 13;
    int m_radius = 0;
    QFileSystemWatcher m_watcher;
    QTimer m_debounce;
};
