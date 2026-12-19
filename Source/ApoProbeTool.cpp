// ApoProbeTool v0.1.7 - register/unregister ApoProbe APO on ONE capture endpoint.
// Safety policy for this prototype:
//  - Only EMPTY slots of the chosen mode are used. Existing driver APOs are never
//    overwritten (no child-APO wrapping yet), so install refuses if all occupied.
//  - Every registry value we touch is backed up first (registry + text file),
//    and uninstall restores the exact original bytes / absence.
//  - DisableProtectedAudioDG is restored to its previous state on uninstall.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <objbase.h>
#include <audioenginebaseapo.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>
#include <cmath>
#include <fcntl.h>
#include <io.h>

static const wchar_t* kClsidText = L"{3A9A749C-9BD2-4CCF-AC07-F222D7A37A4B}";
static const wchar_t* kAppKey = L"SOFTWARE\\LatencyProbeApoProbe";
static const wchar_t* kBackupKey = L"SOFTWARE\\LatencyProbeApoProbe\\Backup";
static const wchar_t* kCaptureRoot =
    L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Capture";
static const wchar_t* kFxFmt = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d}";
static const wchar_t* kModesFmt = L"{d3993a3f-99c2-4402-b5ec-a92a0367664b}";
static const wchar_t* kEffectPackFmt = L"{c876062a-a276-4ed6-b15b-3962e69007f8}";
static const wchar_t* kDisableSysFxName = L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5";

struct SlotInfo { const wchar_t* name; int pid; };
// pid 5/6/7 = SFX/MFX/EFX (Win8.1+), pid 1/2 = LFX/GFX (legacy).
// v0.1.6: on Windows 11 24H2+ many CAPTURE endpoints reportedly only adopt
// an APO installed as LFX/GFX; SFX+EFX (v0.1.5) never entered the graph on
// the test PC, so LFX+GFX is now an install choice (see RESEARCH.md).
static const SlotInfo kSlots[] = {{L"SFX", 5}, {L"MFX", 6}, {L"EFX", 7},
                                  {L"LFX", 1}, {L"GFX", 2}};
static const int kSlotCount = 5;

struct RegValue {
    bool exists = false;
    DWORD type = 0;
    std::vector<BYTE> data;
};

static std::wstring FxValueName(int pid) {
    wchar_t buf[128]; swprintf_s(buf, L"%s,%d", kFxFmt, pid); return buf;
}
static std::wstring ModesValueName(int pid) {
    wchar_t buf[128]; swprintf_s(buf, L"%s,%d", kModesFmt, pid); return buf;
}
static std::wstring EndpointFxKey(const std::wstring& guid) {
    return std::wstring(kCaptureRoot) + L"\\" + guid + L"\\FxProperties";
}

static bool ReadValue(HKEY root, const std::wstring& sub, const wchar_t* name, RegValue& out) {
    out = RegValue{};
    HKEY key = nullptr;
    LSTATUS s = RegOpenKeyExW(root, sub.c_str(), 0, KEY_QUERY_VALUE, &key);
    if (s == ERROR_FILE_NOT_FOUND) return true; // key absent = value absent
    if (s != ERROR_SUCCESS) return false;       // unreadable != absent
    for (int attempt = 0; attempt < 3; ++attempt) {
        DWORD type = 0, size = 0;
        s = RegQueryValueExW(key, name, nullptr, &type, nullptr, &size);
        if (s == ERROR_FILE_NOT_FOUND) { RegCloseKey(key); return true; }
        if (s != ERROR_SUCCESS) { RegCloseKey(key); return false; }
        std::vector<BYTE> data(size);
        DWORD actual = size;
        s = RegQueryValueExW(key, name, nullptr, &type,
                             size ? data.data() : nullptr, &actual);
        if (s == ERROR_MORE_DATA) continue; // value grew; retry with fresh size
        if (s != ERROR_SUCCESS) { RegCloseKey(key); return false; }
        data.resize(actual);
        out.exists = true; out.type = type; out.data = data;
        RegCloseKey(key);
        return true;
    }
    RegCloseKey(key);
    return false;
}
static bool WriteValue(HKEY root, const std::wstring& sub, const wchar_t* name,
                       DWORD type, const BYTE* data, DWORD size) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, sub.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    LSTATUS s = RegSetValueExW(key, name, 0, type, data, size);
    RegCloseKey(key);
    return s == ERROR_SUCCESS;
}
static bool WriteString(HKEY root, const std::wstring& sub, const wchar_t* name, const std::wstring& v) {
    return WriteValue(root, sub, name, REG_SZ, (const BYTE*)v.c_str(),
                      (DWORD)(v.size() + 1) * sizeof(wchar_t));
}
static bool WriteDword(HKEY root, const std::wstring& sub, const wchar_t* name, DWORD v) {
    return WriteValue(root, sub, name, REG_DWORD, (const BYTE*)&v, sizeof(v));
}
static bool DeleteValue(HKEY root, const std::wstring& sub, const wchar_t* name) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub.c_str(), 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) return true;
    LSTATUS s = RegDeleteValueW(key, name);
    RegCloseKey(key);
    return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND;
}
static bool RestoreValue(HKEY root, const std::wstring& sub, const wchar_t* name, const RegValue& v) {
    if (!v.exists) return DeleteValue(root, sub, name);
    return WriteValue(root, sub, name, v.type, v.data.data(), (DWORD)v.data.size());
}
static std::wstring ReadStringValue(HKEY root, const std::wstring& sub, const wchar_t* name) {
    RegValue v;
    if (!ReadValue(root, sub, name, v) || !v.exists) return L"";
    if ((v.type == REG_SZ || v.type == REG_EXPAND_SZ) && v.data.size() >= sizeof(wchar_t)) {
        // REG_SZ is not guaranteed NUL-terminated; bound by byte length.
        std::wstring text((const wchar_t*)v.data.data(),
                          v.data.size() / sizeof(wchar_t));
        size_t nul = text.find(L'\0');
        if (nul != std::wstring::npos) text.resize(nul);
        return text;
    }
    return L"";
}
static DWORD ReadDwordValue(HKEY root, const std::wstring& sub, const wchar_t* name, DWORD fallback) {
    RegValue v;
    if (!ReadValue(root, sub, name, v) || !v.exists || v.data.size() < 4) return fallback;
    DWORD d = 0; memcpy(&d, v.data.data(), 4); return d;
}

// Parse a CLSID stored as REG_SZ "{...}" or REG_BINARY PROPVARIANT VT_CLSID.
static std::wstring ParseClsidValue(const RegValue& v) {
    if (!v.exists) return L"";
    if ((v.type == REG_SZ || v.type == REG_EXPAND_SZ) && v.data.size() >= sizeof(wchar_t)) {
        std::wstring text((const wchar_t*)v.data.data(),
                          v.data.size() / sizeof(wchar_t));
        size_t nul = text.find(L'\0');
        if (nul != std::wstring::npos) text.resize(nul);
        return text;
    }
    if (v.type == REG_BINARY && v.data.size() >= 24) {
        DWORD vt = 0; memcpy(&vt, v.data.data(), 4);
        if ((vt & 0xFFFF) == 72 /*VT_CLSID*/) {
            GUID g; memcpy(&g, v.data.data() + 8, sizeof(g));
            wchar_t buf[64];
            if (StringFromGUID2(g, buf, 64) > 0) return buf;
        }
    }
    return L"(unknown format)";
}
static bool IsOurClsid(const std::wstring& s) {
    return _wcsicmp(s.c_str(), kClsidText) == 0;
}
// Build REG_BINARY PROPVARIANT VT_CLSID payload for our CLSID.
[[maybe_unused]] static std::vector<BYTE> ClsidPropVariant() {
    std::vector<BYTE> b(24, 0);
    DWORD vt = 72; memcpy(b.data(), &vt, 4);
    GUID g{};
    CLSIDFromString(kClsidText, &g);
    memcpy(b.data() + 8, &g, sizeof(g));
    return b;
}
// Processing modes are stored as REG_MULTI_SZ of GUID strings
// (PKEY_*_ProcessingModes_Supported_For_Streaming is VT_VECTOR|VT_LPWSTR).
static std::vector<BYTE> ModesMultiSz() {
    static const wchar_t* kModes[] = {
        L"{C18E2F7E-933D-4965-B7D1-1EEF228D2AF3}", // DEFAULT
        L"{98951333-B9CD-48B1-A0A3-FF40682D73F7}", // COMMUNICATIONS
        L"{4780004E-7133-41D8-8C74-660DADD2C0EE}", // MEDIA
        // SPEECH: capture endpoints / mic test / voice apps may open in
        // speech mode; v0.1.3 did not declare it, so the APO could be left
        // out of the graph for those streams (hypothesis, see RESEARCH.md).
        L"{FC1CFC9B-B9D6-4CFA-B5E0-4BB2166878B2}", // SPEECH
        L"{B26FEB0D-EC94-477C-9494-D1AB8E753F6E}", // MOVIE
        // RAW: raw streams bypass SFX/MFX, but the endpoint (EFX) slot is
        // endpoint-specific always-on processing. Declaring RAW support is
        // what should keep an EFX APO in the path for raw-mode apps
        // (Discord etc. are reported to open raw; hypothesis, see RESEARCH.md).
        L"{9E90EA20-B493-4FD1-A1A8-7E1361A956CF}", // RAW
    };
    std::wstring all;
    for (auto* m : kModes) { all += m; all.push_back(L'\0'); }
    all.push_back(L'\0');
    std::vector<BYTE> b(all.size() * sizeof(wchar_t));
    memcpy(b.data(), all.data(), b.size());
    return b;
}

struct Endpoint {
    std::wstring guid;
    std::wstring name;
    DWORD state = 0;
    std::wstring slotClsid[5];
    std::wstring legacyClsid[4];
    bool compositePresent = false;
    bool readError = false;
};

static std::vector<Endpoint> ListEndpoints() {
    std::vector<Endpoint> result;
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kCaptureRoot, 0, KEY_ENUMERATE_SUB_KEYS, &root) != ERROR_SUCCESS)
        return result;
    for (DWORD i = 0;; ++i) {
        wchar_t sub[256]; DWORD len = 256;
        if (RegEnumKeyExW(root, i, sub, &len, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break;
        Endpoint ep;
        ep.guid = sub;
        std::wstring base = std::wstring(kCaptureRoot) + L"\\" + ep.guid;
        ep.state = ReadDwordValue(HKEY_LOCAL_MACHINE, base, L"DeviceState", 0);
        std::wstring props = base + L"\\Properties";
        ep.name = ReadStringValue(HKEY_LOCAL_MACHINE, props, L"{a45c254e-df1c-4efd-8020-67d146a850e0},14");
        if (ep.name.empty())
            ep.name = ReadStringValue(HKEY_LOCAL_MACHINE, props, L"{a45c254e-df1c-4efd-8020-67d146a850e0},2");
        if (ep.name.empty()) ep.name = L"(名前なし)";
        std::wstring fx = EndpointFxKey(ep.guid);
        for (int s = 0; s < kSlotCount; ++s) {
            RegValue v;
            if (!ReadValue(HKEY_LOCAL_MACHINE, fx, FxValueName(kSlots[s].pid).c_str(), v))
                ep.readError = true;
            ep.slotClsid[s] = ParseClsidValue(v);
        }
        // Legacy APO slots are ,1 (LFX) and ,2 (GFX) only; ,0 is
        // PKEY_FX_Association, not an APO, and must not block install.
        for (int s = 1; s <= 2; ++s) {
            RegValue v;
            if (!ReadValue(HKEY_LOCAL_MACHINE, fx, FxValueName(s).c_str(), v))
                ep.readError = true;
            ep.legacyClsid[s] = ParseClsidValue(v);
        }
        for (int pid : {13, 14, 15}) {
            RegValue v;
            ReadValue(HKEY_LOCAL_MACHINE, fx, FxValueName(pid).c_str(), v);
            if (v.exists) ep.compositePresent = true;
        }
        result.push_back(ep);
    }
    RegCloseKey(root);
    return result;
}

static const wchar_t* StateText(DWORD s) {
    switch (s) {
        case 1: return L"有効";
        case 2: return L"無効";
        case 4: return L"接続なし";
        case 8: return L"抜かれている";
        default: return L"不明";
    }
}
static void PrintEndpoints(const std::vector<Endpoint>& eps) {
    wprintf(L"録音デバイス一覧（%zu件）\n", eps.size());
    for (size_t i = 0; i < eps.size(); ++i) {
        const Endpoint& ep = eps[i];
        wprintf(L"[%zu] %s  (%s)  %s\n", i + 1, ep.name.c_str(), StateText(ep.state), ep.guid.c_str());
        for (int s = 0; s < kSlotCount; ++s)
            wprintf(L"     %s: %s\n", kSlots[s].name,
                    ep.slotClsid[s].empty() ? L"(空き)" : ep.slotClsid[s].c_str());
        // LFX/GFX (,1/,2) are shown in the slot lines above (v0.1.6).
        if (ep.readError)
            wprintf(L"     ※一部の値を読めませんでした（空き判定は信用できません）\n");
        if (ep.compositePresent)
            wprintf(L"     ※CompositeFX(,13/,14/,15)あり。従来スロットが無視される可能性あり\n");
    }
}

static bool IsAdmin() {
    BOOL admin = FALSE;
    PSID group = nullptr;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid(&authority, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                 DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &group)) {
        CheckTokenMembership(nullptr, group, &admin);
        FreeSid(group);
    }
    return admin != FALSE;
}

static std::wstring ExeDir() {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring p = path;
    size_t pos = p.find_last_of(L"\\/");
    return pos == std::wstring::npos ? L"." : p.substr(0, pos);
}
static std::wstring ProgramDataDir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"ProgramData", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"C:\\ProgramData\\LatencyProbeApoProbe";
    return std::wstring(buf) + L"\\LatencyProbeApoProbe";
}
// v0.1.4: the DLL itself lives under Program Files (admin-only writes, like
// Equalizer APO), not ProgramData. A DLL in a folder writable by the audio
// service account / standard users may be refused by the protected audiodg
// even with DisableProtectedAudioDG=1 (hypothesis). Log stays in ProgramData.
static std::wstring DllDir() {
    wchar_t buf[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"ProgramFiles", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"C:\\Program Files\\LatencyProbeApoProbe";
    return std::wstring(buf) + L"\\LatencyProbeApoProbe";
}
static std::wstring InstalledDllPath() { return DllDir() + L"\\ApoProbe.dll"; }

// --- Log writability -------------------------------------------------------
// audiodg.exe runs as Local Service (S-1-5-19). The folder/log are created by
// this tool running as administrator, so the inherited DACL may not let
// audiodg append to apo.log (APO loaded but no log lines). Grant the dedicated
// folder and log file explicitly: SYSTEM / Administrators / Local Service get
// full access, authenticated users get read (so the log can be opened without
// elevation). Failure is a warning only; it must never block install.
// ConvertStringSecurityDescriptorToSecurityDescriptorW (sddl.h) and
// SetNamedSecurityInfoW (aclapi.h) are both in advapi32, already linked.
static bool ApplyLogDacl(const std::wstring& path, bool isDirectory, DWORD& error) {
    const wchar_t* sddl = isDirectory
        ? L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FA;;;S-1-5-19)(A;OICI;GRGX;;;AU)"
        : L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;S-1-5-19)(A;;GR;;;AU)";
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl, SDDL_REVISION_1, &sd, nullptr)) {
        error = GetLastError();
        return false;
    }
    BOOL daclPresent = FALSE, daclDefaulted = FALSE;
    PACL dacl = nullptr;
    bool ok = GetSecurityDescriptorDacl(sd, &daclPresent, &dacl, &daclDefaulted) != FALSE &&
              daclPresent != FALSE && dacl != nullptr;
    if (ok) {
        std::wstring mutablePath = path; // SetNamedSecurityInfoW takes LPWSTR
        error = SetNamedSecurityInfoW(&mutablePath[0], SE_FILE_OBJECT,
                                      DACL_SECURITY_INFORMATION |
                                          PROTECTED_DACL_SECURITY_INFORMATION,
                                      nullptr, nullptr, dacl, nullptr);
        ok = (error == ERROR_SUCCESS);
    } else {
        error = GetLastError();
    }
    LocalFree(sd);
    return ok;
}

// Create the folder + apo.log if needed and make both writable by audiodg.
// If ApoProbe.dll already exists in the folder, its DACL is fixed too (a DLL
// audiodg cannot read/execute never loads, which also yields no log lines).
// Prints what happened; returns true only if both DACLs were applied.
// Note: this creates apo.log itself, so the file merely existing afterwards
// is not proof the APO ran -- Initialize / LockForProcess lines are.
static bool EnsureLogWritable(bool quiet = false) {
    std::wstring dir = ProgramDataDir();
    std::wstring log = dir + L"\\apo.log";
    if (!CreateDirectoryW(dir.c_str(), nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        wprintf(L"警告: ログ用フォルダを作れませんでした（エラー%lu）: %s\n",
                GetLastError(), dir.c_str());
        return false;
    }
    HANDLE h = CreateFileW(log.c_str(), FILE_APPEND_DATA,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        wprintf(L"警告: apo.logを作れませんでした（エラー%lu）: %s\n",
                GetLastError(), log.c_str());
    else
        CloseHandle(h);
    DWORD dirErr = ERROR_SUCCESS, logErr = ERROR_SUCCESS, dllErr = ERROR_SUCCESS;
    bool dirOk = ApplyLogDacl(dir, true, dirErr);
    bool logOk = ApplyLogDacl(log, false, logErr);
    std::wstring dll = dir + L"\\ApoProbe.dll";
    bool dllPresent = GetFileAttributesW(dll.c_str()) != INVALID_FILE_ATTRIBUTES;
    bool dllOk = !dllPresent || ApplyLogDacl(dll, false, dllErr);
    if (dirOk && logOk && dllOk) {
        if (!quiet)
            wprintf(L"ログ書込権限: フォルダとapo.log%sにLocal Service（audiodg）への許可を設定しました。\n",
                    dllPresent ? L"とApoProbe.dll" : L"");
        return true;
    }
    wprintf(L"警告: 権限を設定できませんでした（フォルダ=エラー%lu、apo.log=エラー%lu、DLL=エラー%lu）。\n"
            L"      管理者として実行しているか確認してください。処理自体は続けます。\n",
            dirErr, logErr, dllErr);
    return false;
}

// Create the Program Files DLL folder with admin-only writes:
// SYSTEM/Administrators full, Local Service + Authenticated Users read/exec
// only (audiodg must load the DLL but must not be able to replace it).
static bool EnsureDllDir() {
    std::wstring dir = DllDir();
    if (!CreateDirectoryW(dir.c_str(), nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        wprintf(L"警告: DLL用フォルダを作れませんでした（エラー%lu）: %s\n",
                GetLastError(), dir.c_str());
        return false;
    }
    PSECURITY_DESCRIPTOR sd = nullptr;
    const wchar_t* sddl =
        L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;GRGX;;;S-1-5-19)(A;OICI;GRGX;;;AU)";
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl, SDDL_REVISION_1, &sd, nullptr)) {
        wprintf(L"警告: DLLフォルダの権限を設定できませんでした（エラー%lu）。処理は続けます。\n",
                GetLastError());
        return false;
    }
    BOOL present = FALSE, defaulted = FALSE;
    PACL dacl = nullptr;
    bool ok = GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted) != FALSE &&
              present != FALSE && dacl != nullptr;
    DWORD err = ERROR_SUCCESS;
    if (ok) {
        std::wstring mutableDir = dir;
        err = SetNamedSecurityInfoW(&mutableDir[0], SE_FILE_OBJECT,
                                    DACL_SECURITY_INFORMATION |
                                        PROTECTED_DACL_SECURITY_INFORMATION,
                                    nullptr, nullptr, dacl, nullptr);
        ok = (err == ERROR_SUCCESS);
    }
    LocalFree(sd);
    if (!ok)
        wprintf(L"警告: DLLフォルダの権限を設定できませんでした（エラー%lu）。処理は続けます。\n", err);
    return ok;
}

// CopyFileW keeps an existing destination file's DACL on overwrite, so set
// the DLL file's DACL explicitly (admin write, Local Service read/exec).
static void ApplyDllFileDacl(const std::wstring& dllPath) {
    PSECURITY_DESCRIPTOR sd = nullptr;
    const wchar_t* sddl =
        L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;GRGX;;;S-1-5-19)(A;;GRGX;;;AU)";
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            sddl, SDDL_REVISION_1, &sd, nullptr))
        return;
    BOOL present = FALSE, defaulted = FALSE;
    PACL dacl = nullptr;
    if (GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted) && present && dacl) {
        std::wstring mutablePath = dllPath;
        SetNamedSecurityInfoW(&mutablePath[0], SE_FILE_OBJECT,
                              DACL_SECURITY_INFORMATION |
                                  PROTECTED_DACL_SECURITY_INFORMATION,
                              nullptr, nullptr, dacl, nullptr);
    }
    LocalFree(sd);
}

// --- status display helpers -------------------------------------------------
static const wchar_t* RegTypeName(DWORD type) {
    switch (type) {
        case REG_SZ: return L"REG_SZ";
        case REG_EXPAND_SZ: return L"REG_EXPAND_SZ";
        case REG_BINARY: return L"REG_BINARY";
        case REG_DWORD: return L"REG_DWORD";
        case REG_MULTI_SZ: return L"REG_MULTI_SZ";
        case REG_QWORD: return L"REG_QWORD";
        default: return L"その他";
    }
}
static bool DwordFromValue(const RegValue& v, DWORD& out) {
    if (!v.exists || v.data.size() < sizeof(DWORD)) return false;
    memcpy(&out, v.data.data(), sizeof(DWORD));
    return true;
}
// Prints "label: なし / (読めない) / あり（型=..., サイズ=...バイト）" with no newline,
// so the caller can append the interpreted value on the same line.
static void PrintValueHead(const wchar_t* label, bool readOk, const RegValue& v) {
    if (!readOk) { wprintf(L"%s: (読めない)", label); return; }
    if (!v.exists) { wprintf(L"%s: なし", label); return; }
    wprintf(L"%s: あり（型=%s、サイズ=%zuバイト）", label, RegTypeName(v.type), v.data.size());
}
static bool FileSizeOf(const std::wstring& path, ULONGLONG& size) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;
    if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) return false;
    size = ((ULONGLONG)data.nFileSizeHigh << 32) | (ULONGLONG)data.nFileSizeLow;
    return true;
}
static bool RegKeyExists(const std::wstring& sub) {
    HKEY key = nullptr;
    LSTATUS s = RegOpenKeyExW(HKEY_LOCAL_MACHINE, sub.c_str(), 0, KEY_QUERY_VALUE, &key);
    if (s != ERROR_SUCCESS) return false;
    RegCloseKey(key);
    return true;
}
static std::vector<std::wstring> MultiSzStrings(const RegValue& v) {
    std::vector<std::wstring> result;
    if (!v.exists || (v.type != REG_MULTI_SZ && v.type != REG_SZ)) return result;
    size_t count = v.data.size() / sizeof(wchar_t);
    const wchar_t* p = (const wchar_t*)v.data.data();
    size_t start = 0;
    for (size_t i = 0; i < count; ++i) {
        if (p[i] != L'\0') continue;
        if (i == start) break; // empty string = end of MULTI_SZ
        result.emplace_back(p + start, i - start);
        start = i + 1;
    }
    return result;
}
static const wchar_t* ModeFriendlyName(const std::wstring& guid) {
    if (_wcsicmp(guid.c_str(), L"{C18E2F7E-933D-4965-B7D1-1EEF228D2AF3}") == 0) return L"DEFAULT";
    if (_wcsicmp(guid.c_str(), L"{98951333-B9CD-48B1-A0A3-FF40682D73F7}") == 0) return L"COMMUNICATIONS";
    if (_wcsicmp(guid.c_str(), L"{4780004E-7133-41D8-8C74-660DADD2C0EE}") == 0) return L"MEDIA";
    if (_wcsicmp(guid.c_str(), L"{9E90EA20-B493-4FD1-A1A8-7E1361A956CF}") == 0) return L"RAW";
    if (_wcsicmp(guid.c_str(), L"{FC1CFC9B-B9D6-4CFA-B5E0-4BB2166878B2}") == 0) return L"SPEECH";
    if (_wcsicmp(guid.c_str(), L"{B26FEB0D-EC94-477C-9494-D1AB8E753F6E}") == 0) return L"MOVIE";
    return L"その他モード";
}


// --- status expansion helpers (v0.1.4) --------------------------------------
static std::wstring TruncateText(const std::wstring& text, size_t maxLen) {
    if (text.size() <= maxLen) return text;
    return text.substr(0, maxLen) + L"…(省略)";
}
// One-line interpretation of a registry value for status display. Long values
// are truncated; the caller prints name/type/size separately.
static std::wstring InterpretValue(const RegValue& v) {
    if (!v.exists) return L"";
    DWORD dwordVal = 0;
    if ((v.type == REG_DWORD || v.type == REG_BINARY) && v.data.size() == sizeof(DWORD) &&
        DwordFromValue(v, dwordVal) && v.type == REG_DWORD)
        return L"値=" + std::to_wstring(dwordVal);
    if (v.type == REG_MULTI_SZ) {
        auto items = MultiSzStrings(v);
        std::wstring out = L"値=[";
        for (size_t i = 0; i < items.size() && i < 6; ++i) {
            if (i) out += L", ";
            out += TruncateText(items[i], 48);
            const wchar_t* mode = ModeFriendlyName(items[i]);
            if (wcscmp(mode, L"その他モード") != 0) { out += L"("; out += mode; out += L")"; }
        }
        if (items.size() > 6) out += L", …(他" + std::to_wstring(items.size() - 6) + L"件)";
        out += L"]";
        return out;
    }
    if (v.type == REG_SZ || v.type == REG_EXPAND_SZ) {
        if (v.data.size() < sizeof(wchar_t)) return L"値=(空)";
        std::wstring text((const wchar_t*)v.data.data(),
                          v.data.size() / sizeof(wchar_t));
        size_t nul = text.find(L'\0');
        if (nul != std::wstring::npos) text.resize(nul);
        std::wstring out = L"値=" + TruncateText(text, 80);
        if (IsOurClsid(text)) out += L"（ApoProbe）";
        return out;
    }
    if (v.type == REG_BINARY) {
        std::wstring clsid = ParseClsidValue(v);
        if (clsid != L"(unknown format)" && !clsid.empty())
            return L"値=" + clsid + (IsOurClsid(clsid) ? L"（ApoProbe）" : L"");
        if (v.data.size() == sizeof(DWORD) && DwordFromValue(v, dwordVal))
            return L"値=" + std::to_wstring(dwordVal) + L"（DWORDとして）";
        std::wstring out = L"値=hex:";
        wchar_t b[4];
        for (size_t i = 0; i < v.data.size() && i < 16; ++i) {
            swprintf_s(b, L"%02x", v.data[i]);
            out += b;
        }
        if (v.data.size() > 16) out += L"…(省略)";
        return out;
    }
    if (v.type == REG_QWORD && v.data.size() == 8) {
        unsigned long long q = 0;
        memcpy(&q, v.data.data(), 8);
        return L"値=" + std::to_wstring(q);
    }
    return L"";
}
static void PrintOsBuild() {
    const wchar_t* key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    std::wstring display = ReadStringValue(HKEY_LOCAL_MACHINE, key, L"DisplayVersion");
    std::wstring build = ReadStringValue(HKEY_LOCAL_MACHINE, key, L"CurrentBuildNumber");
    RegValue ubrV;
    DWORD ubr = 0;
    bool haveUbr = ReadValue(HKEY_LOCAL_MACHINE, key, L"UBR", ubrV) && DwordFromValue(ubrV, ubr);
    wprintf(L"OS: DisplayVersion=%s  CurrentBuildNumber=%s%s\n",
            display.empty() ? L"(なし)" : display.c_str(),
            build.empty() ? L"(なし)" : build.c_str(),
            haveUbr ? (L"  UBR=" + std::to_wstring(ubr)).c_str() : L"");
}
// Every value under the endpoint's FxProperties (name / type / size / value).
static void PrintAllFxValues(const std::wstring& guid) {
    std::wstring fxKey = EndpointFxKey(guid);
    wprintf(L"FxProperties全値一覧（%s）:\n", fxKey.c_str());
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, fxKey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        wprintf(L"  (キーを開けませんでした)\n");
        return;
    }
    for (DWORD i = 0;; ++i) {
        wchar_t name[512];
        DWORD nameLen = 512, type = 0, dataSize = 0;
        LSTATUS st = RegEnumValueW(key, i, name, &nameLen, nullptr, &type, nullptr, &dataSize);
        if (st == ERROR_NO_MORE_ITEMS) break;
        if (st != ERROR_SUCCESS) {
            wprintf(L"  (列挙エラー%ldで打ち切り)\n", (long)st);
            break;
        }
        std::wstring valueName(name, nameLen);
        RegValue v;
        bool readOk = ReadValue(HKEY_LOCAL_MACHINE, fxKey, valueName.c_str(), v);
        wprintf(L"  %s: 型=%s、サイズ=%luバイト%s%s\n",
                valueName.empty() ? L"(既定値)" : valueName.c_str(),
                RegTypeName(type), dataSize,
                readOk ? L" " : L" (読めない)",
                readOk ? InterpretValue(v).c_str() : L"");
    }
    RegCloseKey(key);
}
// UserSelectedEffectPack / LastSet under the endpoint's Properties key.
static void PrintEffectPackValues(const std::wstring& guid) {
    std::wstring propsKey = std::wstring(kCaptureRoot) + L"\\" + guid + L"\\Properties";
    const struct { const wchar_t* label; int pid; } items[] = {
        {L"UserSelectedEffectPack", 2}, {L"LastSet", 3}};
    for (const auto& item : items) {
        wchar_t name[128];
        swprintf_s(name, L"%s,%d", kEffectPackFmt, item.pid);
        RegValue v;
        bool readOk = ReadValue(HKEY_LOCAL_MACHINE, propsKey, name, v);
        wchar_t label[160];
        swprintf_s(label, L"%s（%s）", item.label, name);
        PrintValueHead(label, readOk, v);
        if (readOk && v.exists) wprintf(L" %s", InterpretValue(v).c_str());
        wprintf(L"\n");
    }
}

// v0.1.6 diagnostics: decode LastSetEffectPack and inventory registered
// Effect Packs, so "which pack does audiosrv think is active" is visible in
// one screenshot. LastSet is either a REG_SZ GUID or a 36-byte blob whose
// bytes 8..23 hold the GUID (little-endian fields). The sentinel
// {00D5B26C-4D0F-4A83-BB69-C2F12DC5FB10} means Device Default Effects.
static std::wstring GuidFromBytes(const BYTE* b) {
    wchar_t buf[64];
    swprintf_s(buf, L"{%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
               b[3], b[2], b[1], b[0], b[5], b[4], b[7], b[6],
               b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
    return buf;
}
static void PrintEffectPackDiagnosis(const std::wstring& guid) {
    std::wstring propsKey = std::wstring(kCaptureRoot) + L"\\" + guid + L"\\Properties";
    wchar_t name[128];
    swprintf_s(name, L"%s,3", kEffectPackFmt);
    RegValue v;
    if (ReadValue(HKEY_LOCAL_MACHINE, propsKey, name, v) && v.exists) {
        std::wstring decoded;
        if (v.type == REG_BINARY && v.data.size() >= 24)
            decoded = GuidFromBytes(v.data.data() + 8);
        else if ((v.type == REG_SZ || v.type == REG_EXPAND_SZ) &&
                 v.data.size() >= sizeof(wchar_t)) {
            decoded.assign((const wchar_t*)v.data.data(),
                           v.data.size() / sizeof(wchar_t));
            size_t nul = decoded.find(L'\0');
            if (nul != std::wstring::npos) decoded.resize(nul);
        }
        if (!decoded.empty())
            wprintf(L"LastSetEffectPack解読: %s%s\n", decoded.c_str(),
                    _wcsicmp(decoded.c_str(),
                             L"{00D5B26C-4D0F-4A83-BB69-C2F12DC5FB10}") == 0
                        ? L"（Device Default Effects＝ドライバ既定）"
                        : L" ※ドライバ既定以外のEffect Packが有効です");
    }
    // Registered Effect Packs live under the AudioProcessingObject device
    // setup class. List name/GUID/apply flags (read-only).
    const wchar_t* classKey =
        L"SYSTEM\\CurrentControlSet\\Control\\Class\\{5989fce8-9cd0-467d-8a6a-5419e31529d4}";
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, classKey, 0,
                      KEY_ENUMERATE_SUB_KEYS, &root) != ERROR_SUCCESS) {
        wprintf(L"登録Effect Pack: クラスキーを開けませんでした\n");
        return;
    }
    int found = 0;
    for (DWORD i = 0;; ++i) {
        wchar_t sub[256]; DWORD len = 256;
        if (RegEnumKeyExW(root, i, sub, &len, nullptr, nullptr, nullptr,
                          nullptr) != ERROR_SUCCESS) break;
        if (len != 4) continue; // driver instances are 0000, 0001, ...
        std::wstring drvKey = std::wstring(classKey) + L"\\" + sub;
        std::wstring regKey = drvKey + L"\\EffectPackRegistration";
        HKEY reg = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, regKey.c_str(), 0,
                          KEY_ENUMERATE_SUB_KEYS, &reg) != ERROR_SUCCESS)
            continue;
        for (DWORD j = 0;; ++j) {
            wchar_t pack[256]; DWORD plen = 256;
            if (RegEnumKeyExW(reg, j, pack, &plen, nullptr, nullptr, nullptr,
                              nullptr) != ERROR_SUCCESS) break;
            std::wstring packKey = regKey + L"\\" + pack;
            std::wstring packName = ReadStringValue(
                HKEY_LOCAL_MACHINE, packKey,
                L"{B725F130-47EF-101A-A5F1-02608C9EEBAC},10");
            std::wstring fxKey2 = packKey + L"\\FxProperties";
            auto flag = [&](int pid) {
                wchar_t vn[128];
                swprintf_s(vn, L"%s,%d", kFxFmt, pid);
                RegValue fv; DWORD d = 0;
                return (ReadValue(HKEY_LOCAL_MACHINE, fxKey2, vn, fv) &&
                        DwordFromValue(fv, d)) ? (int)d : -1;
            };
            wprintf(L"登録Effect Pack: %s %s（USB=%d Capture=%d Render=%d 既定要求=%d）\n",
                    packName.empty() ? L"(名前なし)" : packName.c_str(), pack,
                    flag(31), flag(33), flag(32), flag(34));
            ++found;
        }
        RegCloseKey(reg);
    }
    RegCloseKey(root);
    if (found == 0) wprintf(L"登録Effect Pack: なし\n");
    // Memory integrity (HVCI) state: unsigned code in protected processes
    // can be blocked when on; shown for diagnosis only, never changed here.
    RegValue hvci;
    DWORD hvciVal = 0;
    bool hvciOk = ReadValue(
        HKEY_LOCAL_MACHINE,
        L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity",
        L"Enabled", hvci);
    if (hvciOk && hvci.exists && DwordFromValue(hvci, hvciVal))
        wprintf(L"メモリ整合性(HVCI): %s\n", hvciVal ? L"オン" : L"オフ");
    else
        wprintf(L"メモリ整合性(HVCI): レジストリ値なし（既定）\n");
}

// Last 10 lines of apo.log (UTF-16LE). Read-only; never creates the file.
static void PrintLogTail(const std::wstring& logPath) {
    HANDLE h = CreateFileW(logPath.c_str(), GENERIC_READ,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        wprintf(L"apo.log末尾: 読めませんでした（エラー%lu。無い場合はまだ作られていません）\n",
                GetLastError());
        return;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size) || size.QuadPart == 0) {
        wprintf(L"apo.log末尾: 0バイト（APOからのログ行はまだありません）\n");
        CloseHandle(h);
        return;
    }
    const LONGLONG kMaxRead = 256 * 1024;
    LONGLONG start = size.QuadPart > kMaxRead ? size.QuadPart - kMaxRead : 0;
    if (start % 2 != 0) ++start; // keep UTF-16 alignment
    LARGE_INTEGER pos{};
    pos.QuadPart = start;
    SetFilePointerEx(h, pos, nullptr, FILE_BEGIN);
    std::vector<BYTE> data((size_t)(size.QuadPart - start));
    DWORD read = 0;
    bool ok = ReadFile(h, data.data(), (DWORD)data.size(), &read, nullptr) != FALSE;
    CloseHandle(h);
    if (!ok) {
        wprintf(L"apo.log末尾: 読み込みに失敗しました（エラー%lu）\n", GetLastError());
        return;
    }
    data.resize(read);
    std::wstring text;
    size_t count = data.size() / sizeof(wchar_t);
    const wchar_t* p = (const wchar_t*)data.data();
    for (size_t i = 0; i < count; ++i) {
        if (i == 0 && start == 0 && p[i] == (wchar_t)0xFEFF) continue; // BOM
        text.push_back(p[i] == L'\0' ? L' ' : p[i]);
    }
    std::vector<std::wstring> lines;
    size_t begin = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] != L'\n') continue;
        std::wstring line = text.substr(begin, i - begin);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (!line.empty()) lines.push_back(line);
        begin = i + 1;
    }
    if (begin < text.size()) {
        std::wstring line = text.substr(begin);
        if (!line.empty() && line.back() == L'\r') line.pop_back();
        if (!line.empty()) lines.push_back(line);
    }
    if (lines.empty()) {
        wprintf(L"apo.log末尾: 行がありません（%lldバイト）\n", (long long)size.QuadPart);
        return;
    }
    size_t from = lines.size() > 10 ? lines.size() - 10 : 0;
    wprintf(L"apo.log末尾%zu行（全%zu行中）:\n", lines.size() - from, lines.size());
    for (size_t i = from; i < lines.size(); ++i)
        wprintf(L"  %s\n", TruncateText(lines[i], 200).c_str());
}

static void RestartAudioService() {
    wprintf(L"Windows Audioサービスを再起動します（一瞬音が止まります）...\n");
    SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT);
    if (!scm) { wprintf(L"  サービスを開けませんでした。PCを再起動してください。\n"); return; }
    SC_HANDLE svc = OpenServiceW(scm, L"Audiosrv", SERVICE_STOP | SERVICE_START | SERVICE_QUERY_STATUS);
    if (!svc) { wprintf(L"  Audiosrvを開けませんでした。PCを再起動してください。\n"); CloseServiceHandle(scm); return; }
    SERVICE_STATUS status{};
    bool stopped = false;
    if (ControlService(svc, SERVICE_CONTROL_STOP, &status)) {
        for (int i = 0; i < 50; ++i) {
            if (!QueryServiceStatus(svc, &status)) break;
            if (status.dwCurrentState == SERVICE_STOPPED) { stopped = true; break; }
            Sleep(200);
        }
    } else if (QueryServiceStatus(svc, &status) && status.dwCurrentState == SERVICE_STOPPED) {
        stopped = true;
    }
    if (!stopped) {
        wprintf(L"  Audiosrvを止められませんでした。設定を反映するにはPCを再起動してください。\n");
        CloseServiceHandle(svc); CloseServiceHandle(scm); return;
    }
    if (!StartServiceW(svc, 0, nullptr)) {
        wprintf(L"  Audiosrvを開始できませんでした（エラー%lu）。PCを再起動してください。\n", GetLastError());
        CloseServiceHandle(svc); CloseServiceHandle(scm); return;
    }
    for (int i = 0; i < 50; ++i) {
        if (QueryServiceStatus(svc, &status) && status.dwCurrentState == SERVICE_RUNNING) break;
        Sleep(200);
    }
    if (status.dwCurrentState == SERVICE_RUNNING) wprintf(L"  再起動しました。\n");
    else wprintf(L"  開始待ちが終わりませんでした。少し待ってから確認してください。\n");
    CloseServiceHandle(svc);
    CloseServiceHandle(scm);
}

// Backup one value into Backup key as <prefix>Exists/Type/Data.
static bool BackupOne(const wchar_t* prefix, const RegValue& v) {
    std::wstring p = prefix;
    bool ok = WriteDword(HKEY_LOCAL_MACHINE, kBackupKey, (p + L"Exists").c_str(), v.exists ? 1 : 0) &&
              WriteDword(HKEY_LOCAL_MACHINE, kBackupKey, (p + L"Type").c_str(), v.type);
    if (ok && v.exists)
        ok = WriteValue(HKEY_LOCAL_MACHINE, kBackupKey, (p + L"Data").c_str(),
                        REG_BINARY, v.data.data(), (DWORD)v.data.size());
    return ok;
}
static RegValue LoadBackupOne(const wchar_t* prefix) {
    RegValue v;
    std::wstring p = prefix;
    v.exists = ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, (p + L"Exists").c_str(), 0) != 0;
    v.type = ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, (p + L"Type").c_str(), 0);
    RegValue data;
    ReadValue(HKEY_LOCAL_MACHINE, kBackupKey, (p + L"Data").c_str(), data);
    v.data = data.data;
    return v;
}

static bool AlreadyInstalled() {
    return ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, L"Complete", 0) != 0 &&
           !ReadStringValue(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointGuid").empty();
}
static bool IncompleteBackup() {
    return !AlreadyInstalled() &&
           !ReadStringValue(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointGuid").empty();
}

static int CmdList() {
    PrintEndpoints(ListEndpoints());
    return 0;
}

static int CmdStatus() {
    wprintf(L"=== ApoProbe 状態（v0.1.7）===\n");
    PrintOsBuild();

    // Gain (APO reads GainMilli only in Initialize / LockForProcess, and only
    // as REG_DWORD; anything else means it falls back to 1.00).
    RegValue gainV;
    bool gainOk = ReadValue(HKEY_LOCAL_MACHINE, kAppKey, L"GainMilli", gainV);
    DWORD gainMilli = 0;
    if (!gainOk)
        wprintf(L"ゲイン: (読めない)\n");
    else if (!gainV.exists)
        wprintf(L"ゲイン: 1.000（未設定のため既定）\n");
    else if (gainV.type != REG_DWORD || !DwordFromValue(gainV, gainMilli))
        wprintf(L"ゲイン: 型がREG_DWORDでないためAPOは1.000扱い（型=%s、サイズ=%zuバイト）\n",
                RegTypeName(gainV.type), gainV.data.size());
    else
        wprintf(L"ゲイン: %.3f（GainMilli=%lu、型=%s）\n",
                gainMilli / 1000.0, gainMilli, RegTypeName(gainV.type));

    // Unsigned-APO switch.
    RegValue dp;
    bool dpOk = ReadValue(HKEY_LOCAL_MACHINE,
                          L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio",
                          L"DisableProtectedAudioDG", dp);
    PrintValueHead(L"DisableProtectedAudioDG", dpOk, dp);
    DWORD dpVal = 0;
    if (dpOk && DwordFromValue(dp, dpVal))
        wprintf(L" 値=%lu%s", dpVal,
                dpVal == 1 ? L"（未署名APO許可）"
                           : L" ※1でないと未署名APOが読み込まれない可能性があります");
    else if (dpOk && !dp.exists)
        wprintf(L" ※1でないと未署名APOが読み込まれない可能性があります");
    wprintf(L"\n");

    // Install record + endpoint slot / modes / DisableSysFx.
    bool installed = AlreadyInstalled();
    bool incomplete = IncompleteBackup();
    std::wstring guid = ReadStringValue(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointGuid");
    DWORD pid = ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotPid", 5);
    if (installed) {
        wprintf(L"インストール記録: あり  endpoint=%s  名前=%s  スロット=%s（pid=%lu）\n",
                guid.c_str(),
                ReadStringValue(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointName").c_str(),
                ReadStringValue(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotName").c_str(), pid);
        bool found = false;
        for (const Endpoint& ep : ListEndpoints()) {
            if (_wcsicmp(ep.guid.c_str(), guid.c_str()) != 0) continue;
            found = true;
            wprintf(L"対象デバイス現在: %s（%s）%s%s\n", ep.name.c_str(), StateText(ep.state),
                    ep.compositePresent ? L" ※CompositeFXあり" : L"",
                    ep.readError ? L" ※一部読めない値あり" : L"");
            for (int i = 0; i < kSlotCount; ++i)
                wprintf(L"  %s（pid=%d）: %s\n", kSlots[i].name, kSlots[i].pid,
                        ep.slotClsid[i].empty() ? L"(空き)" : ep.slotClsid[i].c_str());
        }
        if (!found)
            wprintf(L"対象デバイス現在: 一覧に見つかりません（取り外し／ドライバ変更の可能性）\n");
    } else if (incomplete) {
        wprintf(L"インストール記録: 不完全（endpoint=%s はあるが完了記録なし）。"
                L"READMEの復旧手順を確認してください。\n", guid.c_str());
    } else {
        wprintf(L"インストール記録: なし（未インストール）\n");
    }

    if (!guid.empty()) {
        std::wstring fxKey = EndpointFxKey(guid);
        DWORD pid2 = ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotPid2", 0);
        for (DWORD slotPid : {pid, pid2}) {
        if (slotPid == 0) continue;
        pid = slotPid;
        RegValue slotV;
        bool slotOk = ReadValue(HKEY_LOCAL_MACHINE, fxKey, FxValueName((int)pid).c_str(), slotV);
        wchar_t slotLabel[64];
        swprintf_s(slotLabel, L"スロット実値（pid=%lu）", pid);
        PrintValueHead(slotLabel, slotOk, slotV);
        if (slotOk && slotV.exists) {
            std::wstring clsid = ParseClsidValue(slotV);
            wprintf(L" 値=%s%s", clsid.c_str(),
                    IsOurClsid(clsid) ? L"（ApoProbe）" : L" ※ApoProbeではありません");
        }
        wprintf(L"\n");
        if (slotOk && installed && !IsOurClsid(ParseClsidValue(slotV)))
            wprintf(L"※スロットが書き換わっています（ドライバ更新等）。"
                    L"statusの表示を報告してから、uninstall→入れ直しを検討してください。\n");

        if (pid < 5) {
            wprintf(L"処理モード: 旧方式（LFX/GFX）には処理モード値はありません（正常）\n");
            continue;
        }
        RegValue modesV;
        bool modesOk = ReadValue(HKEY_LOCAL_MACHINE, fxKey, ModesValueName((int)pid).c_str(), modesV);
        PrintValueHead(L"処理モード", modesOk, modesV);
        wprintf(L"\n");
        if (modesOk && modesV.exists) {
            auto modes = MultiSzStrings(modesV);
            if (modes.empty())
                wprintf(L"  中身を文字列として読めませんでした（型がREG_MULTI_SZでない等）\n");
            for (const std::wstring& m : modes)
                wprintf(L"  %s（%s）\n", m.c_str(), ModeFriendlyName(m));
        } else if (modesOk) {
            wprintf(L"  ※処理モードが無いと、モードによってはAPOが使われない可能性があります\n");
        }
        } // for each recorded slot

        RegValue sysFxV;
        bool sysFxOk = ReadValue(HKEY_LOCAL_MACHINE, fxKey, kDisableSysFxName, sysFxV);
        PrintValueHead(L"DisableSysFx（拡張機能オフスイッチ）", sysFxOk, sysFxV);
        DWORD sysFxVal = 0;
        if (sysFxOk && DwordFromValue(sysFxV, sysFxVal))
            wprintf(L" 値=%lu（%s）", sysFxVal,
                    sysFxVal == 0 ? L"拡張機能オン" : L"拡張機能オフ ※APOは効きません");
        else if (sysFxOk && !sysFxV.exists)
            wprintf(L"（既定。Windows設定の「オーディオの拡張機能」がオンか確認してください）");
        wprintf(L"\n");

        // All three slots as they are right now (not only the installed one),
        // so a slot move / driver rewrite is visible in one screenshot.
        wprintf(L"全スロット現在値:\n");
        for (int i = 0; i < kSlotCount; ++i) {
            RegValue v;
            bool readOk = ReadValue(HKEY_LOCAL_MACHINE, fxKey,
                                    FxValueName(kSlots[i].pid).c_str(), v);
            wchar_t label[64];
            swprintf_s(label, L"  %s（pid=%d）", kSlots[i].name, kSlots[i].pid);
            PrintValueHead(label, readOk, v);
            if (readOk && v.exists) wprintf(L" %s", InterpretValue(v).c_str());
            wprintf(L"\n");
        }
        PrintAllFxValues(guid);
        // CompositeFX (,13/,14/,15 REG_MULTI_SZ) takes priority over single
        // slots when present; association ,0 shown for completeness.
        for (int cpid : {0, 13, 14, 15}) {
            RegValue cv;
            bool cok = ReadValue(HKEY_LOCAL_MACHINE, fxKey, FxValueName(cpid).c_str(), cv);
            wchar_t clabel[96];
            swprintf_s(clabel, L"%s（pid=%d）",
                       cpid == 0 ? L"Association" : L"CompositeFX", cpid);
            PrintValueHead(clabel, cok, cv);
            if (cok && cv.exists) wprintf(L" %s", InterpretValue(cv).c_str());
            wprintf(L"\n");
        }
        PrintEffectPackValues(guid);
        PrintEffectPackDiagnosis(guid);
    } else {
        wprintf(L"スロット実値／処理モード／DisableSysFx: インストール記録がないため省略\n");
    }

    // COM + AudioEngine registration.
    std::wstring clsidKey = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidText;
    std::wstring inprocKey = clsidKey + L"\\InprocServer32";
    std::wstring apoKey =
        std::wstring(L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\") + kClsidText;
    RegValue inprocV;
    bool inprocOk = ReadValue(HKEY_LOCAL_MACHINE, inprocKey, nullptr, inprocV);
    PrintValueHead(L"COM登録 InprocServer32", inprocOk, inprocV);
    if (inprocOk && inprocV.exists)
        wprintf(L" 値=%s", ReadStringValue(HKEY_LOCAL_MACHINE, inprocKey, nullptr).c_str());
    wprintf(L"\n");
    wprintf(L"  ThreadingModel: %s\n",
            ReadStringValue(HKEY_LOCAL_MACHINE, inprocKey, L"ThreadingModel").empty()
                ? L"(なし)"
                : ReadStringValue(HKEY_LOCAL_MACHINE, inprocKey, L"ThreadingModel").c_str());
    if (!RegKeyExists(apoKey)) {
        wprintf(L"AudioEngine登録: なし ※これが無いとAPOとして認識されません\n");
    } else {
        RegValue flagsV;
        bool flagsOk = ReadValue(HKEY_LOCAL_MACHINE, apoKey, L"Flags", flagsV);
        DWORD flags = 0;
        wprintf(L"AudioEngine登録: あり  FriendlyName=%s  Flags=%s  NumAPOInterfaces=%lu  APOInterface0=%s  APOInterface1=%s  APOInterface2=%s\n",
                ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"FriendlyName").c_str(),
                (flagsOk && DwordFromValue(flagsV, flags))
                    ? std::to_wstring(flags).c_str() : L"(なし/読めない)",
                ReadDwordValue(HKEY_LOCAL_MACHINE, apoKey, L"NumAPOInterfaces", 0),
                ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface0").empty()
                    ? L"(なし)"
                    : ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface0").c_str(),
                ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface1").empty()
                    ? L"(なし) ※v0.1.7ではIAudioSystemEffectsが入ります"
                    : ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface1").c_str(),
                ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface2").empty()
                    ? L"(なし) ※v0.1.7ではIAudioSystemEffects2が入ります"
                    : ReadStringValue(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface2").c_str());
    }

    // DLL / log on disk (state BEFORE any repair below, as evidence).
    std::wstring dir = ProgramDataDir();
    std::wstring dll = InstalledDllPath();
    std::wstring log = dir + L"\\apo.log";
    ULONGLONG dllSize = 0, logSize = 0;
    if (FileSizeOf(dll, dllSize))
        wprintf(L"DLL: あり（%lluバイト）%s\n", dllSize, dll.c_str());
    else
        wprintf(L"DLL: なし %s\n", dll.c_str());
    {
        ULONGLONG oldSize = 0;
        std::wstring oldDll = dir + L"\\ApoProbe.dll";
        if (FileSizeOf(oldDll, oldSize))
            wprintf(L"旧DLL（ProgramData、v0.1.3以前の置き場所）: あり（%lluバイト）%s\n",
                    oldSize, oldDll.c_str());
    }
    bool logExisted = FileSizeOf(log, logSize);
    if (logExisted)
        wprintf(L"apo.log（修復前）: あり（%lluバイト）%s\n", logSize, log.c_str());
    else
        wprintf(L"apo.log（修復前）: なし %s\n", log.c_str());

    // Repair log writability in place, so an already-installed APO can start
    // logging without uninstall/reinstall. Only when installed; a plain
    // status on a clean machine must not create folders.
    if (installed) {
        wprintf(L"ログ書込権限の確認・修復を試みます（管理者として実行していないと失敗します）...\n");
        EnsureLogWritable();
        ULONGLONG afterSize = 0;
        if (FileSizeOf(log, afterSize))
            wprintf(L"apo.log（修復後）: あり（%lluバイト）。"
                    L"※ファイルの存在だけではAPOが動いた証拠になりません。"
                    L"Discordを完全終了→開き直した後に Initialize / LockForProcess の行が"
                    L"増えるか見てください。\n", afterSize);
        else
            wprintf(L"apo.log（修復後）: まだありません。管理者として実行して再度 status してください。\n");
    } else {
        wprintf(L"ログ書込権限: インストール完了記録がないため触っていません"
                L"（インストール時に自動で設定します）。\n");
    }
    PrintLogTail(log);
    return 0;
}

static bool ParseGain(const wchar_t* text, double& gain) {
    if (!text || !*text) return false;
    wchar_t* end = nullptr;
    gain = wcstod(text, &end);
    if (end == text) return false;
    while (end && (*end == L' ' || *end == L'\t' || *end == L'\r' || *end == L'\n')) ++end;
    return end && *end == L'\0' && std::isfinite(gain);
}
static int CmdSetGain(double gain) {
    if (!std::isfinite(gain) || gain < 0.0 || gain > 2.0) { wprintf(L"ゲインは0.00〜2.00の数値で指定してください。\n"); return 1; }
    if (!WriteDword(HKEY_LOCAL_MACHINE, kAppKey, L"GainMilli", (DWORD)(gain * 1000.0 + 0.5))) {
        wprintf(L"書き込めませんでした。管理者として実行してください。\n"); return 1;
    }
    // The APO reads the gain only in Initialize / LockForProcess, i.e. when an
    // app (re)opens the microphone stream. A running app keeps the old gain.
    wprintf(L"ゲインを%.3fにしました。\n"
            L"反映には、マイクを使うアプリを完全終了して開き直してください。\n"
            L"（Discordはウィンドウの×だけではトレイに残ります。"
            L"タスクトレイのDiscordアイコンを右クリック→終了してから開き直してください）\n", gain);
    return 0;
}


// COM + AudioEngine registration pointing at the copied DLL. Shared by
// install and update-dll so the two paths can never drift apart.
// Keep in sync with DllRegisterServer() in ApoProbe.cpp.
static bool WriteRegistration(const std::wstring& dstDll) {
    std::wstring clsidKey = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidText;
    std::wstring apoKey = std::wstring(L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\") + kClsidText;
    return WriteString(HKEY_LOCAL_MACHINE, clsidKey, nullptr, L"LatencyProbe ApoProbe (gain)") &&
           WriteString(HKEY_LOCAL_MACHINE, clsidKey + L"\\InprocServer32", nullptr, dstDll) &&
           WriteString(HKEY_LOCAL_MACHINE, clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Both") &&
           WriteString(HKEY_LOCAL_MACHINE, apoKey, L"FriendlyName", L"LatencyProbe ApoProbe (gain)") &&
           WriteString(HKEY_LOCAL_MACHINE, apoKey, L"Copyright", L"tami (prototype)") &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MajorVersion", 1) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MinorVersion", 7) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"Flags", 15) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MinInputConnections", 1) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MaxInputConnections", 1) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MinOutputConnections", 1) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MaxOutputConnections", 1) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"MaxInstances", 0xFFFFFFFFu) &&
           WriteDword(HKEY_LOCAL_MACHINE, apoKey, L"NumAPOInterfaces", 3) &&
           // IID_IAudioProcessingObject (must be APOInterface0)
           WriteString(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface0",
                       L"{FD7F2B29-24D0-4B5C-B177-592C39F9CA10}") &&
           // IID_IAudioSystemEffects
           WriteString(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface1",
                       L"{5FA00F27-ADD6-499A-8A9D-6B98521FA75B}") &&
           // IID_IAudioSystemEffects2 (effects discovery)
           WriteString(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface2",
                       L"{BAFE99D2-7436-44CE-9E0E-4D89AFBFFF56}");
}

// Slot argument -> slot indexes into kSlots (0=SFX,1=MFX,2=EFX,3=LFX,4=GFX).
// v0.1.7: single LFX / GFX were already accepted here (--slot lfx / gfx)
// and backup/restore already handle a single slot (SlotPid2=0, second
// backup recorded absent); the interactive menu now exposes them as
// 7) LFXのみ / 8) GFXのみ so capture can be tried LFX-only (the form
// some reports say capture endpoints expect) and GFX can be isolated as
// the possible failure factor. Existing menu numbers 1-6 are unchanged.
// v0.1.4 default is SFX+EFX pair (Equalizer APO's modern default): a single
// EFX (or SFX) slot alone was never adopted into the graph on the test PC
// (apo.log stayed empty), so install both stages like EAPO does.
static bool ParseSlotArg(const std::wstring& slotArg, std::vector<int>& slots,
                         std::wstring& label) {
    slots.clear();
    if (slotArg.empty() || _wcsicmp(slotArg.c_str(), L"sfx+efx") == 0) {
        slots = {0, 2}; label = L"SFX+EFX"; return true;
    }
    if (_wcsicmp(slotArg.c_str(), L"sfx+mfx") == 0) {
        slots = {0, 1}; label = L"SFX+MFX"; return true;
    }
    if (_wcsicmp(slotArg.c_str(), L"lfx+gfx") == 0) {
        slots = {3, 4}; label = L"LFX+GFX"; return true;
    }
    for (int i = 0; i < kSlotCount; ++i)
        if (_wcsicmp(slotArg.c_str(), kSlots[i].name) == 0) {
            slots = {i}; label = kSlots[i].name; return true;
        }
    return false;
}

static int CmdInstall(int index1Based, const std::wstring& slotArg, bool force) {
    if (!IsAdmin()) { wprintf(L"管理者として実行してください（右クリック→管理者として実行）。\n"); return 1; }
    if (AlreadyInstalled()) {
        wprintf(L"すでにインストール済みです。先に uninstall してください。\n"); return 1;
    }
    auto eps = ListEndpoints();
    if (index1Based < 1 || index1Based > (int)eps.size()) {
        wprintf(L"番号が範囲外です。list で確認してください。\n"); PrintEndpoints(eps); return 1;
    }
    const Endpoint& ep = eps[index1Based - 1];
    std::vector<int> slots;
    std::wstring slotLabel;
    if (!ParseSlotArg(slotArg, slots, slotLabel)) {
        wprintf(L"--slot は sfx+efx / sfx+mfx / lfx+gfx / sfx / mfx / efx / lfx / gfx のどれかです。\n"); return 1;
    }
    if (ep.readError) {
        wprintf(L"このデバイスのFxPropertiesを正しく読めなかったため中止しました\n"
                L"（既存APOを上書きしないため）。管理者として実行しているか確認してください。\n");
        return 1;
    }
    bool legacyPresent = false;
    for (auto& l : ep.legacyClsid) if (!l.empty()) legacyPresent = true;
    bool installingLegacy = false;
    for (int slot : slots) if (kSlots[slot].pid < 5) installingLegacy = true;
    // LFX/GFX install uses the legacy slots themselves; the occupied check
    // below protects existing driver APOs there. The legacy warning only
    // applies when modern slots would shadow a legacy driver APO.
    if (installingLegacy && !force) {
        // Mirror warning: writing LFX/GFX can shadow a driver APO sitting in
        // the modern slots (or the other legacy slot, for single installs).
        bool shadowed = false;
        for (int i = 0; i < kSlotCount; ++i) {
            bool chosen = false;
            for (int slot : slots) if (slot == i) chosen = true;
            if (!chosen && !ep.slotClsid[i].empty() &&
                !IsOurClsid(ep.slotClsid[i]))
                shadowed = true;
        }
        if (shadowed) {
            wprintf(L"このデバイスの他のスロット（新方式SFX/MFX/EFX等）に既存APOがあります。\n"
                    L"旧方式LFX/GFXを書くとそちらが無視され、ドライバのノイズ抑制等が\n"
                    L"効かなくなる可能性があります。list結果を報告してください。\n"
                    L"それでも試す場合は --force を付けてください。\n");
            return 1;
        }
    }
    if (legacyPresent && !installingLegacy && !force) {
        wprintf(L"旧方式スロット(,0〜,3)に既存APOがあります。新方式を書くと旧方式が無視され、\n"
                L"ドライバのノイズ抑制等が効かなくなる可能性があります。list結果を報告してください。\n"
                L"それでも試す場合は --force を付けてください。\n");
        return 1;
    }
    if (ep.state != 1)
        wprintf(L"警告: このデバイスは「%s」です。有効なマイクを選ぶのがおすすめです。\n", StateText(ep.state));
    if (ep.compositePresent && !force) {
        wprintf(L"このデバイスはCompositeFX方式のため、従来スロットでは効かない可能性があります。\n"
                L"それでも試す場合は --force を付けてください。まず list の結果を報告してもらえると助かります。\n");
        return 1;
    }
    for (int slot : slots) {
        if (IsOurClsid(ep.slotClsid[slot])) {
            wprintf(L"すでに%sスロットに入っています。\n", kSlots[slot].name); return 1;
        }
        if (!ep.slotClsid[slot].empty()) {
            wprintf(L"%sスロットが埋まっているため入れられません（%s）\n"
                    L"（既存のドライバAPOを上書きしない方針のため）。list の結果を報告してください。\n",
                    kSlots[slot].name, ep.slotClsid[slot].c_str());
            PrintEndpoints(eps);
            return 1;
        }
    }
    std::wstring srcDll = ExeDir() + L"\\ApoProbe.dll";
    if (GetFileAttributesW(srcDll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        wprintf(L"ApoProbe.dll がツールと同じフォルダにありません: %s\n", srcDll.c_str()); return 1;
    }
    std::wstring dir = ProgramDataDir();
    EnsureLogWritable(); // log folder/file only; DLL goes to Program Files
    EnsureDllDir();
    std::wstring dstDll = InstalledDllPath();
    if (_wcsicmp(srcDll.c_str(), dstDll.c_str()) == 0) {
        wprintf(L"ツールがインストール先フォルダから起動されています。別のフォルダから実行してください。\n");
        return 1;
    }
    if (!CopyFileW(srcDll.c_str(), dstDll.c_str(), FALSE)) {
        wprintf(L"DLLをコピーできませんでした（エラー%lu）。audiodgが使用中なら uninstall 後に再試行してください。\n",
                GetLastError());
        return 1;
    }
    ApplyDllFileDacl(dstDll);

    std::wstring fxKey = EndpointFxKey(ep.guid);
    RegValue oldFx[2], oldModes[2], oldDisableSysFx, oldDisableProtected, oldGain;
    bool readOk = true;
    for (size_t i = 0; i < slots.size(); ++i) {
        readOk = readOk &&
            ReadValue(HKEY_LOCAL_MACHINE, fxKey, FxValueName(kSlots[slots[i]].pid).c_str(), oldFx[i]) &&
            ReadValue(HKEY_LOCAL_MACHINE, fxKey, ModesValueName(kSlots[slots[i]].pid).c_str(), oldModes[i]);
    }
    readOk = readOk &&
        ReadValue(HKEY_LOCAL_MACHINE, fxKey, kDisableSysFxName, oldDisableSysFx) &&
        ReadValue(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio",
                  L"DisableProtectedAudioDG", oldDisableProtected) &&
        ReadValue(HKEY_LOCAL_MACHINE, kAppKey, L"GainMilli", oldGain);
    if (!readOk) {
        wprintf(L"現在の設定を読めなかったため中止しました（レジストリは何も変更していません）。\n");
        return 1;
    }

    // Backup first (both slots; second slot recorded as absent when single,
    // so a stale two-slot backup can never leak into a later uninstall).
    RegValue absent;
    bool ok = WriteString(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointGuid", ep.guid) &&
              WriteString(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointName", ep.name) &&
              WriteString(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotName", slotLabel) &&
              WriteDword(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotPid", (DWORD)kSlots[slots[0]].pid) &&
              WriteDword(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotPid2",
                         slots.size() > 1 ? (DWORD)kSlots[slots[1]].pid : 0) &&
              BackupOne(L"Fx", oldFx[0]) && BackupOne(L"Modes", oldModes[0]) &&
              BackupOne(L"Fx2", slots.size() > 1 ? oldFx[1] : absent) &&
              BackupOne(L"Modes2", slots.size() > 1 ? oldModes[1] : absent) &&
              BackupOne(L"DisableSysFx", oldDisableSysFx) &&
              BackupOne(L"DisableProtected", oldDisableProtected) &&
              BackupOne(L"Gain", oldGain) &&
              WriteDword(HKEY_LOCAL_MACHINE, kBackupKey, L"Complete", 1);
    if (!ok) { wprintf(L"バックアップを書けなかったため中止しました。\n"); return 1; }

    {
        std::wstring path = ExeDir() + L"\\ApoProbe-backup.txt";
        FILE* f = nullptr;
        if (_wfopen_s(&f, path.c_str(), L"w,ccs=UTF-8") == 0 && f) {
            fwprintf(f, L"endpoint=%s\nname=%s\nslot=%s pid=%d pid2=%d\n", ep.guid.c_str(),
                     ep.name.c_str(), slotLabel.c_str(), kSlots[slots[0]].pid,
                     slots.size() > 1 ? kSlots[slots[1]].pid : 0);
            auto hex = [](const RegValue& v) {
                std::wstring s;
                wchar_t b[4];
                for (BYTE byte : v.data) { swprintf_s(b, L"%02x", byte); s += b; }
                return s;
            };
            fwprintf(f, L"oldFx exists=%d type=%lu hex=%s\n", oldFx[0].exists ? 1 : 0, oldFx[0].type, hex(oldFx[0]).c_str());
            fwprintf(f, L"oldModes exists=%d type=%lu hex=%s\n", oldModes[0].exists ? 1 : 0, oldModes[0].type, hex(oldModes[0]).c_str());
            if (slots.size() > 1) {
                fwprintf(f, L"oldFx2 exists=%d type=%lu hex=%s\n", oldFx[1].exists ? 1 : 0, oldFx[1].type, hex(oldFx[1]).c_str());
                fwprintf(f, L"oldModes2 exists=%d type=%lu hex=%s\n", oldModes[1].exists ? 1 : 0, oldModes[1].type, hex(oldModes[1]).c_str());
            }
            fwprintf(f, L"oldDisableSysFx exists=%d type=%lu hex=%s\n", oldDisableSysFx.exists ? 1 : 0, oldDisableSysFx.type, hex(oldDisableSysFx).c_str());
            fwprintf(f, L"oldDisableProtected exists=%d type=%lu hex=%s\n", oldDisableProtected.exists ? 1 : 0, oldDisableProtected.type, hex(oldDisableProtected).c_str());
            fwprintf(f, L"oldGain exists=%d type=%lu hex=%s\n", oldGain.exists ? 1 : 0, oldGain.type, hex(oldGain).c_str());
            fclose(f);
        }
    }

    ok = WriteRegistration(dstDll);
    ok = ok && WriteDword(HKEY_LOCAL_MACHINE,
                          L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio",
                          L"DisableProtectedAudioDG", 1);
    auto modesData = ModesMultiSz();
    for (int slot : slots) {
        ok = ok && WriteString(HKEY_LOCAL_MACHINE, fxKey,
                               FxValueName(kSlots[slot].pid).c_str(), kClsidText);
        // Processing-mode properties exist only for SFX/MFX/EFX (pid 5/6/7).
        // Legacy LFX/GFX (pid 1/2) have no modes value; do not invent one.
        // (Backup/restore still cover the modes name, so uninstall puts
        // back whatever was there before, untouched.)
        if (kSlots[slot].pid >= 5)
            ok = ok && WriteValue(HKEY_LOCAL_MACHINE, fxKey,
                                  ModesValueName(kSlots[slot].pid).c_str(), REG_MULTI_SZ,
                                  modesData.data(), (DWORD)modesData.size());
    }
    ok = ok && WriteDword(HKEY_LOCAL_MACHINE, fxKey, kDisableSysFxName, 0);
    if (!ok) {
        wprintf(L"登録中に失敗しました。uninstall で元に戻してください。\n");
        return 1;
    }
    wprintf(L"インストールしました: %s の %s スロット、ゲイン%.3f\nDLL: %s\n",
            ep.name.c_str(), slotLabel.c_str(),
            ReadDwordValue(HKEY_LOCAL_MACHINE, kAppKey, L"GainMilli", 1000) / 1000.0,
            dstDll.c_str());
    RestartAudioService();
    wprintf(L"次にマイクを使うアプリ（Discord等）を完全終了して開き直して確認してください。\n"
            L"（Discordはタスクトレイのアイコンを右クリック→終了。×だけでは残ります）\n"
            L"効いているかは %s\\apo.log の DllGetClassObject / Initialize / LockForProcess 行で分かります。\n",
            dir.c_str());
    return 0;
}

static int CmdUninstall(bool force) {
    if (!IsAdmin()) { wprintf(L"管理者として実行してください（右クリック→管理者として実行）。\n"); return 1; }
    if (IncompleteBackup()) {
        wprintf(L"バックアップが不完全なため自動では戻しません。READMEの復旧手順と\n"
                L"ApoProbe-backup.txt を確認してください（記録は消していません）。\n");
        return 1;
    }
    if (!AlreadyInstalled()) { wprintf(L"インストール記録がありません。\n"); return 1; }
    std::wstring guid = ReadStringValue(HKEY_LOCAL_MACHINE, kBackupKey, L"EndpointGuid");
    DWORD pids[2] = {ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotPid", 5),
                     ReadDwordValue(HKEY_LOCAL_MACHINE, kBackupKey, L"SlotPid2", 0)};
    std::wstring fxKey = EndpointFxKey(guid);
    for (int i = 0; i < 2; ++i) {
        if (pids[i] == 0) continue;
        RegValue curFx;
        if (!ReadValue(HKEY_LOCAL_MACHINE, fxKey, FxValueName((int)pids[i]).c_str(), curFx)) {
            wprintf(L"現在のスロットを読めないため中止しました（記録は残しています）。\n");
            return 1;
        }
        // Empty slot = partial install failure; restoring it is safe.
        // Only a different CLSID blocks uninstall.
        if (curFx.exists && !ParseClsidValue(curFx).empty() &&
            !IsOurClsid(ParseClsidValue(curFx)) && !force) {
            wprintf(L"スロット(pid=%lu)の現在の値がApoProbeではありません（%s）。\n"
                    L"ドライバ更新等で書き換わった可能性があります。上書きせず中止しました。\n"
                    L"バックアップ値で強制的に戻す場合は uninstall --force です。\n",
                    pids[i], ParseClsidValue(curFx).c_str());
            return 1;
        }
    }
    bool okFx = RestoreValue(HKEY_LOCAL_MACHINE, fxKey, FxValueName((int)pids[0]).c_str(), LoadBackupOne(L"Fx"));
    bool okModes = RestoreValue(HKEY_LOCAL_MACHINE, fxKey, ModesValueName((int)pids[0]).c_str(), LoadBackupOne(L"Modes"));
    bool okFx2 = true, okModes2 = true;
    if (pids[1] != 0) {
        okFx2 = RestoreValue(HKEY_LOCAL_MACHINE, fxKey, FxValueName((int)pids[1]).c_str(), LoadBackupOne(L"Fx2"));
        okModes2 = RestoreValue(HKEY_LOCAL_MACHINE, fxKey, ModesValueName((int)pids[1]).c_str(), LoadBackupOne(L"Modes2"));
    }
    bool okSysFx = RestoreValue(HKEY_LOCAL_MACHINE, fxKey, kDisableSysFxName, LoadBackupOne(L"DisableSysFx"));
    bool okProtected = RestoreValue(HKEY_LOCAL_MACHINE,
                           L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio",
                           L"DisableProtectedAudioDG", LoadBackupOne(L"DisableProtected"));
    bool okGain = RestoreValue(HKEY_LOCAL_MACHINE, kAppKey, L"GainMilli", LoadBackupOne(L"Gain"));
    bool ok = okFx && okModes && okFx2 && okModes2 && okSysFx && okProtected && okGain;
    if (!ok) {
        wprintf(L"一部戻せませんでした（Fx=%d Modes=%d Fx2=%d Modes2=%d DisableSysFx=%d DisableProtected=%d Gain=%d）。\n"
                L"バックアップ記録は残してあるので、再起動後に再度 uninstall を試してください。\n",
                okFx ? 1 : 0, okModes ? 1 : 0, okFx2 ? 1 : 0, okModes2 ? 1 : 0,
                okSysFx ? 1 : 0, okProtected ? 1 : 0, okGain ? 1 : 0);
        return 1;
    }
    RegDeleteTreeW(HKEY_LOCAL_MACHINE,
                   (std::wstring(L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\") + kClsidText).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE,
                   (std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidText).c_str());
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kBackupKey);
    wprintf(L"元に戻しました。\n");
    RestartAudioService();
    wprintf(L"DLLは %s、ログは %s に残っています（削除は再起動後が安全です）。\n",
            InstalledDllPath().c_str(), ProgramDataDir().c_str());
    return 0;
}

static int CmdUpdateDll() {
    if (!IsAdmin()) { wprintf(L"管理者として実行してください（右クリック→管理者として実行）。\n"); return 1; }
    if (!AlreadyInstalled()) {
        wprintf(L"DLL更新はインストール済みの場合のみ使えます。先に 2) インストール をしてください。\n");
        return 1;
    }
    std::wstring srcDll = ExeDir() + L"\\ApoProbe.dll";
    std::wstring dir = ProgramDataDir();
    std::wstring dstDll = InstalledDllPath();
    if (GetFileAttributesW(srcDll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        wprintf(L"ApoProbe.dll がツールと同じフォルダにありません: %s\n", srcDll.c_str());
        return 1;
    }
    if (_wcsicmp(srcDll.c_str(), dstDll.c_str()) == 0) {
        wprintf(L"ツールがインストール先フォルダから起動されています。"
                L"新しいApoProbe.dllとApoProbeTool.exeを別のフォルダに置いて、そちらから実行してください。\n");
        return 1;
    }
    EnsureLogWritable(true); // log folder/file (ProgramData)
    EnsureDllDir();          // DLL folder (Program Files, admin-only writes)
    bool copied = CopyFileW(srcDll.c_str(), dstDll.c_str(), FALSE) != FALSE;
    if (copied) ApplyDllFileDacl(dstDll);
    if (!copied) {
        wprintf(L"DLLをコピーできませんでした（エラー%lu）。\n"
                L"audiodgが使用中の可能性があります。その場合はこの順で入れ直してください:\n"
                L"  1. メニュー 3) 元に戻す\n"
                L"  2. PCを再起動\n"
                L"  3. メニュー 2) インストール（前回と同じスロット選択でOK）\n",
                GetLastError());
        return 1;
    }
    ULONGLONG dllSize = 0;
    FileSizeOf(dstDll, dllSize);
    wprintf(L"DLLを更新しました（%lluバイト）: %s\n", dllSize, dstDll.c_str());
    if (!WriteRegistration(dstDll)) {
        wprintf(L"COM/AudioEngine登録を貼り直せませんでした。管理者として実行しているか確認し、"
                L"もう一度 6) DLL更新 を試してください。\n");
        return 1;
    }
    wprintf(L"COM/AudioEngine登録を貼り直しました。\n");
    EnsureLogWritable();
    RestartAudioService();
    wprintf(L"次にマイクを使うアプリ（Discord等）を完全終了して開き直して確認してください。\n"
            L"（Discordはタスクトレイのアイコンを右クリック→終了。×だけでは残ります）\n"
            L"新しいDLLが読まれれば %s\\apo.log に DllGetClassObject / CreateInstance / Initialize v0.1.7 の行が増えます。\n",
            dir.c_str());
    return 0;
}

// Load the DLL next to this tool in-process and exercise the COM/APO entry
// points. Proves the DLL itself loads and answers; if this passes but
// apo.log stays empty after a stream, the graph never adopted the APO
// (slot/mode/effect-pack side), not a broken DLL.
static int CmdSelfTest() {
    std::wstring srcDll = ExeDir() + L"\\ApoProbe.dll";
    wprintf(L"=== DLL自己診断（v0.1.7）===\n対象: %s\n"
            L"注意: 自己診断でもapo.logにこのツールのpidでログ行が書かれます。"
            L"その行はaudiodgが読んだ証拠にはなりません"
            L"（証拠はaudiodgのpidの行だけです）。\n", srcDll.c_str());
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    HANDLE fh = CreateFileW(srcDll.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh == INVALID_HANDLE_VALUE) {
        wprintf(L"DLLが開けません（エラー%lu）。ツールと同じフォルダに置いてください。\n",
                GetLastError());
        return 1;
    }
    BYTE dos[64] = {};
    DWORD rd = 0;
    ReadFile(fh, dos, sizeof(dos), &rd, nullptr);
    LONG peOff = 0;
    if (rd >= 64) memcpy(&peOff, dos + 60, 4);
    WORD machine = 0;
    if (peOff > 0 && SetFilePointer(fh, peOff + 4, nullptr, FILE_BEGIN) != INVALID_SET_FILE_POINTER)
        ReadFile(fh, &machine, 2, &rd, nullptr);
    CloseHandle(fh);
    wprintf(L"PE Machine: 0x%04X（%s）\n", machine,
            machine == 0x8664 ? L"x64" : machine == 0x14c ? L"x86 ※audiodg(x64)では読めません"
                                                          : L"不明");
    HMODULE mod = LoadLibraryW(srcDll.c_str());
    if (!mod) {
        wprintf(L"LoadLibrary失敗（エラー%lu）。依存DLL不足／アーキテクチャ不一致の可能性。\n",
                GetLastError());
        return 1;
    }
    wprintf(L"LoadLibrary: OK\n");
    using DllGetClassObjectFn = HRESULT(WINAPI*)(REFCLSID, REFIID, void**);
    auto getClassObject = (DllGetClassObjectFn)GetProcAddress(mod, "DllGetClassObject");
    wprintf(L"DllGetClassObject export: %s\n", getClassObject ? L"あり" : L"なし");
    wprintf(L"DllCanUnloadNow export: %s\n",
            GetProcAddress(mod, "DllCanUnloadNow") ? L"あり" : L"なし");
    wprintf(L"DllRegisterServer export: %s\n",
            GetProcAddress(mod, "DllRegisterServer") ? L"あり" : L"なし");
    if (!getClassObject) { FreeLibrary(mod); return 1; }
    CLSID clsid{};
    CLSIDFromString(kClsidText, &clsid);
    IClassFactory* factory = nullptr;
    HRESULT hr = getClassObject(clsid, IID_IClassFactory, (void**)&factory);
    wprintf(L"DllGetClassObject(IClassFactory): hr=0x%08lX\n", (unsigned long)hr);
    if (FAILED(hr) || !factory) { FreeLibrary(mod); return 1; }
    IAudioProcessingObject* apo = nullptr;
    // NOTE: the IID_IAudioProcessingObject* / IID_IAudioSystemEffects*
    // symbols are NOT in uuid.lib (MSVC LNK2019 in v0.1.4 selftest), so use
    // __uuidof(), which embeds the GUID from the interface declaration and
    // needs no external symbol. Same approach as ApoProbe.cpp.
    hr = factory->CreateInstance(nullptr, __uuidof(IAudioProcessingObject), (void**)&apo);
    wprintf(L"CreateInstance(IAudioProcessingObject): hr=0x%08lX\n", (unsigned long)hr);
    factory->Release();
    if (FAILED(hr) || !apo) { FreeLibrary(mod); return 1; }
    const struct { const wchar_t* name; IID iid; } ifaces[] = {
        {L"IAudioProcessingObjectRT", __uuidof(IAudioProcessingObjectRT)},
        {L"IAudioProcessingObjectConfiguration", __uuidof(IAudioProcessingObjectConfiguration)},
        {L"IAudioSystemEffects", __uuidof(IAudioSystemEffects)},
        {L"IAudioSystemEffects2", __uuidof(IAudioSystemEffects2)},
    };
    for (const auto& it : ifaces) {
        IUnknown* unk = nullptr;
        HRESULT qhr = apo->QueryInterface(it.iid, (void**)&unk);
        wprintf(L"QueryInterface(%s): hr=0x%08lX\n", it.name, (unsigned long)qhr);
        if (unk) unk->Release();
    }
    APO_REG_PROPERTIES* props = nullptr;
    hr = apo->GetRegistrationProperties(&props);
    wprintf(L"GetRegistrationProperties: hr=0x%08lX", (unsigned long)hr);
    if (SUCCEEDED(hr) && props) {
        wprintf(L"  Flags=%lu  Version=%lu.%lu  NumAPOInterfaces=%lu",
                (unsigned long)props->Flags, (unsigned long)props->u32MajorVersion,
                (unsigned long)props->u32MinorVersion,
                (unsigned long)props->u32NumAPOInterfaces);
        UINT32 shown = props->u32NumAPOInterfaces > 16 ? 16 : props->u32NumAPOInterfaces;
        for (UINT32 i = 0; i < shown; ++i) {
            wchar_t guidText[64] = {};
            StringFromGUID2(props->iidAPOInterfaceList[i], guidText, 64);
            wprintf(L"\n  APOInterface%lu=%s", (unsigned long)i, guidText);
        }
        CoTaskMemFree(props);
    }
    wprintf(L"\n");
    APOInitSystemEffects2 init{};
    init.APOInit.cbSize = sizeof(init);
    init.APOInit.clsid = clsid;
    CLSIDFromString(L"{FC1CFC9B-B9D6-4CFA-B5E0-4BB2166878B2}", &init.AudioProcessingMode);
    init.InitializeForDiscoveryOnly = TRUE;
    hr = apo->Initialize(sizeof(init), (BYTE*)&init);
    wprintf(L"Initialize(SPEECH, discoveryOnly): hr=0x%08lX\n", (unsigned long)hr);
    IAudioSystemEffects2* fx2 = nullptr;
    if (SUCCEEDED(apo->QueryInterface(__uuidof(IAudioSystemEffects2), (void**)&fx2)) && fx2) {
        LPGUID ids = nullptr;
        UINT32 count = 0;
        hr = fx2->GetEffectsList(&ids, &count, nullptr);
        wprintf(L"GetEffectsList: hr=0x%08lX  count=%lu\n",
                (unsigned long)hr, (unsigned long)count);
        if (ids) CoTaskMemFree(ids);
        fx2->Release();
    }
    apo->Release();
    FreeLibrary(mod);
    wprintf(L"自己診断完了。ここまでOKでapo.logが空なら、DLLではなく"
            L"スロット／モード／Effect Pack側でグラフに入っていない可能性が高いです。\n");
    return 0;
}

static void PrintUsage() {
    wprintf(L"ApoProbeTool v0.1.7\n"
            L"  list                     録音デバイスとAPOスロット一覧\n"
            L"  install <番号> [--slot sfx+efx|sfx+mfx|lfx+gfx|sfx|mfx|efx|lfx|gfx] [--force]\n"
            L"  uninstall [--force]      元に戻す\n"
            L"  status                   状態表示\n"
            L"  set-gain <0.00-2.00>     ゲイン設定（1.00=素通し、0.50=半分）\n"
            L"  update-dll               インストール済みDLLをツール横のDLLに差し替え\n"
            L"  selftest                 DLL自己診断（読み込み・COM・登録申告）\n"
            L"引数なしで起動すると対話メニューになります。\n");
}

static int Interactive() {
    wprintf(L"ApoProbeTool v0.1.7（APO試作）\n\n");
    for (;;) {
        wprintf(L"1) デバイス一覧   2) インストール   3) 元に戻す   4) 状態   5) ゲイン設定   6) DLL更新   7) DLL自己診断   0) 終了\n> ");
        wchar_t line[128];
        if (!fgetws(line, 128, stdin)) return 0;
        int choice = _wtoi(line);
        if (choice == 0) return 0;
        if (choice == 1) CmdList();
        else if (choice == 2) {
            auto eps = ListEndpoints();
            PrintEndpoints(eps);
            wprintf(L"入れるマイクの番号: ");
            if (!fgetws(line, 128, stdin)) return 0;
            int n = _wtoi(line);
            if (n < 1 || n > (int)eps.size()) {
                wprintf(L"番号が範囲外のため中止しました。\n");
            } else {
                wprintf(L"スロットを選んでください:\n"
                        L" 1) SFX+EFX（既定）\n"
                        L" 2) SFX+MFX\n"
                        L" 3) LFX+GFX（Win11 24H2以降のマイクで効く報告が多い方式）\n"
                        L" 4) SFXのみ\n"
                        L" 5) MFXのみ\n"
                        L" 6) EFXのみ\n"
                        L" 7) LFXのみ（v0.1.7診断・本命）\n"
                        L" 8) GFXのみ（切り分け用）\n"
                        L"> ");
                if (!fgetws(line, 128, stdin)) return 0;
                // Strict: only a single digit 1-8 (plus whitespace) is valid.
                const wchar_t* q = line;
                while (*q == L' ' || *q == L'\t') ++q;
                wchar_t digit = *q;
                if (digit != L'\0') ++q;
                while (*q == L' ' || *q == L'\t' || *q == L'\r' || *q == L'\n') ++q;
                const wchar_t* slotArg = nullptr;
                const wchar_t* slotLabel = nullptr;
                if (*q == L'\0' && digit == L'1') { slotArg = L"sfx+efx"; slotLabel = L"SFX+EFX"; }
                else if (*q == L'\0' && digit == L'2') { slotArg = L"sfx+mfx"; slotLabel = L"SFX+MFX"; }
                else if (*q == L'\0' && digit == L'3') { slotArg = L"lfx+gfx"; slotLabel = L"LFX+GFX"; }
                else if (*q == L'\0' && digit == L'4') { slotArg = L"sfx"; slotLabel = L"SFX"; }
                else if (*q == L'\0' && digit == L'5') { slotArg = L"mfx"; slotLabel = L"MFX"; }
                else if (*q == L'\0' && digit == L'6') { slotArg = L"efx"; slotLabel = L"EFX"; }
                else if (*q == L'\0' && digit == L'7') { slotArg = L"lfx"; slotLabel = L"LFX"; }
                else if (*q == L'\0' && digit == L'8') { slotArg = L"gfx"; slotLabel = L"GFX"; }
                if (!slotArg) {
                    wprintf(L"スロット選択が不正なため中止しました（1〜8のどれか1文字で入力してください）。\n");
                } else {
                    wprintf(L"対象: %s %s\nスロット: %s\n",
                            eps[n - 1].name.c_str(), eps[n - 1].guid.c_str(), slotLabel);
                    wprintf(L"本当にインストールしますか？ 音が出なくなる可能性があり、戻す手順はREADMEにあります。\n"
                            L"続ける場合は YES と入力: ");
                    if (!fgetws(line, 128, stdin)) return 0;
                    if (wcsncmp(line, L"YES", 3) == 0) CmdInstall(n, slotArg, false);
                    else wprintf(L"中止しました。\n");
                }
            }
        }
        else if (choice == 3) CmdUninstall(false);
        else if (choice == 6) CmdUpdateDll();
        else if (choice == 7) CmdSelfTest();
        else if (choice == 4) CmdStatus();
        else if (choice == 5) {
            wprintf(L"ゲイン（0.00-2.00、1.00=素通し）: ");
            if (!fgetws(line, 128, stdin)) return 0;
            double g = 0;
            if (ParseGain(line, g)) CmdSetGain(g);
            else wprintf(L"数値として読めませんでした。変更していません。\n");
        }
        wprintf(L"\n");
    }
}

int wmain(int argc, wchar_t** argv) {
    // Console output in Japanese; keep errors visible for double-click use.
    _setmode(_fileno(stdout), _O_U16TEXT);
    _setmode(_fileno(stdin), _O_U16TEXT);
    if (argc < 2) return Interactive();
    std::wstring cmd = argv[1];
    if (cmd == L"list") return CmdList();
    if (cmd == L"status") return CmdStatus();
    if (cmd == L"update-dll") return CmdUpdateDll();
    if (cmd == L"selftest") return CmdSelfTest();
    if (cmd == L"uninstall") return CmdUninstall(argc >= 3 && wcscmp(argv[2], L"--force") == 0);
    if (cmd == L"set-gain" && argc >= 3) {
        double g = 0;
        if (!ParseGain(argv[2], g)) { wprintf(L"ゲインは0.00〜2.00の数値で指定してください。\n"); return 1; }
        return CmdSetGain(g);
    }
    if (cmd == L"install" && argc >= 3) {
        std::wstring slot; bool force = false;
        for (int i = 3; i < argc; ++i) {
            if (wcscmp(argv[i], L"--force") == 0) force = true;
            else if (wcscmp(argv[i], L"--slot") == 0 && i + 1 < argc) slot = argv[++i];
            else { wprintf(L"不明な引数です: %s\n", argv[i]); PrintUsage(); return 1; }
        }
        return CmdInstall(_wtoi(argv[2]), slot, force);
    }
    PrintUsage();
    return 1;
}
