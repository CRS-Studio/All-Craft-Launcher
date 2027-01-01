#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

static void join_path(wchar_t* out, size_t capacity, const wchar_t* left, const wchar_t* right) {
  size_t length = 0;
  while (left[length] != L'\0' && length + 1 < capacity) {
    out[length] = left[length];
    length += 1;
  }
  if (length > 0 && out[length - 1] != L'\\' && out[length - 1] != L'/' && length + 1 < capacity) {
    out[length++] = L'\\';
  }
  size_t index = 0;
  while (right[index] != L'\0' && length + 1 < capacity) {
    out[length++] = right[index++];
  }
  out[length] = L'\0';
}

static int directory_exists(const wchar_t* path) {
  DWORD attributes = GetFileAttributesW(path);
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static int ensure_directories(const wchar_t* path) {
  wchar_t buffer[1024];
  const size_t length = wcslen(path);
  if (length >= 1024) {
    return 0;
  }
  wcscpy(buffer, path);
  for (size_t index = 3; index < length; index += 1) {
    if (buffer[index] == L'\\' || buffer[index] == L'/') {
      wchar_t saved = buffer[index];
      buffer[index] = L'\0';
      if (!directory_exists(buffer)) {
        CreateDirectoryW(buffer, NULL);
      }
      buffer[index] = saved;
    }
  }
  if (!directory_exists(buffer)) {
    CreateDirectoryW(buffer, NULL);
  }
  return directory_exists(buffer);
}

static uint64_t file_size_of(const wchar_t* path) {
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
    return UINT64_MAX;
  }
  if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
    return UINT64_MAX;
  }
  return (static_cast<uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
}

static int copy_range(HANDLE source, uint64_t offset, uint64_t size, const wchar_t* destination) {
  wchar_t temporary[1200];
  if (wcslen(destination) + 5 >= 1200) {
    return 0;
  }
  wcscpy(temporary, destination);
  wcscat(temporary, L".tmp");
  DeleteFileW(temporary);
  HANDLE output = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (output == INVALID_HANDLE_VALUE) {
    return 0;
  }
  LARGE_INTEGER position;
  position.QuadPart = static_cast<LONGLONG>(offset);
  if (!SetFilePointerEx(source, position, NULL, FILE_BEGIN)) {
    CloseHandle(output);
    DeleteFileW(temporary);
    return 0;
  }
  uint8_t buffer[262144];
  uint64_t remaining = size;
  int ok = 1;
  while (remaining > 0) {
    DWORD want = remaining > sizeof(buffer) ? static_cast<DWORD>(sizeof(buffer)) : static_cast<DWORD>(remaining);
    DWORD read = 0;
    if (!ReadFile(source, buffer, want, &read, NULL) || read == 0) {
      ok = 0;
      break;
    }
    DWORD written = 0;
    if (!WriteFile(output, buffer, read, &written, NULL) || written != read) {
      ok = 0;
      break;
    }
    remaining -= read;
  }
  FlushFileBuffers(output);
  CloseHandle(output);
  if (!ok) {
    DeleteFileW(temporary);
    return 0;
  }
  if (!MoveFileExW(temporary, destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    DeleteFileW(temporary);
    return 0;
  }
  return 1;
}

static void fail_message(const wchar_t* message) {
  MessageBoxW(NULL, message, L"ACL", MB_OK | MB_ICONERROR);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show_command) {
  (void)instance;
  (void)previous;
  (void)command_line;
  (void)show_command;
  wchar_t self_path[1024];
  DWORD self_length = GetModuleFileNameW(NULL, self_path, 1024);
  if (self_length == 0 || self_length >= 1024) {
    fail_message(L"无法读取启动器路径");
    return 1;
  }
  wchar_t parent_dir[1024];
  wcscpy(parent_dir, self_path);
  wchar_t* separator = wcsrchr(parent_dir, L'\\');
  if (separator == NULL) {
    fail_message(L"无法读取启动器目录");
    return 1;
  }
  *separator = L'\0';
  HANDLE source = CreateFileW(self_path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
  if (source == INVALID_HANDLE_VALUE) {
    fail_message(L"无法打开启动器文件");
    return 1;
  }
  LARGE_INTEGER total_size;
  if (!GetFileSizeEx(source, &total_size) || total_size.QuadPart < 48) {
    CloseHandle(source);
    fail_message(L"启动器文件不完整");
    return 1;
  }
  uint8_t footer[48];
  LARGE_INTEGER footer_position;
  footer_position.QuadPart = -48;
  DWORD footer_read = 0;
  if (!SetFilePointerEx(source, footer_position, NULL, FILE_END) || !ReadFile(source, footer, 48, &footer_read, NULL) ||
      footer_read != 48 || memcmp(footer, "ACLSFX01", 8) != 0) {
    CloseHandle(source);
    fail_message(L"启动器数据损坏");
    return 1;
  }
  uint32_t launcher_size = static_cast<uint32_t>(footer[8]) | (static_cast<uint32_t>(footer[9]) << 8) |
                           (static_cast<uint32_t>(footer[10]) << 16) | (static_cast<uint32_t>(footer[11]) << 24);
  uint32_t dll_size = static_cast<uint32_t>(footer[12]) | (static_cast<uint32_t>(footer[13]) << 8) |
                      (static_cast<uint32_t>(footer[14]) << 16) | (static_cast<uint32_t>(footer[15]) << 24);
  wchar_t build_id[17];
  for (int index = 0; index < 16; index += 1) {
    build_id[index] = static_cast<wchar_t>(footer[16 + index]);
  }
  build_id[16] = L'\0';
  uint64_t stub_size = static_cast<uint64_t>(total_size.QuadPart) - 48 - launcher_size - dll_size;
  if (stub_size == 0 || launcher_size == 0 || dll_size == 0) {
    CloseHandle(source);
    fail_message(L"启动器数据损坏");
    return 1;
  }
  wchar_t local_app_data[1024];
  DWORD local_length = GetEnvironmentVariableW(L"LOCALAPPDATA", local_app_data, 1024);
  if (local_length == 0 || local_length >= 1024) {
    DWORD temp_length = GetTempPathW(1024, local_app_data);
    if (temp_length == 0 || temp_length >= 1024) {
      CloseHandle(source);
      fail_message(L"无法读取缓存目录");
      return 1;
    }
  }
  wchar_t acl_dir[1024];
  wchar_t portable_dir[1024];
  wchar_t cache_dir[1024];
  join_path(acl_dir, 1024, local_app_data, L"ACL");
  join_path(portable_dir, 1024, acl_dir, L"portable");
  join_path(cache_dir, 1024, portable_dir, build_id);
  if (!ensure_directories(cache_dir)) {
    CloseHandle(source);
    fail_message(L"无法创建缓存目录");
    return 1;
  }
  wchar_t launcher_path[1024];
  wchar_t dll_path[1024];
  join_path(launcher_path, 1024, cache_dir, L"all-craft-launcher.exe");
  join_path(dll_path, 1024, cache_dir, L"WebView2Loader.dll");
  if (file_size_of(launcher_path) != static_cast<uint64_t>(launcher_size)) {
    if (!copy_range(source, stub_size, launcher_size, launcher_path)) {
      CloseHandle(source);
      fail_message(L"无法解压启动器");
      return 1;
    }
  }
  if (file_size_of(dll_path) != static_cast<uint64_t>(dll_size)) {
    if (!copy_range(source, stub_size + launcher_size, dll_size, dll_path)) {
      CloseHandle(source);
      fail_message(L"无法解压运行库");
      return 1;
    }
  }
  CloseHandle(source);
  SetEnvironmentVariableW(L"ACL_SFX_ROOT", parent_dir);
  SetEnvironmentVariableW(L"ACL_SFX_PATH", self_path);
  SetCurrentDirectoryW(parent_dir);
  wchar_t command[1200];
  command[0] = L'"';
  wcscpy(command + 1, launcher_path);
  size_t command_length = wcslen(command);
  command[command_length] = L'"';
  command[command_length + 1] = L'\0';
  STARTUPINFOW startup;
  PROCESS_INFORMATION process;
  ZeroMemory(&startup, sizeof(startup));
  ZeroMemory(&process, sizeof(process));
  startup.cb = sizeof(startup);
  if (!CreateProcessW(launcher_path, command, NULL, NULL, FALSE, 0, NULL, parent_dir, &startup, &process)) {
    fail_message(L"无法启动 ACL");
    return 1;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return 0;
}