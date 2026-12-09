#include "shell_test_support.h"

struct TestWindow {
    std::string title;
    HWND window = nullptr;
    explicit TestWindow(std::string value) : title(std::move(value)) {}
    static BOOL CALLBACK find(HWND window, LPARAM context) {
        auto *self = reinterpret_cast<TestWindow *>(context);
        char text[1024];
        GetWindowTextA(window, text, sizeof(text));
        if (std::string(text).find(self->title) != std::string::npos) self->window = window;
        return TRUE;
    }
    bool locate() { window = nullptr; EnumWindows(find, reinterpret_cast<LPARAM>(this)); return window != nullptr; }
    void close() {
        if (!locate()) return;
        check(PostMessageA(window, WM_CLOSE, 0, 0) != 0, "close owned Terminal window");
        const auto deadline = GetTickCount64() + 8000;
        while (IsWindow(window) && GetTickCount64() < deadline) Sleep(25);
        check(!IsWindow(window), "Terminal window did not close");
    }
    ~TestWindow() { if (locate()) PostMessageA(window, WM_CLOSE, 0, 0); }
};
struct OwnedChild : Handle {
    explicit OwnedChild(DWORD pid, const fs::path &expectedImage) :
        Handle(OpenProcess(SYNCHRONIZE | PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        check(h != nullptr, "open owned fixture");
        char image[32768]; DWORD size = sizeof(image);
        check(QueryFullProcessImageNameA(h, 0, image, &size) != 0 &&
            _stricmp(image, expectedImage.string().c_str()) == 0, "fixture identity mismatch");
    }
    ~OwnedChild() {
        if (h && h != INVALID_HANDLE_VALUE && WaitForSingleObject(h, 0) == WAIT_TIMEOUT) {
            TerminateProcess(h, 91); WaitForSingleObject(h, 4000);
        }
    }
};
int main(int argc, char **argv) {
    try {
        check(argc == 5, "arguments: winnohup shell scenario fixture");
        Shell shell(argv[2]);
        char terminal[32768];
        if (!SearchPathA(nullptr, "wt.exe", nullptr, sizeof(terminal), terminal, nullptr) || shell.path.empty()) {
            std::cout << "SKIP Windows Terminal or shell unavailable\n"; return 77;
        }
        Workspace workspace; Job launcherJob;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check(SetInformationJobObject(launcherJob.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) != 0, "launcher cleanup job");
        const auto child = workspace.path / "terminal child.exe";
        const auto application = workspace.path / "winnohup with spaces.exe";
        fs::copy_file(fs::absolute(argv[1]), application);
        fs::copy_file(fs::absolute(argv[4]), child);
        std::ofstream(workspace.path / "input") << "";
        const std::string scenario = argv[3];
        const bool detached = scenario.rfind("detached", 0) == 0;
        const bool nativeConsoleOutput = scenario.find("default") != std::string::npos;
        const std::string title = "winnohup-wt-test-" + std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64());
        TestWindow window(title);
        std::string code = shell.executable(application) + (detached ? " --detach --pidfile child.pid " : " ") +
            (nativeConsoleOutput ? "" : "--output child.log ") +
            shell.literal(shell.bash ? child.generic_string() : child.string()) + " --fixture lifetime-console";
        if (detached) code += shell.ps ? "\nStart-Sleep -Seconds 30" : shell.bash ? "\nread -r unused" : "\nset /p unused=wait";
        auto shellArgs = shell.arguments(code, workspace.path);
        std::vector<std::string> args{"--window", "new", "new-tab", "--title", title,
            "--suppressApplicationTitle", "--startingDirectory", workspace.path.string(), shell.path};
        args.insert(args.end(), shellArgs.begin(), shellArgs.end());
        const auto launch = run(terminal, args, workspace.path, launcherJob.h, false, false, 5000, "", true);
        check(launch.code == 0, "Windows Terminal launcher failed");
        const auto deadline = GetTickCount64() + 8000;
        while ((!window.locate() || !IsWindowVisible(window.window) || read(workspace.path / "ready").empty()) && GetTickCount64() < deadline) Sleep(25);
        check(window.locate() && IsWindowVisible(window.window), "visible test Terminal window not found");
        check(!read(workspace.path / "ready").empty(), "fixture did not start in Terminal");
        const DWORD pid = static_cast<DWORD>(std::stoul(read(workspace.path / "ready")));
        OwnedChild process(pid, child);
        check(WaitForSingleObject(process.h, 0) == WAIT_TIMEOUT, "fixture not alive before close");
        if (detached) {
            await_file(workspace.path / "child.pid");
            check(static_cast<DWORD>(std::stoul(read(workspace.path / "child.pid"))) == pid, "Terminal PID mismatch");
        }
        window.close();
        check(WaitForSingleObject(process.h, 300) == WAIT_TIMEOUT, "child terminated with Terminal window");
        std::ofstream(workspace.path / "release-child") << "go";
        check(WaitForSingleObject(process.h, 4000) == WAIT_OBJECT_0, "fixture did not finish after Terminal close");
        const auto text = clean(read(workspace.path / (nativeConsoleOutput ? "nohup.out" : "child.log")));
        check(text.find("stdout-marker") != std::string::npos && text.find("stderr-marker") != std::string::npos &&
            text.find("after-shell-exit") != std::string::npos, "Terminal output missing after window close");
        check(read(workspace.path / "finished") == "done", "Terminal fixture completion missing");
        launcherJob.stop();
        // The fixture handle is closed before workspace removal by the owning scope.
        CloseHandle(process.h); process.h = INVALID_HANDLE_VALUE;
        workspace.cleanup();
        std::cout << "PASS wt/" << shell.kind << '/' << scenario << ": survived window close, output preserved\n";
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
