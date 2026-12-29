#pragma once

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <vector>

struct WindowsTestResult {
    int exit_code = -1;
    std::string output;
};

inline std::string test_utf8(const wchar_t* text) {
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return {};
    std::string result(size, '\0');
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, -1, result.data(), size, nullptr, nullptr))
        return {};
    result.pop_back();
    return result;
}

inline std::wstring test_wide(const std::string& text) {
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
    if (size <= 0)
        return {};
    std::wstring result(size, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, result.data(), size))
        return {};
    result.pop_back();
    return result;
}

// Quote an argument according to the Windows C runtime command line rules.
inline std::string quote_windows_argument(const std::string& argument) {
    std::string result = "\"";
    std::size_t slashes = 0;
    for (char character : argument) {
        if (character == '\\') {
            ++slashes;
            continue;
        }
        result.append(character == '"' ? slashes * 2 + 1 : slashes, '\\');
        result += character;
        slashes = 0;
    }
    result.append(slashes * 2, '\\');
    return result + '"';
}

inline WindowsTestResult run_windows_test_process(const std::string& binary, const std::vector<std::string>& arguments,
                                                  bool capture) {
    WindowsTestResult result;
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (capture && (!CreatePipe(&read_pipe, &write_pipe, &security, 0) ||
                    !SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0))) {
        if (read_pipe)
            CloseHandle(read_pipe);
        if (write_pipe)
            CloseHandle(write_pipe);
        return result;
    }
    HANDLE null_file = CreateFileA("NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                                   OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (null_file == INVALID_HANDLE_VALUE) {
        if (read_pipe)
            CloseHandle(read_pipe);
        if (write_pipe)
            CloseHandle(write_pipe);
        return result;
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = null_file;
    startup.hStdError = null_file;
    startup.hStdOutput = capture ? write_pipe : null_file;
    PROCESS_INFORMATION process{};
    std::string command = quote_windows_argument(binary);
    for (const auto& argument : arguments)
        command += " " + quote_windows_argument(argument);
    const auto wide_binary = test_wide(binary);
    auto wide_command = test_wide(command);
    const BOOL started = !wide_binary.empty() && !wide_command.empty() &&
                         CreateProcessW(wide_binary.c_str(), wide_command.data(), nullptr, nullptr, TRUE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    CloseHandle(null_file);
    if (write_pipe)
        CloseHandle(write_pipe);
    if (!started) {
        if (read_pipe)
            CloseHandle(read_pipe);
        return result;
    }
    if (read_pipe) {
        char buffer[4096];
        DWORD size = 0;
        while (ReadFile(read_pipe, buffer, sizeof(buffer), &size, nullptr) && size)
            result.output.append(buffer, size);
        CloseHandle(read_pipe);
    }
    DWORD code = 0;
    if (WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 && GetExitCodeProcess(process.hProcess, &code))
        result.exit_code = static_cast<int>(code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return result;
}
#endif
