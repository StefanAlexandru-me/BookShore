#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace bookshore {

// A single chat bubble stored inside a Chapter Markdown file.
struct Message {
    std::string timestamp; // Format: "YYYY-MM-DD HH:MM"
    std::string text;      // Unescaped message body (may contain [[Book/Chapter|Alias]] links)
};

// A Chapter maps 1-to-1 to a .md file inside a Book folder.
struct Chapter {
    std::string name;               // Filename without ".md"
    std::filesystem::path filePath; // Full path to the .md file
};

// A Book maps 1-to-1 to a subfolder inside ./Vault/.
struct Book {
    std::string name;                 // Folder name
    std::filesystem::path folderPath; // Full path to the Book folder
    float colorR = 0.25f;             // RGB accent color in range [0.0, 1.0]
    float colorG = 0.48f;
    float colorB = 0.78f;
    std::vector<Chapter> chapters;
};

// String utility helpers (simple, beginner-readable, no regex required).
std::string TrimWhitespace(const std::string& text);
std::string SanitizeFileName(const std::string& rawName);
std::string GetCurrentTimestamp();

// Collision-proof delimiter escaping:
// Prevents user text containing "<!-- msg:" from splitting a message bubble.
std::string EscapeMessageText(const std::string& rawText);
std::string UnescapeMessageText(const std::string& escapedText);

// Creates ./Vault with two starter Books (Journal and Recipes) if missing.
void InitializeSampleVaultIfMissing(const std::filesystem::path& vaultRoot);

// Scans ./Vault/ for Books (folders), reads optional book.cfg colors,
// and lists every .md Chapter file inside each Book.
std::vector<Book> ScanVault(const std::filesystem::path& vaultRoot);

// Creates a Book folder (and writes book.cfg with an RGB accent color).
// Passing negative RGB values picks a deterministic pleasant default color.
bool CreateBook(const std::filesystem::path& vaultRoot,
                const std::string& bookName,
                float r = -1.0f,
                float g = -1.0f,
                float b = -1.0f);

// Ensures the Book exists and creates an empty Chapter .md file if missing.
bool CreateChapter(const std::filesystem::path& vaultRoot,
                   const std::string& bookName,
                   const std::string& chapterName);

// Ensures both Book folder and Chapter .md file exist. Sets createdAny = true
// if either the folder or the file had to be created.
bool EnsureBookAndChapterExist(const std::filesystem::path& vaultRoot,
                               const std::string& bookName,
                               const std::string& chapterName,
                               bool& createdAny);

// Reads all chat-bubble messages from a Chapter .md file.
std::vector<Message> LoadMessages(const std::filesystem::path& chapterPath);

// Appends one new chat-bubble message to a Chapter .md file.
// If timestamp is empty, uses the current local date/time ("YYYY-MM-DD HH:MM").
bool AppendMessage(const std::filesystem::path& chapterPath,
                   const std::string& messageText,
                   const std::string& timestamp = "");

// Attempts to open ./Vault in the Obsidian desktop app if installed.
// Writes a user-friendly status message explaining the outcome.
bool OpenVaultInObsidian(const std::filesystem::path& vaultRoot,
                         std::string& outStatusMessage);

} // namespace bookshore
