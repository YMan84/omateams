.pragma library

// The icon names and glyph() are omawarp's (native/omawarp/qml/Icons.js; its Glyph draws them). These
// are the chat's own helpers: a shared file's icon name, initials, times, presence strokes.
// The icon for a shared file, by its extension.
function fileIcon(type) {
    switch ((type || "").toLowerCase()) {
    case "xlsx": case "xls": case "csv": return "file-spreadsheet"
    case "docx": case "doc": case "odt": return "file-word"
    case "pptx": case "ppt": return "file-presentation"
    case "pdf": return "file-pdf"
    case "zip": case "rar": case "7z": case "tar": case "gz": return "file-archive"
    case "png": case "jpg": case "jpeg": case "gif": case "webp": return "file-image"
    case "mp4": case "mov": return "file-video"
    case "txt": case "md": return "file-text"
    default: return "file"
    }
}

// Up to two initials of a name, for an avatar without a picture.
function initials(name) {
    const words = (name || "").replace(/[()\[\]]/g, " ").trim().split(/\s+/).filter(w => w.length > 0)
    if (words.length === 0) return "?"
    const first = words[0].charAt(0)
    const last = words.length > 1 ? words[words.length - 1].charAt(0) : ""
    return (first + last).toUpperCase()
}

// A time for a list: the time today, the date otherwise.
function shortTime(ms, locale) {
    if (!ms) return ""
    const d = new Date(ms)
    if (d.toDateString() === new Date().toDateString()) return d.toLocaleTimeString(locale, 1 /* Locale.ShortFormat */)
    return d.toLocaleDateString(locale, 1 /* Locale.ShortFormat */)
}

// A time for a message: the time, with the date when it is not today.
function messageTime(ms, locale) {
    if (!ms) return ""
    const d = new Date(ms)
    const time = d.toLocaleTimeString(locale, 1 /* Locale.ShortFormat */)
    if (d.toDateString() === new Date().toDateString()) return time
    return d.toLocaleDateString(locale, 1 /* Locale.ShortFormat */) + " " + time
}

// The symbol inside the availability dot (Theme::presenceSymbol's names), as Teams draws it: lines
// of points in a unit square, stroked by PresenceAvatar. The check, the bar, the x and the arrow
// have their middle at the square's middle; the clock's hands start there, as a clock's do.
function presenceStrokes(name) {
    switch (name) {
    case "presence-available": return [[[0.29, 0.51], [0.44, 0.65], [0.71, 0.37]]]
    case "presence-away": return [[[0.5, 0.28], [0.5, 0.52], [0.66, 0.63]]]
    case "presence-dnd": return [[[0.29, 0.5], [0.71, 0.5]]]
    case "presence-offline": return [[[0.35, 0.35], [0.65, 0.65]], [[0.65, 0.35], [0.35, 0.65]]]
    case "presence-oof": return [[[0.68, 0.5], [0.32, 0.5]], [[0.48, 0.34], [0.32, 0.5], [0.48, 0.66]]]
    default: return []
    }
}

// Text from Teams (a name, a message) made safe to put into rich text (Text.StyledText): its &, <, >
// and " become entities, so it shows as typed rather than as formatting or a link.
function escaped(text) {
    return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/"/g, "&quot;")
}
