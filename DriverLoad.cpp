#include "DriverLoad.h"
#include <winreg.h>
#include <string>
#include "myutils.hpp" 

// Ensure handles are properly closed to prevent resource leaks.
// This is a RAII wrapper for HKEY.
class RegistryKeyHandle {
public:
    RegistryKeyHandle() : _key(nullptr) {}
    ~RegistryKeyHandle() {
        if (_key) {
            RegCloseKey(_key);
        }
    }
    // Disable copy semantics
    RegistryKeyHandle(const RegistryKeyHandle&) = delete;
    RegistryKeyHandle& operator=(const RegistryKeyHandle&) = delete;

    HKEY* operator&() { return &_key; }
    operator HKEY() const { return _key; }
private:
    HKEY _key;
};


bool DriverLoad::Init(std::string Driver_Path)
{
    // Convert the input path to wstring for Unicode API compatibility
    std::wstring w_driver_path = myutils::C_TO_W(Driver_Path);

    wchar_t drive[_MAX_DRIVE];
    wchar_t dir[_MAX_DIR];
    wchar_t fname[_MAX_FNAME];
    wchar_t ext[_MAX_EXT];

    // Use the safe version of splitpath for wide characters
    errno_t err = _wsplitpath_s(w_driver_path.c_str(), drive, _MAX_DRIVE, dir, _MAX_DIR, fname, _MAX_FNAME, ext, _MAX_EXT);
    if (err != 0) {
        // Path parsing failed, this is an invalid input
        _Last_Error = ERROR_INVALID_NAME;
        return false;
    }

    _Driver_Name = fname;
    _Driver_Path = w_driver_path;
    _Driver_Ext = ext;
    
    // The `Sys_File > 0` condition seems like a quirky flag to bypass the check on subsequent calls.
    if (_Driver_Ext == L".sys" || Sys_File > 0)
    {
        return true;
    }

    Sys_File++; // Increment on first-time failure with non-.sys file
    return false;
}

bool DriverLoad::Get_Driver_Handle()
{
    if (!_Server_Handle)
    {
        _Server_Handle = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
        if (!_Server_Handle)
        {
            _Last_Error = GetLastError();
            return false;
        }
    }

    if (!_Drive_Handle)
    {
        // Use Unicode version of the API
        _Drive_Handle = OpenServiceW(_Server_Handle, _Driver_Name.c_str(), SERVICE_ALL_ACCESS);
        if (!_Drive_Handle)
        {
            _Last_Error = GetLastError();
            return false;
        }
    }
    return true;
}

bool DriverLoad::Register_Driver()
{
    // Ensure previous handles are closed before creating new ones
    if (_Drive_Handle) { CloseServiceHandle(_Drive_Handle); _Drive_Handle = nullptr; }
    if (_Server_Handle) { CloseServiceHandle(_Server_Handle); _Server_Handle = nullptr; }

    _Server_Handle = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!_Server_Handle)
    {
        _Last_Error = GetLastError();
        return false;
    }

    // Use Unicode version of the API
    _Drive_Handle = CreateServiceW(_Server_Handle,
        _Driver_Name.c_str(),
        _Driver_Name.c_str(),
        SERVICE_ALL_ACCESS,
        SERVICE_KERNEL_DRIVER,
        SERVICE_DEMAND_START,
        SERVICE_ERROR_NORMAL, // Use NORMAL instead of IGNORE for better diagnostics
        _Driver_Path.c_str(),
        nullptr, nullptr, nullptr, nullptr, nullptr);

    if (!_Drive_Handle)
    {
        _Last_Error = GetLastError();
        // Clean up SCM handle on failure
        CloseServiceHandle(_Server_Handle);
        _Server_Handle = nullptr;
        return false;
    }
    return true;
}

bool DriverLoad::Start_Driver()
{
    if (!Get_Driver_Handle())
    {
        return false;
    }

    // StartService has A/W variants; use the standard macro which resolves to W with UNICODE defined.
    if (!StartServiceW(_Drive_Handle, 0, nullptr))
    {
        _Last_Error = GetLastError();
        // It's not an error if the service is already running.
        if (_Last_Error == ERROR_SERVICE_ALREADY_RUNNING)
        {
            return true;
        }
        return false;
    }
    return true;
}

bool DriverLoad::Stop_Driver()
{
    if (!Get_Driver_Handle())
    {
        return false;
    }

    SERVICE_STATUS status = {0};
    if (!ControlService(_Drive_Handle, SERVICE_CONTROL_STOP, &status))
    {
        _Last_Error = GetLastError();
        return false;
    }
    
    // This treats a successful stop or pending stop as a "failure" for the caller,
    // possibly to communicate the driver's exit code via _Last_Error.
    if (status.dwCurrentState == SERVICE_STOP_PENDING || status.dwCurrentState == SERVICE_STOPPED)
    {
        _Last_Error = status.dwServiceSpecificExitCode;
        return false; 
    }

    return true;
}

bool DriverLoad::UnRegister_Driver()
{
    if (!Get_Driver_Handle())
    {
        return false;
    }

    if (!DeleteService(_Drive_Handle))
    {
        _Last_Error = GetLastError();
        return false;
    }

    // Success: Close handles as they are now invalid.
    CloseServiceHandle(_Drive_Handle);
    _Drive_Handle = nullptr;
    CloseServiceHandle(_Server_Handle);
    _Server_Handle = nullptr;
    
    return true;
}

bool DriverLoad::Minifilter_Register_Driver()
{
    // Clean up any existing handles first
    if (_Drive_Handle) { CloseServiceHandle(_Drive_Handle); _Drive_Handle = nullptr; }
    if (_Server_Handle) { CloseServiceHandle(_Server_Handle); _Server_Handle = nullptr; }

    _Server_Handle = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_ALL_ACCESS);
    if (!_Server_Handle)
    {
        _Last_Error = GetLastError();
        return false;
    }

    _Drive_Handle = CreateServiceW(_Server_Handle,
        _Driver_Name.c_str(),
        _Driver_Name.c_str(),
        SERVICE_ALL_ACCESS,
        SERVICE_FILE_SYSTEM_DRIVER,
        SERVICE_DEMAND_START,
        SERVICE_ERROR_NORMAL,
        _Driver_Path.c_str(),
        L"FltMgr", // Minifilters depend on FltMgr
        nullptr, nullptr, nullptr, nullptr);

    if (!_Drive_Handle)
    {
        _Last_Error = GetLastError();
        CloseServiceHandle(_Server_Handle);
        _Server_Handle = nullptr;
        return false;
    }
    
    // Minifilter configuration is done via registry, not CreateService parameters
    std::wstring reg_path = L"SYSTEM\\CurrentControlSet\\Services\\" + _Driver_Name;
    HKEY service_key = nullptr;
    
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, reg_path.c_str(), 0, KEY_ALL_ACCESS, &service_key) != ERROR_SUCCESS)
    {
        _Last_Error = GetLastError();
        // Don't leak the service handle if registry operations fail
        DeleteService(_Drive_Handle);
        CloseServiceHandle(_Drive_Handle);
        CloseServiceHandle(_Server_Handle);
        _Drive_Handle = nullptr;
        _Server_Handle = nullptr;
        return false;
    }
    
    // Use an RAII wrapper to ensure the registry key is closed
    RegistryKeyHandle h_service_key_guard;
    *(&h_service_key_guard) = service_key; // Transfer ownership

    std::wstring description = _Driver_Name + L" Driver";
    const wchar_t* group = L"FSFilter Activity Monitor";
    
    // Set registry values
    RegSetValueExW(service_key, L"Description", 0, REG_SZ, (const BYTE*)description.c_str(), (DWORD)((description.length() + 1) * sizeof(wchar_t)));
    RegSetValueExW(service_key, L"Group", 0, REG_SZ, (const BYTE*)group, (DWORD)((wcslen(group) + 1) * sizeof(wchar_t)));
    
    // Create and configure the "Instances" subkey
    HKEY instances_key = nullptr;
    if (RegCreateKeyExW(service_key, L"Instances", 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &instances_key, nullptr) == ERROR_SUCCESS)
    {
        RegistryKeyHandle h_instances_key_guard;
        *(&h_instances_key_guard) = instances_key;

        std::wstring default_instance_name = _Driver_Name + L" Instance";
        RegSetValueExW(instances_key, L"DefaultInstance", 0, REG_SZ, (const BYTE*)default_instance_name.c_str(), (DWORD)((default_instance_name.length() + 1) * sizeof(wchar_t)));

        // Create the specific instance subkey
        HKEY instance_key = nullptr;
        if (RegCreateKeyExW(instances_key, default_instance_name.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &instance_key, nullptr) == ERROR_SUCCESS)
        {
            RegistryKeyHandle h_instance_key_guard;
            *(&h_instance_key_guard) = instance_key;

            const wchar_t* altitude = L"325107";
            DWORD flags = 0; // Flags are typically 0 for a standard minifilter instance
            RegSetValueExW(instance_key, L"Altitude", 0, REG_SZ, (const BYTE*)altitude, (DWORD)((wcslen(altitude) + 1) * sizeof(wchar_t)));
            RegSetValueExW(instance_key, L"Flags", 0, REG_DWORD, (const BYTE*)&flags, sizeof(flags));
        }
    }

    return true;
}

bool DriverLoad::Enable_Debug()
{
    HANDLE hToken = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &hToken))
    {
        _Last_Error = GetLastError();
        return false;
    }

    TOKEN_PRIVILEGES tp;
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;

    if (!LookupPrivilegeValueW(nullptr, SE_LOAD_DRIVER_NAME, &tp.Privileges[0].Luid))
    {
        _Last_Error = GetLastError();
        CloseHandle(hToken);
        return false;
    }
    
    if (!AdjustTokenPrivileges(hToken, FALSE, &tp, sizeof(tp), nullptr, nullptr))
    {
        _Last_Error = GetLastError();
        CloseHandle(hToken);
        return false;
    }

    // Check if the privilege was actually enabled.
    if (GetLastError() == ERROR_NOT_ALL_ASSIGNED)
    {
        // The user does not have the privilege, even if the call 'succeeded'.
        CloseHandle(hToken);
        return false;
    }
    
    CloseHandle(hToken);
    return true;
}

bool DriverLoad::Nt_Register_Driver()
{
    std::wstring reg_path = L"SYSTEM\\CurrentControlSet\\Services\\" + _Driver_Name;
    RegistryKeyHandle service_key_handle;
    
    if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, reg_path.c_str(), 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &service_key_handle, nullptr) != ERROR_SUCCESS)
    {
        _Last_Error = GetLastError();
        return false;
    }

    auto Replace = [](std::wstring& str, const std::wstring& from, const std::wstring& to) {
        size_t start_pos = 0;
        while((start_pos = str.find(from, start_pos)) != std::wstring::npos) {
            str.replace(start_pos, from.length(), to);
            start_pos += to.length(); // In case 'to' contains 'from'
        }
    };
    
    std::wstring image_path = _Driver_Path;
    Replace(image_path, L"/", L"\\");
    image_path.insert(0, L"\\??\\");

    DWORD type = 1; // SERVICE_KERNEL_DRIVER
    DWORD start = 3; // SERVICE_DEMAND_START
    DWORD error_control = 1; // SERVICE_ERROR_NORMAL

    RegSetValueExW(service_key_handle, L"Type", 0, REG_DWORD, (const BYTE*)&type, sizeof(type));
    RegSetValueExW(service_key_handle, L"Start", 0, REG_DWORD, (const BYTE*)&start, sizeof(start));
    RegSetValueExW(service_key_handle, L"ErrorControl", 0, REG_DWORD, (const BYTE*)&error_control, sizeof(error_control));
    RegSetValueExW(service_key_handle, L"ImagePath", 0, REG_EXPAND_SZ, (const BYTE*)image_path.c_str(), (DWORD)((image_path.length() + 1) * sizeof(wchar_t)));
    
    return true;
}

bool DriverLoad::Nt_Start_Driver()
{
    if (!Enable_Debug())
    {
        // _Last_Error is set by Enable_Debug()
        return false;
    }

    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
    if (!hNtdll) {
        _Last_Error = GetLastError();
        return false;
    }
    
    auto pfnNtLoadDriver = (_NtLoadDriver)GetProcAddress(hNtdll, "NtLoadDriver");
    if (!pfnNtLoadDriver)
    {
        _Last_Error = GetLastError();
        return false;
    }

    std::wstring reg_path = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\" + _Driver_Name;
    
    UNICODE_STRING uDriver;
    RtlInitUnicodeString(&uDriver, reg_path.c_str());

    NTSTATUS status = pfnNtLoadDriver(&uDriver);
    
    if (status >= 0) // STATUS_SUCCESS is 0. Any non-negative value is success.
    {
        return true;
    }
    else
    {
        // Convert NTSTATUS to a Win32 error code for consistency if possible
        _Last_Error = RtlNtStatusToDosError(status);
        QMessageBox::information(nullptr, "Error", QString("NTSTATUS: 0x%1").arg(static_cast<ULONG>(status), 8, 16, QLatin1Char('0')));
        return false;
    }
}

bool DriverLoad::Nt_Stop_Driver()
{
    if (!Enable_Debug())
    {
        return false;
    }

    HMODULE hNtdll = GetModuleHandleW(L"ntdll.dll");
     if (!hNtdll) {
        _Last_Error = GetLastError();
        return false;
    }

    auto pfnNtUnloadDriver = (_NtUnLoadDriver)GetProcAddress(hNtdll, "NtUnloadDriver");
    if (!pfnNtUnloadDriver)
    {
        _Last_Error = GetLastError();
        return false;
    }

    std::wstring reg_path = L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\" + _Driver_Name;
    UNICODE_STRING uDriver;
    RtlInitUnicodeString(&uDriver, reg_path.c_str());
    
    NTSTATUS status = pfnNtUnloadDriver(&uDriver);

    if (status >= 0)
    {
        return true;
    }
    else
    {
        _Last_Error = RtlNtStatusToDosError(status);
        QMessageBox::information(nullptr, "Error", QString("NTSTATUS: 0x%1").arg(static_cast<ULONG>(status), 8, 16, QLatin1Char('0')));
        return false;
    }
}

bool DriverLoad::Nt_UnRegister_Driver()
{
    std::wstring reg_path = L"SYSTEM\\CurrentControlSet\\Services\\" + _Driver_Name;
    LSTATUS status = RegDeleteTreeW(HKEY_LOCAL_MACHINE, reg_path.c_str());

    if (status == ERROR_SUCCESS)
    {
        return true;
    }
    
    _Last_Error = status;
    return false;
}