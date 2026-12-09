#include "process_test_support.h"
static int fixture(int argc, char **argv) {
    const std::string mode = argc > 2 ? argv[2] : "";
    if (mode == "sleep") { Sleep(10000); return 0; }
    if (mode == "exit") return 513;
    if (mode == "stdin") { std::cout << std::cin.rdbuf(); return 0; }
    if (mode == "handle") {
        auto value = static_cast<uintptr_t>(std::stoull(argv[3]));
        SetEvent(reinterpret_cast<HANDLE>(value));
        std::ofstream("handle-done") << "done";
        return 0;
    }
    if (mode == "args") {
        for (int i = 3; i < argc; ++i) std::cout << std::string(argv[i]).size() << ':' << argv[i] << '\n';
    } else { std::cout << "stdout-marker\n"; std::cerr << "stderr-marker\n"; }
    return 0;
}
int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--fixture") return fixture(argc, argv);
    try {
        check(argc == 3, "arguments: winnohup test-case");
        Workspace workspace;
        Job job;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check(SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) != 0, "job limits");
        std::ofstream(workspace.path / "input", std::ios::binary) << "input-marker\n";
        char self[32768]; check(GetModuleFileNameA(nullptr, self, sizeof(self)) != 0, "self path");
        auto child = workspace.path / "child fixture.exe";
        fs::copy_file(self, child);
        std::string exe = fs::absolute(argv[1]).string(), name = argv[2];
        std::vector<std::string> args;
        DWORD expected = 0;
        bool pipes = false;
        std::vector<std::string> values{"plain", "two words", "", "embedded\"quote", "space slash\\", "\\\\\"", "&|<>^%"};
        Handle sentinel;
        if (name == "help") args = {"--help"};
        else if (name == "version") args = {"--version"};
        else if (name == "missing") expected = 125;
        else if (name == "unknown") { args = {"--unknown"}; expected = 125; }
        else if (name == "missing-output") { args = {"--output"}; expected = 125; }
        else if (name == "missing-detach-command") { args = {"--detach"}; expected = 125; }
        else if (name == "output-conflict") { args = {"--output", "custom.log", "--force-nohup-out", child.string()}; expected = 125; }
        else if (name == "output-error") { args = {"--output", "missing/custom.log", child.string()}; expected = 125; }
        else if (name == "missing-pidfile") { args = {"--detach", "--pidfile"}; expected = 125; }
        else if (name == "pid-requires-detach") { args = {"--pid-stdout", child.string()}; expected = 125; }
        else if (name == "not-found") { args = {"nonexistent-winnohup-test-command"}; expected = 127; }
        else if (name == "recursion" || name == "recursion-no-ext") {
            args = {name == "recursion" ? exe : fs::path(exe).replace_extension().string()}; expected = 125;
        }
        else if (name == "bad-image") {
            auto bad = workspace.path / "invalid.exe"; std::ofstream(bad) << "not an executable";
            args = {bad.string()}; expected = 126;
        } else if (name == "shell") { args = {"cmd.exe", "/c", "exit 37"}; expected = 37; }
        else {
            args = {child.string(), "--fixture", "io"};
            if (name == "args") { args.back() = "args"; args.insert(args.end(), values.begin(), values.end()); }
            else if (name == "exit-code") { args.back() = "exit"; expected = 513; }
            else if (name == "stdin" || name == "stdin-pipe") args.back() = "stdin";
            else if (name == "pipe") pipes = true;
            else if (name == "handles" || name == "detached-handles") {
                SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
                sentinel.h = CreateEventA(&sa, TRUE, FALSE, nullptr);
                check(sentinel.h != nullptr, "sentinel");
                args.back() = "handle";
                args.push_back(std::to_string(reinterpret_cast<uintptr_t>(sentinel.h)));
                if (name == "detached-handles") args.insert(args.begin(), "--detach");
            } else if (name == "output" || name == "output-append") {
                args.insert(args.begin(), "custom.log"); args.insert(args.begin(), "--output");
            }
            else if (name.rfind("fallback-", 0) == 0) args.insert(args.begin(), "--force-nohup-out");
            else if (name == "force" || name == "append") args.insert(args.begin(), "--force-nohup-out");
            else if (name.rfind("detached", 0) == 0 || name == "bad-pidfile") {
                args.back() = "sleep";
                args.insert(args.begin(), "--detach");
                if (name == "detached-priority") {
                    args.insert(args.begin(), {"--pid-stderr", "--pid-stdout", "--pidfile", "child.pid"});
                }
                else if (name == "detached-stderr") args.insert(args.begin(), "--pid-stderr");
                else if (name == "detached-pidfile" || name == "bad-pidfile") {
                    args.insert(args.begin(), name == "bad-pidfile" ? "missing/pid" : "child.pid");
                    args.insert(args.begin(), "--pidfile");
                } else if (name == "detached-force" || name == "detached-file") {
                    args.back() = "io";
                    if (name == "detached-force") args.insert(args.begin(), "--force-nohup-out");
                } else if (name != "detached-no-pid") args.insert(args.begin(), "--pid-stdout");
                pipes = name != "bad-pidfile" && name != "detached-force" && name != "detached-file";
                if (name == "bad-pidfile") expected = 125;
            }
        }
        if (name.rfind("fallback-", 0) == 0) {
            fs::create_directory(workspace.path / "nohup.out");
            fs::create_directory(workspace.path / "home");
            if (name == "fallback-home") check(SetEnvironmentVariableA("HOME", (workspace.path / "home").string().c_str()) != 0, "test HOME");
            else {
                check(SetEnvironmentVariableA("HOME", nullptr) != 0, "clear test HOME");
                check(SetEnvironmentVariableA("USERPROFILE", (workspace.path / "home").string().c_str()) != 0, "test USERPROFILE");
            }
        }
        if (name == "output-append") std::ofstream(workspace.path / "custom.log") << "previous\n";
        if (name == "append") std::ofstream(workspace.path / "nohup.out") << "previous\n";
        Result result = run(exe, args, workspace.path, job.h, pipes, name == "stdin-pipe");
        std::cerr << "exit=" << result.code << " stdout=" << result.out << " stderr=" << result.err << '\n';
        check(result.code == expected, "unexpected exit code");
        if (name == "detached-handles") {
            auto deadline = GetTickCount64() + 3000;
            while (read(workspace.path / "handle-done") != "done" && GetTickCount64() < deadline) Sleep(10);
            check(read(workspace.path / "handle-done") == "done", "detached handle test did not finish");
        }
        if (name == "handles" || name == "detached-handles") check(WaitForSingleObject(sentinel.h, 0) == WAIT_TIMEOUT, "unrelated event inherited");
        if (name == "help") check(result.out.find("Usage:") != std::string::npos, "help");
        if (name == "version") check(result.out.find("(Windows)") != std::string::npos, "version");
        if (name == "args") {
            std::string expectedText;
            for (const auto &v : values) expectedText += std::to_string(v.size()) + ":" + v + "\r\n";
            check(result.out == expectedText, "argv round trip");
        }
        if (name == "redirect") {
            check(result.out == "stdout-marker\r\n" && result.err == "stderr-marker\r\n", "file redirection");
            check(!fs::exists(workspace.path / "nohup.out"), "unexpected nohup.out");
        }
        if (name == "pipe") check(result.out.find("stdout-marker") != std::string::npos && result.out.find("stderr-marker") != std::string::npos, "foreground pipe output");
        if (name == "stdin-pipe") check(result.out == "pipe-input\r\n", "stdin pipe forwarding");
        if (name == "detached-no-pid") check(result.out.empty(), "unexpected PID output");
        if (name == "stdin") check(result.out == "input-marker\r\n", "stdin forwarding");
        if (name == "output" || name == "output-append" || name.rfind("fallback-", 0) == 0) {
            const auto file = name.rfind("fallback-", 0) == 0 ? workspace.path / "home/nohup.out" : workspace.path / "custom.log";
            auto text = read(file);
            check(text.find("stdout-marker") != std::string::npos && text.find("stderr-marker") != std::string::npos, "native output file");
            check(result.out.empty() && result.err.empty(), "native output routing");
            if (name == "output-append") check(text.rfind("previous", 0) == 0, "native output append");
        }
        if (name == "force" || name == "append") {
            auto text = read(workspace.path / "nohup.out");
            check(text.find("stdout-marker") != std::string::npos && text.find("stderr-marker") != std::string::npos, "forced output");
            check(result.out.empty() && result.err.empty(), "force overrides redirection");
            if (name == "append") check(text.rfind("previous", 0) == 0, "append preservation");
        }
        if (name == "detached" || name == "detached-stderr" || name == "detached-pidfile" || name == "detached-priority") {
            auto text = (name == "detached-pidfile" || name == "detached-priority") ? read(workspace.path / "child.pid") : result.out;
            size_t end = 0; DWORD pid = static_cast<DWORD>(std::stoul(text, &end));
            check(pid != 0 && text.find_first_not_of("\r\n", end) == std::string::npos, "numeric PID");
            Handle process(OpenProcess(SYNCHRONIZE, FALSE, pid));
            check(process.h != nullptr && WaitForSingleObject(process.h, 0) == WAIT_TIMEOUT, "detached child alive");
        }
        if (name == "detached-force" || name == "detached-file") {
            const auto target = workspace.path / (name == "detached-force" ? "nohup.out" : "stdout");
            const auto deadline = GetTickCount64() + 3000;
            while (read(target).find("stdout-marker") == std::string::npos && GetTickCount64() < deadline) Sleep(10);
            check(read(target).find("stdout-marker") != std::string::npos, "detached file output");
        }
        job.stop();
        workspace.cleanup();
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
