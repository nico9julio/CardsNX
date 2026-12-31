#include "TextEntryScreen.hpp"

#include "core/DebugLog.hpp"

#include <nxui/core/I18n.hpp>
#include <nxui/core/Renderer.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {

int sequenceLength(unsigned char lead) {
    if ((lead & 0x80u) == 0x00u) return 1;
    if ((lead & 0xE0u) == 0xC0u) return 2;
    if ((lead & 0xF0u) == 0xE0u) return 3;
    if ((lead & 0xF8u) == 0xF0u) return 4;
    return 1;
}

int countCodepoints(const std::string& text) {
    int count = 0;
    for (std::size_t i = 0; i < text.size();) {
        i += static_cast<std::size_t>(sequenceLength(static_cast<unsigned char>(text[i])));
        ++count;
    }
    return count;
}

std::size_t clampCursor(const std::string& text, std::size_t pos) {
    if (pos >= text.size()) return text.size();
    while (pos > 0 && (static_cast<unsigned char>(text[pos]) & 0xC0u) == 0x80u)
        --pos;
    return pos;
}

std::size_t prevCodepointOffset(const std::string& text, std::size_t pos) {
    pos = clampCursor(text, pos);
    if (pos == 0) return 0;
    std::size_t prev = pos - 1;
    while (prev > 0 && (static_cast<unsigned char>(text[prev]) & 0xC0u) == 0x80u)
        --prev;
    return prev;
}

std::size_t nextCodepointOffset(const std::string& text, std::size_t pos) {
    pos = clampCursor(text, pos);
    if (pos >= text.size()) return text.size();
    const std::size_t step = static_cast<std::size_t>(
        sequenceLength(static_cast<unsigned char>(text[pos])));
    return std::min(text.size(), pos + step);
}

int codepointsBefore(const std::string& text, std::size_t bytePos) {
    const std::size_t limit = clampCursor(text, bytePos);
    int count = 0;
    for (std::size_t i = 0; i < limit;) {
        i += static_cast<std::size_t>(sequenceLength(static_cast<unsigned char>(text[i])));
        ++count;
    }
    return count;
}

#ifdef __SWITCH__
// USB HID keyboard usage codes matching HidKeyboardKey / HidKeyboardModifier.
constexpr std::uint64_t kModShift    = (1ULL << 1);
constexpr std::uint64_t kModRightAlt = (1ULL << 3);
constexpr std::uint64_t kModCapsLock = (1ULL << 8);

constexpr std::uint8_t kKeyReturn       = 40;
constexpr std::uint8_t kKeyEscape       = 41;
constexpr std::uint8_t kKeyBackspace    = 42;
constexpr std::uint8_t kKeyTab          = 43;
constexpr std::uint8_t kKeySpace        = 44;
constexpr std::uint8_t kKeyCapsLock     = 57;
constexpr std::uint8_t kKeyHome         = 74;
constexpr std::uint8_t kKeyDelete       = 76;
constexpr std::uint8_t kKeyEnd          = 77;
constexpr std::uint8_t kKeyRightArrow   = 79;
constexpr std::uint8_t kKeyLeftArrow    = 80;
constexpr std::uint8_t kKeyNumPadEnter  = 88;
constexpr std::uint8_t kKeyLeftShift    = 225;
constexpr std::uint8_t kKeyRightShift   = 229;
constexpr std::uint8_t kKeyRightAlt     = 230;
constexpr std::uint8_t kKeyDummyCalc    = 251; // sys-botbase / SwitchNetKeyboard dummy transition key

bool kbdKeyIsDown(const HidKeyboardState& st, std::uint8_t key) {
    return (st.keys[key >> 6] & (1ULL << (key & 63u))) != 0;
}

std::uint64_t effectiveKeyboardModifiers(const HidKeyboardState& st) {
    std::uint64_t mods = st.modifiers;
    if (kbdKeyIsDown(st, kKeyLeftShift) || kbdKeyIsDown(st, kKeyRightShift))
        mods |= kModShift;
    if (kbdKeyIsDown(st, kKeyRightAlt))
        mods |= kModRightAlt;
    return mods;
}

std::string applyDeadAccent(char accent, char base, bool upper) {
    if (accent == '\'') {
        switch (base) {
            case 'a': return upper ? "Á" : "á";
            case 'e': return upper ? "É" : "é";
            case 'i': return upper ? "Í" : "í";
            case 'o': return upper ? "Ó" : "ó";
            case 'u': return upper ? "Ú" : "ú";
            default: break;
        }
    } else if (accent == '"') {
        switch (base) {
            case 'a': return upper ? "Ä" : "ä";
            case 'e': return upper ? "Ë" : "ë";
            case 'i': return upper ? "Ï" : "ï";
            case 'o': return upper ? "Ö" : "ö";
            case 'u': return upper ? "Ü" : "ü";
            default: break;
        }
    } else if (accent == '`') {
        switch (base) {
            case 'a': return upper ? "À" : "à";
            case 'e': return upper ? "È" : "è";
            case 'i': return upper ? "Ì" : "ì";
            case 'o': return upper ? "Ò" : "ò";
            case 'u': return upper ? "Ù" : "ù";
            default: break;
        }
    } else if (accent == '^') {
        switch (base) {
            case 'a': return upper ? "Â" : "â";
            case 'e': return upper ? "Ê" : "ê";
            case 'i': return upper ? "Î" : "î";
            case 'o': return upper ? "Ô" : "ô";
            case 'u': return upper ? "Û" : "û";
            default: break;
        }
    }
    std::string out;
    if (accent == '\'') out = "´";
    else if (accent == '"') out = "¨";
    else out.push_back(accent);
    out.push_back(upper ? static_cast<char>(base - 'a' + 'A') : base);
    return out;
}

std::string flushDeadAccent(char& deadAccent) {
    const char acc = deadAccent;
    deadAccent = 0;
    if (acc == '\'') return "´";
    if (acc == '"') return "¨";
    if (acc != 0) return std::string(1, acc);
    return {};
}

std::string translateHidKeyToUtf8(std::uint8_t hidKey, std::uint64_t modifiers,
                                  bool spanishLayout, char& deadAccent) {
    const bool shift = (modifiers & kModShift) != 0;
    const bool caps  = (modifiers & kModCapsLock) != 0;
    const bool ralt  = (modifiers & kModRightAlt) != 0;
    const bool upper = shift ^ caps;

    if (hidKey == kKeySpace) {
        if (deadAccent != 0)
            return flushDeadAccent(deadAccent);
        return " ";
    }

    // Letters A-Z (HID 4..29)
    if (hidKey >= 4 && hidKey <= 29) {
        if (spanishLayout && ralt && hidKey == 8) { // AltGr+E
            std::string pre = deadAccent ? flushDeadAccent(deadAccent) : std::string{};
            return pre + "€";
        }
        const char base = static_cast<char>('a' + (hidKey - 4));
        if (deadAccent != 0) {
            const char acc = deadAccent;
            deadAccent = 0;
            return applyDeadAccent(acc, base, upper);
        }
        return std::string(1, static_cast<char>(upper ? ('A' + (hidKey - 4)) : base));
    }

    // NumPad digits & operators
    if (hidKey >= 89 && hidKey <= 97) return std::string(1, static_cast<char>('1' + (hidKey - 89)));
    if (hidKey == 98) return "0";
    if (hidKey == 84) return "/";
    if (hidKey == 85) return "*";
    if (hidKey == 86) return "-";
    if (hidKey == 87) return "+";
    if (hidKey == 99) return ".";

    std::string out;
    auto flushIfPending = [&]() {
        if (deadAccent != 0) out += flushDeadAccent(deadAccent);
    };

    if (spanishLayout) {
        if (hidKey >= 30 && hidKey <= 39) {
            static constexpr const char* kNormal[10] = {"1","2","3","4","5","6","7","8","9","0"};
            static constexpr const char* kShift[10]  = {"!","\"","·","$","%","&","/","(",")","="};
            static constexpr const char* kAltGr[10]  = {"|","@","#","~","","","","","",""};
            const int idx = hidKey - 30;
            flushIfPending();
            if (ralt && kAltGr[idx][0] != '\0') return out + kAltGr[idx];
            return out + (shift ? kShift[idx] : kNormal[idx]);
        }
        switch (hidKey) {
            case 45: flushIfPending(); return out + (shift ? "?" : "'");
            case 46: flushIfPending(); return out + (shift ? "¿" : "¡");
            case 47: // dead ` / ^ or [
                if (ralt) { flushIfPending(); return out + "["; }
                if (deadAccent != 0) { std::string pre = flushDeadAccent(deadAccent); return pre + (shift ? "^" : "`"); }
                deadAccent = shift ? '^' : '`';
                return {};
            case 48: flushIfPending(); return out + (ralt ? "]" : (shift ? "*" : "+"));
            case 49:
            case 50: flushIfPending(); return out + (ralt ? "}" : (shift ? "Ç" : "ç"));
            case 51: flushIfPending(); return out + (shift ? "Ñ" : "ñ");
            case 52: // dead ´ / ¨ or {
                if (ralt) { flushIfPending(); return out + "{"; }
                if (deadAccent != 0) { std::string pre = flushDeadAccent(deadAccent); return pre + (shift ? "¨" : "´"); }
                deadAccent = shift ? '"' : '\'';
                return {};
            case 53: flushIfPending(); return out + (ralt ? "\\" : (shift ? "ª" : "º"));
            case 54: flushIfPending(); return out + (shift ? ";" : ",");
            case 55: flushIfPending(); return out + (shift ? ":" : ".");
            case 56: flushIfPending(); return out + (shift ? "_" : "-");
            case 100: flushIfPending(); return out + (shift ? ">" : "<");
            default: return {};
        }
    }

    // US QWERTY
    deadAccent = 0;
    if (hidKey >= 30 && hidKey <= 39) {
        static constexpr const char* kNormal[10] = {"1","2","3","4","5","6","7","8","9","0"};
        static constexpr const char* kShift[10]  = {"!","@","#","$","%","^","&","*","(",")"};
        const int idx = hidKey - 30;
        return shift ? kShift[idx] : kNormal[idx];
    }
    switch (hidKey) {
        case 45: return shift ? "_" : "-";
        case 46: return shift ? "+" : "=";
        case 47: return shift ? "{" : "[";
        case 48: return shift ? "}" : "]";
        case 49:
        case 50: return shift ? "|" : "\\";
        case 51: return shift ? ":" : ";";
        case 52: return shift ? "\"" : "'";
        case 53: return shift ? "~" : "`";
        case 54: return shift ? "<" : ",";
        case 55: return shift ? ">" : ".";
        case 56: return shift ? "?" : "/";
        case 100: return shift ? "|" : "\\";
        default: return {};
    }
}
#endif // __SWITCH__

} // namespace

TextEntryScreen::TextEntryScreen() {
    setFrameworkTouchEnabled(false);
    setVisible(false);
    setFocusable(true);
    // Frosted backdrop is applied in onRender (same path as settings overlays).
    setLiquidGlassEnabled(false);
    setForceLiquidGlass(false);
    setBlurEnabled(false);
    setPanelOpacity(0.94f);
    setCornerRadius(18.f);
    setBorderWidth(1.f);
    applyPanelRect();
    buildLayout();
}

void TextEntryScreen::setTheme(const nxui::Theme* theme) {
    m_theme = theme;
    if (!m_theme)
        return;
    setBaseColor(m_theme->panelBase.withAlpha(
        std::clamp(m_theme->panelBase.a * 0.92f, 0.30f, 0.52f)));
    setBorderColor(m_theme->panelBorder.withAlpha(
        std::clamp(m_theme->panelBorder.a * 0.92f, 0.14f, 0.42f)));
    setHighlightColor(m_theme->panelHighlight.withAlpha(
        std::clamp(m_theme->panelHighlight.a * 0.92f, 0.05f, 0.18f)));
    setLiquidGlassShade(m_theme->mode == nxui::ThemeMode::Dark ? 0.08f : -0.03f);
}

TextEntryScreen::Metrics TextEntryScreen::metrics() const {
    // The keyboard is always drawn in the compact, flat style.
    Metrics m;
    m.panelX = 64.f;
    m.panelY = 70.f;
    m.panelW = 1152.f;
    m.panelH = 580.f;
    m.inset = 26.f;
    m.keyGap = 6.f;
    m.rowHeight = 70.f;
    m.fieldTop = 90.f;
    m.fieldHeight = 58.f;
    m.keyboardTop = 162.f;
    m.keyRadius = 12.f;
    m.boardPad = 0.f;
    return m;
}

void TextEntryScreen::applyPanelRect() {
    const Metrics m = metrics();
    setRect({m.panelX, m.panelY, m.panelW, m.panelH});
    setCornerRadius(26.f);
}

void TextEntryScreen::buildLayout() {
    auto letter = [](const char* lower, const char* upper) {
        Key key;
        key.lower = lower;
        key.upper = upper;
        return key;
    };
    auto action = [](Action what, int span) {
        Key key;
        key.action = what;
        key.span = span;
        return key;
    };

    const std::vector<Key> numberRow = {
        letter("1", "1"), letter("2", "2"), letter("3", "3"), letter("4", "4"),
        letter("5", "5"), letter("6", "6"), letter("7", "7"), letter("8", "8"),
        letter("9", "9"), letter("0", "0")};
    const std::string language = nxui::I18n::instance().activeLanguageTag();
    const bool french = language.rfind("fr", 0) == 0;
    const bool german = language.rfind("de", 0) == 0;
    const bool russian = language.rfind("ru", 0) == 0;
    const bool spanish = language.rfind("es", 0) == 0;
    const bool italian = language.rfind("it", 0) == 0;
    const bool portuguese = language.rfind("pt", 0) == 0;

    m_letters.clear();
    m_letters.push_back(numberRow);
    if (russian) {
        m_letters.push_back({letter("й", "Й"), letter("ц", "Ц"), letter("у", "У"), letter("к", "К"),
                             letter("е", "Е"), letter("н", "Н"), letter("г", "Г"), letter("ш", "Ш"),
                             letter("щ", "Щ"), letter("з", "З")});
        m_letters.push_back({letter("ф", "Ф"), letter("ы", "Ы"), letter("в", "В"), letter("а", "А"),
                             letter("п", "П"), letter("р", "Р"), letter("о", "О"), letter("л", "Л"),
                             letter("д", "Д"), letter("ж", "Ж")});
        m_letters.push_back({letter("я", "Я"), letter("ч", "Ч"), letter("с", "С"), letter("м", "М"),
                             letter("и", "И"), letter("т", "Т"), letter("ь", "Ь"), letter("б", "Б"),
                             letter("ю", "Ю"), letter("ё", "Ё")});
    } else if (french) {
        m_letters.push_back({letter("a", "A"), letter("z", "Z"), letter("e", "E"), letter("r", "R"),
                             letter("t", "T"), letter("y", "Y"), letter("u", "U"), letter("i", "I"),
                             letter("o", "O"), letter("p", "P")});
        m_letters.push_back({letter("q", "Q"), letter("s", "S"), letter("d", "D"), letter("f", "F"),
                             letter("g", "G"), letter("h", "H"), letter("j", "J"), letter("k", "K"),
                             letter("l", "L"), letter("m", "M")});
        m_letters.push_back({letter("w", "W"), letter("x", "X"), letter("c", "C"), letter("v", "V"),
                             letter("b", "B"), letter("n", "N"), letter("é", "É"), letter("è", "È"),
                             letter("à", "À"), letter("ç", "Ç")});
    } else {
        m_letters.push_back({letter("q", "Q"), letter("w", "W"), letter("e", "E"), letter("r", "R"),
                             letter("t", "T"), letter(german ? "z" : "y", german ? "Z" : "Y"),
                             letter("u", "U"), letter("i", "I"), letter("o", "O"), letter("p", "P")});
        const char* localeLower = german ? "ü" : (spanish ? "ñ" : (italian ? "ò" : (portuguese ? "ç" : "'")));
        const char* localeUpper = german ? "Ü" : (spanish ? "Ñ" : (italian ? "Ò" : (portuguese ? "Ç" : "\"")));
        m_letters.push_back({letter("a", "A"), letter("s", "S"), letter("d", "D"), letter("f", "F"),
                             letter("g", "G"), letter("h", "H"), letter("j", "J"), letter("k", "K"),
                             letter("l", "L"), letter(localeLower, localeUpper)});
        m_letters.push_back({letter(german ? "y" : "z", german ? "Y" : "Z"),
                             letter("x", "X"), letter("c", "C"), letter("v", "V"),
                             letter("b", "B"), letter("n", "N"), letter("m", "M"),
                             letter(german ? "ö" : ",", german ? "Ö" : ";"),
                             letter(german ? "ä" : ".", german ? "Ä" : ":"),
                             letter(german ? "ß" : "-", german ? "ẞ" : "_")});
    }

    m_symbols = {
        {letter("!", "!"), letter("@", "@"), letter("#", "#"), letter("$", "$"),
         letter("%", "%"), letter("&", "&"), letter("*", "*"), letter("(", "("),
         letter(")", ")"), letter("_", "_")},
        {letter("+", "+"), letter("=", "="), letter("/", "/"), letter("\\", "\\"),
         letter(":", ":"), letter(";", ";"), letter("\"", "\""), letter("'", "'"),
         letter("~", "~"), letter("|", "|")},
        {letter("?", "?"), letter("<", "<"), letter(">", ">"), letter("[", "["),
         letter("]", "]"), letter("{", "{"), letter("}", "}"), letter("^", "^"),
         letter("`", "`"), letter("°", "°")},
        russian
            ? std::vector<Key>{letter("ъ", "Ъ"), letter("э", "Э"), letter("ё", "Ё"), letter("№", "№"),
                               letter(",", ";"), letter(".", ":"), letter("-", "_"), letter("!", "!"),
                               letter("?", "?"), letter("…", "…")}
            : french
                ? std::vector<Key>{letter("é", "É"), letter("è", "È"), letter("à", "À"), letter("ç", "Ç"),
                                   letter("ù", "Ù"), letter("ê", "Ê"), letter("â", "Â"), letter("î", "Î"),
                                   letter("ô", "Ô"), letter("û", "Û")}
            : german
                ? std::vector<Key>{letter("ä", "Ä"), letter("ö", "Ö"), letter("ü", "Ü"), letter("ß", "ẞ"),
                                   letter("é", "É"), letter("è", "È"), letter(",", ";"), letter(".", ":"),
                                   letter("-", "_"), letter("?", "?")}
            : spanish
                ? std::vector<Key>{letter("á", "Á"), letter("é", "É"), letter("í", "Í"), letter("ó", "Ó"),
                                   letter("ú", "Ú"), letter("ü", "Ü"), letter("ñ", "Ñ"), letter("¿", "¿"),
                                   letter("¡", "¡"), letter("ç", "Ç")}
            : italian
                ? std::vector<Key>{letter("à", "À"), letter("è", "È"), letter("é", "É"), letter("ì", "Ì"),
                                   letter("í", "Í"), letter("ò", "Ò"), letter("ó", "Ó"), letter("ù", "Ù"),
                                   letter("ú", "Ú"), letter("ç", "Ç")}
            : portuguese
                ? std::vector<Key>{letter("á", "Á"), letter("é", "É"), letter("í", "Í"), letter("ó", "Ó"),
                                   letter("ú", "Ú"), letter("ã", "Ã"), letter("õ", "Õ"), letter("â", "Â"),
                                   letter("ê", "Ê"), letter("ô", "Ô")}
                : std::vector<Key>{letter(",", ";"), letter(".", ":"), letter("-", "_"), letter("'", "\""),
                                   letter("@", "@"), letter("&", "&"), letter("/", "\\"), letter("?", "?"),
                                   letter("!", "!"), letter("€", "€")},
    };

    // Space and backspace get the wide slots; OK stays reachable on the right.
    // Cancel lives as a chrome chip so the board can stay dense.
    const std::vector<Key> actionRow = {
        action(Action::Shift, 1), action(Action::Page, 1), action(Action::Space, 4),
        action(Action::Backspace, 2), action(Action::Accept, 2),
    };
    m_letters.push_back(actionRow);
    m_symbols.push_back(actionRow);
}

const std::vector<std::vector<TextEntryScreen::Key>>& TextEntryScreen::rows() const {
    return m_page == 0 ? m_letters : m_symbols;
}

void TextEntryScreen::show(const Request& request) {
    DebugLog::log("[textentry] TextEntryScreen::show title=%s already-active=%d",
                  request.title.c_str(), m_active);
    if (m_active)
        return;
    buildLayout();
    if (m_request.password || m_request.sensitive)
        std::fill(m_text.begin(), m_text.end(), '\0');
    m_request = request;
    m_text = request.initial;
    m_cursor = m_text.size();
    m_scrollX = 0.f;
    m_active = true;
    m_animatingOut = false;
    m_accepted = false;
    m_shift = false;
    m_shiftLock = false;
    m_page = 0;
    m_row = 1;
    m_column = 0;
    m_caretTime = 0.f;
    m_touchRow = m_touchColumn = -1;
    m_touchOnCancelChip = false;
    m_touchOnField = false;
    m_waitingForTouchRelease = true;
    m_backspaceHeld = false;
    m_backspaceHoldTime = 0.f;
    m_backspaceRepeatLeft = 0.f;
    m_cursorHoldDir = 0;
    m_cursorHoldTime = 0.f;
    m_cursorRepeatLeft = 0.f;
#ifdef __SWITCH__
    static bool s_kbdInit = false;
    if (!s_kbdInit) {
        hidInitializeKeyboard();
        s_kbdInit = true;
    }
    m_prevKbdState = {};
    m_kbdHasPrev = (hidGetKeyboardStates(&m_prevKbdState, 1) > 0);
    m_repeatHidKey = 0;
    m_repeatHidMods = 0;
    m_repeatHoldTime = 0.f;
    m_repeatTimer = 0.f;
    m_deadAccent = 0;
#endif
    m_alpha.setImmediate(0.f);
    m_alpha.set(1.f, 0.18f, nxui::Easing::outCubic);
    m_backdropReady = false;
    applyPanelRect();
    setVisible(true);
    setupActions();
    if (m_accessibilityCb) {
        auto& i18n = nxui::I18n::instance();
        m_accessibilityCb(request.title + ". " +
            i18n.tr("text_entry.opened",
                    "On-screen keyboard. Directional pad to choose a key, A to type, "
                    "X to erase, ZL and ZR to move the cursor, Plus to confirm, B to cancel."));
    }
}

void TextEntryScreen::hide(bool accepted) {
    DebugLog::log("[textentry] TextEntryScreen::hide accepted=%d active=%d animatingOut=%d",
                  accepted, m_active, m_animatingOut);
    if (!m_active || m_animatingOut)
        return;
    m_accepted = accepted;
    m_animatingOut = true;
    m_backspaceHeld = false;
    m_cursorHoldDir = 0;
    m_touchOnField = false;
#ifdef __SWITCH__
    m_repeatHidKey = 0;
    m_deadAccent = 0;
#endif
    if (m_closeSfxCb) m_closeSfxCb();
    m_alpha.set(0.f, 0.15f, nxui::Easing::outCubic);
    clearActions();
}

void TextEntryScreen::setupActions() {
    clearActions();
    addDirectionAction(nxui::FocusDirection::UP, [this]() { moveSelection(0, -1); });
    addDirectionAction(nxui::FocusDirection::DOWN, [this]() { moveSelection(0, 1); });
    addDirectionAction(nxui::FocusDirection::LEFT, [this]() { moveSelection(-1, 0); });
    addDirectionAction(nxui::FocusDirection::RIGHT, [this]() { moveSelection(1, 0); });

    addAction(static_cast<std::uint64_t>(nxui::Button::A), [this]() { pressSelected(); });
    addAction(static_cast<std::uint64_t>(nxui::Button::B), [this]() { hide(false); });
    addAction(static_cast<std::uint64_t>(nxui::Button::X), [this]() {
        backspace();
        beginBackspaceHold();
    });
    addAction(static_cast<std::uint64_t>(nxui::Button::Y), [this]() {
        Key shiftKey;
        shiftKey.action = Action::Shift;
        shiftKey.span = 1;
        pressKey(shiftKey);
    });
    addAction(static_cast<std::uint64_t>(nxui::Button::L), [this]() { togglePage(); });
    addAction(static_cast<std::uint64_t>(nxui::Button::R), [this]() { togglePage(); });
    addAction(static_cast<std::uint64_t>(nxui::Button::ZL), [this]() {
        moveCursorLeft();
        beginCursorHold(-1);
    });
    addAction(static_cast<std::uint64_t>(nxui::Button::ZR), [this]() {
        moveCursorRight();
        beginCursorHold(1);
    });
    addAction(static_cast<std::uint64_t>(nxui::Button::Plus), [this]() { hide(true); });
}

nxui::Rect TextEntryScreen::fieldRect() const {
    const Metrics m = metrics();
    const nxui::Rect panel = rect();
    return {panel.x + m.inset, panel.y + m.fieldTop,
            panel.width - m.inset * 2.f, m.fieldHeight};
}

nxui::Rect TextEntryScreen::keyRect(int row, int column) const {
    const auto& all = rows();
    if (row < 0 || row >= static_cast<int>(all.size()))
        return {};
    const auto& keys = all[static_cast<std::size_t>(row)];
    if (column < 0 || column >= static_cast<int>(keys.size()))
        return {};

    const Metrics m = metrics();
    const nxui::Rect panel = rect();
    const float usable = panel.width - m.inset * 2.f;
    const float unit = (usable - m.keyGap * (kColumns - 1)) / kColumns;
    const float top = panel.y + m.keyboardTop + row * (m.rowHeight + m.keyGap);

    int spanBefore = 0;
    for (int i = 0; i < column; ++i)
        spanBefore += std::max(1, keys[static_cast<std::size_t>(i)].span);
    const int span = std::max(1, keys[static_cast<std::size_t>(column)].span);

    const float x = panel.x + m.inset + spanBefore * (unit + m.keyGap);
    const float width = unit * span + m.keyGap * (span - 1);
    return {x, top, width, m.rowHeight};
}

nxui::Rect TextEntryScreen::keyboardBoardRect() const {
    const Metrics m = metrics();
    const nxui::Rect panel = rect();
    const auto& all = rows();
    const float rowsH = static_cast<float>(all.size()) * m.rowHeight
        + static_cast<float>(std::max(0, static_cast<int>(all.size()) - 1)) * m.keyGap;
    return {panel.x + m.inset, panel.y + m.keyboardTop,
            panel.width - m.inset * 2.f, rowsH};
}

nxui::Rect TextEntryScreen::cancelChipRect() const {
    const Metrics m = metrics();
    const nxui::Rect panel = rect();
    return {panel.right() - m.inset - 110.f, panel.y + 18.f, 106.f, 40.f};
}

std::size_t TextEntryScreen::cursorIndexFromFieldX(float touchX) const {
    if (!m_font || m_text.empty())
        return 0;
    const nxui::Rect field = fieldRect();
    const float targetX = touchX - (field.x + kFieldPadX - m_scrollX);
    if (targetX <= 0.f)
        return 0;

    std::size_t bestPos = 0;
    float bestDist = targetX;
    std::size_t pos = 0;
    while (pos < m_text.size()) {
        const std::size_t next = nextCodepointOffset(m_text, pos);
        const std::string prefix = displayPrefix(next);
        const float px = m_font->measure(prefix).x * kFieldScale;
        const float dist = std::fabs(px - targetX);
        if (dist <= bestDist) {
            bestDist = dist;
            bestPos = next;
        }
        if (px > targetX && dist > bestDist)
            break;
        pos = next;
    }
    return bestPos;
}

void TextEntryScreen::togglePage() {
    m_page = m_page == 0 ? 1 : 0;
    const auto& all = rows();
    m_row = std::clamp(m_row, 0, static_cast<int>(all.size()) - 1);
    m_column = std::clamp(m_column, 0,
        static_cast<int>(all[static_cast<std::size_t>(m_row)].size()) - 1);
    if (m_keySfxCb) m_keySfxCb();
}

void TextEntryScreen::moveSelection(int dx, int dy) {
    if (!m_active || m_animatingOut)
        return;
    const auto& all = rows();
    if (all.empty())
        return;

    if (dy != 0) {
        const auto& from = all[static_cast<std::size_t>(m_row)];
        int spanBefore = 0;
        for (int i = 0; i < m_column; ++i)
            spanBefore += std::max(1, from[static_cast<std::size_t>(i)].span);
        const int centre = spanBefore +
            std::max(1, from[static_cast<std::size_t>(m_column)].span) / 2;

        m_row = (m_row + dy + static_cast<int>(all.size())) % static_cast<int>(all.size());
        const auto& to = all[static_cast<std::size_t>(m_row)];
        int walked = 0;
        m_column = static_cast<int>(to.size()) - 1;
        for (std::size_t i = 0; i < to.size(); ++i) {
            const int span = std::max(1, to[i].span);
            if (centre < walked + span) {
                m_column = static_cast<int>(i);
                break;
            }
            walked += span;
        }
    }

    if (dx != 0) {
        const int count = static_cast<int>(all[static_cast<std::size_t>(m_row)].size());
        m_column = (m_column + dx + count) % count;
    }

    if (m_navigateSfxCb) m_navigateSfxCb();
    announceSelection();
}

void TextEntryScreen::pressSelected() {
    if (!m_active || m_animatingOut)
        return;
    const auto& all = rows();
    if (m_row < 0 || m_row >= static_cast<int>(all.size()))
        return;
    const auto& keys = all[static_cast<std::size_t>(m_row)];
    if (m_column < 0 || m_column >= static_cast<int>(keys.size()))
        return;
    pressKey(keys[static_cast<std::size_t>(m_column)]);
}

void TextEntryScreen::pressKey(const Key& key) {
    switch (key.action) {
        case Action::Shift:
            // First tap = one-shot shift; second tap while shifted = caps lock;
            // third tap clears.
            if (m_shiftLock) {
                m_shift = false;
                m_shiftLock = false;
            } else if (m_shift) {
                m_shiftLock = true;
            } else {
                m_shift = true;
            }
            if (m_keySfxCb) m_keySfxCb();
            return;
        case Action::Page:
            togglePage();
            return;
        case Action::Space:
            appendText(" ");
            return;
        case Action::Backspace:
            backspace();
            beginBackspaceHold();
            return;
        case Action::Accept:
            hide(true);
            return;
        case Action::Cancel:
            hide(false);
            return;
        case Action::None:
            break;
    }
    appendText(m_shift ? key.upper : key.lower);
    if (m_shift && !m_shiftLock)
        m_shift = false;
}

void TextEntryScreen::appendText(const std::string& utf8) {
    if (utf8.empty())
        return;
    const int addCount = countCodepoints(utf8);
    if (textLength() + addCount > std::max(1, m_request.maxLength)) {
        if (m_accessibilityCb)
            m_accessibilityCb(nxui::I18n::instance().tr("text_entry.full",
                                                        "Maximum length reached"));
        return;
    }
    m_cursor = clampCursor(m_text, m_cursor);
    m_text.insert(m_cursor, utf8);
    m_cursor += utf8.size();
    m_caretTime = 0.f;
    if (m_keySfxCb) m_keySfxCb();
}

void TextEntryScreen::backspace() {
    if (!m_active || m_animatingOut || m_text.empty())
        return;
    m_cursor = clampCursor(m_text, m_cursor);
    if (m_cursor == 0)
        return;
    const std::size_t cut = prevCodepointOffset(m_text, m_cursor);
    m_text.erase(cut, m_cursor - cut);
    m_cursor = cut;
    m_caretTime = 0.f;
    if (m_keySfxCb) m_keySfxCb();
}

void TextEntryScreen::deleteForward() {
    if (!m_active || m_animatingOut || m_text.empty())
        return;
    m_cursor = clampCursor(m_text, m_cursor);
    if (m_cursor >= m_text.size())
        return;
    const std::size_t end = nextCodepointOffset(m_text, m_cursor);
    m_text.erase(m_cursor, end - m_cursor);
    m_caretTime = 0.f;
    if (m_keySfxCb) m_keySfxCb();
}

void TextEntryScreen::moveCursorLeft() {
    if (!m_active || m_animatingOut)
        return;
    const std::size_t prev = prevCodepointOffset(m_text, m_cursor);
    if (prev != m_cursor) {
        m_cursor = prev;
        m_caretTime = 0.f;
        if (m_navigateSfxCb) m_navigateSfxCb();
    }
}

void TextEntryScreen::moveCursorRight() {
    if (!m_active || m_animatingOut)
        return;
    const std::size_t next = nextCodepointOffset(m_text, m_cursor);
    if (next != m_cursor) {
        m_cursor = next;
        m_caretTime = 0.f;
        if (m_navigateSfxCb) m_navigateSfxCb();
    }
}

void TextEntryScreen::moveCursorHome() {
    if (!m_active || m_animatingOut)
        return;
    if (m_cursor != 0) {
        m_cursor = 0;
        m_caretTime = 0.f;
        if (m_navigateSfxCb) m_navigateSfxCb();
    }
}

void TextEntryScreen::moveCursorEnd() {
    if (!m_active || m_animatingOut)
        return;
    if (m_cursor != m_text.size()) {
        m_cursor = m_text.size();
        m_caretTime = 0.f;
        if (m_navigateSfxCb) m_navigateSfxCb();
    }
}

void TextEntryScreen::beginBackspaceHold() {
    m_backspaceHeld = true;
    m_backspaceHoldTime = 0.f;
    m_backspaceRepeatLeft = 0.35f;
}

void TextEntryScreen::updateBackspaceHold(float dt, bool held) {
    if (!m_backspaceHeld)
        return;
    if (!held) {
        m_backspaceHeld = false;
        return;
    }
    m_backspaceHoldTime += dt;
    m_backspaceRepeatLeft -= dt;
    if (m_backspaceHoldTime < 0.35f || m_backspaceRepeatLeft > 0.f)
        return;
    backspace();
    // Accelerate slightly while held.
    m_backspaceRepeatLeft = std::max(0.04f, 0.10f - m_backspaceHoldTime * 0.01f);
}

void TextEntryScreen::beginCursorHold(int dir) {
    m_cursorHoldDir = dir;
    m_cursorHoldTime = 0.f;
    m_cursorRepeatLeft = 0.32f;
}

void TextEntryScreen::updateCursorHold(float dt, bool held) {
    if (m_cursorHoldDir == 0)
        return;
    if (!held) {
        m_cursorHoldDir = 0;
        return;
    }
    m_cursorHoldTime += dt;
    m_cursorRepeatLeft -= dt;
    if (m_cursorHoldTime < 0.32f || m_cursorRepeatLeft > 0.f)
        return;
    if (m_cursorHoldDir < 0) moveCursorLeft();
    else moveCursorRight();
    m_cursorRepeatLeft = 0.055f;
}

void TextEntryScreen::handleUsbKey(std::uint8_t hidKey, std::uint64_t modifiers, bool isRepeat) {
#ifdef __SWITCH__
    if (!m_active || m_animatingOut)
        return;

    switch (hidKey) {
        case kKeyReturn:
        case kKeyNumPadEnter:
            if (!isRepeat) hide(true);
            return;
        case kKeyEscape:
            if (!isRepeat) hide(false);
            return;
        case kKeyBackspace:
            if (m_deadAccent != 0) {
                m_deadAccent = 0;
                return;
            }
            backspace();
            return;
        case kKeyDelete:
            deleteForward();
            return;
        case kKeyLeftArrow:
            moveCursorLeft();
            return;
        case kKeyRightArrow:
            moveCursorRight();
            return;
        case kKeyHome:
            moveCursorHome();
            return;
        case kKeyEnd:
            moveCursorEnd();
            return;
        case kKeyTab:
        case kKeyCapsLock:
            return;
        default:
            break;
    }

    const bool spanish = nxui::I18n::instance().activeLanguageTag().rfind("es", 0) == 0;
    const std::string utf8 = translateHidKeyToUtf8(hidKey, modifiers, spanish, m_deadAccent);
    if (!utf8.empty())
        appendText(utf8);
#else
    (void)hidKey;
    (void)modifiers;
    (void)isRepeat;
#endif
}

void TextEntryScreen::pollUsbKeyboard(float dt) {
#ifdef __SWITCH__
    HidKeyboardState cur{};
    if (hidGetKeyboardStates(&cur, 1) == 0)
        return;

    if (!m_kbdHasPrev) {
        m_prevKbdState = cur;
        m_kbdHasPrev = true;
        return;
    }

    const std::uint64_t effectiveMods = effectiveKeyboardModifiers(cur);
    bool anyNewKey = false;
    for (int k = 4; k <= 101; ++k) {
        const std::uint8_t key = static_cast<std::uint8_t>(k);
        if (key == kKeyDummyCalc)
            continue;
        const bool nowDown = kbdKeyIsDown(cur, key);
        const bool wasDown = kbdKeyIsDown(m_prevKbdState, key);
        if (nowDown && !wasDown) {
            handleUsbKey(key, effectiveMods, false);
            if (!m_active || m_animatingOut) {
                m_prevKbdState = cur;
                return;
            }
            m_repeatHidKey = key;
            m_repeatHidMods = effectiveMods;
            m_repeatHoldTime = 0.f;
            m_repeatTimer = 0.40f;
            anyNewKey = true;
        }
    }

    if (!anyNewKey && m_repeatHidKey != 0) {
        if (!kbdKeyIsDown(cur, m_repeatHidKey)) {
            m_repeatHidKey = 0;
        } else {
            m_repeatHoldTime += dt;
            m_repeatTimer -= dt;
            if (m_repeatHoldTime >= 0.40f && m_repeatTimer <= 0.f) {
                handleUsbKey(m_repeatHidKey, effectiveMods, true);
                m_repeatTimer = 0.05f;
            }
        }
    }

    m_prevKbdState = cur;
#else
    (void)dt;
#endif
}

int TextEntryScreen::textLength() const {
    return countCodepoints(m_text);
}

std::string TextEntryScreen::displayText() const {
    if (!m_request.password)
        return m_text;
    std::string masked;
    const int count = textLength();
    masked.reserve(static_cast<std::size_t>(count) * 3);
    for (int i = 0; i < count; ++i)
        masked += "•";
    return masked;
}

std::string TextEntryScreen::displayPrefix(std::size_t bytePos) const {
    const std::size_t pos = clampCursor(m_text, bytePos);
    if (!m_request.password)
        return m_text.substr(0, pos);
    const int count = codepointsBefore(m_text, pos);
    std::string masked;
    masked.reserve(static_cast<std::size_t>(count) * 3);
    for (int i = 0; i < count; ++i)
        masked += "•";
    return masked;
}

std::string TextEntryScreen::keyLabel(const Key& key) const {
    auto& i18n = nxui::I18n::instance();
    switch (key.action) {
        case Action::Shift:
            return m_shiftLock ? i18n.tr("text_entry.caps", "CAPS")
                               : i18n.tr("text_entry.shift", "Shift");
        case Action::Page:      return m_page == 0 ? i18n.tr("text_entry.symbols", "?12#")
                                                   : i18n.tr("text_entry.letters", "ABC");
        case Action::Space:     return i18n.tr("text_entry.space", "Space");
        case Action::Backspace: return i18n.tr("text_entry.backspace", "←");
        case Action::Accept:    return i18n.tr("button.ok", "OK");
        case Action::Cancel:    return i18n.tr("button.cancel", "Cancel");
        case Action::None:      break;
    }
    return m_shift ? key.upper : key.lower;
}

void TextEntryScreen::announceSelection() {
    if (!m_accessibilityCb)
        return;
    const auto& all = rows();
    if (m_row < 0 || m_row >= static_cast<int>(all.size()))
        return;
    const auto& keys = all[static_cast<std::size_t>(m_row)];
    if (m_column < 0 || m_column >= static_cast<int>(keys.size()))
        return;
    m_accessibilityCb(keyLabel(keys[static_cast<std::size_t>(m_column)]));
}

void TextEntryScreen::handleTouch(nxui::Input& input) {
    if (!m_active || m_animatingOut)
        return;
    if (m_waitingForTouchRelease) {
        if (input.touchUp() || !input.isTouching())
            m_waitingForTouchRelease = false;
        return;
    }
    const auto& all = rows();

    // Stop ZL/ZR cursor repeat when the matching shoulder button is released.
    if ((m_cursorHoldDir < 0 && !input.isHeld(nxui::Button::ZL)) ||
        (m_cursorHoldDir > 0 && !input.isHeld(nxui::Button::ZR)))
        m_cursorHoldDir = 0;

    // Hold-to-repeat backspace from X or a held backspace key.
    bool touchBackspaceHeld = false;
    if (input.isTouching() && m_touchRow >= 0 && m_touchRow < static_cast<int>(all.size())) {
        const auto& keys = all[static_cast<std::size_t>(m_touchRow)];
        if (m_touchColumn >= 0 && m_touchColumn < static_cast<int>(keys.size())
            && keys[static_cast<std::size_t>(m_touchColumn)].action == Action::Backspace
            && keyRect(m_touchRow, m_touchColumn).contains(input.touchX(), input.touchY()))
            touchBackspaceHeld = true;
    }
    if (!(input.isHeld(nxui::Button::X) || touchBackspaceHeld))
        m_backspaceHeld = false;

    if (m_touchOnField && input.isTouching()) {
        const std::size_t newPos = cursorIndexFromFieldX(input.touchX());
        if (newPos != m_cursor) {
            m_cursor = newPos;
            m_caretTime = 0.f;
        }
    }

    if (input.touchDown()) {
        m_touchRow = m_touchColumn = -1;
        m_touchOnCancelChip = false;
        m_touchOnField = false;
        if (cancelChipRect().contains(input.touchX(), input.touchY())) {
            m_touchOnCancelChip = true;
            return;
        }
        if (fieldRect().contains(input.touchX(), input.touchY())) {
            m_touchOnField = true;
            m_cursor = cursorIndexFromFieldX(input.touchX());
            m_caretTime = 0.f;
            if (m_navigateSfxCb) m_navigateSfxCb();
            return;
        }
        for (int row = 0; row < static_cast<int>(all.size()); ++row) {
            const auto& keys = all[static_cast<std::size_t>(row)];
            for (int column = 0; column < static_cast<int>(keys.size()); ++column) {
                if (!keyRect(row, column).contains(input.touchX(), input.touchY()))
                    continue;
                m_touchRow = row;
                m_touchColumn = column;
                m_row = row;
                m_column = column;
                // Backspace fires on press so hold-to-repeat can continue while
                // the finger stays down (other keys still commit on release).
                if (keys[static_cast<std::size_t>(column)].action == Action::Backspace)
                    pressKey(keys[static_cast<std::size_t>(column)]);
                return;
            }
        }
        return;
    }

    if (input.touchUp()) {
        if (m_touchOnField) {
            m_touchOnField = false;
            return;
        }
        if (m_touchOnCancelChip) {
            m_touchOnCancelChip = false;
            if (cancelChipRect().contains(input.touchX(), input.touchY()))
                hide(false);
            return;
        }
        if (m_touchRow >= 0) {
            const int row = m_touchRow;
            const int column = m_touchColumn;
            m_touchRow = m_touchColumn = -1;
            if (row < static_cast<int>(all.size())) {
                const auto& keys = all[static_cast<std::size_t>(row)];
                if (column < static_cast<int>(keys.size())
                    && keys[static_cast<std::size_t>(column)].action != Action::Backspace
                    && keyRect(row, column).contains(input.touchX(), input.touchY()))
                    pressKey(keys[static_cast<std::size_t>(column)]);
            }
            if (!input.isHeld(nxui::Button::X))
                m_backspaceHeld = false;
        }
    }
}

void TextEntryScreen::onUpdate(float dt) {
    if (!isActive())
        return;
    m_alpha.update(dt);
    m_caretTime += dt;
    if (m_backspaceHeld)
        updateBackspaceHold(dt, true);
    if (m_cursorHoldDir != 0)
        updateCursorHold(dt, true);
    if (m_active && !m_animatingOut)
        pollUsbKeyboard(dt);
    setOpacity(m_alpha.value());
    if (m_animatingOut && m_alpha.value() <= 0.01f) {
        m_active = false;
        m_animatingOut = false;
        setVisible(false);
        const bool accepted = m_accepted;
        std::string value = m_text;
        auto accept = m_acceptCb;
        auto cancel = m_cancelCb;
        if (m_request.password || m_request.sensitive) {
            std::fill(m_text.begin(), m_text.end(), '\0');
            m_text.clear();
            m_cursor = 0;
        }
        DebugLog::log("[textentry] close accepted=%d length=%d hasAcceptCb=%d hasCancelCb=%d",
                      accepted, countCodepoints(value), (bool)accept, (bool)cancel);
        if (accepted) {
            if (accept) accept(value);
        } else if (cancel) {
            cancel();
        }
        if (m_request.password || m_request.sensitive)
            std::fill(value.begin(), value.end(), '\0');
        DebugLog::log("[textentry] onUpdate close transition callback returned");
    }
}

void TextEntryScreen::onRender(nxui::Renderer& ren) {
    if (!isActive() || !m_theme || !m_font || !m_smallFont)
        return;
    const float alpha = m_alpha.value();
    if (!m_backdropReady) {
        ren.captureToOffscreen(false);
        ren.applyBlur(4.f, 3);
        ren.copyOffscreen(0, 2);
        m_backdropReady = true;
    }
    ren.drawRect({0.f, 0.f, 1280.f, 720.f},
                 nxui::Color::black().withAlpha(0.72f * alpha));
    // Flat: opaque panel for maximum contrast / readability.
    ren.drawRoundedRect(rect(), m_theme->panelBase.withAlpha(0.96f * alpha), 26.f);
    ren.drawRoundedRectOutline(rect(), m_theme->panelBorder.withAlpha(0.40f * alpha), 26.f, 1.2f);
    onContentRender(ren);
}

void TextEntryScreen::onContentRender(nxui::Renderer& ren) {
    const float alpha = m_alpha.value();
    const Metrics m = metrics();
    const nxui::Rect panel = rect();
    auto& i18n = nxui::I18n::instance();

    ren.drawText(m_request.title, {panel.x + 30.f, panel.y + 22.f}, m_font,
                 m_theme->textPrimary.withAlpha(alpha), 0.96f);
    if (!m_request.guide.empty())
        ren.drawText(m_request.guide, {panel.x + 30.f, panel.y + 56.f}, m_smallFont,
                     m_theme->textSecondary.withAlpha(0.86f * alpha), 0.70f);

    auto drawChip = [&](const nxui::Rect& r, const std::string& label) {
        ren.drawRoundedRect(r, m_theme->panelHighlight.withAlpha(0.20f * alpha), 10.f);
        ren.drawRoundedRectOutline(r, m_theme->panelBorder.withAlpha(0.42f * alpha), 10.f, 1.f);
        const float scale = 0.66f;
        const nxui::Vec2 size = m_smallFont->measure(label);
        ren.drawText(label,
            {r.x + (r.width - size.x * scale) * 0.5f,
             r.y + (r.height - size.y * scale) * 0.5f},
            m_smallFont, m_theme->textPrimary.withAlpha(alpha), scale);
    };
    drawChip(cancelChipRect(), i18n.tr("button.cancel", "Cancel"));

    const nxui::Rect field = fieldRect();
    ren.drawRoundedRect(field, m_theme->panelBase.withAlpha(0.40f * alpha), 14.f);
    ren.drawRoundedRectOutline(field, m_theme->panelBorder.withAlpha(0.42f * alpha), 14.f, 1.2f);

    char counter[32]{};
    std::snprintf(counter, sizeof(counter), "%d/%d", textLength(),
                  std::max(1, m_request.maxLength));
    const nxui::Vec2 counterSize = m_smallFont->measure(counter);
    const float counterWidth = counterSize.x * 0.64f;
    ren.drawText(counter, {field.right() - 16.f - counterWidth,
                           field.y + (field.height - counterSize.y * 0.64f) * 0.5f},
                 m_smallFont, m_theme->textSecondary.withAlpha(0.70f * alpha), 0.64f);

    const std::string shown = displayText();
    const std::string prefix = displayPrefix(m_cursor);
    const nxui::Vec2 measured = m_font->measure(shown);
    const float fullPx = measured.x * kFieldScale;
    const float caretPx = m_font->measure(prefix).x * kFieldScale;
    const float visibleW = std::max(40.f, field.width - counterWidth - 40.f);

    if (caretPx < m_scrollX)
        m_scrollX = caretPx;
    else if (caretPx > m_scrollX + visibleW - 4.f)
        m_scrollX = caretPx - visibleW + 4.f;
    const float maxScroll = std::max(0.f, fullPx - visibleW + 8.f);
    m_scrollX = std::clamp(m_scrollX, 0.f, maxScroll);

    const float textX = field.x + kFieldPadX - m_scrollX;
    const float textY = field.y + (field.height - measured.y * kFieldScale) * 0.5f;
    const float clipX = field.x + 10.f;
    const float clipW = visibleW + 10.f;
    if (!shown.empty()) {
        ren.pushClipRect({clipX, field.y, clipW, field.height});
        ren.drawText(shown, {textX, textY}, m_font,
                     m_theme->textPrimary.withAlpha(alpha), kFieldScale);
        ren.popClipRect();
    }
    if (std::fmod(m_caretTime, 1.0f) < 0.55f) {
        const float caretX = std::clamp(textX + caretPx + 1.f,
                                        clipX + 2.f, clipX + clipW - 4.f);
        ren.drawRect({caretX, field.y + 12.f, 2.f, field.height - 24.f},
                     m_theme->cursorNormal.withAlpha(0.92f * alpha));
    }

    const auto& all = rows();
    for (int row = 0; row < static_cast<int>(all.size()); ++row) {
        const auto& keys = all[static_cast<std::size_t>(row)];
        for (int column = 0; column < static_cast<int>(keys.size()); ++column) {
            const Key& key = keys[static_cast<std::size_t>(column)];
            const nxui::Rect r = keyRect(row, column);
            const bool selected = row == m_row && column == m_column;
            const bool shiftLit = (m_shift || m_shiftLock) && key.action == Action::Shift;
            const bool accept = key.action == Action::Accept;

            nxui::Color fill = m_theme->panelHighlight.withAlpha(0.18f * alpha);
            if (accept) fill = m_theme->cursorNormal.withAlpha(0.32f * alpha);
            else if (shiftLit) fill = m_theme->cursorNormal.withAlpha(0.28f * alpha);
            if (selected) fill = m_theme->cursorNormal.withAlpha(0.55f * alpha);
            ren.drawRoundedRect(r, fill, m.keyRadius);
            ren.drawRoundedRectOutline(r,
                (selected ? m_theme->textPrimary : m_theme->panelBorder)
                    .withAlpha((selected ? 0.68f : 0.30f) * alpha), m.keyRadius, 1.f);

            const std::string label = keyLabel(key);
            const bool wide = key.action != Action::None;
            const float labelScale = wide ? 0.60f : 0.80f;
            nxui::Font* labelFont = (wide && key.action != Action::Backspace)
                ? m_smallFont : m_font;
            const nxui::Vec2 size = labelFont->measure(label);
            ren.drawText(label,
                {r.x + (r.width - size.x * labelScale) * 0.5f,
                 r.y + (r.height - size.y * labelScale) * 0.5f},
                labelFont,
                (selected ? m_theme->textPrimary : m_theme->textSecondary).withAlpha(alpha),
                labelScale);
        }
    }

    const nxui::Rect board = keyboardBoardRect();
    const float hintY = board.bottom() + 8.f;
    if (hintY + 20.f < panel.bottom() - 8.f) {
        const std::string hint = i18n.tr("text_entry.hint",
            "A type · X erase · Y shift · L/R symbols · ZL/ZR cursor · + OK · B cancel");
        const nxui::Vec2 hintSize = m_smallFont->measure(hint);
        const float hintScale = 0.60f;
        ren.drawText(hint,
                     {panel.x + (panel.width - hintSize.x * hintScale) * 0.5f, hintY},
                     m_smallFont, m_theme->textSecondary.withAlpha(0.78f * alpha), hintScale);
    }
}
