.pragma library

// The window's icons: glyphs of the Nerd Font Omarchy's font setting installs (Font Awesome's code
// points, which every Nerd Font carries), so they are drawn in the theme's own colors and follow a
// theme switch like the text does. One name per meaning; Glyph.qml draws them.
const codes = {
    "add": 0xf067, "add-person": 0xf234, "agent": 0xf06a9, "at": 0xf1fa, "attach": 0xf0c6, "back": 0xf060, "bell": 0xf0f3, "bell-off": 0xf1f6,
    "calendar": 0xf073, "call": 0xf095, "camera": 0xf03d, "camera-off": 0xf05df, "chat": 0xf27a, "chats": 0xf086,
    "check": 0xf00c, "eye": 0xf06e, "chevron-down": 0xf078, "chevron-left": 0xf053, "chevron-right": 0xf054, "chevron-up": 0xf077,
    "clock": 0xf017, "code": 0xf121, "close": 0xf00d, "copy": 0xf0c5, "delete": 0xf1f8, "download": 0xf019, "edit": 0xf040,
    "email": 0xf0e0, "emoji": 0xf118, "error": 0xf057, "file": 0xf016, "file-archive": 0xf1c6, "file-image": 0xf1c5,
    "file-pdf": 0xf1c1, "file-presentation": 0xf1c4, "file-spreadsheet": 0xf1c3, "file-text": 0xf0f6,
    "file-video": 0xf1c8, "file-word": 0xf1c2, "filter": 0xf0b0, "fit": 0xf0b2, "hang-up": 0xf0402, "hide": 0xf070, "history": 0xf1da,
    "image": 0xf03e, "info": 0xf05a, "leave": 0xf235, "menu": 0xf142, "mic": 0xf130, "mic-off": 0xf131,
    "new-chat": 0xf044, "open": 0xf08e, "person": 0xf007, "pin": 0xf08d, "power": 0xf011, "refresh": 0xf021,
    "reply": 0xf112, "save": 0xf0c7, "screen": 0xf108, "search": 0xf002, "send": 0xf1d8, "settings": 0xf013,
    "sign-in": 0xf090, "sign-out": 0xf08b, "stop": 0xf04d, "teams": 0xf0c0, "unread": 0xf0e0, "video": 0xf03d,
    "warning": 0xf071, "web": 0xf0ac, "zoom-in": 0xf00e, "zoom-out": 0xf010
}

function glyph(name) {
    const code = codes[name]
    return code === undefined ? "" : String.fromCodePoint(code)
}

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
