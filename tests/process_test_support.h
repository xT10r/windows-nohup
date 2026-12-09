#pragma once
#define _CRT_SECURE_NO_WARNINGS
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs = std::filesystem;
static void check(bool ok, const char *what) {
    if (!ok) throw std::runtime_error(std::string(what) + " (Win32 " + std::to_string(GetLastError()) + ")");
}
struct Handle {
    HANDLE h = INVALID_HANDLE_VALUE;
    explicit Handle(HANDLE value = INVALID_HANDLE_VALUE) : h(value) {}
    ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Handle(const Handle &) = delete;
    Handle &operator=(const Handle &) = delete;
};
// Independent test-side encoder; application output is checked against original argv.
static std::string quote(const std::string &s) {
    std::string r = "\"";
    size_t slashes = 0;
    for (char c : s) {
        if (c == '\\') { ++slashes; continue; }
        r.append(c == '"' ? 2 * slashes + 1 : slashes, '\\');
        slashes = 0;
        r += c;
    }
    r.append(2 * slashes, '\\');
    return r + '"';
}
static std::string read(const fs::path &p) {
    std::ifstream f(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
struct Workspace {
    fs::path path;
    Workspace() {
        char tmp[MAX_PATH];
        check(GetTempPathA(MAX_PATH, tmp) != 0, "temp path");
        const auto prefix = std::string("winnohup-test-") + std::to_string(GetCurrentProcessId()) +
                            "-" + std::to_string(GetTickCount64()) + "-";
        for (unsigned attempt = 0; attempt < 128; ++attempt) {
            path = fs::path(tmp) / (prefix + std::to_string(attempt));
            if (CreateDirectoryA(path.string().c_str(), nullptr)) return;
            check(GetLastError() == ERROR_ALREADY_EXISTS, "create test directory");
        }
        throw std::runtime_error("cannot allocate unique test directory");
    }
    void cleanup() {
        // Job termination is asynchronous; image mappings can briefly outlive ActiveProcesses=0.
        const auto deadline = GetTickCount64() + 3000;
        for (;;) {
            std::error_code ec;
            fs::remove_all(path, ec);
            if (!ec) return;
            const bool pending = ec == std::errc::permission_denied ||
                ec.value() == ERROR_ACCESS_DENIED || ec.value() == ERROR_SHARING_VIOLATION ||
                ec.value() == ERROR_DIR_NOT_EMPTY;
            if (!pending || GetTickCount64() >= deadline) throw fs::filesystem_error("test cleanup", path, ec);
            Sleep(10);
        }
    }
    ~Workspace() { std::error_code ec; fs::remove_all(path, ec); }

};
struct Job : Handle {
    Job() : Handle(CreateJobObjectA(nullptr, nullptr)) { check(h != nullptr, "cleanup job"); }
    void stop() {
        check(TerminateJobObject(h, 0) != 0, "terminate owned process tree");
        const auto deadline = GetTickCount64() + 3000;
        for (;;) {
            JOBOBJECT_BASIC_ACCOUNTING_INFORMATION info{};
            check(QueryInformationJobObject(h, JobObjectBasicAccountingInformation,
                &info, sizeof(info), nullptr) != 0, "query cleanup job");
            if (!info.ActiveProcesses) return;
            check(GetTickCount64() < deadline, "process cleanup timeout");
            Sleep(10);
        }
    }
    ~Job() { try { stop(); } catch (const std::exception &e) { std::cerr << e.what() << '\n'; } }
};
struct Result { DWORD code; std::string out, err; };
static Result run(const std::string &exe, const std::vector<std::string> &args,
                  const fs::path &dir, HANDLE job, bool pipes = false, bool inputPipe = false, DWORD timeout = 5000, const std::string &rawTail = "", bool visibleWindow = false) {
    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    Handle input(CreateFileA((dir / "input").string().c_str(), GENERIC_READ,
        FILE_SHARE_READ, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    check(input.h != INVALID_HANDLE_VALUE, "input");
    Handle output(CreateFileA((dir / "stdout").string().c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    Handle error(CreateFileA((dir / "stderr").string().c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    check(output.h != INVALID_HANDLE_VALUE && error.h != INVALID_HANDLE_VALUE, "capture files");
    Handle pipeRead, pipeWrite;
    if (pipes) {
        check(CreatePipe(&pipeRead.h, &pipeWrite.h, &sa, 0) != 0, "capture pipe");
        check(SetHandleInformation(pipeRead.h, HANDLE_FLAG_INHERIT, 0) != 0, "pipe reader inheritance");
    }
    std::string command = quote(exe);
    if (!rawTail.empty()) command += " " + rawTail;
    else for (const auto &arg : args) command += " " + quote(arg);
    Handle stdinRead, stdinWrite;
    if (inputPipe) {
        check(CreatePipe(&stdinRead.h, &stdinWrite.h, &sa, 0) != 0, "stdin pipe");
        DWORD written = 0;
        check(WriteFile(stdinWrite.h, "pipe-input\n", 11, &written, nullptr) && written == 11, "feed stdin");
        CloseHandle(stdinWrite.h); stdinWrite.h = INVALID_HANDLE_VALUE;
    }
    STARTUPINFOA si{}; si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = static_cast<WORD>(visibleWindow ? SW_SHOWNORMAL : SW_HIDE);
    si.hStdInput = inputPipe ? stdinRead.h : input.h;
    si.hStdOutput = pipes ? pipeWrite.h : output.h;
    si.hStdError = pipes ? pipeWrite.h : error.h;
    PROCESS_INFORMATION pi{};
    check(CreateProcessA(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
        // CLI shells get a private hidden console. A terminal host explicitly
        // opens its GUI while its launcher receives no extra console window.
        CREATE_SUSPENDED | (visibleWindow ? CREATE_NO_WINDOW : CREATE_NEW_CONSOLE), nullptr, dir.string().c_str(), &si, &pi) != 0, "start wrapper");
    Handle process(pi.hProcess), thread(pi.hThread);
    if (!AssignProcessToJobObject(job, process.h)) {
        TerminateProcess(process.h, 1);
        throw std::runtime_error("assign test process to cleanup job");
    }
    check(ResumeThread(thread.h) != static_cast<DWORD>(-1), "resume");
    const auto waited = WaitForSingleObject(process.h, timeout);
    if (waited != WAIT_OBJECT_0) {
        std::cerr << "Timed out command: " << command << "\nstdout: " << read(dir / "stdout") << "\nstderr: " << read(dir / "stderr") << '\n';
    }
    check(waited == WAIT_OBJECT_0, "launcher timeout");
    DWORD code = 0;
    check(GetExitCodeProcess(process.h, &code) != 0, "exit code");
    std::string captured;
    if (pipes) {
        CloseHandle(pipeWrite.h); pipeWrite.h = INVALID_HANDLE_VALUE;
        ULONGLONG deadline = GetTickCount64() + 2000;
        for (;;) {
            DWORD available = 0;
            if (!PeekNamedPipe(pipeRead.h, nullptr, 0, nullptr, &available, nullptr)) {
                check(GetLastError() == ERROR_BROKEN_PIPE, "pipe read error");
                break;
            }
            if (available) {
                char buf[1024]; DWORD got = 0;
                check(ReadFile(pipeRead.h, buf, sizeof(buf), &got, nullptr) != 0, "read pipe");
                captured.append(buf, got);
            } else {
                check(GetTickCount64() < deadline, "detached child retained capture pipe");
                Sleep(10);
            }
        }
    }
    return {code, pipes ? captured : read(dir / "stdout"), read(dir / "stderr")};
}
