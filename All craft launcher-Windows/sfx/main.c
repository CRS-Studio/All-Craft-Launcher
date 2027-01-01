#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

#pragma pack(push, 1)
typedef struct {
  char magic[8];
  uint32_t launcher_size;
  uint32_t dll_size;
  char build_id[32];
} SfxFooter;
#pragma pack(pop)

static const char SFX_MAGIC[8] = {'A', 'C', 'L', 'S', 'F', 'X', '0', '1'};
static const wchar_t *WINDOW_TITLE = L"All craft launcher";

static void show_error(const wchar_t *message) {
  MessageBoxW(NULL, message, WINDOW_TITLE, MB_ICONERROR | MB_OK);
}

static int valid_build_id(const char *id) {
  size_t length = 0;
  while (length < 32 && id[length] != '\0') {
    const char c = id[length];
    const int ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
    if (!ok) {
      return 0;
    }
    ++length;
  }
  return length > 0 && length < 32;
}

static int ensure_directory(const wchar_t *path) {
  wchar_t buffer[32768];
  const size_t length = wcslen(path);
  if (length == 0 || length >= 32768) {
    return 0;
  }
  wmemcpy(buffer, path, length + 1);
  wchar_t *cursor = buffer;
  if (buffer[1] == L':' && buffer[2] == L'\\') {
    cursor = buffer + 3;
  } else if (buffer[1] == L':') {
    cursor = buffer + 2;
  }
  for (; *cursor != L'\0'; ++cursor) {
    if (*cursor == L'\\') {
      *cursor = L'\0';
      if (buffer[0] != L'\0' && !CreateDirectoryW(buffer, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        return 0;
      }
      *cursor = L'\\';
    }
  }
  if (!CreateDirectoryW(buffer, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
    return 0;
  }
  return 1;
}

static int join_path(wchar_t *out, size_t out_capacity, const wchar_t *left, const wchar_t *right) {
  const size_t left_len = wcslen(left);
  const size_t right_len = wcslen(right);
  if (left_len + right_len + 2 > out_capacity) {
    return 0;
  }
  wmemcpy(out, left, left_len);
  out[left_len] = L'\\';
  wmemcpy(out + left_len + 1, right, right_len + 1);
  return 1;
}

static int file_matches_size(const wchar_t *path, uint64_t expected_size) {
  WIN32_FILE_ATTRIBUTE_DATA data;
  if (!GetFileAttributesExW(path, GetFileExInfoStandard, &data)) {
    return 0;
  }
  if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
    return 0;
  }
  const uint64_t actual_size = ((uint64_t)data.nFileSizeHigh << 32) | (uint64_t)data.nFileSizeLow;
  return actual_size == expected_size;
}

static int extract_payload(HANDLE self, uint64_t offset, uint64_t size, const wchar_t *dest) {
  wchar_t temp[32768];
  const size_t dest_length = wcslen(dest);
  if (dest_length + 5 > 32768) {
    return 0;
  }
  wmemcpy(temp, dest, dest_length);
  wmemcpy(temp + dest_length, L".tmp", 5);
  LARGE_INTEGER position;
  position.QuadPart = (LONGLONG)offset;
  if (!SetFilePointerEx(self, position, NULL, FILE_BEGIN)) {
    return 0;
  }
  HANDLE output = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (output == INVALID_HANDLE_VALUE) {
    return 0;
  }
  static unsigned char buffer[262144];
  uint64_t remaining = size;
  int ok = 1;
  while (remaining > 0) {
    const DWORD request = (DWORD)(remaining > sizeof(buffer) ? sizeof(buffer) : remaining);
    DWORD read = 0;
    if (!ReadFile(self, buffer, request, &read, NULL) || read == 0) {
      ok = 0;
      break;
    }
    DWORD written_total = 0;
    while (written_total < read) {
      DWORD written = 0;
      if (!WriteFile(output, buffer + written_total, read - written_total, &written, NULL) || written == 0) {
        ok = 0;
        break;
      }
      written_total += written;
    }
    if (!ok) {
      break;
    }
    remaining -= read;
  }
  if (ok && !FlushFileBuffers(output)) {
    ok = 0;
  }
  CloseHandle(output);
  if (ok) {
    if (!MoveFileExW(temp, dest, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
      ok = 0;
    }
  }
  if (!ok) {
    DeleteFileW(temp);
    return 0;
  }
  return file_matches_size(dest, size);
}

static int parent_directory(wchar_t *out, size_t capacity, const wchar_t *path) {
  const size_t length = wcslen(path);
  if (length == 0 || length >= capacity) {
    return 0;
  }
  wmemcpy(out, path, length + 1);
  wchar_t *separator = wcsrchr(out, L'\\');
  wchar_t *slash = wcsrchr(out, L'/');
  if (slash != NULL && (separator == NULL || slash > separator)) {
    separator = slash;
  }
  if (separator == NULL) {
    return 0;
  }
  if (separator == out + 2 && out[1] == L':') {
    separator[1] = L'\0';
    return 1;
  }
  *separator = L'\0';
  return out[0] != L'\0';
}

static wchar_t *build_child_command_line(const wchar_t *exe_path) {
  const wchar_t *cursor = GetCommandLineW();
  if (*cursor == L'"') {
    ++cursor;
    while (*cursor != L'\0' && *cursor != L'"') {
      ++cursor;
    }
    if (*cursor == L'"') {
      ++cursor;
    }
  } else {
    while (*cursor != L'\0' && *cursor != L' ' && *cursor != L'\t') {
      ++cursor;
    }
  }
  while (*cursor == L' ' || *cursor == L'\t') {
    ++cursor;
  }
  const size_t exe_length = wcslen(exe_path);
  const size_t rest_length = wcslen(cursor);
  const size_t total = exe_length + rest_length + 8;
  wchar_t *line = (wchar_t *)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, total * sizeof(wchar_t));
  if (line == NULL) {
    return NULL;
  }
  size_t index = 0;
  line[index++] = L'"';
  wmemcpy(line + index, exe_path, exe_length);
  index += exe_length;
  line[index++] = L'"';
  if (rest_length > 0) {
    line[index++] = L' ';
    wmemcpy(line + index, cursor, rest_length);
    index += rest_length;
  }
  line[index] = L'\0';
  return line;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous_instance, LPSTR command_line, int show_command) {
  (void)instance;
  (void)previous_instance;
  (void)command_line;
  (void)show_command;

  wchar_t self_path[32768];
  const DWORD self_length = GetModuleFileNameW(NULL, self_path, 32768);
  if (self_length == 0 || self_length >= 32768) {
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  wchar_t self_directory[32768];
  if (!parent_directory(self_directory, 32768, self_path)) {
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  HANDLE self = CreateFileW(
    self_path,
    GENERIC_READ,
    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
    NULL,
    OPEN_EXISTING,
    FILE_ATTRIBUTE_NORMAL,
    NULL
  );
  if (self == INVALID_HANDLE_VALUE) {
    show_error(L"启动失败，请重新下载。");
    return 1;
  }

  LARGE_INTEGER file_size;
  if (!GetFileSizeEx(self, &file_size)) {
    CloseHandle(self);
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  const uint64_t total_size = (uint64_t)file_size.QuadPart;
  SfxFooter footer;
  if (total_size < (uint64_t)sizeof(footer)) {
    CloseHandle(self);
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  LARGE_INTEGER footer_position;
  footer_position.QuadPart = (LONGLONG)(total_size - sizeof(footer));
  DWORD footer_read = 0;
  if (!SetFilePointerEx(self, footer_position, NULL, FILE_BEGIN) ||
      !ReadFile(self, &footer, sizeof(footer), &footer_read, NULL) ||
      footer_read != sizeof(footer) ||
      memcmp(footer.magic, SFX_MAGIC, 8) != 0 ||
      !valid_build_id(footer.build_id) ||
      footer.launcher_size < 4096 ||
      footer.dll_size < 1024) {
    CloseHandle(self);
    show_error(L"启动失败，请重新下载。");
    return 1;
  }

  const uint64_t payload_total = (uint64_t)footer.launcher_size + (uint64_t)footer.dll_size;
  if (total_size < sizeof(footer) + payload_total) {
    CloseHandle(self);
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  const uint64_t launcher_offset = total_size - sizeof(footer) - payload_total;
  const uint64_t dll_offset = launcher_offset + footer.launcher_size;

  wchar_t directory[32768];
  wchar_t build_id_wide[33];
  for (size_t i = 0; i < 32; ++i) {
    build_id_wide[i] = (wchar_t)(unsigned char)footer.build_id[i];
  }
  build_id_wide[32] = L'\0';
  wchar_t cache_root[32768];
  DWORD env_length = GetEnvironmentVariableW(L"ACL_PORTABLE_CACHE", cache_root, 32768);
  if (env_length > 0 && env_length < 32768) {
    size_t cursor = env_length;
    wmemcpy(directory, cache_root, cursor);
    directory[cursor++] = L'\\';
    const size_t id_length = wcslen(build_id_wide);
    if (cursor + id_length + 1 > 32768) {
      CloseHandle(self);
      show_error(L"启动失败，请重新下载。");
      return 1;
    }
    wmemcpy(directory + cursor, build_id_wide, id_length + 1);
  } else {
    const DWORD e_type = GetDriveTypeW(L"E:\\");
    const int has_e_drive = e_type == DRIVE_FIXED || e_type == DRIVE_REMOVABLE || e_type == DRIVE_RAMDISK;
    if (has_e_drive) {
      wmemcpy(cache_root, L"E:\\ACL\\portable", 16);
    } else {
      wchar_t local_app_data[MAX_PATH + 1];
      if (FAILED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, local_app_data))) {
        CloseHandle(self);
        show_error(L"启动失败，请重新下载。");
        return 1;
      }
      const size_t local_length = wcslen(local_app_data);
      if (local_length + 16 > 32768) {
        CloseHandle(self);
        show_error(L"启动失败，请重新下载。");
        return 1;
      }
      wmemcpy(cache_root, local_app_data, local_length);
      wmemcpy(cache_root + local_length, L"\\ACL\\portable", 14);
    }
    size_t cursor = wcslen(cache_root);
    const size_t id_length = wcslen(build_id_wide);
    if (cursor + id_length + 2 > 32768) {
      CloseHandle(self);
      show_error(L"启动失败，请重新下载。");
      return 1;
    }
    directory[0] = L'\0';
    wmemcpy(directory, cache_root, cursor);
    directory[cursor++] = L'\\';
    wmemcpy(directory + cursor, build_id_wide, id_length + 1);
  }

  wchar_t launcher_path[32768];
  wchar_t loader_path[32768];
  if (!ensure_directory(directory) ||
      !join_path(launcher_path, 32768, directory, L"all-craft-launcher.exe") ||
      !join_path(loader_path, 32768, directory, L"WebView2Loader.dll")) {
    CloseHandle(self);
    show_error(L"启动失败，请重新下载。");
    return 1;
  }

  if (!file_matches_size(launcher_path, footer.launcher_size) ||
      !file_matches_size(loader_path, footer.dll_size)) {
    if (!extract_payload(self, launcher_offset, footer.launcher_size, launcher_path) ||
        !extract_payload(self, dll_offset, footer.dll_size, loader_path)) {
      CloseHandle(self);
      show_error(L"启动失败，请重新下载。");
      return 1;
    }
  }
  CloseHandle(self);

  if (!SetEnvironmentVariableW(L"ACL_SFX_ROOT", self_directory) ||
      !SetEnvironmentVariableW(L"ACL_SFX_PATH", self_path)) {
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  wchar_t *child_command_line = build_child_command_line(launcher_path);
  if (child_command_line == NULL) {
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  STARTUPINFOW startup;
  ZeroMemory(&startup, sizeof(startup));
  startup.cb = sizeof(startup);
  PROCESS_INFORMATION process;
  ZeroMemory(&process, sizeof(process));
  SetCurrentDirectoryW(self_directory);
  const BOOL started = CreateProcessW(
    launcher_path,
    child_command_line,
    NULL,
    NULL,
    FALSE,
    0,
    NULL,
    self_directory,
    &startup,
    &process
  );
  HeapFree(GetProcessHeap(), 0, child_command_line);
  if (!started) {
    show_error(L"启动失败，请重新下载。");
    return 1;
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return 0;
}
