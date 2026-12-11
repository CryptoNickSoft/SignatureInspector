// Определитель формата файла по сигнатуре (Win32, без внешних зависимостей)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <gdiplus.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdint>
#include <cwchar>
#include <cmath>
#include "signatures_db.h"

using namespace Gdiplus;

// команды системного меню окна
#define IDM_THEME_AUTO  0x0101
#define IDM_THEME_LIGHT 0x0102
#define IDM_THEME_DARK  0x0103

// ─────────────────────────── палитра ───────────────────────────
enum ThemeMode { ThemeAuto = 0, ThemeLight = 1, ThemeDark = 2 };
static ThemeMode g_themeMode = ThemeAuto;
static bool g_dark = false;

static Color C_BG(255, 243, 245, 248);
static Color C_CARD(255, 255, 255, 255);
static Color C_BORDER(255, 226, 231, 238);
static Color C_TEXT(255, 17, 24, 39);
static Color C_MUTED(255, 107, 114, 128);
static Color C_ACCENT(255, 47, 111, 237);
static Color C_ACCENT_SOFT(255, 238, 242, 255);
static Color C_OK(255, 14, 159, 110);
static Color C_WARN_BG(255, 255, 247, 237);
static Color C_WARN(255, 180, 83, 9);
static Color C_DROP_BG(255, 248, 250, 253);
static Color C_DROP_ACTIVE(255, 236, 243, 255);
static Color C_DROP_BORDER(255, 196, 205, 217);
static Color C_DUMP(255, 75, 85, 99);
static Color C_FOOTER(255, 160, 168, 180);
static Color C_SCROLL(255, 214, 222, 233);
static Color C_FIELD(255, 255, 255, 255);

static void ApplyPalette(bool dark) {
    if (!dark) {
        C_BG = Color(255, 243, 245, 248);
        C_CARD = Color(255, 255, 255, 255);
        C_BORDER = Color(255, 226, 231, 238);
        C_TEXT = Color(255, 17, 24, 39);
        C_MUTED = Color(255, 107, 114, 128);
        C_ACCENT = Color(255, 47, 111, 237);
        C_ACCENT_SOFT = Color(255, 238, 242, 255);
        C_OK = Color(255, 14, 159, 110);
        C_WARN_BG = Color(255, 255, 247, 237);
        C_WARN = Color(255, 180, 83, 9);
        C_DROP_BG = Color(255, 248, 250, 253);
        C_DROP_ACTIVE = Color(255, 236, 243, 255);
        C_DROP_BORDER = Color(255, 196, 205, 217);
        C_DUMP = Color(255, 75, 85, 99);
        C_FOOTER = Color(255, 160, 168, 180);
        C_SCROLL = Color(255, 214, 222, 233);
        C_FIELD = Color(255, 255, 255, 255);
    } else {
        C_BG = Color(255, 17, 19, 24);
        C_CARD = Color(255, 27, 30, 37);
        C_BORDER = Color(255, 45, 50, 62);
        C_TEXT = Color(255, 232, 234, 237);
        C_MUTED = Color(255, 152, 160, 174);
        C_ACCENT = Color(255, 91, 141, 239);
        C_ACCENT_SOFT = Color(255, 30, 42, 68);
        C_OK = Color(255, 52, 211, 153);
        C_WARN_BG = Color(255, 42, 33, 20);
        C_WARN = Color(255, 251, 191, 36);
        C_DROP_BG = Color(255, 22, 25, 31);
        C_DROP_ACTIVE = Color(255, 27, 39, 64);
        C_DROP_BORDER = Color(255, 58, 65, 80);
        C_DUMP = Color(255, 154, 163, 178);
        C_FOOTER = Color(255, 110, 118, 132);
        C_SCROLL = Color(255, 58, 65, 80);
        C_FIELD = Color(255, 35, 39, 48);
    }
}

static bool SystemUsesDark() {
    HKEY k = nullptr;
    DWORD val = 1, sz = sizeof(val), type = 0;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &k) == ERROR_SUCCESS) {
        RegQueryValueExW(k, L"AppsUseLightTheme", nullptr, &type, (BYTE*)&val, &sz);
        RegCloseKey(k);
    }
    return val == 0;
}

static void ApplyDarkFrame(HWND h, bool dark) {
    if (!h) return;
    BOOL v = dark ? TRUE : FALSE;
    if (FAILED(DwmSetWindowAttribute(h, 20, &v, sizeof(v))))
        DwmSetWindowAttribute(h, 19, &v, sizeof(v));
    SetWindowPos(h, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// ─────────────────────────── состояние ───────────────────────────
static HWND g_hwnd = nullptr;
static int g_dpi = 96;
static float g_s = 1.0f;
static int g_scroll = 0, g_maxScroll = 0;
static bool g_dragOver = false;
static bool g_hoverDrop = false;
static int g_hoverBtn = -1;
static RECT g_rcDrop{}, g_rcCard{};
static RECT g_rcBtnOpen{}, g_rcBtnCopy{}, g_rcBtnDb{}, g_rcBtnHelp{};
static RECT g_rcBtnTheme{};
static std::wstring g_path;
static std::wstring ThemeLabel();   // подпись кнопки темы (используется при отрисовке)
static std::wstring g_error;
static std::wstring g_helpPath;
static bool g_helpAvailable = false;
static HWND g_hTip = nullptr;
static HMENU g_hThemeMenu = nullptr;

static void UpdateTooltipTheme() {
    if (!g_hTip) return;
    SendMessageW(g_hTip, TTM_SETTIPBKCOLOR,
                 (WPARAM)(g_dark ? RGB(45, 50, 62) : RGB(255, 255, 255)), 0);
    SendMessageW(g_hTip, TTM_SETTIPTEXTCOLOR,
                 (WPARAM)(g_dark ? RGB(232, 234, 237) : RGB(17, 24, 39)), 0);
}

struct Cand {
    std::wstring name, exts, openers, category, hex;
    int offset = 0;
    int len = 0;
    int score = 0;
    bool probe = false;
};

static std::vector<Cand> g_matches;      // все совпадения, лучший первым
static Cand g_best;
static bool g_hasFile = false;
static std::wstring g_note;
static std::wstring g_fileInfo;
static std::vector<uint8_t> g_head;      // первые байты
static uint64_t g_size = 0;

// шрифты
static Font* fTitle = nullptr;
static Font* fSub = nullptr;
static Font* fDropBig = nullptr;
static Font* fDropSmall = nullptr;
static Font* fName = nullptr;
static Font* fChip = nullptr;
static Font* fLabel = nullptr;
static Font* fBody = nullptr;
static Font* fBodyBold = nullptr;
static Font* fMono = nullptr;
static Font* fBtn = nullptr;

// ─────────────────────────── база сигнатур ───────────────────────────
struct Sig {
    std::vector<uint8_t> val, mask;
    int offset = 0;
    int exact = 0;
    bool curated = false;
    std::wstring name, exts, openers, category, hex;
};
static std::vector<Sig> g_sigs;

static bool ParseHexStr(const std::wstring& h, std::vector<uint8_t>& val,
                        std::vector<uint8_t>& mask, int& exact) {
    val.clear(); mask.clear(); exact = 0;
    size_t i = 0;
    while (i < h.size()) {
        while (i < h.size() && h[i] == L' ') ++i;
        if (i >= h.size()) break;
        wchar_t a = h[i++];
        wchar_t b = (i < h.size() && h[i] != L' ') ? h[i++] : L'?';
        if (a == L'?' && b == L'?') { val.push_back(0); mask.push_back(0); }
        else if (a == L'?') {
            int lo = (int)wcstol(std::wstring(1, b).c_str(), nullptr, 16);
            val.push_back((uint8_t)lo); mask.push_back(0x0F); ++exact;
        } else if (b == L'?') {
            int hi = (int)wcstol(std::wstring(1, a).c_str(), nullptr, 16);
            val.push_back((uint8_t)(hi << 4)); mask.push_back(0xF0); ++exact;
        } else {
            wchar_t buf[3] = { a, b, 0 };
            int v = (int)wcstol(buf, nullptr, 16);
            val.push_back((uint8_t)v); mask.push_back(0xFF); ++exact;
        }
    }
    return !val.empty();
}

static void LoadSignatures() {
    g_sigs.reserve(kSigCount);
    for (int i = 0; i < kSigCount; ++i) {
        Sig s;
        if (!ParseHexStr(kSigDefs[i].hex, s.val, s.mask, s.exact)) continue;
        s.offset = kSigDefs[i].offset;
        s.name = kSigDefs[i].name;
        s.exts = kSigDefs[i].exts;
        s.openers = kSigDefs[i].openers;
        s.category = kSigDefs[i].category;
        s.hex = kSigDefs[i].hex;
        s.curated = (i < kCuratedCount);
        g_sigs.push_back(std::move(s));
    }
}

static bool MatchAt(const std::vector<uint8_t>& d, size_t pos, const Sig& s) {
    if (pos + s.val.size() > d.size()) return false;
    for (size_t i = 0; i < s.val.size(); ++i)
        if ((d[pos + i] & s.mask[i]) != s.val[i]) return false;
    return true;
}

// ─────────────────────────── чтение файла ───────────────────────────
struct FileData {
    std::vector<uint8_t> head;
    std::vector<uint8_t> tail;
    std::vector<uint8_t> whole;
    uint64_t size = 0;
};

static bool ReadFileData(const std::wstring& path, FileData& fd) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER li{};
    if (!GetFileSizeEx(h, &li)) { CloseHandle(h); return false; }
    fd.size = (uint64_t)li.QuadPart;

    const DWORD HEAD = 65536;
    DWORD toRead = (DWORD)std::min<uint64_t>(fd.size, HEAD);
    fd.head.resize(toRead);
    DWORD got = 0;
    if (toRead && !ReadFile(h, fd.head.data(), toRead, &got, nullptr)) got = 0;
    fd.head.resize(got);

    if (fd.size > 512 && fd.size > HEAD) {
        LARGE_INTEGER pos{}; pos.QuadPart = (LONGLONG)(fd.size - 512);
        if (SetFilePointerEx(h, pos, nullptr, FILE_BEGIN)) {
            fd.tail.resize(512);
            DWORD g2 = 0;
            if (ReadFile(h, fd.tail.data(), 512, &g2, nullptr)) fd.tail.resize(g2);
            else fd.tail.clear();
        }
    } else if (fd.size <= 512) {
        fd.tail = fd.head;
    }

    const uint64_t WHOLE_LIMIT = 32ull * 1024 * 1024;
    if (fd.size <= WHOLE_LIMIT) {
        LARGE_INTEGER z{}; z.QuadPart = 0;
        SetFilePointerEx(h, z, nullptr, FILE_BEGIN);
        fd.whole.resize((size_t)fd.size);
        size_t total = 0;
        while (total < fd.whole.size()) {
            DWORD chunk = (DWORD)std::min<size_t>(fd.whole.size() - total, 1u << 20);
            DWORD r = 0;
            if (!ReadFile(h, fd.whole.data() + total, chunk, &r, nullptr) || r == 0) break;
            total += r;
        }
        fd.whole.resize(total);
    }
    CloseHandle(h);
    return true;
}

// ─────────────────────────── утилиты строк ───────────────────────────
static std::wstring ToW(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static std::string ToA(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string a(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &a[0], n, nullptr, nullptr);
    return a;
}
static std::wstring Lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}
static std::wstring Trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n");
    if (a == std::wstring::npos) return L"";
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}
static std::wstring ExtOf(const std::wstring& path) {
    size_t dot = path.find_last_of(L'.');
    size_t slash = path.find_last_of(L"\\/");
    if (dot == std::wstring::npos) return L"";
    if (slash != std::wstring::npos && dot < slash) return L"";
    std::wstring e = Lower(path.substr(dot + 1));
    if (e.size() > 12) return L"";
    return e;
}
static std::wstring FileNameOf(const std::wstring& path) {
    size_t slash = path.find_last_of(L"\\/");
    return slash == std::wstring::npos ? path : path.substr(slash + 1);
}
static std::wstring HumanSize(uint64_t n) {
    wchar_t buf[128];
    double v = (double)n;
    if (n < 1024) swprintf_s(buf, L"%llu байт", (unsigned long long)n);
    else if (n < 1024ull * 1024) swprintf_s(buf, L"%.1f КБ", v / 1024.0);
    else if (n < 1024ull * 1024 * 1024) swprintf_s(buf, L"%.1f МБ", v / (1024.0 * 1024.0));
    else swprintf_s(buf, L"%.2f ГБ", v / (1024.0 * 1024.0 * 1024.0));
    std::wstring s(buf);
    std::wstring out;
    for (wchar_t c : s) { if (c == L'.') out += L','; else out += c; }
    // разделение разрядов у числа байт
    if (n < 1024) {
        std::wstring digits = out.substr(0, out.find(L' '));
        std::wstring rest = out.substr(out.find(L' '));
        std::wstring grouped;
        int cnt = 0;
        for (int i = (int)digits.size() - 1; i >= 0; --i) {
            grouped.insert(grouped.begin(), digits[i]);
            if (++cnt % 3 == 0 && i > 0) grouped.insert(grouped.begin(), L' ');
        }
        return grouped + rest;
    }
    return out;
}
static bool StartsWithNoCase(const std::vector<uint8_t>& d, const char* s) {
    size_t n = strlen(s);
    if (d.size() < n) return false;
    for (size_t i = 0; i < n; ++i) {
        char a = (char)d[i];
        if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
        char b = s[i];
        if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
        if (a != b) return false;
    }
    return true;
}
static bool ContainsAscii(const std::vector<uint8_t>& d, const char* s, size_t limit = SIZE_MAX) {
    size_t n = strlen(s);
    if (n == 0 || d.size() < n) return false;
    size_t end = std::min(d.size(), limit);
    for (size_t i = 0; i + n <= end; ++i) {
        bool ok = true;
        for (size_t j = 0; j < n; ++j) if (d[i + j] != (uint8_t)s[j]) { ok = false; break; }
        if (ok) return true;
    }
    return false;
}
static bool ContainsUtf16(const std::vector<uint8_t>& d, const wchar_t* s) {
    size_t n = wcslen(s);
    if (d.size() < n * 2) return false;
    for (size_t i = 0; i + n * 2 <= d.size(); i += 2) {
        bool ok = true;
        for (size_t j = 0; j < n; ++j) {
            if (d[i + j * 2] != (uint8_t)(s[j] & 0xFF) || d[i + j * 2 + 1] != 0) { ok = false; break; }
        }
        if (ok) return true;
    }
    return false;
}

// ─────────────────────────── эвристики ───────────────────────────
static Cand MakeCand(const wchar_t* name, const wchar_t* exts, const wchar_t* openers,
                     const wchar_t* cat, std::wstring hex, int offset, int score, bool probe = true) {
    Cand c;
    c.name = name; c.exts = exts; c.openers = openers; c.category = cat;
    c.hex = std::move(hex); c.offset = offset; c.score = score; c.probe = probe;
    c.len = (int)(c.hex.size() / 3) + 1;
    return c;
}

static bool ProbeZip(const FileData& fd, Cand& out) {
    if (fd.head.size() < 4) return false;
    if (!(fd.head[0] == 'P' && fd.head[1] == 'K')) return false;
    const std::vector<uint8_t>& d = fd.whole.empty() ? fd.head : fd.whole;
    struct Mark { const char* tag; const wchar_t* name; const wchar_t* exts; const wchar_t* openers; const wchar_t* cat; };
    static const Mark marks[] = {
        { "application/epub+zip", L"Электронная книга EPUB", L"epub", L"Calibre, SumatraPDF, Thorium", L"Документы" },
        { "word/document.xml", L"Документ Microsoft Word (DOCX)", L"docx,docm", L"Microsoft Word, LibreOffice Writer", L"Документы" },
        { "word\\document.xml", L"Документ Microsoft Word (DOCX)", L"docx,docm", L"Microsoft Word, LibreOffice Writer", L"Документы" },
        { "xl/workbook.xml", L"Таблица Microsoft Excel (XLSX)", L"xlsx,xlsm", L"Microsoft Excel, LibreOffice Calc", L"Документы" },
        { "xl\\workbook.xml", L"Таблица Microsoft Excel (XLSX)", L"xlsx,xlsm", L"Microsoft Excel, LibreOffice Calc", L"Документы" },
        { "ppt/presentation.xml", L"Презентация Microsoft PowerPoint (PPTX)", L"pptx,pptm", L"Microsoft PowerPoint, LibreOffice Impress", L"Документы" },
        { "ppt\\presentation.xml", L"Презентация Microsoft PowerPoint (PPTX)", L"pptx,pptm", L"Microsoft PowerPoint, LibreOffice Impress", L"Документы" },
        { "xl/workbook.bin", L"Таблица Microsoft Excel (XLSB)", L"xlsb", L"Microsoft Excel", L"Документы" },
        { "AndroidManifest.xml", L"Приложение Android (APK)", L"apk", L"Android; 7-Zip для распаковки", L"Исполняемые" },
        { "META-INF/MANIFEST.MF", L"Java-архив (JAR)", L"jar", L"Java, 7-Zip", L"Исполняемые" },
        { "doc.kml", L"Карта Google Earth (KMZ)", L"kmz", L"Google Earth, 7-Zip", L"Данные" },
        { "3D/3dmodel.model", L"3D-модель 3MF", L"3mf", L"3D Builder, Bambu Studio", L"3D" },
        { "application/vnd.oasis.opendocument.text", L"Документ OpenDocument (ODT)", L"odt", L"LibreOffice Writer", L"Документы" },
        { "application/vnd.oasis.opendocument.spreadsheet", L"Таблица OpenDocument (ODS)", L"ods", L"LibreOffice Calc", L"Документы" },
        { "application/vnd.oasis.opendocument.presentation", L"Презентация OpenDocument (ODP)", L"odp", L"LibreOffice Impress", L"Документы" },
        { "[Content_Types].xml", L"Документ Office Open XML (DOCX/XLSX/PPTX)", L"docx,xlsx,pptx", L"Microsoft Office, LibreOffice", L"Документы" },
    };
    for (const auto& m : marks) {
        if (ContainsAscii(d, m.tag, 1024 * 1024)) {
            out = MakeCand(m.name, m.exts, m.openers, m.cat, L"50 4B 03 04", 0, 2000);
            return true;
        }
    }
    return false;
}

static bool ProbeOle(const FileData& fd, Cand& out) {
    static const uint8_t ole[8] = { 0xD0, 0xCF, 0x11, 0xE0, 0xA1, 0xB1, 0x1A, 0xE1 };
    if (fd.head.size() < 8 || memcmp(fd.head.data(), ole, 8) != 0) return false;
    const std::vector<uint8_t>& d = fd.whole.empty() ? fd.head : fd.whole;
    if (ContainsUtf16(d, L"WordDocument")) {
        out = MakeCand(L"Документ Microsoft Word 97–2003 (DOC)", L"doc,dot",
                       L"Microsoft Word, LibreOffice Writer", L"Документы", L"D0 CF 11 E0 A1 B1 1A E1", 0, 2000);
        return true;
    }
    if (ContainsUtf16(d, L"PowerPoint Document")) {
        out = MakeCand(L"Презентация Microsoft PowerPoint 97–2003 (PPT)", L"ppt,pps",
                       L"Microsoft PowerPoint, LibreOffice Impress", L"Документы", L"D0 CF 11 E0 A1 B1 1A E1", 0, 2000);
        return true;
    }
    if (ContainsUtf16(d, L"Workbook") || ContainsUtf16(d, L"Book")) {
        out = MakeCand(L"Таблица Microsoft Excel 97–2003 (XLS)", L"xls,xlt",
                       L"Microsoft Excel, LibreOffice Calc", L"Документы", L"D0 CF 11 E0 A1 B1 1A E1", 0, 2000);
        return true;
    }
    if (ContainsUtf16(d, L"VisioDocument")) {
        out = MakeCand(L"Схема Microsoft Visio (VSD)", L"vsd,vsdx",
                       L"Microsoft Visio, LibreOffice Draw", L"Документы", L"D0 CF 11 E0 A1 B1 1A E1", 0, 2000);
        return true;
    }
    if (ContainsUtf16(d, L"!_Tables") || ContainsUtf16(d, L"!_StringData")) {
        out = MakeCand(L"Установочный пакет Microsoft Installer (MSI)", L"msi,msp",
                       L"Windows Installer, 7-Zip", L"Исполняемые", L"D0 CF 11 E0 A1 B1 1A E1", 0, 2000);
        return true;
    }
    return false;
}

static bool ProbeFtyp(const FileData& fd, Cand& out) {
    if (fd.head.size() < 12) return false;
    if (!(fd.head[4] == 'f' && fd.head[5] == 't' && fd.head[6] == 'y' && fd.head[7] == 'p')) return false;
    char brand[5] = { (char)fd.head[8], (char)fd.head[9], (char)fd.head[10], (char)fd.head[11], 0 };
    std::wstring b = ToW(std::string(brand));
    std::wstring hx = L"66 74 79 70 " + ToW(std::string(brand));
    struct B { const wchar_t* brand; const wchar_t* name; const wchar_t* exts; const wchar_t* op; const wchar_t* cat; };
    static const B brands[] = {
        { L"heic", L"Изображение HEIC (Apple/HEIF)", L"heic", L"Просмотр фотографий Windows (HEIF), Photoshop", L"Изображения" },
        { L"heix", L"Изображение HEIC (Apple/HEIF)", L"heic", L"Просмотр фотографий Windows (HEIF), Photoshop", L"Изображения" },
        { L"heim", L"Изображение HEIF", L"heif", L"Просмотр фотографий Windows (HEIF)", L"Изображения" },
        { L"heis", L"Изображение HEIF", L"heif", L"Просмотр фотографий Windows (HEIF)", L"Изображения" },
        { L"mif1", L"Изображение HEIF", L"heif", L"Просмотр фотографий Windows (HEIF)", L"Изображения" },
        { L"msf1", L"Изображение HEIF (последовательность)", L"heif", L"Просмотр фотографий Windows (HEIF)", L"Изображения" },
        { L"avif", L"Изображение AVIF", L"avif", L"Браузер, Просмотр фотографий (AVIF)", L"Изображения" },
        { L"avis", L"Изображение AVIF (последовательность)", L"avif", L"Браузер, Просмотр фотографий (AVIF)", L"Изображения" },
        { L"crx ", L"Фотоаппаратный RAW Canon (CR3)", L"cr3", L"Adobe Lightroom, Canon DPP, darktable", L"Изображения" },
        { L"jxl ", L"Изображение JPEG XL (контейнер)", L"jxl", L"GIMP, браузер (с расширением)", L"Изображения" },
        { L"qt  ", L"Видео QuickTime (MOV)", L"mov", L"QuickTime, VLC", L"Видео" },
        { L"M4A ", L"Аудио MPEG-4 (M4A)", L"m4a", L"Проигрыватель Windows Media, VLC, iTunes", L"Аудио" },
        { L"M4V ", L"Видео MPEG-4 (M4V)", L"m4v", L"VLC, iTunes", L"Видео" },
        { L"M4B ", L"Аудиокнига MPEG-4 (M4B)", L"m4b", L"VLC, iTunes", L"Аудио" },
        { L"3gp4", L"Видео 3GPP (3GP)", L"3gp", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"3gp5", L"Видео 3GPP (3GP)", L"3gp", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"3gp6", L"Видео 3GPP (3GP)", L"3gp", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"jp2 ", L"Изображение JPEG 2000", L"jp2", L"Photoshop, GIMP, XnView", L"Изображения" },
        { L"isom", L"Видео MP4 (ISO Media)", L"mp4", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"iso2", L"Видео MP4 (ISO Media)", L"mp4", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"mp41", L"Видео MP4", L"mp4", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"mp42", L"Видео MP4", L"mp4", L"VLC, Проигрыватель Windows Media", L"Видео" },
        { L"avc1", L"Видео MP4 (H.264)", L"mp4", L"VLC, Проигрыватель Windows Media", L"Видео" },
    };
    for (const auto& x : brands) {
        if (b == x.brand) {
            out = MakeCand(x.name, x.exts, x.op, x.cat, hx, 4, 2000);
            return true;
        }
    }
    out = MakeCand(L"Медиаконтейнер ISO Base Media (MP4/MOV/HEIF)", L"mp4,mov,m4a,heic",
                   L"VLC, Проигрыватель Windows Media", L"Видео", hx, 4, 1600);
    return true;
}

static bool ProbeRiff(const FileData& fd, Cand& out) {
    if (fd.head.size() < 12) return false;
    if (!(fd.head[0] == 'R' && fd.head[1] == 'I' && fd.head[2] == 'F' && fd.head[3] == 'F')) return false;
    char sub[5] = { (char)fd.head[8], (char)fd.head[9], (char)fd.head[10], (char)fd.head[11], 0 };
    std::wstring t = ToW(std::string(sub));
    if (t == L"WAVE") {
        out = MakeCand(L"Аудио WAV (RIFF WAVE)", L"wav", L"Проигрыватель Windows Media, Audacity, VLC",
                       L"Аудио", L"52 49 46 46 ?? ?? ?? ?? 57 41 56 45", 0, 2000);
        return true;
    }
    if (t == L"AVI ") {
        out = MakeCand(L"Видео AVI (RIFF AVI)", L"avi", L"VLC, Проигрыватель Windows Media",
                       L"Видео", L"52 49 46 46 ?? ?? ?? ?? 41 56 49 20", 0, 2000);
        return true;
    }
    if (t == L"WEBP") {
        out = MakeCand(L"Изображение WebP", L"webp", L"Браузер, Просмотр фотографий, GIMP",
                       L"Изображения", L"52 49 46 46 ?? ?? ?? ?? 57 45 42 50", 0, 2000);
        return true;
    }
    if (t == L"CDDA") {
        out = MakeCand(L"Аудио CD (RIFF CDDA)", L"cda", L"Проигрыватель Windows Media",
                       L"Аудио", L"52 49 46 46 ?? ?? ?? ?? 43 44 44 41", 0, 2000);
        return true;
    }
    if (t == L"sfbk") {
        out = MakeCand(L"Банк звуков SoundFont (SF2)", L"sf2", L"SynthFont, FluidSynth",
                       L"Аудио", L"52 49 46 46 ?? ?? ?? ?? 73 66 62 6B", 0, 2000);
        return true;
    }
    if (t == L"QLCM") {
        out = MakeCand(L"Аудио Qualcomm PureVoice (QCP)", L"qcp", L"VLC, ffmpeg",
                       L"Аудио", L"52 49 46 46 ?? ?? ?? ?? 51 4C 43 4D", 0, 2000);
        return true;
    }
    return false;
}

static bool ProbeMkv(const FileData& fd, Cand& out) {
    static const uint8_t mk[4] = { 0x1A, 0x45, 0xDF, 0xA3 };
    if (fd.head.size() < 4 || memcmp(fd.head.data(), mk, 4) != 0) return false;
    const std::vector<uint8_t>& d = fd.whole.empty() ? fd.head : fd.whole;
    if (ContainsAscii(d, "webm", 4096)) {
        out = MakeCand(L"Видео WebM (Matroska)", L"webm", L"VLC, браузер, mpv",
                       L"Видео", L"1A 45 DF A3", 0, 2000);
    } else {
        out = MakeCand(L"Видео Matroska (MKV)", L"mkv,mka,mks", L"VLC, mpv, MPC-HC",
                       L"Видео", L"1A 45 DF A3", 0, 2000);
    }
    return true;
}

static bool ProbeTs(const FileData& fd, Cand& out) {
    if (fd.head.size() < 189) return false;
    if (fd.head[0] != 0x47) return false;
    if (fd.head[188] != 0x47) return false;
    out = MakeCand(L"Видеопоток MPEG-TS (транспортный поток)", L"ts,m2ts,mts",
                   L"VLC, Проигрыватель Windows Media", L"Видео", L"47", 0, 1500);
    return true;
}

static bool ProbePe(const FileData& fd, Cand& out) {
    if (fd.head.size() < 0x40) return false;
    if (!(fd.head[0] == 'M' && fd.head[1] == 'Z')) return false;
    uint32_t lfanew = 0;
    memcpy(&lfanew, &fd.head[0x3C], 4);
    if (lfanew + 4 <= fd.head.size() &&
        fd.head[lfanew] == 'P' && fd.head[lfanew + 1] == 'E' &&
        fd.head[lfanew + 2] == 0 && fd.head[lfanew + 3] == 0) {
        uint16_t machine = 0, subsys = 0, magic = 0;
        if (lfanew + 6 <= fd.head.size()) memcpy(&machine, &fd.head[lfanew + 4], 2);
        if (lfanew + 24 <= fd.head.size()) memcpy(&subsys, &fd.head[lfanew + 24], 2);
        if (lfanew + 26 <= fd.head.size()) memcpy(&magic, &fd.head[lfanew + 24], 2);
        std::wstring kind = L"Исполняемый файл Windows (PE)";
        if (machine == 0x8664 || machine == 0xAA64) kind = L"Исполняемый файл Windows 64-бит (PE32+)";
        else if (machine == 0x014C) kind = L"Исполняемый файл Windows 32-бит (PE32)";
        if (subsys == 2 || subsys == 9) kind += L" — графическое приложение";
        else if (subsys == 3) kind += L" — консольное приложение";
        out = MakeCand(kind.c_str(), L"exe,dll,sys,scr,cpl,ocx",
                       L"Запуск в Windows; анализ — PE-bear, CFF Explorer, HxD",
                       L"Исполняемые", L"4D 5A", 0, 2200);
        return true;
    }
    out = MakeCand(L"DOS-программа или MZ-заголовок", L"exe,com",
                   L"DOSBox, эмуляторы DOS; анализ — HxD", L"Исполняемые", L"4D 5A", 0, 1400);
    return true;
}

static bool LooksText(const std::vector<uint8_t>& d) {
    if (d.empty()) return false;
    size_t n = std::min<size_t>(d.size(), 4096);
    size_t printable = 0;
    for (size_t i = 0; i < n; ++i) {
        uint8_t c = d[i];
        if (c == 0) return false;
        if (c == 9 || c == 10 || c == 13) { ++printable; continue; }
        if (c >= 32 && c != 127) ++printable;
    }
    return printable * 100 >= n * 95;
}

static bool DecodeTextView(const std::vector<uint8_t>& d, std::wstring& view,
                           std::wstring& enc, bool& bom) {
    view.clear();
    bom = false;
    if (d.size() >= 2 && d[0] == 0xFF && d[1] == 0xFE) {
        size_t n = std::min<size_t>(d.size() - 2, 16384) & ~size_t(1);
        if (n == 0) return false;
        view.assign((const wchar_t*)(d.data() + 2), n / 2);
        enc = L"UTF-16 LE";
        bom = true;
        return true;
    }
    if (d.size() >= 2 && d[0] == 0xFE && d[1] == 0xFF) {
        size_t n = std::min<size_t>(d.size() - 2, 16384) & ~size_t(1);
        if (n == 0) return false;
        view.reserve(n / 2);
        for (size_t i = 0; i < n; i += 2)
            view.push_back((wchar_t)((uint16_t)(d[2 + i] << 8) | d[3 + i]));
        enc = L"UTF-16 BE";
        bom = true;
        return true;
    }
    if (!LooksText(d)) return false;

    size_t start = 0;
    if (d.size() >= 3 && d[0] == 0xEF && d[1] == 0xBB && d[2] == 0xBF) { start = 3; bom = true; }

    bool utf8 = true;
    {
        size_t i = start;
        while (i < d.size()) {
            uint8_t c = d[i];
            size_t extra = 0;
            if (c < 0x80) extra = 0;
            else if ((c & 0xE0) == 0xC0) extra = 1;
            else if ((c & 0xF0) == 0xE0) extra = 2;
            else if ((c & 0xF8) == 0xF0) extra = 3;
            else { utf8 = false; break; }
            if (i + extra >= d.size()) break;
            for (size_t k = 1; k <= extra; ++k)
                if ((d[i + k] & 0xC0) != 0x80) { utf8 = false; break; }
            if (!utf8) break;
            i += extra + 1;
        }
    }
    size_t n = std::min<size_t>(d.size(), 4096);
    std::string ascii;
    for (size_t i = start; i < n; ++i) ascii.push_back((char)d[i]);
    view = ToW(ascii);
    enc = bom ? L"UTF-8 (BOM)" : (utf8 ? L"UTF-8" : L"Windows-1251 / ANSI");
    return true;
}

static bool LooksIni(const std::wstring& text, bool iniExt) {
    bool section = false, pair = false;
    size_t pos = 0;
    int lines = 0;
    while (pos <= text.size() && lines < 300) {
        size_t nl = text.find(L'\n', pos);
        size_t len = (nl == std::wstring::npos) ? std::wstring::npos : nl - pos;
        std::wstring line = Trim(text.substr(pos, len));
        if (!line.empty()) {
            wchar_t c = line.front();
            if (c == L'[' && line.back() == L']') {
                section = true;
            } else if (c != L';' && c != L'#') {
                size_t eq = line.find(L'=');
                if (eq != std::wstring::npos && eq > 0) pair = true;
            }
        }
        ++lines;
        if (nl == std::wstring::npos) break;
        pos = nl + 1;
    }
    if (section && pair) return true;
    return iniExt && (section || pair);
}

static bool LooksPureBasic(const std::wstring& text) {
    std::wstring low = Lower(text);
    if (low.find(L"endprocedure") != std::wstring::npos) return true;
    if (low.find(L"enableexplicit") != std::wstring::npos) return true;
    if (low.find(L"xincludefile") != std::wstring::npos) return true;
    if (low.find(L"compilerif") != std::wstring::npos &&
        low.find(L"compilerendif") != std::wstring::npos) return true;
    if (low.find(L"; purebasic") != std::wstring::npos) return true;
    return false;
}

static bool ProbeText(const FileData& fd, Cand& out) {
    std::wstring view, enc;
    bool bom = false;
    if (!DecodeTextView(fd.head, view, enc, bom)) return false;

    std::wstring trimmed = Trim(view);
    std::wstring low = Lower(trimmed);
    std::wstring ext = ExtOf(g_path);

    if (trimmed.rfind(L"Windows Registry Editor Version", 0) == 0 ||
        trimmed.rfind(L"REGEDIT4", 0) == 0) {
        out = MakeCand(L"Файл реестра Windows (REG)", L"reg",
                       L"Редактор реестра (regedit), Блокнот", L"Система",
                       L"текстовый файл", 0, 1300);
        return true;
    }
    bool looksJson = false;
    if (!trimmed.empty()) {
        if (trimmed[0] == L'{') {
            looksJson = trimmed.find(L'"') != std::wstring::npos &&
                        trimmed.find(L':') != std::wstring::npos;
        } else if (trimmed[0] == L'[') {
            size_t i = 1;
            while (i < trimmed.size() && (trimmed[i] == L' ' || trimmed[i] == L'\t' ||
                                          trimmed[i] == L'\r' || trimmed[i] == L'\n')) ++i;
            if (i < trimmed.size())
                looksJson = (trimmed[i] == L'"' || trimmed[i] == L'{' ||
                             trimmed[i] == L'[' || trimmed[i] == L']');
        }
    }
    if (looksJson) {
        out = MakeCand(L"Данные JSON", L"json", L"Блокнот, редактор кода, браузер",
                       L"Данные", L"текстовый файл", 0, 1200);
        out.openers += L" · кодировка " + enc;
        return true;
    }
    if (low.find(L"<svg") != std::wstring::npos) {
        out = MakeCand(L"Векторное изображение SVG", L"svg", L"Браузер, Inkscape",
                       L"Изображения", L"текстовый файл", 0, 1300);
        return true;
    }
    if (ext == L"csv" || ext == L"tsv") {
        out = MakeCand(L"Таблица CSV (разделители)", L"csv,tsv", L"Excel, LibreOffice Calc, Блокнот",
                       L"Данные", L"текстовый файл", 0, 1100);
        out.openers += L" · кодировка " + enc;
        return true;
    }
    if (ext == L"md" || ext == L"markdown") {
        out = MakeCand(L"Документ Markdown", L"md", L"редактор Markdown, VS Code, браузер",
                       L"Текст", L"текстовый файл", 0, 1100);
        return true;
    }

    bool iniExt = (ext == L"ini" || ext == L"inf" || ext == L"cfg" || ext == L"conf");
    if (LooksIni(trimmed, iniExt)) {
        out = MakeCand(L"Файл конфигурации INI", L"ini,inf,cfg,conf",
                       L"Блокнот, редактор кода", L"Настройки",
                       L"текстовый файл", 0, 1200);
        out.openers += L" · кодировка " + enc;
        return true;
    }

    if (LooksPureBasic(trimmed)) {
        out = MakeCand(L"Исходный код PureBasic", L"pb,pbi",
                       L"PureBasic IDE, VS Code", L"Код",
                       L"текстовый файл", 0, 1150);
        out.openers += L" · кодировка " + enc;
        return true;
    }

    struct TextExtInfo {
        const wchar_t* ext;
        const wchar_t* name;
        const wchar_t* openers;
        const wchar_t* cat;
    };
    static const TextExtInfo kTextExts[] = {
        { L"pb", L"Исходный код PureBasic", L"PureBasic IDE, VS Code", L"Код" },
        { L"pbi", L"Включаемый файл PureBasic", L"PureBasic IDE", L"Код" },
        { L"pbf", L"Форма PureBasic (Designer)", L"PureBasic IDE", L"Код" },
        { L"pbp", L"Проект PureBasic", L"PureBasic IDE", L"Код" },
        { L"au3", L"Скрипт AutoIt", L"AutoIt, SciTE4AutoIt3", L"Код" },
        { L"ahk", L"Скрипт AutoHotkey", L"AutoHotkey", L"Код" },
        { L"vbs", L"Скрипт VBScript", L"Windows Script Host, Блокнот", L"Код" },
        { L"vbe", L"Зашифрованный скрипт VBScript", L"Windows Script Host", L"Код" },
        { L"js", L"Скрипт JavaScript", L"Node.js, браузер, VS Code", L"Код" },
        { L"mjs", L"Скрипт JavaScript (модуль)", L"Node.js, VS Code", L"Код" },
        { L"cjs", L"Скрипт JavaScript (CommonJS)", L"Node.js, VS Code", L"Код" },
        { L"ts", L"Скрипт TypeScript", L"VS Code, tsc", L"Код" },
        { L"jsx", L"Исходный код React (JSX)", L"VS Code", L"Код" },
        { L"tsx", L"Исходный код React (TSX)", L"VS Code", L"Код" },
        { L"py", L"Скрипт Python", L"Python, VS Code", L"Код" },
        { L"pyw", L"Скрипт Python (оконный)", L"Python", L"Код" },
        { L"ps1", L"Скрипт PowerShell", L"PowerShell, VS Code", L"Код" },
        { L"psm1", L"Модуль PowerShell", L"PowerShell", L"Код" },
        { L"bat", L"Командный файл Windows", L"cmd.exe, Блокнот", L"Код" },
        { L"cmd", L"Командный файл Windows", L"cmd.exe, Блокнот", L"Код" },
        { L"sh", L"Скрипт оболочки", L"bash, редактор кода", L"Код" },
        { L"bash", L"Скрипт оболочки Bash", L"bash", L"Код" },
        { L"c", L"Исходный код C", L"VS Code, компилятор C", L"Код" },
        { L"h", L"Заголовочный файл C/C++", L"VS Code", L"Код" },
        { L"hpp", L"Заголовочный файл C++", L"VS Code", L"Код" },
        { L"cpp", L"Исходный код C++", L"VS Code, MSVC", L"Код" },
        { L"cc", L"Исходный код C++", L"VS Code", L"Код" },
        { L"cs", L"Исходный код C#", L"Visual Studio, VS Code", L"Код" },
        { L"java", L"Исходный код Java", L"IntelliJ IDEA, VS Code", L"Код" },
        { L"kt", L"Исходный код Kotlin", L"IntelliJ IDEA", L"Код" },
        { L"go", L"Исходный код Go", L"VS Code, GoLand", L"Код" },
        { L"rs", L"Исходный код Rust", L"VS Code, rust-analyzer", L"Код" },
        { L"swift", L"Исходный код Swift", L"Xcode", L"Код" },
        { L"php", L"Скрипт PHP", L"PHP, VS Code", L"Код" },
        { L"rb", L"Скрипт Ruby", L"Ruby, VS Code", L"Код" },
        { L"pl", L"Скрипт Perl", L"Perl", L"Код" },
        { L"pm", L"Модуль Perl", L"Perl", L"Код" },
        { L"lua", L"Скрипт Lua", L"Lua, VS Code", L"Код" },
        { L"r", L"Скрипт R", L"RStudio", L"Код" },
        { L"sql", L"SQL-скрипт", L"СУБД, DBeaver", L"Код" },
        { L"html", L"Веб-страница HTML", L"Браузер", L"Документы" },
        { L"htm", L"Веб-страница HTML", L"Браузер", L"Документы" },
        { L"css", L"Таблица стилей CSS", L"Браузер, VS Code", L"Код" },
        { L"scss", L"Таблица стилей SCSS", L"VS Code, Sass", L"Код" },
        { L"less", L"Таблица стилей LESS", L"VS Code, Less", L"Код" },
        { L"yml", L"Файл YAML", L"VS Code, редактор кода", L"Данные" },
        { L"yaml", L"Файл YAML", L"VS Code, редактор кода", L"Данные" },
        { L"toml", L"Файл TOML", L"VS Code, редактор кода", L"Данные" },
        { L"srt", L"Субтитры SubRip", L"VLC, Блокнот", L"Видео" },
        { L"vtt", L"Субтитры WebVTT", L"VLC, браузер", L"Видео" },
        { L"tex", L"Документ LaTeX", L"TeXworks, Overleaf", L"Документы" },
        { L"nsi", L"Скрипт NSIS", L"NSIS", L"Код" },
        { L"nsh", L"Скрипт NSIS", L"NSIS", L"Код" },
        { L"iss", L"Скрипт Inno Setup", L"Inno Setup", L"Код" },
        { L"sln", L"Решение Visual Studio", L"Visual Studio", L"Код" },
        { L"csproj", L"Проект .NET (C#)", L"Visual Studio, MSBuild", L"Код" },
        { L"vbproj", L"Проект .NET (VB)", L"Visual Studio, MSBuild", L"Код" },
        { L"desktop", L"Ярлык .desktop (Linux)", L"Linux", L"Система" },
    };
    for (const auto& m : kTextExts) {
        if (ext == m.ext) {
            out = MakeCand(m.name, m.ext, m.openers, m.cat, L"текстовый файл", 0, 1100);
            out.openers += L" · кодировка " + enc;
            return true;
        }
    }

    static const wchar_t* known[] = { L"txt", L"log", L"ini", L"cfg", L"reg", L"inf", L"bat",
        L"cmd", L"ps1", L"vbs", L"js", L"py", L"c", L"cpp", L"h", L"cs", L"java", L"go",
        L"rs", L"html", L"htm", L"css", L"xml", L"yml", L"yaml", L"srt", L"vtt", L"sql", L"sh" };
    std::wstring exts = L"txt,log,ini,cfg";
    for (const wchar_t* x : known) {
        if (ext == x && ext != L"txt") { exts += L"," + ext; break; }
    }

    out = MakeCand(L"Текстовый файл", L"txt,log,ini,cfg", L"Блокнот, любой текстовый редактор",
                   L"Текст", L"текстовый файл", 0, 900);
    out.exts = exts;
    out.openers += L" · кодировка " + enc;
    return true;
}

// ─────────────────────────── определение ───────────────────────────
static bool IsTextExt(const std::wstring& e) {
    static const wchar_t* ext[] = { L"txt", L"log", L"ini", L"cfg", L"py", L"js", L"ts", L"css",
                                    L"html", L"htm", L"xml", L"json", L"yml", L"yaml", L"md",
                                    L"sh", L"bat", L"cmd", L"ps1", L"c", L"cpp", L"h", L"cs",
                                    L"java", L"go", L"rs", L"csv", L"tsv", L"srt", L"vtt", L"sql" };
    for (const wchar_t* x : ext) if (e == x) return true;
    return false;
}

static std::wstring BuildNote(const Cand& best, const std::wstring& ext) {
    if (ext.empty() || best.exts.empty()) return L"";
    if (best.category == L"Текст" || IsTextExt(ext)) return L"";
    std::wstring list = L"," + best.exts + L",";
    if (list.find(L"," + ext + L",") != std::wstring::npos) return L"";
    if (best.exts == L"txt,log,ini,cfg" && (ext == L"txt" || ext == L"log" || ext == L"ini" || ext == L"cfg")) return L"";
    return L"Расширение ." + ext + L" не соответствует содержимому — файл, вероятно, переименован "
           L"или расширение указано неверно.";
}

static bool EncodingOnly(const Cand& c) {
    return c.name.rfind(L"Текст в UTF", 0) == 0;
}

static void Detect(const std::wstring& path) {
    g_path = path;
    g_matches.clear();
    g_note.clear();
    g_error.clear();
    g_hasFile = false;
    g_scroll = 0;

    FileData fd;
    if (!ReadFileData(path, fd)) {
        g_error = L"Не удалось открыть файл. Возможно, он занят другой программой или нет прав на чтение.";
        return;
    }
    g_hasFile = true;
    g_size = fd.size;
    g_head = fd.head;
    g_fileInfo = FileNameOf(path) + L"  ·  " + HumanSize(fd.size) + L"  ·  " +
                 (ExtOf(path).empty() ? std::wstring(L"без расширения") : L"." + ExtOf(path));

    if (fd.size == 0) {
        g_best = MakeCand(L"Пустой файл (0 байт)", L"", L"—", L"Прочее", L"", 0, 3000);
        g_matches.push_back(g_best);
        return;
    }

    std::vector<Cand> found;

    bool bom = fd.head.size() >= 3 && fd.head[0] == 0xEF && fd.head[1] == 0xBB && fd.head[2] == 0xBF;
    for (const auto& s : g_sigs) {
        bool ok = false;
        int off = s.offset;
        if (off >= 0) {
            ok = MatchAt(fd.head, (size_t)off, s);
            if (!ok && bom) {
                ok = MatchAt(fd.head, (size_t)(off + 3), s);
                if (ok) off += 3;
            }
        } else {
            int pos = (int)fd.tail.size() + off;
            if (pos >= 0) ok = MatchAt(fd.tail, (size_t)pos, s);
        }
        if (!ok) continue;
        Cand c;
        c.name = s.name; c.exts = s.exts; c.openers = s.openers; c.category = s.category;
        c.hex = s.hex; c.offset = off; c.len = (int)s.val.size();
        c.score = s.exact * 2 + (off == 0 ? 1 : 0) + (s.curated ? 4 : 0);
        found.push_back(std::move(c));
    }

    Cand probe;
    if (ProbePe(fd, probe)) found.push_back(probe);
    if (ProbeZip(fd, probe)) found.push_back(probe);
    if (ProbeOle(fd, probe)) found.push_back(probe);
    if (ProbeFtyp(fd, probe)) found.push_back(probe);
    if (ProbeRiff(fd, probe)) found.push_back(probe);
    if (ProbeMkv(fd, probe)) found.push_back(probe);
    if (ProbeTs(fd, probe)) found.push_back(probe);

    std::stable_sort(found.begin(), found.end(), [](const Cand& a, const Cand& b) {
        return a.score > b.score;
    });

    int bestScore = found.empty() ? 0 : found.front().score;

    if (bestScore < 8 || (!found.empty() && EncodingOnly(found.front()))) {
        if (ProbeText(fd, probe)) {
            found.insert(found.begin(), probe);
            bestScore = probe.score;
        }
    }

    if (found.empty()) {
        g_best = MakeCand(L"Формат не определён", L"", L"—", L"Неизвестно", L"", 0, 0);
        g_matches.push_back(g_best);
        return;
    }

    g_best = found.front();
    g_matches.push_back(g_best);
    for (size_t i = 1; i < found.size() && g_matches.size() < 7; ++i) {
        bool dup = false;
        for (const auto& m : g_matches)
            if (m.name == found[i].name) { dup = true; break; }
        if (!dup) g_matches.push_back(found[i]);
    }
    g_note = BuildNote(g_best, ExtOf(path));
}

static std::wstring HexDump(const std::vector<uint8_t>& d, size_t limit = 64) {
    std::wstring out;
    size_t n = std::min(limit, d.size());
    wchar_t line[256];
    for (size_t i = 0; i < n; i += 16) {
        size_t end = std::min(n, i + 16);
        std::wstring hex, asc;
        for (size_t j = i; j < i + 16; ++j) {
            if (j < end) {
                wchar_t b[4]; swprintf_s(b, L"%02X ", d[j]); hex += b;
                uint8_t c = d[j];
                asc += (c >= 32 && c < 127) ? (wchar_t)c : L'.';
            } else {
                hex += L"   ";
                asc += L" ";
            }
        }
        swprintf_s(line, L"%08zX  %s |%s|", i, hex.c_str(), asc.c_str());
        out += line;
        out += L"\n";
    }
    return out;
}

static std::wstring BuildReport() {
    if (!g_hasFile) return g_error;
    std::wstring r;
    wchar_t buf[512];
    r += L"Файл: " + FileNameOf(g_path) + L"\n";
    r += L"Путь: " + g_path + L"\n";
    r += L"Размер: " + HumanSize(g_size) + L"\n\n";
    r += L"ФОРМАТ: " + g_best.name + L"\n";
    r += L"Категория: " + g_best.category + L"\n";
    const wchar_t* conf = g_best.score >= 16 ? L"высокая" : (g_best.score >= 6 ? L"средняя" : L"низкая");
    r += L"Уверенность: " + std::wstring(conf) + L"\n";
    if (!g_best.hex.empty())
        r += L"Сигнатура: " + g_best.hex + L" (смещение " + std::to_wstring(g_best.offset) + L")\n";
    if (!g_best.exts.empty())
        r += L"Расширения формата: " + g_best.exts + L"\n";
    r += L"\nЧЕМ ОТКРЫТЬ:\n" + (g_best.openers.empty() ? std::wstring(L"специализированная программа") : g_best.openers) + L"\n";
    if (!g_note.empty()) r += L"\n! " + g_note + L"\n";
    if (!g_matches.empty()) {
        r += L"\nДРУГИЕ СОВПАДЕНИЯ:\n";
        for (size_t i = 1; i < g_matches.size(); ++i) {
            swprintf_s(buf, L"• %s", g_matches[i].name.c_str());
            r += buf;
            if (!g_matches[i].exts.empty()) r += L" (" + g_matches[i].exts + L")";
            r += L"\n";
        }
    }
    r += L"\nПЕРВЫЕ БАЙТЫ:\n" + HexDump(g_head, 64);
    return r;
}

// ─────────────────────────── копирование ───────────────────────────
static void CopyToClipboard(HWND hwnd, const std::wstring& text) {
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem) {
        void* p = GlobalLock(mem);
        if (p) {
            memcpy(p, text.c_str(), bytes);
            GlobalUnlock(mem);
            SetClipboardData(CF_UNICODETEXT, mem);
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

// ─────────────────────────── GDI+ помощники ───────────────────────────
static void DrawStr(Graphics& g, const std::wstring& t, Font& f, Color c, float x, float y, float w) {
    if (t.empty()) return;
    SolidBrush b(c);
    g.DrawString(t.c_str(), (INT)t.size(), &f, RectF(x, y, w, 100000.0f), nullptr, &b);
}
static void DrawStrCenter(Graphics& g, const std::wstring& t, Font& f, Color c, float x, float y, float w) {
    if (t.empty()) return;
    SolidBrush b(c);
    StringFormat sf;
    sf.SetAlignment(StringAlignmentCenter);
    sf.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(t.c_str(), (INT)t.size(), &f, RectF(x, y, w, 60.0f * g_s), &sf, &b);
}
static float MeasureH(Graphics& g, const std::wstring& t, Font& f, float w) {
    if (t.empty()) return 0;
    RectF box(0, 0, w, 100000.0f), out;
    g.MeasureString(t.c_str(), (INT)t.size(), &f, box, nullptr, &out);
    return out.Height;
}
static void RoundRect(Graphics& g, RectF r, float rad, Color fill, Color border, float bw = 1.0f) {
    GraphicsPath p;
    float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
    SolidBrush fb(fill);
    g.FillPath(&fb, &p);
    if (bw > 0) { Pen pen(border, bw); g.DrawPath(&pen, &p); }
}
static void DashedRoundRect(Graphics& g, RectF r, float rad, Color border, float bw) {
    GraphicsPath p;
    float d = rad * 2;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
    Pen pen(border, bw);
    pen.SetDashStyle(DashStyleDash);
    g.DrawPath(&pen, &p);
}

// ─────────────────────────── шрифты ───────────────────────────
static void RebuildFonts() {
    auto del = [](Font*& f) { delete f; f = nullptr; };
    del(fTitle); del(fSub); del(fDropBig); del(fDropSmall); del(fName); del(fChip);
    del(fLabel); del(fBody); del(fBodyBold); del(fMono); del(fBtn);
    auto px = [](float v) { return v * g_s; };
    fTitle = new Font(L"Segoe UI Semibold", px(21), FontStyleRegular, UnitPixel);
    fSub = new Font(L"Segoe UI", px(12), FontStyleRegular, UnitPixel);
    fDropBig = new Font(L"Segoe UI Semibold", px(17), FontStyleRegular, UnitPixel);
    fDropSmall = new Font(L"Segoe UI", px(11.5f), FontStyleRegular, UnitPixel);
    fName = new Font(L"Segoe UI Semibold", px(22), FontStyleRegular, UnitPixel);
    fChip = new Font(L"Segoe UI", px(11), FontStyleRegular, UnitPixel);
    fLabel = new Font(L"Segoe UI", px(10.5f), FontStyleRegular, UnitPixel);
    fBody = new Font(L"Segoe UI", px(13), FontStyleRegular, UnitPixel);
    fBodyBold = new Font(L"Segoe UI Semibold", px(13), FontStyleRegular, UnitPixel);
    fMono = new Font(L"Consolas", px(12), FontStyleRegular, UnitPixel);
    fBtn = new Font(L"Segoe UI Semibold", px(12.5f), FontStyleRegular, UnitPixel);
}

// ─────────────────────────── отрисовка ───────────────────────────
static std::wstring ExeDir() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    std::wstring p(buf, n);
    size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? p : p.substr(0, s);
}

// настройки лежат в INI рядом с программой, имя совпадает с именем EXE
static std::wstring IniPath() {
    wchar_t buf[MAX_PATH * 2];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)std::size(buf));
    std::wstring p(buf, n);
    size_t dot = p.find_last_of(L'.');
    size_t slash = p.find_last_of(L"\\/");
    if (dot != std::wstring::npos && (slash == std::wstring::npos || dot > slash))
        p.resize(dot);
    return p + L".ini";
}

static int IniGetInt(const wchar_t* sec, const wchar_t* key, int def) {
    return (int)GetPrivateProfileIntW(sec, key, def, IniPath().c_str());
}

static void IniSetInt(const wchar_t* sec, const wchar_t* key, int val) {
    wchar_t buf[32];
    swprintf_s(buf, L"%d", val);
    WritePrivateProfileStringW(sec, key, buf, IniPath().c_str());
}

static void SaveWindowRect(const wchar_t* sec, HWND h) {
    if (!h || !IsWindow(h)) return;
    WINDOWPLACEMENT wp{};
    wp.length = sizeof(wp);
    if (!GetWindowPlacement(h, &wp)) return;
    RECT r = wp.rcNormalPosition;
    IniSetInt(sec, L"X", r.left);
    IniSetInt(sec, L"Y", r.top);
    IniSetInt(sec, L"W", r.right - r.left);
    IniSetInt(sec, L"H", r.bottom - r.top);
    IniSetInt(sec, L"Maximized", wp.showCmd == SW_SHOWMAXIMIZED ? 1 : 0);
}

static bool CheckHelp() {
    std::wstring p = ExeDir() + L"\\SignatureInspector.chm";
    DWORD a = GetFileAttributesW(p.c_str());
    bool ok = (a != INVALID_FILE_ATTRIBUTES) && !(a & FILE_ATTRIBUTE_DIRECTORY);
    if (ok) g_helpPath = p;
    return ok;
}

static void OpenHelp() {
    if (!g_helpAvailable) return;
    std::wstring args = L"\"" + g_helpPath + L"\"";
    HINSTANCE r = ShellExecuteW(nullptr, L"open", L"hh.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32)
        ShellExecuteW(nullptr, L"open", g_helpPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

static void CreateTooltips(HWND owner) {
    g_hTip = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                             WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                             CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
                             owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!g_hTip) return;
    SendMessageW(g_hTip, TTM_SETMAXTIPWIDTH, 0, 340);

    std::wstring texts[4];
    texts[0] = L"Открыть базу сигнатур: поиск по " + std::to_wstring(g_sigs.size()) + L" записям";
    texts[1] = L"Скопировать отчёт о файле в буфер обмена";
    texts[2] = L"Выбрать файл для анализа (или перетащите его в окно)";
    texts[3] = L"Открыть справку SignatureInspector.chm";

    for (int i = 0; i < 4; ++i) {
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.uFlags = TTF_SUBCLASS;
        ti.hwnd = owner;
        ti.uId = (UINT_PTR)(i + 1);
        ti.lpszText = (LPWSTR)texts[i].c_str();
        ti.rect = RECT{ 0, 0, 0, 0 };
        SendMessageW(g_hTip, TTM_ADDTOOLW, 0, (LPARAM)&ti);
    }
}

static void UpdateTooltips() {
    if (!g_hTip) return;
    auto setRect = [](int id, const RECT& r) {
        TOOLINFOW ti{};
        ti.cbSize = sizeof(ti);
        ti.hwnd = g_hwnd;
        ti.uId = (UINT_PTR)(id + 1);
        ti.rect = r;
        SendMessageW(g_hTip, TTM_NEWTOOLRECTW, 0, (LPARAM)&ti);
    };
    setRect(0, g_rcBtnDb);
    setRect(1, g_rcBtnCopy);
    setRect(2, g_rcBtnOpen);
    setRect(3, g_helpAvailable ? g_rcBtnHelp : RECT{ 0, 0, 0, 0 });
}

static void Layout(int w, int h) {
    float m = 24 * g_s;
    float headerH = 62 * g_s;
    g_rcDrop = { (LONG)m, (LONG)(headerH + 8 * g_s), (LONG)(w - m), (LONG)(headerH + 8 * g_s + 128 * g_s) };
    float bottom = (float)h - 74 * g_s;
    g_rcCard = { (LONG)m, (LONG)(g_rcDrop.bottom + 14 * g_s), (LONG)(w - m), (LONG)bottom };
    float by = (float)h - 56 * g_s;
    float bh = 36 * g_s;
    float bx = m;
    g_rcBtnDb = { (LONG)bx, (LONG)by, (LONG)(bx + 150 * g_s), (LONG)(by + bh) };
    bx = (float)g_rcBtnDb.right + 10 * g_s;
    if (g_helpAvailable) {
        g_rcBtnHelp = { (LONG)bx, (LONG)by, (LONG)(bx + 118 * g_s), (LONG)(by + bh) };
        bx = (float)g_rcBtnHelp.right + 10 * g_s;
    }
    g_rcBtnCopy = { (LONG)bx, (LONG)by, (LONG)(bx + 160 * g_s), (LONG)(by + bh) };
    g_rcBtnOpen = { (LONG)(w - m - 168 * g_s), (LONG)by, (LONG)(w - m), (LONG)(by + bh) };
    // кнопка переключения темы — по правому краю (справа от заголовка «Определитель формата файла»)
    float ty = 17 * g_s, th = 36 * g_s;
    g_rcBtnTheme = { (LONG)(w - m - 146 * g_s), (LONG)ty, (LONG)(w - m), (LONG)(ty + th) };
    UpdateTooltips();
}

static void PaintWindow(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc; GetClientRect(hwnd, &rc);
    int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) { EndPaint(hwnd, &ps); return; }

    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    {
        Graphics g(mem);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        g.Clear(C_BG);
        Layout(w, h);

        float m = 24 * g_s;
        float cw = w - 2 * m;

        // заголовок
        DrawStr(g, L"Определитель формата файла", *fTitle, C_TEXT, m, 16 * g_s, cw * 0.7f);
        DrawStr(g, L"Сигнатуры и «магические числа» · база " + std::to_wstring(g_sigs.size()) + L" форматов",
                *fSub, C_MUTED, m, 46 * g_s, cw);

        // кнопка переключения темы (справа от заголовка)
        {
            RectF tr((float)g_rcBtnTheme.left, (float)g_rcBtnTheme.top,
                     (float)(g_rcBtnTheme.right - g_rcBtnTheme.left),
                     (float)(g_rcBtnTheme.bottom - g_rcBtnTheme.top));
            Color tfill = g_hoverBtn == 4 ? C_ACCENT_SOFT : C_CARD;
            RoundRect(g, tr, 9 * g_s, tfill, (g_hoverBtn == 4 ? C_ACCENT : C_BORDER), 1.0f * g_s);
            std::wstring label = ThemeLabel();
            float thh = MeasureH(g, label, *fBtn, tr.Width);
            StringFormat sf; sf.SetAlignment(StringAlignmentCenter);
            SolidBrush tb(C_TEXT);
            g.DrawString(label.c_str(), (INT)label.size(), fBtn,
                         RectF(tr.X, tr.Y + (tr.Height - thh) / 2 - 1, tr.Width, thh + 4), &sf, &tb);
        }

        // зона перетаскивания
        RectF drop((float)g_rcDrop.left, (float)g_rcDrop.top,
                   (float)(g_rcDrop.right - g_rcDrop.left), (float)(g_rcDrop.bottom - g_rcDrop.top));
        RoundRect(g, drop, 12 * g_s, g_dragOver ? C_DROP_ACTIVE : C_DROP_BG, Color(0, 0, 0, 0), 0);
        DashedRoundRect(g, drop, 12 * g_s, g_dragOver ? C_ACCENT : C_DROP_BORDER, 1.6f * g_s);

        // иконка
        float cx = drop.X + drop.Width / 2;
        float iy = drop.Y + 30 * g_s;
        Pen pen(C_ACCENT, 2.2f * g_s);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        g.DrawLine(&pen, cx, iy, cx, iy + 26 * g_s);
        g.DrawLine(&pen, cx - 9 * g_s, iy + 17 * g_s, cx, iy + 26 * g_s);
        g.DrawLine(&pen, cx + 9 * g_s, iy + 17 * g_s, cx, iy + 26 * g_s);
        SolidBrush ab(C_ACCENT);
        g.FillRectangle(&ab, cx - 22 * g_s, iy + 32 * g_s, 44 * g_s, 3 * g_s);

        DrawStrCenter(g, g_dragOver ? L"Отпустите файл" : L"Перетащите файл сюда", *fDropBig, C_TEXT,
                      drop.X + 10 * g_s, iy + 44 * g_s, drop.Width - 20 * g_s);
        DrawStrCenter(g, L"или нажмите, чтобы выбрать · определяем по первым байтам, а не по расширению",
                      *fDropSmall, C_MUTED, drop.X + 10 * g_s, iy + 72 * g_s, drop.Width - 20 * g_s);

        // центрирование текста в зоне
        // (текст рисуется слева; для аккуратности сдвигаем по центру)
        // — реализовано ниже отдельным проходом не требуется

        // карточка результата
        RectF card((float)g_rcCard.left, (float)g_rcCard.top,
                   (float)(g_rcCard.right - g_rcCard.left), (float)(g_rcCard.bottom - g_rcCard.top));
        RoundRect(g, card, 12 * g_s, C_CARD, C_BORDER, 1.0f * g_s);

        g.SetClip(card);
        GraphicsState st = g.Save();
        g.TranslateTransform(0, (float)-g_scroll);

        float px = card.X + 22 * g_s;
        float pw = card.Width - 44 * g_s;
        float y = card.Y + 18 * g_s;

        if (!g_hasFile) {
            std::wstring msg = g_error.empty() ? L"Здесь появится результат: формат, расширения и программы для открытия." : g_error;
            DrawStr(g, msg, *fBody, g_error.empty() ? C_MUTED : C_WARN, px, y, pw);
            y += MeasureH(g, msg, *fBody, pw) + 8;
        } else {
            DrawStr(g, g_fileInfo, *fSub, C_MUTED, px, y, pw);
            y += MeasureH(g, g_fileInfo, *fSub, pw) + 10 * g_s;

            // название формата
            DrawStr(g, g_best.name, *fName, C_TEXT, px, y, pw - 130 * g_s);
            float nameH = MeasureH(g, g_best.name, *fName, pw - 130 * g_s);

            // чип категории
            if (!g_best.category.empty()) {
                float tw = MeasureH(g, g_best.category, *fChip, 400);
                RectF probe(0, 0, 0, 0);
                StringFormat sf;
                RectF box(0, 0, 400, 60), out;
                g.MeasureString(g_best.category.c_str(), (INT)g_best.category.size(), fChip, box, &sf, &out);
                float chipW = out.Width + 20 * g_s;
                float chipH = 24 * g_s;
                RoundRect(g, RectF(card.GetRight() - 22 * g_s - chipW, y + 4 * g_s, chipW, chipH),
                          12 * g_s, C_ACCENT_SOFT, Color(0, 0, 0, 0), 0);
                DrawStr(g, g_best.category, *fChip, C_ACCENT,
                        card.GetRight() - 22 * g_s - chipW + 10 * g_s, y + 7 * g_s, chipW);
                (void)tw; (void)probe;
            }
            y += std::max(nameH, 30 * g_s) + 6 * g_s;

            // уверенность
            {
                const wchar_t* conf = g_best.score >= 16 ? L"высокая" : (g_best.score >= 6 ? L"средняя" : L"низкая");
                Color cc = g_best.score >= 16 ? C_OK : (g_best.score >= 6 ? C_TEXT : C_MUTED);
                std::wstring line = std::wstring(L"Уверенность: ") + conf;
                if (!g_best.exts.empty()) line += L"   ·   Расширения: " + g_best.exts;
                DrawStr(g, line, *fBody, cc, px, y, pw);
                y += MeasureH(g, line, *fBody, pw) + 6 * g_s;
            }

            // сигнатура
            if (!g_best.hex.empty() && g_best.hex != L"текстовый файл") {
                DrawStr(g, L"СИГНАТУРА", *fLabel, C_MUTED, px, y, pw);
                y += 16 * g_s;
                std::wstring sig = g_best.hex;
                wchar_t off[64];
                swprintf_s(off, L"   (смещение %d)", g_best.offset);
                DrawStr(g, sig + off, *fMono, C_TEXT, px, y, pw);
                y += MeasureH(g, sig + off, *fMono, pw) + 8 * g_s;
            }

            // чем открыть
            DrawStr(g, L"ЧЕМ ОТКРЫТЬ", *fLabel, C_MUTED, px, y, pw);
            y += 16 * g_s;
            std::wstring ops = g_best.openers.empty() ? L"Специализированная программа, поддерживающая этот формат" : g_best.openers;
            DrawStr(g, ops, *fBody, C_TEXT, px, y, pw);
            y += MeasureH(g, ops, *fBody, pw) + 10 * g_s;

            // предупреждение
            if (!g_note.empty()) {
                float nh = MeasureH(g, g_note, *fBody, pw - 20 * g_s);
                RoundRect(g, RectF(px, y, pw, nh + 16 * g_s), 8 * g_s, C_WARN_BG, Color(0, 0, 0, 0), 0);
                DrawStr(g, g_note, *fBody, C_WARN, px + 10 * g_s, y + 8 * g_s, pw - 20 * g_s);
                y += nh + 22 * g_s;
            }

            // другие совпадения
            if (g_matches.size() > 1) {
                DrawStr(g, L"ДРУГИЕ ВОЗМОЖНЫЕ СОВПАДЕНИЯ", *fLabel, C_MUTED, px, y, pw);
                y += 16 * g_s;
                for (size_t i = 1; i < g_matches.size(); ++i) {
                    std::wstring line = L"·  " + g_matches[i].name;
                    if (!g_matches[i].exts.empty()) line += L"  (" + g_matches[i].exts + L")";
                    DrawStr(g, line, *fBody, C_MUTED, px, y, pw);
                    y += MeasureH(g, line, *fBody, pw) + 2 * g_s;
                }
                y += 8 * g_s;
            }

            // hex-дамп
            if (!g_head.empty()) {
                DrawStr(g, L"ПЕРВЫЕ БАЙТЫ", *fLabel, C_MUTED, px, y, pw);
                y += 16 * g_s;
                std::wstring dump = HexDump(g_head, 64);
                DrawStr(g, dump, *fMono, C_DUMP, px, y, pw);
                y += MeasureH(g, dump, *fMono, pw) + 10 * g_s;
            }
        }

        float contentH = (y + g_scroll) - card.Y + 16 * g_s;
        g_maxScroll = (int)std::max(0.0f, contentH - card.Height);
        if (g_scroll > g_maxScroll) g_scroll = g_maxScroll;

        g.Restore(st);
        g.ResetClip();

        // индикатор прокрутки
        if (g_maxScroll > 0) {
            float trackH = card.Height - 16 * g_s;
            float th = std::max(24.0f * g_s, trackH * (card.Height / (contentH + 1)));
            float ty = card.Y + 8 * g_s + (trackH - th) * ((float)g_scroll / g_maxScroll);
            SolidBrush sb(C_SCROLL);
            g.FillRectangle(&sb, card.GetRight() - 7 * g_s, ty, 4 * g_s, th);
        }

        // нижние кнопки
        auto button = [&](RECT r, const std::wstring& text, bool primary, bool hovered) {
            RectF rf((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top));
            Color fill = primary ? (hovered ? Color(255, 37, 99, 235) : C_ACCENT) : C_CARD;
            Color border = primary ? fill : (hovered ? C_ACCENT : C_BORDER);
            RoundRect(g, rf, 9 * g_s, fill, border, 1.0f * g_s);
            Color tc = primary ? Color(255, 255, 255, 255) : C_TEXT;
            float th2 = MeasureH(g, text, *fBtn, rf.Width);
            StringFormat sf;
            sf.SetAlignment(StringAlignmentCenter);
            SolidBrush tb(tc);
            g.DrawString(text.c_str(), (INT)text.size(), fBtn, RectF(rf.X, rf.Y + (rf.Height - th2) / 2 - 1, rf.Width, th2 + 4), &sf, &tb);
        };
        button(g_rcBtnOpen, L"Открыть файл…", true, g_hoverBtn == 2);
        button(g_rcBtnCopy, L"Копировать отчёт", false, g_hoverBtn == 1);
        button(g_rcBtnDb, L"База сигнатур", false, g_hoverBtn == 0);
        if (g_helpAvailable) button(g_rcBtnHelp, L"Справка", false, g_hoverBtn == 3);

        DrawStr(g, L"Файлы не покидают компьютер · без интернета и зависимостей",
                *fSub, C_FOOTER, m, (float)h - 16 * g_s, cw);
    }
    BitBlt(hdc, 0, 0, w, h, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

// ─────────────────────────── окно базы сигнатур ───────────────────────────
static HWND g_dbWnd = nullptr, g_dbEdit = nullptr, g_dbList = nullptr;
static HFONT g_uiFont = nullptr, g_monoFont = nullptr;
static HBRUSH g_dbBgBrush = nullptr, g_fieldBrush = nullptr;

// ─────────────── собственная отрисовка заголовка таблицы баз ───────────────
// Заголовок ListView на Windows 11 плохо поддаётся теме (рисует белым текстом
// или белым фоном). Красим его вручную через подкласс: фон и текст по палитре.
static const wchar_t* g_dbHeads[] = { L"Сигнатура (hex)", L"Описание", L"Расширения", L"Смещение", L"Категория" };
static int  g_dbWidths[] = { 200, 330, 170, 80, 150 };
static int  g_dbColCount = 5;
static bool g_headerSubclassed = false;
static WNDPROC g_oldHeaderProc = nullptr;

static LRESULT CALLBACK DbHeaderProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;                                  // фон рисуем в WM_PAINT
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);
        Color bg  = g_dark ? Color(255, 35, 39, 48) : Color(255, 243, 245, 248);
        Color txt = g_dark ? Color(255, 216, 219, 224) : Color(255, 60, 66, 78);
        HBRUSH bb = CreateSolidBrush(RGB(bg.GetR(), bg.GetG(), bg.GetB()));
        FillRect(dc, &rc, bb);
        DeleteObject(bb);
        int total = 0;
        for (int i = 0; i < g_dbColCount; ++i) total += g_dbWidths[i];
        if (total <= 0) total = 1;
        HFONT oldf = (HFONT)SelectObject(dc, g_uiFont ? g_uiFont : GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(txt.GetR(), txt.GetG(), txt.GetB()));
        int x = 0;
        for (int i = 0; i < g_dbColCount && x < rc.right; ++i) {
            int cw = g_dbWidths[i];
            if (cw <= 0) cw = 60;
            if (x + cw > rc.right) cw = rc.right - x;     // не вылезать за край
            if (cw <= 0) break;
            RECT cr{ x, rc.top, x + cw, rc.bottom };
            RECT tr{ x + 8, rc.top, x + cw - 8, rc.bottom };
            if (tr.right > tr.left + 4) {
                DrawTextW(dc, g_dbHeads[i], -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            if (i == 0 && cr.right < rc.right) {          // разделитель после первой колонки
                RECT lr{ cr.right - 1, cr.top, cr.right, cr.bottom };
                HBRUSH lb = CreateSolidBrush(RGB(C_BORDER.GetR(), C_BORDER.GetG(), C_BORDER.GetB()));
                FillRect(dc, &lr, lb);
                DeleteObject(lb);
            }
            x += cw;
        }
        SelectObject(dc, oldf);
        EndPaint(hwnd, &ps);
        return 0;
    }
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

static void EnsureHeaderSubclass(HWND list) {
    if (!list) return;
    HWND hdr = ListView_GetHeader(list);
    if (!hdr) return;
    if (!g_headerSubclassed) {
        SetWindowSubclass(hdr, (SUBCLASSPROC)DbHeaderProc, 1, 0);
        g_oldHeaderProc = (WNDPROC)GetWindowLongPtrW(hdr, GWLP_WNDPROC);
        g_headerSubclassed = true;
    }
    // убираем системную тему, чтобы наш WM_PAINT был единственным отрисовщиком
    SetWindowTheme(hdr, L"", nullptr);
    InvalidateRect(hdr, nullptr, TRUE);
}

static void UpdateDbTheme() {
    if (g_dbBgBrush) { DeleteObject(g_dbBgBrush); g_dbBgBrush = nullptr; }
    if (g_fieldBrush) { DeleteObject(g_fieldBrush); g_fieldBrush = nullptr; }
    g_dbBgBrush = CreateSolidBrush(RGB(C_BG.GetR(), C_BG.GetG(), C_BG.GetB()));
    g_fieldBrush = CreateSolidBrush(RGB(C_FIELD.GetR(), C_FIELD.GetG(), C_FIELD.GetB()));
    if (g_dbList) {
        ListView_SetBkColor(g_dbList, RGB(C_CARD.GetR(), C_CARD.GetG(), C_CARD.GetB()));
        ListView_SetTextBkColor(g_dbList, RGB(C_CARD.GetR(), C_CARD.GetG(), C_CARD.GetB()));
        Color listText = g_dark ? C_MUTED : C_TEXT;
        ListView_SetTextColor(g_dbList, RGB(listText.GetR(), listText.GetG(), listText.GetB()));
        SetWindowTheme(g_dbList, g_dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        EnsureHeaderSubclass(g_dbList);   // перекрашивает заголовок по палитре
        InvalidateRect(g_dbList, nullptr, TRUE);
    }
    if (g_dbEdit) {
        SetWindowTheme(g_dbEdit, g_dark ? L"DarkMode_Explorer" : L"Explorer", nullptr);
        InvalidateRect(g_dbEdit, nullptr, TRUE);
    }
    if (g_dbWnd) InvalidateRect(g_dbWnd, nullptr, TRUE);
}

static void FillDbList(const std::wstring& filter) {
    if (!g_dbList) return;
    SendMessageW(g_dbList, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(g_dbList);
    std::wstring f = Lower(filter);
    int row = 0;
    for (const auto& s : g_sigs) {
        if (!f.empty()) {
            std::wstring hay = Lower(s.hex + L" " + s.name + L" " + s.exts + L" " + s.category);
            if (hay.find(f) == std::wstring::npos) continue;
        }
        LVITEMW it{};
        it.mask = LVIF_TEXT;
        it.iItem = row;
        it.pszText = (LPWSTR)s.hex.c_str();
        int idx = ListView_InsertItem(g_dbList, &it);
        ListView_SetItemText(g_dbList, idx, 1, (LPWSTR)s.name.c_str());
        ListView_SetItemText(g_dbList, idx, 2, (LPWSTR)s.exts.c_str());
        std::wstring off = std::to_wstring(s.offset);
        ListView_SetItemText(g_dbList, idx, 3, (LPWSTR)off.c_str());
        ListView_SetItemText(g_dbList, idx, 4, (LPWSTR)s.category.c_str());
        ++row;
    }
    SendMessageW(g_dbList, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(g_dbList, nullptr, TRUE);
}

static LRESULT CALLBACK DbProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: {
        g_dbEdit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                   10, 10, 300, 26, hwnd, (HMENU)100, nullptr, nullptr);
        SendMessageW(g_dbEdit, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
        SendMessageW(g_dbEdit, EM_SETCUEBANNER, TRUE, (LPARAM)L"Поиск: hex, расширение, описание…");

        g_dbList = CreateWindowExW(0, WC_LISTVIEWW, L"",
                                   WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | WS_BORDER,
                                   10, 44, 800, 500, hwnd, (HMENU)101, nullptr, nullptr);
        ListView_SetExtendedListViewStyle(g_dbList, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
        SendMessageW(g_dbList, WM_SETFONT, (WPARAM)g_uiFont, TRUE);

        LVCOLUMNW col{};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
        const wchar_t* heads[] = { L"Сигнатура (hex)", L"Описание", L"Расширения", L"Смещение", L"Категория" };
        int widths[] = { 200, 330, 170, 80, 150 };
        for (int i = 0; i < 5; ++i) {
            col.pszText = (LPWSTR)heads[i];
            col.cx = widths[i];
            col.iSubItem = i;
            ListView_InsertColumn(g_dbList, i, &col);
        }
        FillDbList(L"");
        UpdateDbTheme();
        ApplyDarkFrame(hwnd, g_dark);
        return 0;
    }
    case WM_ERASEBKGND: {
        HDC dc = (HDC)wp;
        RECT r; GetClientRect(hwnd, &r);
        FillRect(dc, &r, g_dbBgBrush ? g_dbBgBrush : (HBRUSH)GetStockObject(WHITE_BRUSH));
        return 1;
    }
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, RGB(C_TEXT.GetR(), C_TEXT.GetG(), C_TEXT.GetB()));
        SetBkColor(dc, RGB(C_FIELD.GetR(), C_FIELD.GetG(), C_FIELD.GetB()));
        HBRUSH br = g_fieldBrush ? g_fieldBrush : (HBRUSH)GetStockObject(WHITE_BRUSH);
        return (LRESULT)br;
    }
    case WM_THEMECHANGED:
        UpdateDbTheme();
        ApplyDarkFrame(hwnd, g_dark);
        return 0;
    case WM_SIZE: {
        int w = LOWORD(lp), h = HIWORD(lp);
        MoveWindow(g_dbEdit, 10, 10, w - 20, 26, TRUE);
        MoveWindow(g_dbList, 10, 44, w - 20, h - 54, TRUE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == 100 && HIWORD(wp) == EN_CHANGE) {
            wchar_t buf[256] = {};
            GetWindowTextW(g_dbEdit, buf, 255);
            FillDbList(buf);
        }
        return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO* mi = (MINMAXINFO*)lp;
        mi->ptMinTrackSize.x = (LONG)std::lround(700 * g_s);
        mi->ptMinTrackSize.y = (LONG)std::lround(420 * g_s);
        return 0;
    }
    case WM_NOTIFY: {
        NMHDR* nh = (NMHDR*)lp;
        if (g_dark && g_dbList && nh->hwndFrom == ListView_GetHeader(g_dbList) &&
            nh->code == NM_CUSTOMDRAW) {
            LPNMCUSTOMDRAW cd = (LPNMCUSTOMDRAW)lp;
            HBRUSH b = CreateSolidBrush(RGB(C_CARD.GetR(), C_CARD.GetG(), C_CARD.GetB()));
            if (cd->dwDrawStage == CDDS_PREPAINT) {
                FillRect(cd->hdc, &cd->rc, b);
                DeleteObject(b);
                return CDRF_NOTIFYITEMDRAW;
            }
            if (cd->dwDrawStage == CDDS_ITEMPREPAINT) {
                FillRect(cd->hdc, &cd->rc, b);
                DeleteObject(b);
                // мягкий светлый оттенок для читаемости на тёмном фоне (не чистый белый)
                Color hdrText = g_dark ? Color(255, 216, 219, 224) : C_TEXT;
                SetTextColor(cd->hdc, RGB(hdrText.GetR(), hdrText.GetG(), hdrText.GetB()));
                SetBkColor(cd->hdc, RGB(C_CARD.GetR(), C_CARD.GetG(), C_CARD.GetB()));
                return CDRF_NEWFONT;
            }
            DeleteObject(b);
        }
        break;
    }
    case WM_CLOSE:
        SaveWindowRect(L"Db", hwnd);
        ShowWindow(hwnd, SW_HIDE);
        return 0;
    case WM_EXITSIZEMOVE:
        SaveWindowRect(L"Db", hwnd);
        return 0;
    case WM_DESTROY:
        g_dbWnd = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

static void ShowDbWindow(HWND owner) {
    if (g_dbWnd && IsWindow(g_dbWnd)) {
        ShowWindow(g_dbWnd, SW_SHOW);
        SetForegroundWindow(g_dbWnd);
        return;
    }
    int dw = IniGetInt(L"Db", L"W", 0), dh = IniGetInt(L"Db", L"H", 0);
    int dx = IniGetInt(L"Db", L"X", 0), dy = IniGetInt(L"Db", L"Y", 0);
    bool have = (dw >= 400 && dh >= 300);
    if (have) {
        RECT r{ dx, dy, dx + dw, dy + dh };
        if (!MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) have = false;
    }
    g_dbWnd = CreateWindowExW(0, L"SigDbWindow", L"База сигнатур", WS_OVERLAPPEDWINDOW,
                              have ? dx : CW_USEDEFAULT, have ? dy : CW_USEDEFAULT,
                              have ? dw : 960, have ? dh : 620,
                              owner, nullptr, GetModuleHandleW(nullptr), nullptr);
    bool dbMax = have && IniGetInt(L"Db", L"Maximized", 0) != 0;
    ShowWindow(g_dbWnd, dbMax ? SW_SHOWMAXIMIZED : SW_SHOW);
}

// ─────────────────────────── главное окно ───────────────────────────
static void ChooseFile(HWND hwnd) {
    wchar_t path[MAX_PATH] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Выберите файл для анализа";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER;
    if (GetOpenFileNameW(&ofn)) {
        Detect(path);
        g_scroll = 0;
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

// ─────────────────────────── режим темы ───────────────────────────
static bool EffectiveDark() {
    if (g_themeMode == ThemeDark) return true;
    if (g_themeMode == ThemeLight) return false;
    return SystemUsesDark();
}

static void SaveThemeMode() {
    IniSetInt(L"Theme", L"Mode", (int)g_themeMode);
}

static void LoadThemeMode() {
    int v = IniGetInt(L"Theme", L"Mode", 9);
    // без настроек — «Как в системе»
    g_themeMode = (v >= 0 && v <= 2) ? (ThemeMode)v : ThemeAuto;
    SaveThemeMode();  // создаёт INI при первом запуске
}

static void UpdateThemeMenuChecks() {
    if (!g_hThemeMenu) return;
    UINT id = IDM_THEME_AUTO;
    if (g_themeMode == ThemeDark) id = IDM_THEME_DARK;
    else if (g_themeMode == ThemeLight) id = IDM_THEME_LIGHT;
    CheckMenuRadioItem(g_hThemeMenu, IDM_THEME_AUTO, IDM_THEME_DARK, id, MF_BYCOMMAND);
    if (g_hwnd) DrawMenuBar(g_hwnd);
}

static void ApplyThemeMode(HWND hwnd) {
    bool dark = EffectiveDark();
    if (dark == g_dark) return;
    g_dark = dark;
    ApplyPalette(dark);
    ApplyDarkFrame(hwnd, dark);
    UpdateTooltipTheme();
    if (g_dbWnd && IsWindow(g_dbWnd))
        SendMessageW(g_dbWnd, WM_THEMECHANGED, 0, 0);
    InvalidateRect(hwnd, nullptr, TRUE);
}

// подпись кнопки переключения темы (справа от заголовка)
static std::wstring ThemeLabel() {
    if (g_themeMode == ThemeDark) return L"Тема: тёмная";
    if (g_themeMode == ThemeLight) return L"Тема: светлая";
    return L"Тема: системная";
}

// принудительно применить текущий режим темы (даже если цвет не изменился)
static void ApplyThemeForce(HWND hwnd) {
    bool dark = EffectiveDark();
    g_dark = dark;
    ApplyPalette(dark);
    ApplyDarkFrame(hwnd, dark);
    UpdateTooltipTheme();
    UpdateDbTheme();
    if (g_dbWnd && IsWindow(g_dbWnd))
        SendMessageW(g_dbWnd, WM_THEMECHANGED, 0, 0);
    InvalidateRect(hwnd, nullptr, TRUE);
}

// циклическое переключение темы: системная → светлая → тёмная → системная …
static void CycleThemeButton(HWND hwnd) {
    if (g_themeMode == ThemeAuto) g_themeMode = ThemeLight;
    else if (g_themeMode == ThemeLight) g_themeMode = ThemeDark;
    else g_themeMode = ThemeAuto;
    SaveThemeMode();
    UpdateThemeMenuChecks();      // сверить радиокнопки системного меню
    ApplyThemeForce(hwnd);
    InvalidateRect(hwnd, nullptr, TRUE);
}

static LRESULT CALLBACK MainProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_GETMINMAXINFO: {
        // минимальный размер, при котором помещаются все элементы карточки и кнопки
        MINMAXINFO* mi = (MINMAXINFO*)lp;
        RECT rc{ 0, 0, (LONG)std::lround(720 * g_s), (LONG)std::lround(660 * g_s) };
        AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
        mi->ptMinTrackSize.x = rc.right - rc.left;
        mi->ptMinTrackSize.y = rc.bottom - rc.top;
        return 0;
    }
    case WM_CREATE:
        if (!g_hwnd) g_hwnd = hwnd;
        DragAcceptFiles(hwnd, TRUE);
        CreateTooltips(hwnd);
        UpdateTooltipTheme();
        ApplyDarkFrame(hwnd, g_dark);
        {
            HMENU sm = GetSystemMenu(hwnd, FALSE);
            if (sm) {
                AppendMenuW(sm, MF_SEPARATOR, 0, nullptr);
                g_hThemeMenu = CreatePopupMenu();
                AppendMenuW(g_hThemeMenu, MF_STRING, IDM_THEME_AUTO, L"Как в системе");
                AppendMenuW(g_hThemeMenu, MF_STRING, IDM_THEME_LIGHT, L"Светлая");
                AppendMenuW(g_hThemeMenu, MF_STRING, IDM_THEME_DARK, L"Тёмная");
                AppendMenuW(sm, MF_POPUP, (UINT_PTR)g_hThemeMenu, L"Тема");
                UpdateThemeMenuChecks();
            }
        }
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) {
            bool has = CheckHelp();
            if (has != g_helpAvailable) {
                g_helpAvailable = has;
                RECT rc; GetClientRect(hwnd, &rc);
                Layout(rc.right, rc.bottom);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;
    case WM_SETTINGCHANGE:
        if (lp && (_wcsicmp((LPCWSTR)lp, L"ImmersiveColorSet") == 0 ||
                   _wcsicmp((LPCWSTR)lp, L"Personalize") == 0)) {
            if (g_themeMode == ThemeAuto) ApplyThemeMode(hwnd);
        }
        return 0;
    case WM_SYSCOMMAND: {
        UINT cmd = (UINT)wp;
        if (cmd == IDM_THEME_AUTO || cmd == IDM_THEME_LIGHT || cmd == IDM_THEME_DARK) {
            g_themeMode = (cmd == IDM_THEME_LIGHT) ? ThemeLight
                        : (cmd == IDM_THEME_DARK) ? ThemeDark : ThemeAuto;
            SaveThemeMode();
            UpdateThemeMenuChecks();
            ApplyThemeMode(hwnd);
            return 0;
        }
        break;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
        PaintWindow(hwnd);
        return 0;
    case WM_SIZE:
        Layout(LOWORD(lp), HIWORD(lp));
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_DPICHANGED: {
        g_dpi = HIWORD(wp);
        g_s = g_dpi / 96.0f;
        RECT* r = (RECT*)lp;
        SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        RebuildFonts();
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_DROPFILES: {
        HDROP hd = (HDROP)wp;
        wchar_t path[MAX_PATH * 2] = {};
        UINT n = DragQueryFileW(hd, 0, path, (UINT)std::size(path));
        DragFinish(hd);
        g_dragOver = false;
        if (n > 0) {
            Detect(path);
            g_scroll = 0;
        }
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        bool overDrop = PtInRect(&g_rcDrop, pt) != 0;
        int btn = -1;
        if (PtInRect(&g_rcBtnOpen, pt)) btn = 2;
        else if (PtInRect(&g_rcBtnCopy, pt)) btn = 1;
        else if (PtInRect(&g_rcBtnDb, pt)) btn = 0;
        else if (g_helpAvailable && PtInRect(&g_rcBtnHelp, pt)) btn = 3;
        else if (PtInRect(&g_rcBtnTheme, pt)) btn = 4;
        if (overDrop != g_hoverDrop || btn != g_hoverBtn) {
            g_hoverDrop = overDrop;
            g_hoverBtn = btn;
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            SetCursor(LoadCursorW(nullptr, (overDrop || btn >= 0) ? IDC_HAND : IDC_ARROW));
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(hwnd, &pt);
            bool hand = PtInRect(&g_rcDrop, pt) || PtInRect(&g_rcBtnOpen, pt) ||
                        PtInRect(&g_rcBtnCopy, pt) || PtInRect(&g_rcBtnDb, pt) ||
                        (g_helpAvailable && PtInRect(&g_rcBtnHelp, pt)) ||
                        PtInRect(&g_rcBtnTheme, pt);
            SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_MOUSELEAVE:
        g_hoverDrop = false;
        g_hoverBtn = -1;
        InvalidateRect(hwnd, nullptr, FALSE);
        return 0;
    case WM_LBUTTONDOWN: {
        POINT pt{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        if (PtInRect(&g_rcDrop, pt)) ChooseFile(hwnd);
        else if (PtInRect(&g_rcBtnOpen, pt)) ChooseFile(hwnd);
        else if (PtInRect(&g_rcBtnCopy, pt)) {
            std::wstring rep = g_hasFile ? BuildReport() : L"Файл ещё не выбран.";
            CopyToClipboard(hwnd, rep);
        } else if (PtInRect(&g_rcBtnDb, pt)) {
            ShowDbWindow(hwnd);
        } else if (g_helpAvailable && PtInRect(&g_rcBtnHelp, pt)) {
            OpenHelp();
        } else if (PtInRect(&g_rcBtnTheme, pt)) {
            CycleThemeButton(hwnd);
        }
        return 0;
    }
    case WM_MOUSEWHEEL: {
        if (g_maxScroll > 0) {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            g_scroll -= delta / WHEEL_DELTA * (int)(56 * g_s);
            if (g_scroll < 0) g_scroll = 0;
            if (g_scroll > g_maxScroll) g_scroll = g_maxScroll;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    }
    case WM_EXITSIZEMOVE:
        SaveWindowRect(L"Main", hwnd);
        return 0;
    case WM_CLOSE:
        SaveWindowRect(L"Main", hwnd);
        if (g_dbWnd && IsWindow(g_dbWnd)) SaveWindowRect(L"Db", g_dbWnd);
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

// ─────────────────────────── точка входа ───────────────────────────
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nCmdShow) {
    GdiplusStartupInput gsi;
    ULONG_PTR token = 0;
    GdiplusStartup(&token, &gsi, nullptr);

    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_WIN95_CLASSES };
    InitCommonControlsEx(&icc);

    // DPI
    {
        typedef DPI_AWARENESS_CONTEXT(WINAPI* FnSetCtx)(DPI_AWARENESS_CONTEXT);
        HMODULE u = GetModuleHandleW(L"user32.dll");
        auto fn = (FnSetCtx)GetProcAddress(u, "SetProcessDpiAwarenessContext");
        bool ok = false;
        if (fn) ok = fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2) != FALSE;
        if (!ok) SetProcessDPIAware();
    }

    LoadSignatures();
    g_helpAvailable = CheckHelp();

    LoadThemeMode();
    g_dark = EffectiveDark();
    ApplyPalette(g_dark);

    HDC screen = GetDC(nullptr);
    g_dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    g_s = g_dpi / 96.0f;
    RebuildFonts();

    g_uiFont = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                           CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_monoFont = CreateFontW(-MulDiv(10, g_dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                             CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MainProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"SigInspectorMain";
    wc.hIcon = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                 GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                   GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!wc.hIconSm) wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);

    WNDCLASSEXW dc = wc;
    dc.lpfnWndProc = DbProc;
    dc.lpszClassName = L"SigDbWindow";
    dc.hbrBackground = nullptr;
    RegisterClassExW(&dc);

    RECT rc{ 0, 0, (LONG)std::lround(720 * g_s), (LONG)std::lround(660 * g_s) };
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int defW = rc.right - rc.left, defH = rc.bottom - rc.top;
    int wx = CW_USEDEFAULT, wy = CW_USEDEFAULT, ww = defW, wh = defH;

    int sw = IniGetInt(L"Main", L"W", 0), sh = IniGetInt(L"Main", L"H", 0);
    int sx = IniGetInt(L"Main", L"X", 0), sy = IniGetInt(L"Main", L"Y", 0);
    bool restored = false;
    if (sw >= defW && sh >= defH) {
        RECT r{ sx, sy, sx + sw, sy + sh };
        if (MonitorFromRect(&r, MONITOR_DEFAULTTONULL)) {
            wx = sx; wy = sy; ww = sw; wh = sh; restored = true;
        }
    }
    bool wmax = restored && IniGetInt(L"Main", L"Maximized", 0) != 0;

    g_hwnd = CreateWindowExW(0, L"SigInspectorMain", L"Определитель формата файла",
                             WS_OVERLAPPEDWINDOW, wx, wy, ww, wh,
                             nullptr, nullptr, hInst, nullptr);
    if (!g_hwnd) return 0;
    if (wmax) nCmdShow = SW_SHOWMAXIMIZED;

    // принять файл из командной строки; --dump <файл> <отчёт.txt> для пакетной проверки
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        if (argv) {
            if (argc >= 4 && _wcsicmp(argv[1], L"--dump") == 0) {
                Detect(argv[2]);
                std::wstring rep = g_hasFile ? BuildReport() : g_error;
                HANDLE hf = CreateFileW(argv[3], GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_NORMAL, nullptr);
                if (hf != INVALID_HANDLE_VALUE) {
                    std::string utf8 = ToA(rep);
                    DWORD wr = 0;
                    WriteFile(hf, utf8.data(), (DWORD)utf8.size(), &wr, nullptr);
                    CloseHandle(hf);
                }
                LocalFree(argv);
                GdiplusShutdown(token);
                return 0;
            }
            if (argc > 1) Detect(argv[1]);
            LocalFree(argv);
        }
    }

    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    delete fTitle; delete fSub; delete fDropBig; delete fDropSmall; delete fName;
    delete fChip; delete fLabel; delete fBody; delete fBodyBold; delete fMono; delete fBtn;
    GdiplusShutdown(token);
    return (int)msg.wParam;
}
