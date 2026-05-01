#include <windows.h>

#include <filesystem>
#include <sstream>
#include <string>

namespace
{
std::wstring quote(const std::wstring& value)
{
    std::wstring result = L"\"";
    for (wchar_t ch : value)
    {
        if (ch == L'"')
        {
            result += L"\\\"";
        }
        else
        {
            result += ch;
        }
    }
    result += L"\"";
    return result;
}

std::wstring get_module_directory()
{
    wchar_t buffer[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    return std::filesystem::path(buffer).parent_path().wstring();
}

int run_process(const std::wstring& command_line, const std::wstring& log_file)
{
    STARTUPINFOW startup_info = {};
    startup_info.cb = sizeof(startup_info);
    startup_info.dwFlags = STARTF_USESTDHANDLES;

    SECURITY_ATTRIBUTES security_attributes = {};
    security_attributes.nLength = sizeof(security_attributes);
    security_attributes.bInheritHandle = TRUE;

    HANDLE log_handle = CreateFileW(
        log_file.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        &security_attributes,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (log_handle == INVALID_HANDLE_VALUE)
    {
        log_handle = GetStdHandle(STD_ERROR_HANDLE);
    }

    startup_info.hStdOutput = log_handle;
    startup_info.hStdError = log_handle;
    startup_info.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    PROCESS_INFORMATION process_info = {};
    std::wstring mutable_command = command_line;

    if (!CreateProcessW(
            nullptr,
            mutable_command.data(),
            nullptr,
            nullptr,
            TRUE,
            CREATE_NO_WINDOW,
            nullptr,
            nullptr,
            &startup_info,
            &process_info))
    {
        const DWORD error = GetLastError();
        std::wstringstream message;
        message << L"Unable to start Cura launcher command.\n\nWin32 error: " << error;
        MessageBoxW(nullptr, message.str().c_str(), L"Cura Launcher", MB_ICONERROR | MB_OK);
        if (log_handle != INVALID_HANDLE_VALUE && log_handle != GetStdHandle(STD_ERROR_HANDLE))
        {
            CloseHandle(log_handle);
        }
        return static_cast<int>(error);
    }

    CloseHandle(process_info.hThread);
    CloseHandle(process_info.hProcess);
    if (log_handle != INVALID_HANDLE_VALUE && log_handle != GetStdHandle(STD_ERROR_HANDLE))
    {
        CloseHandle(log_handle);
    }
    return 0;
}
}

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR args, int)
{
    const std::wstring exe_dir = get_module_directory();
    const std::wstring repo_root = std::filesystem::path(exe_dir).parent_path().wstring();
    const std::wstring launcher_py = repo_root + L"\\run-cura-from-conan.py";
    const std::wstring conanrun = repo_root + L"\\build\\generators\\conanrun.bat";
    const std::wstring python_exe = repo_root + L"\\build\\generators\\cura_venv\\Scripts\\python.exe";
    const std::wstring log_file = exe_dir + L"\\Cura-launch.log";

    if (!std::filesystem::exists(conanrun) || !std::filesystem::exists(python_exe))
    {
        MessageBoxW(nullptr, L"Run Conan install first; generated runtime files are missing.", L"Cura Launcher", MB_ICONERROR | MB_OK);
        return 1;
    }

    std::wstringstream command;
    command
        << L"cmd.exe /d /s /c \"call " << quote(conanrun)
        << L" && " << quote(python_exe) << L" " << quote(launcher_py)
        << (args && args[0] ? L" " + std::wstring(args) : L"")
        << L"\"";

    return run_process(command.str(), log_file);
}
