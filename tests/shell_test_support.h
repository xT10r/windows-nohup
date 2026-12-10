#pragma once
#include "process_test_support.h"
#include <algorithm>
#include <cstdlib>

inline std::string clean(std::string text) {
    if (text.size() >= 2 && static_cast<unsigned char>(text[0]) == 0xff &&
        static_cast<unsigned char>(text[1]) == 0xfe) {
        std::string ascii;
        for (size_t i = 2; i + 1 < text.size(); i += 2) ascii += text[i];
        text = ascii;
    }
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    return text;
}
static std::string encoded_command(const std::string &code) {
    const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string bytes, out;
    for (char c : code) { bytes += c; bytes += '\0'; }
    for (size_t i = 0; i < bytes.size(); i += 3) {
        unsigned n = static_cast<unsigned char>(bytes[i]) << 16;
        if (i + 1 < bytes.size()) n |= static_cast<unsigned char>(bytes[i + 1]) << 8;
        if (i + 2 < bytes.size()) n |= static_cast<unsigned char>(bytes[i + 2]);
        out += alphabet[(n >> 18) & 63]; out += alphabet[(n >> 12) & 63];
        out += i + 1 < bytes.size() ? alphabet[(n >> 6) & 63] : '=';
        out += i + 2 < bytes.size() ? alphabet[n & 63] : '=';
    }
    return out;
}
static std::string resolve_shell(const std::string &kind) {
    if (kind == "gitbash") {
        const char *programs = std::getenv("ProgramFiles");
        if (programs) {
            auto path = fs::path(programs) / "Git/bin/bash.exe";
            if (fs::exists(path)) return path.string();
        }
        return "";
    }
    if (kind == "powershell" || kind == "cmd") {
        char system[MAX_PATH]; check(GetSystemDirectoryA(system, MAX_PATH) != 0, "system directory");
        return (fs::path(system) / (kind == "cmd" ? "cmd.exe" : "WindowsPowerShell/v1.0/powershell.exe")).string();
    }
    char path[32768];
    DWORD n = SearchPathA(nullptr, "pwsh.exe", nullptr, sizeof(path), path, nullptr);
    return n && n < sizeof(path) ? path : "";
}
struct Shell {
    std::string kind, path;
    bool ps, bash, legacy;
    bool batch = true;
    explicit Shell(const std::string &name) : kind(name), path(resolve_shell(name)),
        ps(name != "cmd" && name != "gitbash"), bash(name == "gitbash"),
        legacy(name == "powershell" || name == "pwsh-legacy") {}
    std::string literal(const std::string &value) const {
        if (!ps && !bash) {
            if (!batch) return quote(value);
            std::string batchValue;
            for (char c : value) batchValue += c == '%' ? "%%" : std::string(1, c);
            return quote(batchValue);
        }
        std::string result = "'";
        for (char c : value) result += c == '\'' ? (ps ? "''" : "'\\''") : std::string(1, c);
        return result + "'";
    }
    std::string executable(const fs::path &p) const {
        auto pathText = p.string();
        if (bash) std::replace(pathText.begin(), pathText.end(), '\\', '/');
        return (ps ? "& " : "") + literal(pathText);
    }
    std::vector<std::string> arguments(const std::string &code, const fs::path &dir) const {
        if (ps) {
            std::string prefix;
            if (kind == "pwsh-legacy") prefix = "$PSNativeCommandArgumentPassing='Legacy';\n";
            if (kind == "pwsh-standard") prefix = "$PSNativeCommandArgumentPassing='Standard';\n";
            return {"-NoLogo", "-NoProfile", "-NonInteractive", "-EncodedCommand", encoded_command(prefix + code)};
        }
        if (bash) return {"--noprofile", "--norc", "-c", code};
        const auto script = dir / "scenario.cmd";
        std::ofstream(script) << "@echo off\n" << code << "\n";
        return {"/d", "/c", "scenario.cmd"};
    }
    std::string exit_status() const { return ps ? "\nexit $LASTEXITCODE" : bash ? "\nexit $?" : batch ? "\nexit /b %errorlevel%" : ""; }
};
static void await_file(const fs::path &file) {
    const auto deadline = GetTickCount64() + 4000;
    while (read(file).empty() && GetTickCount64() < deadline) Sleep(10);
    check(!read(file).empty(), ("missing marker " + file.string()).c_str());
}
