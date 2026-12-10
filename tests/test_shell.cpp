#include "shell_test_support.h"
static int fixture(int argc, char **argv) {
    const std::string mode = argc > 2 ? argv[2] : "";
    if (mode == "exit") return 513;
    if (mode == "stdin") { std::cout << std::cin.rdbuf(); return 0; }
    if (mode == "args") {
        for (int i = 3; i < argc; ++i) std::cout << std::string(argv[i]).size() << ':' << argv[i] << '\n';
        return 0;
    }
    std::cout << "stdout-marker\n" << std::flush;
    std::cerr << "stderr-marker\n" << std::flush;
    if (mode == "lifetime-console") {
        char byte; DWORD count = 0;
        if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), &byte, 1, &count, nullptr) || count != 0) return 92;
    }
    if (mode == "lifetime" || mode == "lifetime-console") {
        std::ofstream("output-kind") << GetFileType(GetStdHandle(STD_OUTPUT_HANDLE));
        std::ofstream("ready") << GetCurrentProcessId();
        auto deadline = GetTickCount64() + 15000;
        while (!fs::exists("release-child") && GetTickCount64() < deadline) Sleep(10);
        if (!fs::exists("release-child")) return 90;
        std::cout << "after-shell-exit\n" << std::flush;
        std::ofstream("finished") << "done";
    }
    return 0;
}
int main(int argc, char **argv) {
    if (argc > 1 && std::string(argv[1]) == "--fixture") return fixture(argc, argv);
    try {
        check(argc == 4, "arguments: winnohup shell scenario");
        Shell shell(argv[2]);
        shell.batch = false;
        if (shell.path.empty() || !fs::exists(shell.path)) {
            std::cout << "SKIP unavailable shell: " << argv[2] << '\n'; return 77;
        }
        Workspace workspace; Job job;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        check(SetInformationJobObject(job.h, JobObjectExtendedLimitInformation, &limits, sizeof(limits)) != 0, "job limits");
        std::ofstream(workspace.path / "input") << "input-marker\n";
        char self[32768]; check(GetModuleFileNameA(nullptr, self, sizeof(self)) != 0, "self");
        const std::string name = argv[3];
        auto child = workspace.path / "child fixture.exe";
        const auto application = fs::absolute(argv[1]);
        // Exercise the exact supplied binary. Nested shell cases need no fixture copy.
        if (name.rfind("child-", 0) != 0) fs::copy_file(self, child);
        const std::string app = shell.executable(application);
        const std::string invoke = app + " " + shell.literal(shell.bash ? child.generic_string() : child.string()) + " --fixture ";
        std::string code; DWORD expected = 0;
        bool detached = name.rfind("detached", 0) == 0;
        std::vector<std::string> values{"two words", "", "embedded\"quote", "space slash\\", "&|<>^%"};
        if (name == "help" || name == "version") code = app + " --" + name;
        else if (name == "missing") { code = app; expected = 125; }
        else if (name == "not-found") { code = app + " nonexistent-winnohup-command"; expected = 127; }
        else if (name == "recursion") { code = app + " " + shell.literal(application.string()); expected = 125; }
        else if (name == "exit-code") { code = invoke + "exit"; expected = shell.bash ? 1 : 513; }
        else if (name.rfind("child-", 0) == 0) {
            Shell targetShell(name.substr(6));
            if (targetShell.path.empty()) { std::cout << "SKIP target shell unavailable\n"; return 77; }
            std::vector<std::string> targetArgs;
            if (targetShell.ps) targetArgs = {"-NoProfile", "-NonInteractive", "-EncodedCommand",
                encoded_command("[Console]::WriteLine('child-shell-output'); [Console]::Error.WriteLine('child-shell-error'); exit 37")};
            else if (targetShell.bash) targetArgs = {"--noprofile", "--norc", "-c", "echo child-shell-output; echo child-shell-error >&2; exit 37"};
            else targetArgs = {"/d", "/c", "echo child-shell-output & echo child-shell-error 1>&2 & exit /b 37"};
            code = app + " " + shell.literal(targetShell.path);
            for (const auto &arg : targetArgs) code += " " + shell.literal(arg);
            if (shell.bash && name == "child-cmd") code = "MSYS_NO_PATHCONV=1 " + code;
            expected = 37;
        }
        else if (name == "args" || name == "args-exact" || name == "args-meta") {
            if (name == "args") values = {"two words", "plain"};
            if (name == "args-exact" && (shell.legacy || shell.kind == "cmd")) values.pop_back();
            if (name == "args-meta") values = {"&|<>^%"};
            if ((name == "args-exact" || name == "args-meta") && shell.legacy) {
                code = app + " --% " + quote(child.string()) + " --fixture args";
                for (const auto &v : values) code += " " + quote(v);
            } else {
                code = invoke + "args";
                for (const auto &v : values) code += " " + shell.literal(v);
            }
        } else if (name == "stdin") code = (shell.ps ? "'pipe-input'" : "echo pipe-input") + std::string(" | ") + invoke + "stdin";
        else if (detached) {
            const auto target = shell.literal(shell.bash ? child.generic_string() : child.string()) + " --fixture lifetime";
            if (name == "detached-stdout") {
                auto command = app + " --detach --pid-stdout " + target;
                if (shell.ps) code = "$childPid = " + command + "; $childPid";
                else if (shell.bash) code = "childPid=$(" + command + "); printf '%s\\n' \"$childPid\"";
                else code = command + " | more";
            } else if (name == "detached-stderr") {
                auto command = app + " --detach --pid-stderr " + target;
                code = shell.ps ? "$pidText = " + command + " 2>&1; $pidText | ForEach-Object { $_.ToString() }" : command + " 2> child.pid";
            }
            else if (name == "detached-no-pid") code = app + " --detach " + target;
            else if (name == "detached-force") code = app + " --detach --force-nohup-out --pidfile child.pid " + target;
            else if (name == "detached-file") code = app + " --detach --output child.out --pidfile child.pid " + target;
            else code = app + " --detach --pidfile child.pid " + target + (name == "detached-redirection" ? " > child.out 2> child.err" : "");
        } else {
            code = invoke + "io";
            if (name == "redirect") code += " > child.out 2> child.err";
            if (name == "merged") code += " > merged.out 2>&1";
            if (name == "pipe") code += shell.ps ? " | Out-String" : shell.bash ? " | cat" : " | more";
            if (name == "force" || name == "append") code = app + " --force-nohup-out " + shell.literal(child.string()) + " --fixture io > external.out 2> external.err";
        }
        code += shell.exit_status();
        if (name == "append") std::ofstream(workspace.path / "nohup.out") << "previous\n";
        std::vector<std::string> shellArgs;
        std::string rawTail;
        if (shell.kind == "cmd") {
            // cmd.exe parses a command string rather than CRT argv. /c returns
            // the command's exit code; appending a second command would change
            // how cmd interprets quote-heavy native arguments.
            rawTail = "/d /s /c \"" + code + "\"";
        } else shellArgs = shell.arguments(code, workspace.path);
        const auto result = run(shell.path, shellArgs, workspace.path, job.h, false, false, 10000, rawTail);
        std::cerr << shell.kind << '/' << name << " exit=" << result.code << " stdout=" << clean(result.out) << " stderr=" << clean(result.err) << '\n';
        if (result.code != expected) std::cerr << "shell code:\n" << code << '\n';
        check(result.code == expected, "shell exit status");
        if (name.rfind("child-", 0) == 0) {
            check(clean(result.out).find("child-shell-output") != std::string::npos, "nested shell stdout");
            check(clean(result.err).find("child-shell-error") != std::string::npos, "nested shell stderr");
        }
        if (name == "help") check(result.out.find("Usage:") != std::string::npos, "help output");
        if (name == "version") check(result.out.find("(Windows)") != std::string::npos, "version output");
        if (name == "args" || name == "args-exact" || name == "args-meta") {
            std::string text;
            for (const auto &v : values) text += std::to_string(v.size()) + ":" + v + "\n";
            check(clean(result.out) == text, "shell argv round trip");
        }
        if (name == "stdin") check(clean(result.out).find("pipe-input") != std::string::npos, "shell stdin pipe");
        if (name == "redirect") {
            check(clean(read(workspace.path / "child.out")).find("stdout-marker") != std::string::npos, "stdout redirect");
            check(clean(read(workspace.path / "child.err")).find("stderr-marker") != std::string::npos, "stderr redirect");
            check(!fs::exists(workspace.path / "nohup.out"), "unexpected nohup.out");
        }
        if (name == "merged") {
            auto text = clean(read(workspace.path / "merged.out"));
            check(text.find("stdout-marker") != std::string::npos && text.find("stderr-marker") != std::string::npos, "merged redirection");
        }
        if (name == "pipe") check(clean(result.out).find("stdout-marker") != std::string::npos, "foreground shell pipe");
        if (name == "force" || name == "append") {
            auto text = read(workspace.path / "nohup.out");
            check(text.find("stdout-marker") != std::string::npos && text.find("stderr-marker") != std::string::npos, "forced output");
            check(clean(read(workspace.path / "external.out")).empty(), "force must override shell output");
            if (name == "append") check(text.rfind("previous", 0) == 0, "append previous data");
        }
        if (detached) {
            await_file(workspace.path / "ready");
            DWORD pid = static_cast<DWORD>(std::stoul(read(workspace.path / "ready")));
            Handle process(OpenProcess(SYNCHRONIZE, FALSE, pid));
            check(process.h && WaitForSingleObject(process.h, 0) == WAIT_TIMEOUT, "child did not survive shell exit");
            if (name != "detached-no-pid") {
                const auto text = (name == "detached-stdout" || (name == "detached-stderr" && shell.ps)) ? clean(result.out) : clean(read(workspace.path / "child.pid"));
                check(static_cast<DWORD>(std::stoul(text)) == pid, "reported PID mismatch");
            }
            std::ofstream(workspace.path / "release-child") << "go";
            check(WaitForSingleObject(process.h, 4000) == WAIT_OBJECT_0, "child finish timeout");
            check(read(workspace.path / "finished") == "done", "child could not finish after shell exit");
            if (name == "detached-redirection") {
                auto text = clean(read(workspace.path / "child.out"));
                const auto kind = static_cast<DWORD>(std::stoul(read(workspace.path / "output-kind")));
                check((text.find("after-shell-exit") != std::string::npos) == (kind == FILE_TYPE_DISK),
                      "unexpected shell redirection lifetime");
            }
            if (name == "detached-file" || name == "detached-force") {
                auto text = read(workspace.path / (name == "detached-file" ? "child.out" : "nohup.out"));
                check(text.find("after-shell-exit") != std::string::npos, "output after shell exit lost");
            }
        }
        job.stop(); workspace.cleanup();
        return 0;
    } catch (const std::exception &e) { std::cerr << e.what() << '\n'; return 1; }
}
