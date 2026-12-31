#pragma once
// config.txt, the player's wishes: a line each, "language=fr". Whatever else is in it stays as it was written
#include <string>

namespace config {

// the value after `key=` at the beginning of a line, up to a space, a # or its end; the last one if there are several. Empty: there is none
inline std::string get(const std::string &text, const std::string &key) {
    std::string found;
    for (size_t at = text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0; at < text.size();) { // as some editors begin a file
        const size_t end = std::min(text.find('\n', at), text.size());
        if (text.compare(at, key.size(), key) == 0 && at + key.size() < end && text[at + key.size()] == '=') {
            const size_t from = at + key.size() + 1;
            found = text.substr(from, std::min(text.find_first_of(" \t\r\n#", from), text.size()) - from);
        }
        at = end + 1;
    }
    return found;
}

inline std::string set(const std::string &text, const std::string &key, const std::string &value) {
    std::string out;
    bool done = false;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find('\n', at), text.size()), from = at == 0 && text.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : at;
        if (text.compare(from, key.size() + 1, key + '=') != 0) out += text.substr(at, end - at) + '\n';
        else if (!done) out += key + '=' + value + '\n', done = true;
        at = end + 1;
    }
    return done ? out : out + key + '=' + value + '\n';
}

} // namespace config
