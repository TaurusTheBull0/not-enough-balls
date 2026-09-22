#pragma once
// Minimal hand-rolled JSON *value* readers shared by the flat, one-line persistence files
// (data/settings.json, data/themes/*.json). raylib-free, header-only.
//
// These are key-scan helpers for FLAT objects: each finds the first occurrence of `"key":` anywhere
// in the text and reads the value after it. Nesting is not understood, so keep every file that uses
// them a single flat object. String values are escaped on write (jsonEscape), which also guarantees a
// stored value can never spoof a key: `"` inside a value becomes `\"`, so `"name":` never matches
// inside it.
#include <string>
#include <vector>
#include <fstream>
#include <iterator>
#include <cstring>

namespace jsonu {

// Whole file -> string ("" if absent/unreadable). Plain ifstream: on Android this reads the real
// filesystem (the writable data dir), NOT the APK asset manager.
inline std::string slurpFile(const std::string& path) {
    std::ifstream ifs(path, std::ios::in | std::ios::binary);
    if (!ifs) return {};
    return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
}

// Index of the first non-blank char after `"key":`, or npos when the key is absent.
inline size_t valueStart(const std::string& s, const char* keyWithColon) {
    size_t k = s.find(keyWithColon);
    if (k == std::string::npos) return std::string::npos;
    size_t i = k + std::strlen(keyWithColon);
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t')) ++i;
    return i;
}

inline bool readNum(const std::string& s, const char* keyWithColon, double& out) {
    size_t i = valueStart(s, keyWithColon);
    if (i == std::string::npos) return false;
    try {
        out = std::stod(s.substr(i));
        return true;
    } catch (...) {
        return false;
    }
}

// Accepts true/false and 1/0.
inline bool readBool(const std::string& s, const char* keyWithColon, bool& out) {
    size_t i = valueStart(s, keyWithColon);
    if (i == std::string::npos) return false;
    if (s.compare(i, 4, "true") == 0  || (i < s.size() && s[i] == '1')) { out = true;  return true; }
    if (s.compare(i, 5, "false") == 0 || (i < s.size() && s[i] == '0')) { out = false; return true; }
    return false;
}

// Parse a double-quoted string starting exactly at s[i]. Handles the escapes jsonEscape emits
// (\" and \\) plus the common \/ \n \t \r. `endOut` receives the index just past the closing quote.
inline bool parseQuoted(const std::string& s, size_t i, std::string& out, size_t* endOut = nullptr) {
    if (i >= s.size() || s[i] != '"') return false;
    ++i;
    out.clear();
    while (i < s.size()) {
        char ch = s[i];
        if (ch == '\\' && i + 1 < s.size()) {
            char n = s[i + 1];
            switch (n) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                default:  out += n;    break; // \" \\ \/ and anything else: the literal char
            }
            i += 2;
            continue;
        }
        if (ch == '"') { if (endOut) *endOut = i + 1; return true; }
        out += ch;
        ++i;
    }
    return false; // unterminated
}

inline bool readStr(const std::string& s, const char* keyWithColon, std::string& out) {
    size_t i = valueStart(s, keyWithColon);
    if (i == std::string::npos) return false;
    return parseQuoted(s, i, out);
}

// `"key":["a","b",...]` -> the unescaped items. Returns false if the key is absent or the array is
// malformed (non-string item, unterminated); `out` then holds whatever parsed before the error.
inline bool readStrArray(const std::string& s, const char* keyWithColon, std::vector<std::string>& out) {
    size_t i = valueStart(s, keyWithColon);
    out.clear();
    if (i == std::string::npos || i >= s.size() || s[i] != '[') return false;
    ++i;
    for (;;) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == ',' || s[i] == '\n' || s[i] == '\r')) ++i;
        if (i >= s.size()) return false;
        if (s[i] == ']') return true;
        std::string item;
        size_t end = 0;
        if (!parseQuoted(s, i, item, &end)) return false;
        out.push_back(item);
        i = end;
    }
}

// Escape a string for emission inside double quotes: `"` and `\` get a backslash; control chars
// become spaces (nothing we persist legitimately contains them).
inline std::string jsonEscape(const std::string& in) {
    std::string out;
    out.reserve(in.size() + 8);
    for (char ch : in) {
        if (ch == '"')       out += "\\\"";
        else if (ch == '\\') out += "\\\\";
        else if (static_cast<unsigned char>(ch) < 32) out += ' ';
        else out += ch;
    }
    return out;
}

} // namespace jsonu
