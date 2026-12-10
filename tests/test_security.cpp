#include "process_test_support.h"
#include <winioctl.h>
#include <cwchar>
#include <algorithm>
#include <cstdlib>

// Mount-point junctions do not need the symbolic-link privilege. All targets
// are inside this test's private workspace and are removed before cleanup.
static void junction(const fs::path &link, const fs::path &target) {
    check(CreateDirectoryW(link.c_str(), nullptr) != 0, "junction directory");
    Handle directory(CreateFileW(link.c_str(), GENERIC_WRITE, 0, nullptr,
        OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    check(directory.h != INVALID_HANDLE_VALUE, "junction handle");
    const std::wstring substitute = L"\\??\\" + target.wstring();
    const std::wstring display = target.wstring();
    struct MountPoint {
        DWORD tag;
        WORD size, reserved, substituteOffset, substituteLength, printOffset, printLength;
        wchar_t names[32768];
    } data{};
    data.tag = IO_REPARSE_TAG_MOUNT_POINT;
    data.substituteLength = static_cast<WORD>(substitute.size() * sizeof(wchar_t));
    data.printOffset = static_cast<WORD>(data.substituteLength + sizeof(wchar_t));
    data.printLength = static_cast<WORD>(display.size() * sizeof(wchar_t));
    std::copy(substitute.begin(), substitute.end(), data.names);
    std::copy(display.begin(), display.end(), data.names + substitute.size() + 1);
    data.size = static_cast<WORD>(8 + data.printOffset + data.printLength + sizeof(wchar_t));
    DWORD returned = 0;
    check(DeviceIoControl(directory.h, FSCTL_SET_REPARSE_POINT, &data,
        static_cast<DWORD>(data.size + 8), nullptr, 0, &returned, nullptr) != 0, "set junction");
}

static void enable_symlink_privilege() {
    Handle token;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token.h)) return;
    TOKEN_PRIVILEGES privileges{};
    privileges.PrivilegeCount = 1;
    if (!LookupPrivilegeValueW(nullptr, L"SeCreateSymbolicLinkPrivilege", &privileges.Privileges[0].Luid)) return;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    // Enables only a privilege already present in this test process's token.
    // Does not elevate, grant rights or change machine policy.
    AdjustTokenPrivileges(token.h, FALSE, &privileges, 0, nullptr, nullptr);
}

int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--fixture") {
        std::ofstream("child.started") << "started";
        std::cout << "output-marker\n";
        return 0;
    }
    try {
        check(argc == 3, "arguments: executable security-case");
        Workspace workspace;
        Job job;
        fs::create_directory(workspace.path / "home");
        check(SetEnvironmentVariableA("HOME", (workspace.path / "home").string().c_str()) != 0, "private HOME");
        check(SetEnvironmentVariableA("USERPROFILE", (workspace.path / "home").string().c_str()) != 0, "private USERPROFILE");
        std::ofstream(workspace.path / "input") << "input";
        char self[32768];
        check(GetModuleFileNameA(nullptr, self, sizeof(self)) != 0, "fixture path");
        const std::string exe = fs::absolute(argv[1]).string(), name = argv[2];
        if (name == "fallback-home-truncated" || name == "fallback-userprofile-truncated") {
            // Block cwd/nohup.out so the environment fallback is actually used.
            fs::create_directory(workspace.path / "nohup.out");
            const auto prefix = (workspace.path / "home").string() + "\\";
            check(prefix.size() < MAX_PATH - 1, "fallback fixture prefix");
            const std::string truncated = prefix + std::string(MAX_PATH - 1 - prefix.size(), 'x');
            const std::string home = truncated + "suffix";
            if (name == "fallback-home-truncated")
                check(SetEnvironmentVariableA("HOME", home.c_str()) != 0, "long HOME");
            else {
                check(SetEnvironmentVariableA("HOME", nullptr) != 0, "unset HOME");
                check(SetEnvironmentVariableA("USERPROFILE", home.c_str()) != 0, "long USERPROFILE");
            }
            const auto result = run(exe, {"--force-nohup-out", self, "--fixture"}, workspace.path, job.h);
            check(!fs::exists(truncated), "created a file at the truncated fallback path");
            check(result.code == 125, "reject nonexistent long fallback directory");
            check(!fs::exists(workspace.path / "child.started"), "child started after fallback failure");
            job.stop();
            workspace.cleanup();
            return 0;
        }
        const bool pid = name.rfind("pid-", 0) == 0;
        const auto target = workspace.path / "sentinel";
        const std::string original = "must not change\n";
        std::ofstream(target, std::ios::binary) << original;
        fs::path destination = workspace.path / "destination";
        fs::path link;
        DWORD expected = 125;
        if (name == "pid-existing" || name == "output-append") destination = target;
        else if (name == "pid-hardlink" || name == "output-hardlink") {
            check(CreateHardLinkW(destination.c_str(), target.c_str(), nullptr) != 0, "hard link");
        } else if (name == "pid-symlink" || name == "output-symlink") {
            enable_symlink_privilege();
            if (!CreateSymbolicLinkW(destination.c_str(), target.c_str(), 2) &&
                !CreateSymbolicLinkW(destination.c_str(), target.c_str(), 0)) {
                if (GetLastError() == ERROR_PRIVILEGE_NOT_HELD && !std::getenv("WINNOHUP_REQUIRE_SYMLINK_TESTS")) {
                    std::cerr << "SKIP: symbolic-link privilege unavailable; junction cases remain mandatory\n";
                    return 77;
                }
                check(false, "symbolic link");
            }
            link = destination;
        } else if (name == "pid-junction" || name == "output-junction") {
            fs::create_directory(workspace.path / "real");
            std::ofstream(workspace.path / "real/sentinel", std::ios::binary) << original;
            link = workspace.path / "junction";
            junction(link, workspace.path / "real");
            destination = link / (pid ? "new.pid" : "sentinel");
        } else if (name == "output-readonly") {
            destination = target;
            check(SetFileAttributesW(target.c_str(), FILE_ATTRIBUTE_READONLY) != 0, "readonly target");
        } else if (name == "output-stream") destination = fs::path(target.string() + ":alternate");
        else if (name == "output-device") destination = "NUL";
        else if (name == "output-unc") destination = "//invalid.example.invalid/share/log";
        else if (name == "pid-new") expected = 0;
        else if (name == "pid-bad-image") expected = 126;
        else check(false, "unknown security case");
        if (name == "output-append") expected = 0;
        std::vector<std::string> args;
        if (pid) args = {"--detach", "--pidfile", destination.string(), self, "--fixture"};
        else args = {"--output", destination.string(), self, "--fixture"};
        if (name == "pid-bad-image") {
            const auto bad = workspace.path / "invalid.exe";
            std::ofstream(bad) << "not an executable";
            args[3] = bad.string();
        }
        const auto result = run(exe, args, workspace.path, job.h);
        const auto observed = read(target);
        const auto redirected = read(workspace.path / "real/sentinel");
        if (!link.empty()) {
            if (name.find("junction") != std::string::npos) check(RemoveDirectoryW(link.c_str()) != 0, "remove junction");
            else check(DeleteFileW(link.c_str()) != 0, "remove symbolic link");
        }
        if (name == "output-readonly") SetFileAttributesW(target.c_str(), FILE_ATTRIBUTE_NORMAL);
        check(result.code == expected, "security case exit code");
        check(observed == (name == "output-append" ? original + "output-marker\r\n" : original), "sentinel changed");
        if (name.find("junction") != std::string::npos) {
            check(redirected == original, "junction target changed");
            if (pid) check(!fs::exists(workspace.path / "real/new.pid"), "created PID through junction");
        }
        if (expected != 0) check(!fs::exists(workspace.path / "child.started"), "child started despite rejected destination");
        if (name == "pid-bad-image") check(!fs::exists(destination), "incomplete PID file retained");
        if (name == "pid-new") {
            const auto text = read(destination);
            check(!text.empty() && text.find_first_not_of("0123456789\n") == std::string::npos, "PID contents");
        }
        job.stop();
        workspace.cleanup();
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
