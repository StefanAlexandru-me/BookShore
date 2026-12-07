#include "vault.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace bookshore {

namespace {

const std::string kDelimiterPrefix = "<!-- msg:";
const std::string kEscapedDelimiterPrefix = "&lt;!-- msg:";

// Pick a deterministic, muted RGB accent color from a small readable palette
// when a Book does not yet have a book.cfg file.
void PickDefaultBookColor(const std::string& bookName, float& r, float& g, float& b) {
    struct Rgb {
        float r, g, b;
    };
    static const Rgb kPalette[] = {
        {0.22f, 0.48f, 0.78f}, // Calm Blue
        {0.25f, 0.58f, 0.42f}, // Sage Green
        {0.72f, 0.42f, 0.28f}, // Warm Terracotta
        {0.54f, 0.36f, 0.72f}, // Soft Violet
        {0.68f, 0.54f, 0.22f}, // Ochre Gold
        {0.24f, 0.56f, 0.62f}, // Ocean Teal
    };

    size_t hash = 0;
    for (unsigned char c : bookName) {
        hash = hash * 31 + c;
    }
    const Rgb& chosen = kPalette[hash % (sizeof(kPalette) / sizeof(kPalette[0]))];
    r = chosen.r;
    g = chosen.g;
    b = chosen.b;
}

// Replace all occurrences of `from` with `to` inside `text`.
std::string ReplaceAll(std::string text, const std::string& from, const std::string& to) {
    if (from.empty()) {
        return text;
    }
    size_t pos = 0;
    while ((pos = text.find(from, pos)) != std::string::npos) {
        text.replace(pos, from.size(), to);
        pos += to.size();
    }
    return text;
}

// Load optional RGB accent color from Vault/<Book>/book.cfg.
// Expected format (integers 0-255):
//   r=52
//   g=118
//   b=196
bool LoadBookConfig(const fs::path& configPath, float& outR, float& outG, float& outB) {
    std::ifstream file(configPath);
    if (!file.is_open()) {
        return false;
    }

    bool hasR = false;
    bool hasG = false;
    bool hasB = false;
    std::string line;
    while (std::getline(file, line)) {
        line = TrimWhitespace(line);
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = TrimWhitespace(line.substr(0, eq));
        std::string val = TrimWhitespace(line.substr(eq + 1));

        try {
            float number = std::stof(val);
            // Support either 0..255 integer values or 0.0..1.0 float values.
            if (number > 1.0f) {
                number = number / 255.0f;
            }
            number = std::clamp(number, 0.0f, 1.0f);

            if (key == "r") {
                outR = number;
                hasR = true;
            } else if (key == "g") {
                outG = number;
                hasG = true;
            } else if (key == "b") {
                outB = number;
                hasB = true;
            }
        } catch (...) {
            // Ignore malformed lines gracefully.
        }
    }

    return hasR && hasG && hasB;
}

void SaveBookConfig(const fs::path& configPath, float r, float g, float b) {
    std::ofstream file(configPath);
    if (!file.is_open()) {
        return;
    }
    int ri = static_cast<int>(std::clamp(r, 0.0f, 1.0f) * 255.0f + 0.5f);
    int gi = static_cast<int>(std::clamp(g, 0.0f, 1.0f) * 255.0f + 0.5f);
    int bi = static_cast<int>(std::clamp(b, 0.0f, 1.0f) * 255.0f + 0.5f);

    file << "# BookShore book accent color (0-255 RGB)\n";
    file << "r=" << ri << "\n";
    file << "g=" << gi << "\n";
    file << "b=" << bi << "\n";
}

// URL-encode a filesystem path for use in obsidian://open?path=...
std::string UrlEncode(const std::string& input) {
    static const char* kHex = "0123456789ABCDEF";
    std::string out;
    out.reserve(input.size() * 2);

    for (unsigned char c : input) {
        bool isSafe = std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~' || c == '/';
        if (isSafe) {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(kHex[(c >> 4) & 0x0F]);
            out.push_back(kHex[c & 0x0F]);
        }
    }
    return out;
}

// Trim trailing empty lines from a multi-line message buffer.
std::string TrimTrailingNewlines(std::string text) {
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.pop_back();
    }
    return text;
}

} // namespace

std::string TrimWhitespace(const std::string& text) {
    size_t start = 0;
    while (start < text.size() && std::isspace(static_cast<unsigned char>(text[start]))) {
        ++start;
    }
    size_t end = text.size();
    while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(start, end - start);
}

std::string SanitizeFileName(const std::string& rawName) {
    std::string cleaned = TrimWhitespace(rawName);
    const std::string forbidden = "/\\:*?\"<>|";

    for (char& c : cleaned) {
        if (forbidden.find(c) != std::string::npos) {
            c = '_';
        }
    }

    // Prevent hidden filenames or directory traversal like ".."
    while (!cleaned.empty() && cleaned.front() == '.') {
        cleaned.erase(cleaned.begin());
    }
    cleaned = TrimWhitespace(cleaned);
    return cleaned;
}

std::string GetCurrentTimestamp() {
    std::time_t now = std::time(nullptr);
    std::tm localTime{};
#if defined(_WIN32)
    localtime_s(&localTime, &now);
#else
    localtime_r(&now, &localTime);
#endif
    char buffer[64];
    std::snprintf(buffer,
                  sizeof(buffer),
                  "%04d-%02d-%02d %02d:%02d",
                  localTime.tm_year + 1900,
                  localTime.tm_mon + 1,
                  localTime.tm_mday,
                  localTime.tm_hour,
                  localTime.tm_min);
    return std::string(buffer);
}

std::string EscapeMessageText(const std::string& rawText) {
    return ReplaceAll(rawText, kDelimiterPrefix, kEscapedDelimiterPrefix);
}

std::string UnescapeMessageText(const std::string& escapedText) {
    return ReplaceAll(escapedText, kEscapedDelimiterPrefix, kDelimiterPrefix);
}

void InitializeSampleVaultIfMissing(const fs::path& vaultRoot) {
    if (fs::exists(vaultRoot)) {
        return;
    }

    std::error_code ec;
    fs::create_directories(vaultRoot, ec);

    // 1. Starter Book: Journal (calm blue accent)
    CreateBook(vaultRoot, "Journal", 0.20f, 0.46f, 0.77f);
    fs::path journalChapter = vaultRoot / "Journal" / "2026-12-07.md";
    AppendMessage(journalChapter,
                  "Welcome to BookShore! Every message you send is saved as plain Markdown inside ./Vault.",
                  "2026-12-07 09:15");
    AppendMessage(journalChapter,
                  "Try clicking a cross-book link like [[Recipes/Chicken_Bowl|Chicken Bowl]] to jump straight to another Book.",
                  "2026-12-07 12:30");
    AppendMessage(journalChapter,
                  "Type '[' in the bottom input bar to autocomplete any [Book: Chapter] across your entire vault!",
                  "2026-12-07 14:35");

    // 2. Starter Book: Recipes (sage green accent)
    CreateBook(vaultRoot, "Recipes", 0.24f, 0.58f, 0.41f);
    fs::path recipeChapter = vaultRoot / "Recipes" / "Chicken_Bowl.md";
    AppendMessage(recipeChapter,
                  "Ingredients: grilled chicken breast, jasmine rice, avocado, cucumber, and sesame ginger dressing.",
                  "2026-12-07 11:40");
    AppendMessage(recipeChapter,
                  "Prep tip: marinate the chicken for 20 minutes with soy sauce, garlic, and a squeeze of lime.",
                  "2026-12-07 12:05");
    AppendMessage(recipeChapter,
                  "Mentioned in today's entry: [[Journal/2026-12-07|2026-12-07]].",
                  "2026-12-07 12:32");
}

std::vector<Book> ScanVault(const fs::path& vaultRoot) {
    std::vector<Book> books;
    std::error_code ec;

    if (!fs::exists(vaultRoot, ec)) {
        return books;
    }

    for (const auto& entry : fs::directory_iterator(vaultRoot, ec)) {
        if (!entry.is_directory(ec)) {
            continue;
        }

        std::string folderName = entry.path().filename().string();
        // Skip hidden folders such as Obsidian's ".obsidian" or ".trash"
        if (folderName.empty() || folderName[0] == '.') {
            continue;
        }

        Book book;
        book.name = folderName;
        book.folderPath = entry.path();

        // Read optional book.cfg color, or fall back to a deterministic default
        fs::path configPath = book.folderPath / "book.cfg";
        if (!LoadBookConfig(configPath, book.colorR, book.colorG, book.colorB)) {
            PickDefaultBookColor(book.name, book.colorR, book.colorG, book.colorB);
        }

        // Scan every .md file inside this Book folder
        for (const auto& fileEntry : fs::directory_iterator(book.folderPath, ec)) {
            if (!fileEntry.is_regular_file(ec)) {
                continue;
            }
            if (fileEntry.path().extension() == ".md") {
                Chapter chapter;
                chapter.name = fileEntry.path().stem().string();
                chapter.filePath = fileEntry.path();
                book.chapters.push_back(chapter);
            }
        }

        std::sort(book.chapters.begin(), book.chapters.end(),
                  [](const Chapter& a, const Chapter& b) { return a.name < b.name; });

        books.push_back(book);
    }

    std::sort(books.begin(), books.end(),
              [](const Book& a, const Book& b) { return a.name < b.name; });

    return books;
}

bool CreateBook(const fs::path& vaultRoot,
                const std::string& bookName,
                float r,
                float g,
                float b) {
    std::string safeName = SanitizeFileName(bookName);
    if (safeName.empty()) {
        return false;
    }

    std::error_code ec;
    fs::path bookFolder = vaultRoot / safeName;
    fs::create_directories(bookFolder, ec);
    if (ec) {
        return false;
    }

    fs::path configPath = bookFolder / "book.cfg";
    if (!fs::exists(configPath, ec)) {
        if (r < 0.0f || g < 0.0f || b < 0.0f) {
            PickDefaultBookColor(safeName, r, g, b);
        }
        SaveBookConfig(configPath, r, g, b);
    }
    return true;
}

bool CreateChapter(const fs::path& vaultRoot,
                   const std::string& bookName,
                   const std::string& chapterName) {
    std::string safeBook = SanitizeFileName(bookName);
    std::string safeChapter = SanitizeFileName(chapterName);
    if (safeBook.empty() || safeChapter.empty()) {
        return false;
    }

    if (!CreateBook(vaultRoot, safeBook)) {
        return false;
    }

    fs::path chapterPath = vaultRoot / safeBook / (safeChapter + ".md");
    std::error_code ec;
    if (!fs::exists(chapterPath, ec)) {
        std::ofstream file(chapterPath);
        return file.is_open();
    }
    return true;
}

bool EnsureBookAndChapterExist(const fs::path& vaultRoot,
                               const std::string& bookName,
                               const std::string& chapterName,
                               bool& createdAny) {
    std::string safeBook = SanitizeFileName(bookName);
    std::string safeChapter = SanitizeFileName(chapterName);
    if (safeBook.empty() || safeChapter.empty()) {
        return false;
    }

    std::error_code ec;
    fs::path bookFolder = vaultRoot / safeBook;
    fs::path chapterPath = bookFolder / (safeChapter + ".md");

    if (!fs::exists(bookFolder, ec)) {
        if (!CreateBook(vaultRoot, safeBook)) {
            return false;
        }
        createdAny = true;
    }

    if (!fs::exists(chapterPath, ec)) {
        std::ofstream file(chapterPath);
        if (!file.is_open()) {
            return false;
        }
        createdAny = true;
    }

    return true;
}

std::vector<Message> LoadMessages(const fs::path& chapterPath) {
    std::vector<Message> messages;
    std::ifstream file(chapterPath);
    if (!file.is_open()) {
        return messages;
    }

    bool inMessage = false;
    Message current;
    std::string rawPreHeaderBuffer;

    std::string line;
    while (std::getline(file, line)) {
        // Strip Windows carriage return if present
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }

        // Check if this line is a message delimiter: "<!-- msg:YYYY-MM-DD HH:MM -->"
        bool isDelimiter =
            line.size() >= kDelimiterPrefix.size() + 3 &&
            line.compare(0, kDelimiterPrefix.size(), kDelimiterPrefix) == 0 &&
            line.compare(line.size() - 3, 3, "-->") == 0;

        if (isDelimiter) {
            // Flush any plain Obsidian text that appeared before the first delimiter
            if (!inMessage && !TrimWhitespace(rawPreHeaderBuffer).empty()) {
                Message noteMsg;
                noteMsg.timestamp = "Note";
                noteMsg.text = UnescapeMessageText(TrimTrailingNewlines(rawPreHeaderBuffer));
                messages.push_back(noteMsg);
                rawPreHeaderBuffer.clear();
            }

            // Flush the previous message bubble
            if (inMessage) {
                current.text = UnescapeMessageText(TrimTrailingNewlines(current.text));
                messages.push_back(current);
            }

            // Start a new message bubble
            size_t tsStart = kDelimiterPrefix.size();
            size_t tsLen = line.size() - 3 - tsStart;
            current = Message{};
            current.timestamp = TrimWhitespace(line.substr(tsStart, tsLen));
            inMessage = true;
        } else {
            if (inMessage) {
                if (!current.text.empty()) {
                    current.text += '\n';
                }
                current.text += line;
            } else {
                if (!rawPreHeaderBuffer.empty()) {
                    rawPreHeaderBuffer += '\n';
                }
                rawPreHeaderBuffer += line;
            }
        }
    }

    // Flush the final message at end of file
    if (inMessage) {
        current.text = UnescapeMessageText(TrimTrailingNewlines(current.text));
        messages.push_back(current);
    } else if (!TrimWhitespace(rawPreHeaderBuffer).empty()) {
        Message noteMsg;
        noteMsg.timestamp = "Note";
        noteMsg.text = UnescapeMessageText(TrimTrailingNewlines(rawPreHeaderBuffer));
        messages.push_back(noteMsg);
    }

    return messages;
}

bool AppendMessage(const fs::path& chapterPath,
                   const std::string& messageText,
                   const std::string& timestamp) {
    std::string trimmed = TrimWhitespace(messageText);
    if (trimmed.empty()) {
        return false;
    }

    std::error_code ec;
    if (chapterPath.has_parent_path()) {
        fs::create_directories(chapterPath.parent_path(), ec);
    }

    // Check if the file already has content so we insert a clean blank line separator
    bool needsLeadingNewline = false;
    if (fs::exists(chapterPath, ec) && fs::file_size(chapterPath, ec) > 0) {
        std::ifstream checkFile(chapterPath, std::ios::binary);
        if (checkFile.is_open()) {
            checkFile.seekg(-1, std::ios::end);
            char lastChar = '\n';
            checkFile.get(lastChar);
            if (lastChar != '\n') {
                needsLeadingNewline = true;
            }
        }
    }

    std::ofstream out(chapterPath, std::ios::app);
    if (!out.is_open()) {
        return false;
    }

    std::string ts = timestamp.empty() ? GetCurrentTimestamp() : timestamp;
    std::string escaped = EscapeMessageText(trimmed);

    if (needsLeadingNewline) {
        out << "\n";
    }
    out << kDelimiterPrefix << ts << " -->\n";
    out << escaped << "\n\n";
    out.flush();

    return out.good();
}

bool OpenVaultInObsidian(const fs::path& vaultRoot, std::string& outStatusMessage) {
    std::error_code ec;
    fs::path absPath = fs::absolute(vaultRoot, ec);
    if (ec) {
        absPath = vaultRoot;
    }

    std::string encodedPath = UrlEncode(absPath.generic_string());
    std::string obsidianUri = "obsidian://open?path=" + encodedPath;

#if defined(_WIN32)
    // Check common Windows installation locations or PATH
    const char* localAppData = std::getenv("LOCALAPPDATA");
    bool found = (std::system("where obsidian >nul 2>&1") == 0);
    if (!found && localAppData != nullptr) {
        fs::path p1 = fs::path(localAppData) / "Programs" / "Obsidian" / "Obsidian.exe";
        fs::path p2 = fs::path(localAppData) / "Obsidian" / "Obsidian.exe";
        found = fs::exists(p1, ec) || fs::exists(p2, ec);
    }

    if (!found) {
        outStatusMessage = "Obsidian not found. Run scripts/setup_obsidian.ps1 to install it.";
        return false;
    }

    std::string cmd = "cmd /c start \"\" \"" + obsidianUri + "\"";
    std::system(cmd.c_str());
    outStatusMessage = "Opened ./Vault in Obsidian.";
    return true;

#elif defined(__APPLE__)
    bool found = fs::exists("/Applications/Obsidian.app", ec) ||
                 (std::system("command -v obsidian >/dev/null 2>&1") == 0);
    if (!found) {
        outStatusMessage = "Obsidian not found. Run scripts/setup_obsidian.sh to install it.";
        return false;
    }

    std::string cmd = "open \"" + obsidianUri + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
    outStatusMessage = "Opened ./Vault in Obsidian.";
    return true;

#elif defined(__ANDROID__)
    outStatusMessage = "Opening Obsidian externally is not enabled on Android yet.";
    return false;

#else
    // Linux: check PATH, ~/.local/bin, ~/Applications AppImage, or Flatpak
    const char* home = std::getenv("HOME");
    bool found = (std::system("command -v obsidian >/dev/null 2>&1") == 0);
    if (!found && home != nullptr) {
        fs::path appImage = fs::path(home) / "Applications" / "Obsidian.AppImage";
        fs::path localBin = fs::path(home) / ".local" / "bin" / "obsidian";
        found = fs::exists(appImage, ec) || fs::exists(localBin, ec);
    }
    if (!found) {
        found = (std::system("flatpak list --app 2>/dev/null | grep -q md.obsidian.Obsidian") == 0);
    }

    if (!found) {
        outStatusMessage = "Obsidian not found. Run scripts/setup_obsidian.sh to install it.";
        return false;
    }

    std::string cmd = "xdg-open \"" + obsidianUri + "\" >/dev/null 2>&1 &";
    std::system(cmd.c_str());
    outStatusMessage = "Opened ./Vault in Obsidian.";
    return true;
#endif
}

} // namespace bookshore
