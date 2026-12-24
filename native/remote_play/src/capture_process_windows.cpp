// Domain: remote-runner
// Windows CaptureProcess: CreateProcessW (suspended, then put in a kill-on-close
// job), stdout + stderr on one pipe read by a thread, a waiter for the exit.
#include "capture_process.hpp"

#include "../../presenter/platform/windows/windows_text.hpp"
#include "window_feed_windows.hpp"
#include "odeum/remote_play/capture.hpp"

#include <windows.h>

#include <atomic>
#include <thread>

namespace odeum::remote_play {
namespace {
using presenter::windows::widen;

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
    WindowsCaptureProcess(HANDLE process, HANDLE job, HANDLE output, HANDLE input, LineFn on_line, ExitFn on_exit)
        : process_(process), job_(job), input_(input), on_line_(std::move(on_line)), on_exit_(std::move(on_exit)) {
        reader_ = std::thread([this, output] { read(output); });
        waiter_ = std::thread([this] { wait(); });
    }

    ~WindowsCaptureProcess() override {
        terminate();
        producer_.request_stop();
        if (producer_.joinable()) producer_.join();
        CloseHandle(input_);
        if (waiter_.joinable()) waiter_.join();   // the waiter joins the reader
        CloseHandle(process_);
        CloseHandle(job_);
    }

    bool start_feed(const CaptureTarget& target, std::string& err) {
        std::promise<std::string> ready;
        auto status = ready.get_future();
        producer_ = std::jthread([this, target, ready = std::move(ready)](std::stop_token stop) mutable {
            auto write = [this](const std::vector<std::uint8_t>& image) {
                DWORD sent = 0;
                return WriteFile(input_, image.data(), static_cast<DWORD>(image.size()), &sent, nullptr) && sent == image.size();
            };
            feed_window(stop, target, write, std::move(ready), [this] { terminate(); });
        });
        err = status.get();
        return err.empty();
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
    HANDLE            input_;
    std::jthread      producer_;
    LineFn            on_line_;
    ExitFn            on_exit_;
    std::atomic<bool> running_{true};
    std::atomic<bool> terminated_{false};
    std::thread       reader_, waiter_;
};

} // namespace

std::unique_ptr<CaptureProcess> CaptureProcess::start(const std::string& program, const CaptureTarget& target,
                                                      int port, LineFn on_line, ExitFn on_exit,
                                                      std::string& err) {
    const std::wstring exe = resolve_program(program);
    if (exe.empty()) {
        err = "program not found on PATH: " + program;
        return nullptr;
    }
    std::string cmdline = quote_windows_arg(program);
    for (const auto& a : capture_args(target, port)) cmdline += " " + quote_windows_arg(a);

    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job == nullptr) {
        err = "CreateJobObject failed";
        return nullptr;
    }
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits));

    SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
    HANDLE out_r = nullptr, out_w = nullptr, in_r = nullptr, in_w = nullptr;
    if (!CreatePipe(&out_r, &out_w, &sa, 0) || !CreatePipe(&in_r, &in_w, &sa, 0) ||
        !SetHandleInformation(out_r, HANDLE_FLAG_INHERIT, 0) || !SetHandleInformation(in_w, HANDLE_FLAG_INHERIT, 0)) {
        err = "encoder pipes unavailable";
        for (HANDLE handle : {out_r, out_w, in_r, in_w, job}) if (handle) CloseHandle(handle);
        return nullptr;
    }

    // The encoder must not inherit another game's pipe when two captures start concurrently.
    STARTUPINFOEXW si{};
    si.StartupInfo.cb         = sizeof(si);
    si.StartupInfo.dwFlags    = STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput  = in_r;
    si.StartupInfo.hStdOutput = out_w;
    si.StartupInfo.hStdError  = out_w;
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
    std::vector<unsigned char> storage(bytes);
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the size and layout of the attribute list are known only to Win32 (§C2.5)
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    HANDLE inherited[] = {in_r, out_w};
    const bool initialized = InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &bytes) != FALSE;
    const bool listed = initialized && UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                                 inherited, sizeof(inherited), nullptr, nullptr);
    PROCESS_INFORMATION pi{};
    std::wstring        wcmd = widen(cmdline);
    const std::wstring  wcwd = widen(target.cwd);
    const BOOL ok = listed && CreateProcessW(exe.c_str(), wcmd.data(), nullptr, nullptr, TRUE,
                            CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                            nullptr, wcwd.empty() ? nullptr : wcwd.c_str(), &si.StartupInfo, &pi);
    const DWORD spawn_error = ok ? ERROR_SUCCESS : GetLastError();
    if (initialized) DeleteProcThreadAttributeList(si.lpAttributeList);
    CloseHandle(out_w);
    CloseHandle(in_r);
    if (!ok) {
        err = "CreateProcess failed (error " + std::to_string(spawn_error) + ")";
        CloseHandle(in_w);
        CloseHandle(out_r);
        CloseHandle(job);
        return nullptr;
    }
    if (!AssignProcessToJobObject(job, pi.hProcess)) {
        err = "AssignProcessToJobObject failed";
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        CloseHandle(in_w);
        CloseHandle(out_r);
        CloseHandle(job);
        return nullptr;
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    auto process = std::make_unique<WindowsCaptureProcess>(pi.hProcess, job, out_r, in_w, std::move(on_line), std::move(on_exit));
    if (!process->start_feed(clamped(target), err)) return nullptr;
    return process;
}

} // namespace odeum::remote_play
