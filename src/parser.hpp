#pragma once

#include "vault.hpp"

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace bookshore {

// Represents a target Chapter inside a Book.
struct LinkTarget {
    std::string book;
    std::string chapter;
};

// A piece of a message split for UI rendering: either plain text or a clickable link.
struct MessageSegment {
    bool isLink = false;
    std::string text;          // Plain text, or visible display label for a link
    std::string targetBook;    // Used when isLink == true
    std::string targetChapter; // Used when isLink == true
};

// Describes whether the user's cursor is currently inside an active "[..." link query.
struct AutocompleteContext {
    bool active = false;
    size_t bracketPos = 0; // Index of the opening '[' in the input string
    std::string query;     // Text typed after '[' up to the cursor
};

// Finds all valid "[BookName: ChapterName]" tags inside a user-typed message.
std::vector<LinkTarget> FindInputLinks(const std::string& inputText);

// Scans a message for "[BookName: ChapterName]" tags, automatically creates any
// missing Book folders or Chapter .md files in vaultRoot (when vaultRoot is non-empty),
// and converts each tag to Obsidian wikilink syntax: "[[BookName/ChapterName|ChapterName]]".
std::string ConvertInputLinksToWikilinks(const std::string& inputText,
                                         const std::filesystem::path& vaultRoot,
                                         bool& createdAnyNewFiles);

// Converts stored Obsidian wikilinks "[[BookName/ChapterName|Alias]]" back into
// input syntax "[BookName: ChapterName]".
std::string ConvertWikilinksToInputSyntax(const std::string& storedText);

// Splits stored message text into plain-text segments and clickable link segments
// by parsing "[[BookName/ChapterName|Alias]]" (and "[[BookName/ChapterName]]") tokens.
std::vector<MessageSegment> TokenizeMessageForDisplay(const std::string& storedText);

// Checks whether the user is currently typing a "[Book: Chapter" reference at cursorPos.
AutocompleteContext FindActiveLinkQuery(const std::string& inputText, size_t cursorPos);

// Filters every "Book: Chapter" entry across the entire vault case-insensitively.
std::vector<LinkTarget> FilterVaultLinks(const std::vector<Book>& books,
                                         const std::string& query);

} // namespace bookshore
