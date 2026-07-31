#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <string>
#include <cctype>

/* Small string helpers shared by the Win32-facing modules. */
namespace winstr {

/* Converts a wide string to a narrow UTF-8 std::string. */
inline std::string narrow(const wchar_t* w)
{
    if (!w) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    if (len <= 1) return {};
    std::string s(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], len, nullptr, nullptr);
    return s;
}

/* Converts a narrow UTF-8 std::string to a wide std::wstring. */
inline std::wstring widen(const std::string& s)
{
    if (s.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (len <= 1) return {};
    std::wstring w(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], len);
    return w;
}

/* Human-readable text for a Win32 error code, for failure reporting ("Access
 * is denied."). Falls back to the bare number when the code has no message. */
inline std::string errorText(unsigned long code)
{
    wchar_t* buf = nullptr;
    DWORD    len = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER |
                                  FORMAT_MESSAGE_FROM_SYSTEM |
                                  FORMAT_MESSAGE_IGNORE_INSERTS,
                                  nullptr, code, 0, (wchar_t*)&buf, 0, nullptr);
    if (!len || !buf) {
        if (buf) LocalFree(buf);
        return "error " + std::to_string(code);
    }

    std::string s = narrow(buf);
    LocalFree(buf);

    /* FormatMessage appends CR/LF and often a trailing space. */
    while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' '))
        s.pop_back();
    return s.empty() ? "error " + std::to_string(code) : s;
}

/* Returns an ASCII lower-case copy for case-insensitive matching. */
inline std::string toLower(std::string s)
{
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

} /* namespace winstr */
