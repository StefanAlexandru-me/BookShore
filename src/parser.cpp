#include "parser.hpp"

#include <algorithm>
#include <cctype>

namespace bookshore {

namespace {

std::string ToLowerAscii(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

// Try to parse a single "[BookName: ChapterName]" starting at `openPos`.
// Returns true if valid and fills `closePos`, `book`, and `chapter`.
bool TryParseInputTag(const std::string& text,
                      size_t openPos,
                      size_t& closePos,
                      std::string& book,
                      std::string& chapter) {
    // Do not match Obsidian wikilinks that start with "[["
    if (openPos + 1 < text.size() && text[openPos + 1] == '[') {
        return false;
    }
    if (openPos > 0 && text[openPos - 1] == '[') {
        return false;
    }

    size_t scan = openPos + 1;
    while (scan < text.size()) {
        char c = text[scan];
        if (c == '\n' || c == '[') {
            return false;
        }
        if (c == ']') {
            std::string inside = text.substr(openPos + 1, scan - openPos - 1);
            size_t colon = inside.find(':');
            if (colon == std::string::npos) {
                return false;
            }

            std::string rawBook = SanitizeFileName(inside.substr(0, colon));
            std::string rawChapter = SanitizeFileName(inside.substr(colon + 1));
            if (rawBook.empty() || rawChapter.empty()) {
                return false;
            }

            closePos = scan;
            book = rawBook;
            chapter = rawChapter;
            return true;
        }
        ++scan;
    }

    return false;
}

} // namespace

std::vector<LinkTarget> FindInputLinks(const std::string& inputText) {
    std::vector<LinkTarget> links;

    size_t pos = 0;
    while (pos < inputText.size()) {
        if (inputText[pos] == '[') {
            size_t closePos = 0;
            std::string book;
            std::string chapter;
            if (TryParseInputTag(inputText, pos, closePos, book, chapter)) {
                links.push_back(LinkTarget{book, chapter});
                pos = closePos + 1;
                continue;
            }
        }
        ++pos;
    }

    return links;
}

std::string ConvertInputLinksToWikilinks(const std::string& inputText,
                                         const std::filesystem::path& vaultRoot,
                                         bool& createdAnyNewFiles) {
    std::string result;
    result.reserve(inputText.size() + 32);

    size_t pos = 0;
    while (pos < inputText.size()) {
        if (inputText[pos] == '[') {
            size_t closePos = 0;
            std::string book;
            std::string chapter;
            if (TryParseInputTag(inputText, pos, closePos, book, chapter)) {
                // Auto-create the target Book folder and Chapter .md file if needed
                if (!vaultRoot.empty()) {
                    EnsureBookAndChapterExist(vaultRoot, book, chapter, createdAnyNewFiles);
                }

                // Write standard Obsidian wikilink syntax: [[BookName/ChapterName|ChapterName]]
                result += "[[" + book + "/" + chapter + "|" + chapter + "]]";
                pos = closePos + 1;
                continue;
            }
        }

        result.push_back(inputText[pos]);
        ++pos;
    }

    return result;
}

std::string ConvertWikilinksToInputSyntax(const std::string& storedText) {
    std::string result;
    result.reserve(storedText.size());

    size_t pos = 0;
    while (pos < storedText.size()) {
        if (pos + 1 < storedText.size() && storedText[pos] == '[' && storedText[pos + 1] == '[') {
            size_t closePos = storedText.find("]]", pos + 2);
            if (closePos != std::string::npos) {
                std::string inside = storedText.substr(pos + 2, closePos - (pos + 2));
                size_t pipePos = inside.find('|');
                std::string targetPath = (pipePos == std::string::npos) ? inside : inside.substr(0, pipePos);

                size_t slashPos = targetPath.find('/');
                if (slashPos != std::string::npos) {
                    std::string book = TrimWhitespace(targetPath.substr(0, slashPos));
                    std::string chapter = TrimWhitespace(targetPath.substr(slashPos + 1));
                    if (!book.empty() && !chapter.empty()) {
                        result += "[" + book + ": " + chapter + "]";
                        pos = closePos + 2;
                        continue;
                    }
                }
            }
        }

        result.push_back(storedText[pos]);
        ++pos;
    }

    return result;
}

std::vector<MessageSegment> TokenizeMessageForDisplay(const std::string& storedText) {
    std::vector<MessageSegment> segments;
    std::string plainBuffer;

    auto flushPlain = [&]() {
        if (!plainBuffer.empty()) {
            MessageSegment seg;
            seg.isLink = false;
            seg.text = plainBuffer;
            segments.push_back(seg);
            plainBuffer.clear();
        }
    };

    size_t pos = 0;
    while (pos < storedText.size()) {
        if (pos + 1 < storedText.size() && storedText[pos] == '[' && storedText[pos + 1] == '[') {
            size_t closePos = storedText.find("]]", pos + 2);
            if (closePos != std::string::npos) {
                std::string inside = storedText.substr(pos + 2, closePos - (pos + 2));

                // Split optional alias: "Book/Chapter|Alias"
                size_t pipePos = inside.find('|');
                std::string targetPath = (pipePos == std::string::npos)
                                             ? inside
                                             : inside.substr(0, pipePos);
                std::string alias = (pipePos == std::string::npos)
                                        ? ""
                                        : TrimWhitespace(inside.substr(pipePos + 1));

                // Split Book and Chapter: "Book/Chapter"
                size_t slashPos = targetPath.find('/');
                if (slashPos != std::string::npos) {
                    std::string book = TrimWhitespace(targetPath.substr(0, slashPos));
                    std::string chapter = TrimWhitespace(targetPath.substr(slashPos + 1));
                    if (!book.empty() && !chapter.empty()) {
                        flushPlain();

                        MessageSegment linkSeg;
                        linkSeg.isLink = true;
                        linkSeg.targetBook = book;
                        linkSeg.targetChapter = chapter;
                        linkSeg.text = alias.empty() ? chapter : alias;
                        segments.push_back(linkSeg);

                        pos = closePos + 2;
                        continue;
                    }
                }
            }
        }

        plainBuffer.push_back(storedText[pos]);
        ++pos;
    }

    flushPlain();
    return segments;
}

AutocompleteContext FindActiveLinkQuery(const std::string& inputText, size_t cursorPos) {
    AutocompleteContext ctx;
    if (inputText.empty()) {
        return ctx;
    }

    size_t safeCursor = std::min(cursorPos, inputText.size());
    size_t scan = safeCursor;
    while (scan > 0) {
        --scan;
        char c = inputText[scan];

        // Stop if we hit a closed bracket or newline before finding '['
        if (c == ']' || c == '\n') {
            return ctx;
        }
        if (c == '[') {
            // Ignore "[[" wikilink syntax
            if (scan > 0 && inputText[scan - 1] == '[') {
                return ctx;
            }
            if (scan + 1 < inputText.size() && inputText[scan + 1] == '[') {
                return ctx;
            }

            ctx.active = true;
            ctx.bracketPos = scan;
            ctx.query = inputText.substr(scan + 1, safeCursor - (scan + 1));
            return ctx;
        }
    }

    return ctx;
}

std::vector<LinkTarget> FilterVaultLinks(const std::vector<Book>& books,
                                         const std::string& query) {
    std::vector<LinkTarget> matches;
    std::string lowerQuery = ToLowerAscii(TrimWhitespace(query));

    for (const Book& book : books) {
        for (const Chapter& chapter : book.chapters) {
            std::string combined = book.name + ": " + chapter.name;
            std::string lowerCombined = ToLowerAscii(combined);

            if (lowerQuery.empty() || lowerCombined.find(lowerQuery) != std::string::npos) {
                matches.push_back(LinkTarget{book.name, chapter.name});
            }
        }
    }

    return matches;
}

} // namespace bookshore
