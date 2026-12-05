// OmaTeams' theme: omawarp's WarpTheme (native/omawarp, the operator's apps' shared base: the Omarchy
// palette followed live, the font, the text size and the sizes and mixed colors every component draws
// with) and the colors only a chat needs: its bubbles, people's colors, and presence as Teams draws it.
// It is put on the QML context as `theme` (omawarp's decisions/theme-subclassed-per-app.md).
#pragma once

#include "warptheme.h"

class Theme : public WarpTheme
{
    Q_OBJECT
    Q_PROPERTY(int bubbleRadius READ bubbleRadius NOTIFY changed)
    Q_PROPERTY(int avatarSize READ avatarSize NOTIFY changed)
    Q_PROPERTY(QColor mineBubble READ mineBubble NOTIFY changed)
    Q_PROPERTY(QColor otherBubble READ otherBubble NOTIFY changed)

public:
    // With a directory given, nothing outside it is asked: no shell configuration, no Hyprland.
    // That is what the tests use.
    explicit Theme(const QString &currentDirectory = {}, QObject *parent = nullptr) : WarpTheme(currentDirectory, parent) {}

    int bubbleRadius() const { return radius() + 4; }
    int avatarSize() const { return int(textSize() * 2.6 + 0.5); }
    QColor mineBubble() const { return mix(color("background"), color("accent"), light() ? .14 : .2); }
    QColor otherBubble() const { return raised(); }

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
};
