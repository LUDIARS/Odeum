// Windows CaptureProcess: CreateProcessW (suspended, then put in a kill-on-close
// job), stdout + stderr on one pipe read by a thread, a waiter for the exit.
#include "capture_process.hpp"

#include "wide.hpp"

#include <windows.h>

#include <atomic>
#include <thread>

namespace odeum::remote_play {
namespace {

constexpr std::size_t kMaxLine = 4096;

/// A program name without a directory is looked up on PATH (".exe" added).
std::wstring resolve_program(const std::string& program) {
    const std::wstring wide = widen(program);
    if (program.find_first_of("\\/:") != std::string::npos) return wide;
    wchar_t     buf[MAX_PATH];
    const DWORD n = SearchPathW(nullptr, wide.c_str(), L".exe", MAX_PATH, buf, nullptr);
    if (n == 0 || n >= MAX_PATH) return {};
    return std::wstring(buf, n);
}

class WindowsCaptureProcess final : public CaptureProcess {
public:
    WindowsCaptureProcess(HANDLE process, HANDLE job, HANDLE output, LineFn on_line, ExitFn on_exit)
        : process_(process), job_(job), on_line_(std::move(on_line)), on_exit_(std::move(on_exit)) {
        reader_ = std::thread([this, output] { read(output); });
        waiter_ = std::thread([this] { wait(); });
    }

    ~WindowsCaptureProcess() override {
        terminate();
        if (waiter_.joinable()) waiter_.join();   // the waiter joins the reader
        CloseHandle(process_);
        CloseHandle(job_);
    }

    void terminate() override {
        if (!running_.load()) return;
        terminated_.store(true);
        TerminateJobObject(job_, 1);
    }

private:
    void read(HANDLE pipe) {
        std::string line;
        bool        cutting = false;
        char        buf[4096];
        DWORD       got = 0;
        const auto  emit = [&] {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (on_line_ && !line.empty()) on_line_(line);
            line.clear();
        };
        while (ReadFile(pipe, buf, sizeof(buf), &got, nullptr) && got > 0) {
            for (DWORD i = 0; i < got; ++i) {
                if (buf[i] == '\n') {
                    if (!cutting) emit();
                    line.clear();
                    cutting = false;
                } else if (!cutting) {
                    line.push_back(buf[i]);
                    if (line.size() >= kMaxLine) {
                        emit();
                        cutting = true;
                    }
                }
            }
        }
        if (!cutting) emit();
        CloseHandle(pipe);
    }

    void wait() {
        WaitForSingleObject(process_, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(process_, &code);
        TerminateJobObject(job_, 1);   // children may still hold the pipe
        if (reader_.joinable()) reader_.join();
        running_.store(false);
        if (on_exit_) on_exit_(terminated_.load() ? -1 : static_cast<int>(code));
    }

    HANDLE            process_;
    HANDLE            job_;
    LineFn            on_line_;
    ExitFn            on_exit_;
    std::atomic<bool> running_{true};
    std::atomic<bool> terminated_{false};
    std::thread       reader_, waiter_;
};

} // namespace

std::unique_ptr<CaptureProcess> CaptureProcess::start(const std::string& program, const std::vector<std::string>& args,
                                                      const std::string& cwd, LineFn on_line, ExitFn on_exit,
                                                      std::string& err) {
    const std::wstring exe = resolve_program(program);
    if (exe.empty()) {
        err = "program not found on PATH: " + program;
        return nullptr;
    }
    std::string cmdline = quote_windows_arg(program);
    for (const auto& a : args) cmdline += " " + quote_windows_arg(a);

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job == nullptr) {
        err = "CreateJobObject failed";
        return nullptr;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE out_r = nullptr, out_w = nullptr, null_in = nullptr;
    if (!CreatePipe(&out_r, &out_w, &sa, 0)) {
        err = "CreatePipe failed";
        CloseHandle(job);
        return nullptr;
    }
    SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0);
    null_in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);

    STARTUPINFOW si{};
    si.cb         = sizeof(si);
    si.dwFlags    = STARTF_USESTDHANDLES;
    si.hStdInput  = null_in;
    si.hStdOutput = out_w;
    si.hStdError  = out_w;
    PROCESS_INFORMATION pi{};
    std::wstring        wcmd = widen(cmdline);
    const std::wstring  wcwd = widen(cwd);
    const BOOL ok = CreateProcessW(exe.c_str(), wcmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED,
                                   nullptr, wcwd.empty() ? nullptr : wcwd.c_str(), &si, &pi);
    CloseHandle(out_w);
    if (null_in != INVALID_HANDLE_VALUE && null_in != nullptr) CloseHandle(null_in);
    if (!ok) {
        err = "CreateProcess failed (error " + std::to_string(GetLastError()) + ")";
        CloseHandle(out_r);
        CloseHandle(job);
        return nullptr;
    }
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        err = "AssignProcessToJobObject failed";
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(out_r);
        CloseHandle(job);
        return nullptr;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    return std::make_unique<WindowsCaptureProcess>(pi.hProcess, job, out_r, std::move(on_line), std::move(on_exit));
}

} // namespace odeum::remote_play
