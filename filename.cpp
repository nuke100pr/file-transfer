#include "filename.h"

// Decode only to validate the wire encoding. Keep the original UTF-8 spelling.
static bool printableUtf8(const std::string& name) {
    for (size_t i = 0; i < name.size();) {
        unsigned char first = name[i++];
        if (first < 32 || first == 127) return false;
        if (first < 128) continue;
        if (first < 0xc2 || first > 0xf4) return false;
        int extra = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        unsigned value = first & (0x3f >> extra);
        for (int j = 0; j < extra; ++j) {
            if (i == name.size()) return false;
            unsigned char next = name[i++];
            if ((next & 0xc0) != 0x80) return false;
            value = (value << 6) | (next & 0x3f);
        }
        if (value < 160 || (extra == 2 && value < 0x800) || (extra == 3 && value < 0x10000) ||
            (value >= 0xd800 && value <= 0xdfff) || value > 0x10ffff) return false;
    }
    return true;
}

bool safeName(const std::string& name) {
    if (name.empty() || name.size() > maxName || name.back() == '.' || name.back() == ' ' ||
        name.find_first_of("<>:\"/\\|?*") != std::string::npos || !printableUtf8(name))
        return false;

    // Enforce the same portable subset even when both peers run Linux.
    std::string upper = name;
    for (char& c : upper)
        if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    if (upper == ".PARTIAL") return false;
    std::string stem = upper.substr(0, upper.find('.'));
    while (!stem.empty() && stem.back() == ' ') stem.pop_back();
    if (stem == "CON" || stem == "PRN" || stem == "AUX" || stem == "NUL" ||
        stem == "CONIN$" || stem == "CONOUT$") return false;
    if (stem.substr(0, 3) == "COM" || stem.substr(0, 3) == "LPT") {
        std::string digit = stem.substr(3);
        if ((digit.size() == 1 && digit[0] >= '0' && digit[0] <= '9') ||
            digit == "\xc2\xb9" || digit == "\xc2\xb2" || digit == "\xc2\xb3") return false;
    }
    return true;
}
