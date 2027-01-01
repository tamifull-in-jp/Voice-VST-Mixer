// ApoInstaller.h (v0.62) - APO自動導入/元に戻す。
//
// apo-probe v0.2.0 の ApoProbeTool.cpp で実機実証済みの手順を移植した:
//  - 対象はキャプチャエンドポイント1つの LFX スロット(pid=1)のみ。
//    SFX/MFX/EFX はグラフに採用されず、LFXのみで共有メモリ差し替えが
//    成功した構成そのまま。処理モード値は旧方式には書かない。
//  - 触る値は全部先にバックアップする(スロット/処理モード名/
//    DisableSysFx/DisableProtectedAudioDG/GainMilli)。「元に戻す」は
//    元の型・バイト列/不在までそのまま復元する。バックアップの置き場
//    (HKLM\SOFTWARE\LatencyProbeApoProbe\Backup)もツールと同じなので、
//    ツールで導入済みのPCでも導入済み表示と「元に戻す」がそのまま効く。
//  - 導入済み/不完全バックアップがある間は再導入を拒否する
//    (バックアップを上書きして元の値を失わないため)。
//  - DLLはexeに埋め込んだリソース(RCDATA 101)から
//    %ProgramFiles%\LatencyProbeApoProbe\ApoProbe.dll へ展開する
//    (ツールと同じ置き場所・DACL。ログはProgramData側)。
//    exe単体で完結するので配布物にDLLを添える必要がない。
//  - ゲインは導入時に1.000(GainMilli=1000)へそろえる。元の値は
//    バックアップ済みで「元に戻す」で戻る。ツールはゲインを触らな
//    かったが、素通しが既定という前提を自動導入でも保証するため。
//  - DisableProtectedAudioDG は再生APO(v0.64.10)と共有の値のため、
//    元の値は共有記録(HKLM\SOFTWARE\TVVSM\ProtectedAudioBackup)に
//    1つだけ保持し、どちらか一方でも導入中は1を維持する。両方外した
//    時に元の値へ戻す。
//  - Audiosrv再起動は失敗実績があるため行わない。導入/復元の後は
//    PC再起動を案内する。
//  - 管理者権限が要る。非管理者時は自プロセスを runas で再起動し、
//    --apo-install/--apo-uninstall 引数で導入/復元だけを実行して
//    結果ファイル経由で親へ返す(子はGUIを開かない)。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace apoInstall
{
    enum Code : int
    {
        codeOk = 0,          // 成功
        codeError = 1,       // 失敗(変更なし、または記録を残して中止)
        codeNeedsForce = 2,  // 確認のうえ force で再実行すれば進める
        codeCancelled = 3,   // UACキャンセル等(変更なし)
        codeUnsupported = 4  // Windows以外
    };

    struct Result
    {
        int code = codeError;
        std::string message; // UTF-8(UI表示用)
    };

    struct Endpoint
    {
        std::wstring guid;   // {....} 形式
        std::string name;    // UTF-8(UI表示用)
        std::wstring nameWide; // レジストリへ書く元の名前
        std::uint32_t state = 0; // 1=有効 2=無効 4=接続なし 8=抜かれている
        std::wstring lfxClsid;   // 空=空き
        bool otherSlotOccupied = false; // SFX/MFX/EFX/GFXに他APOあり
        bool ourSlotPresent = false;    // どこかのスロットに自APOあり
        bool compositePresent = false;
        bool readError = false;
    };

    struct State
    {
        bool supported = false;
        bool installed = false;   // 完了記録あり
        bool incomplete = false;  // 記録が途中で切れている
        bool orphan = false;      // 記録なしでスロットに自APOが入っている
        std::wstring endpointGuid;
        std::string endpointName; // UTF-8
        std::string slotName;     // UTF-8
        std::uint32_t slotPid = 0;
        std::uint32_t slotPid2 = 0;
        bool slotMatches = false;   // 記録スロットの実値が自APO
        bool slotRewritten = false; // 記録スロットが他CLSIDに書き換わっている
        bool dllExists = false;
        bool dllMatchesEmbedded = false; // 配置DLL=このexe埋め込み版(v0.64.22)
        bool endpointActive = false;
        bool registeredDllMatches = false;
        bool restartPending = false;     // DLL更新が今回の起動より後(v0.64.22)
        std::string registeredDll; // UTF-8
        std::vector<Endpoint> endpoints;
    };

    // 以下はプラットフォーム別に実装する(Windows以外は未対応を返す)。
    inline bool isAdmin();
    inline State queryState();
    // 導入/復元を実行する。非管理者時はUAC昇格した子プロセスに任せ、
    // 結果を受け取る。待ち時間があるためUIスレッドからは呼ばないこと。
    inline Result runInstall (const std::wstring& endpointGuid, bool force);
    inline Result runUninstall (bool force);
    // 起動引数が昇格子の導入/復元依頼なら実行して true を返す。
    // その場合 exitCode がプロセス終了コードで、GUIは開かない。
    inline bool handleHelperCommandLine (int& exitCode);
}

#if JUCE_WINDOWS
 #include <windows.h>
 #include <aclapi.h>
 #include <sddl.h>
 #include <shellapi.h>
 #include <algorithm>
 #include <cstring>
 #include <cwchar>

namespace apoInstall
{
namespace detail
{
    struct ResultW
    {
        int code = codeError;
        std::wstring message;
    };

    inline const wchar_t* kClsidText = L"{3A9A749C-9BD2-4CCF-AC07-F222D7A37A4B}";
    inline const wchar_t* kAppKey = L"SOFTWARE\\LatencyProbeApoProbe";
    inline const wchar_t* kBackupKey = L"SOFTWARE\\LatencyProbeApoProbe\\Backup";
    inline const wchar_t* kCaptureRoot =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\MMDevices\\Audio\\Capture";
    inline const wchar_t* kFxFmt = L"{d04e05a6-594b-4fb6-a80d-01af5eed7d1d}";
    inline const wchar_t* kModesFmt = L"{d3993a3f-99c2-4402-b5ec-a92a0367664b}";
    inline const wchar_t* kDisableSysFxName = L"{1da5d803-d492-4edd-8c23-e0c0ffee7f0e},5";
    inline const wchar_t* kAudioKey =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Audio";
    inline constexpr int kLfxPid = 1; // 実証済み構成はLFXのみ
    inline constexpr int kDllResourceId = 101;

    struct RegValue
    {
        bool exists = false;
        DWORD type = 0;
        std::vector<BYTE> data;
    };

    inline std::wstring fxValueName (int pid)
    {
        wchar_t buf[128];
        swprintf_s (buf, L"%s,%d", kFxFmt, pid);
        return buf;
    }
    inline std::wstring modesValueName (int pid)
    {
        wchar_t buf[128];
        swprintf_s (buf, L"%s,%d", kModesFmt, pid);
        return buf;
    }
    inline std::wstring endpointFxKey (const std::wstring& guid)
    {
        return std::wstring (kCaptureRoot) + L"\\" + guid + L"\\FxProperties";
    }

    inline bool readValue (const std::wstring& sub, const wchar_t* name, RegValue& out)
    {
        out = RegValue{};
        HKEY key = nullptr;
        LSTATUS s = RegOpenKeyExW (HKEY_LOCAL_MACHINE, sub.c_str(), 0,
                                   KEY_QUERY_VALUE, &key);
        if (s == ERROR_FILE_NOT_FOUND) return true; // キー不在=値不在
        if (s != ERROR_SUCCESS) return false;       // 読めない≠不在
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            DWORD type = 0, size = 0;
            s = RegQueryValueExW (key, name, nullptr, &type, nullptr, &size);
            if (s == ERROR_FILE_NOT_FOUND) { RegCloseKey (key); return true; }
            if (s != ERROR_SUCCESS) { RegCloseKey (key); return false; }
            std::vector<BYTE> data (size);
            DWORD actual = size;
            s = RegQueryValueExW (key, name, nullptr, &type,
                                  size ? data.data() : nullptr, &actual);
            if (s == ERROR_MORE_DATA) continue;
            if (s != ERROR_SUCCESS) { RegCloseKey (key); return false; }
            data.resize (actual);
            out.exists = true;
            out.type = type;
            out.data = data;
            RegCloseKey (key);
            return true;
        }
        RegCloseKey (key);
        return false;
    }
    inline bool writeValue (const std::wstring& sub, const wchar_t* name,
                            DWORD type, const BYTE* data, DWORD size)
    {
        HKEY key = nullptr;
        if (RegCreateKeyExW (HKEY_LOCAL_MACHINE, sub.c_str(), 0, nullptr, 0,
                             KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
            return false;
        LSTATUS s = RegSetValueExW (key, name, 0, type, data, size);
        RegCloseKey (key);
        return s == ERROR_SUCCESS;
    }
    inline bool writeString (const std::wstring& sub, const wchar_t* name,
                             const std::wstring& v)
    {
        return writeValue (sub, name, REG_SZ, (const BYTE*) v.c_str(),
                           (DWORD) (v.size() + 1) * sizeof (wchar_t));
    }
    inline bool writeDword (const std::wstring& sub, const wchar_t* name, DWORD v)
    {
        return writeValue (sub, name, REG_DWORD, (const BYTE*) &v, sizeof (v));
    }
    inline bool deleteValue (const std::wstring& sub, const wchar_t* name)
    {
        HKEY key = nullptr;
        if (RegOpenKeyExW (HKEY_LOCAL_MACHINE, sub.c_str(), 0,
                           KEY_SET_VALUE, &key) != ERROR_SUCCESS)
            return true;
        LSTATUS s = RegDeleteValueW (key, name);
        RegCloseKey (key);
        return s == ERROR_SUCCESS || s == ERROR_FILE_NOT_FOUND;
    }
    inline bool restoreValue (const std::wstring& sub, const wchar_t* name,
                              const RegValue& v)
    {
        if (! v.exists) return deleteValue (sub, name);
        return writeValue (sub, name, v.type, v.data.data(), (DWORD) v.data.size());
    }
    inline std::wstring readStringValue (const std::wstring& sub, const wchar_t* name)
    {
        RegValue v;
        if (! readValue (sub, name, v) || ! v.exists) return L"";
        if ((v.type == REG_SZ || v.type == REG_EXPAND_SZ)
            && v.data.size() >= sizeof (wchar_t))
        {
            std::wstring text ((const wchar_t*) v.data.data(),
                               v.data.size() / sizeof (wchar_t));
            size_t nul = text.find (L'\0');
            if (nul != std::wstring::npos) text.resize (nul);
            return text;
        }
        return L"";
    }
    inline DWORD readDwordValue (const std::wstring& sub, const wchar_t* name,
                                 DWORD fallback)
    {
        RegValue v;
        if (! readValue (sub, name, v) || ! v.exists || v.data.size() < 4)
            return fallback;
        DWORD d = 0;
        std::memcpy (&d, v.data.data(), 4);
        return d;
    }
    // REG_SZ "{...}" と REG_BINARY PROPVARIANT VT_CLSID の両形式を読む。
    inline std::wstring parseClsidValue (const RegValue& v)
    {
        if (! v.exists) return L"";
        if ((v.type == REG_SZ || v.type == REG_EXPAND_SZ)
            && v.data.size() >= sizeof (wchar_t))
        {
            std::wstring text ((const wchar_t*) v.data.data(),
                               v.data.size() / sizeof (wchar_t));
            size_t nul = text.find (L'\0');
            if (nul != std::wstring::npos) text.resize (nul);
            return text;
        }
        if (v.type == REG_BINARY && v.data.size() >= 24)
        {
            DWORD vt = 0;
            std::memcpy (&vt, v.data.data(), 4);
            if ((vt & 0xFFFF) == 72) // VT_CLSID
            {
                GUID g;
                std::memcpy (&g, v.data.data() + 8, sizeof (g));
                wchar_t buf[64];
                if (StringFromGUID2 (g, buf, 64) > 0) return buf;
            }
        }
        return L"(unknown format)";
    }
    inline bool isOurClsid (const std::wstring& s)
    {
        return _wcsicmp (s.c_str(), kClsidText) == 0;
    }
    inline bool isGuidText (const std::wstring& s)
    {
        if (s.size() != 38 || s[0] != L'{' || s[37] != L'}') return false;
        for (size_t i = 1; i < 37; ++i)
        {
            wchar_t c = s[i];
            if (i == 9 || i == 14 || i == 19 || i == 24)
            {
                if (c != L'-') return false;
            }
            else if (! ((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f')
                        || (c >= L'A' && c <= L'F')))
                return false;
        }
        return true;
    }

    inline std::string toUtf8 (const std::wstring& text);
    inline std::wstring fromUtf8 (const std::string& text);

    inline std::vector<Endpoint> listEndpoints()
    {
        std::vector<Endpoint> result;
        HKEY root = nullptr;
        if (RegOpenKeyExW (HKEY_LOCAL_MACHINE, kCaptureRoot, 0,
                           KEY_ENUMERATE_SUB_KEYS, &root) != ERROR_SUCCESS)
            return result;
        const int otherPids[] = { 5, 6, 7, 2 }; // SFX/MFX/EFX/GFX
        for (DWORD i = 0;; ++i)
        {
            wchar_t sub[256];
            DWORD len = 256;
            if (RegEnumKeyExW (root, i, sub, &len, nullptr, nullptr,
                               nullptr, nullptr) != ERROR_SUCCESS)
                break;
            Endpoint ep;
            ep.guid = sub;
            if (! isGuidText (ep.guid)) continue;
            std::wstring base = std::wstring (kCaptureRoot) + L"\\" + ep.guid;
            ep.state = readDwordValue (base, L"DeviceState", 0);
            std::wstring props = base + L"\\Properties";
            ep.nameWide = readStringValue (props, L"{a45c254e-df1c-4efd-8020-67d146a850e0},14");
            if (ep.nameWide.empty())
                ep.nameWide = readStringValue (props, L"{a45c254e-df1c-4efd-8020-67d146a850e0},2");
            if (ep.nameWide.empty()) ep.nameWide = L"(名前なし)";
            ep.name = toUtf8 (ep.nameWide);
            std::wstring fx = endpointFxKey (ep.guid);
            RegValue v;
            if (! readValue (fx, fxValueName (kLfxPid).c_str(), v))
                ep.readError = true;
            ep.lfxClsid = parseClsidValue (v);
            ep.ourSlotPresent = isOurClsid (ep.lfxClsid);
            for (int pid : otherPids)
            {
                RegValue ov;
                if (! readValue (fx, fxValueName (pid).c_str(), ov))
                    ep.readError = true;
                std::wstring clsid = parseClsidValue (ov);
                if (! clsid.empty() && ! isOurClsid (clsid))
                    ep.otherSlotOccupied = true;
                if (isOurClsid (clsid))
                    ep.ourSlotPresent = true;
            }
            for (int pid : { 13, 14, 15 })
            {
                RegValue cv;
                readValue (fx, fxValueName (pid).c_str(), cv);
                if (cv.exists) ep.compositePresent = true;
            }
            result.push_back (ep);
        }
        RegCloseKey (root);
        // 有効なマイクを先頭へ(選択の既定を実用側に寄せる)。
        std::stable_sort (result.begin(), result.end(),
                          [] (const Endpoint& a, const Endpoint& b)
                          { return (a.state == 1) > (b.state == 1); });
        return result;
    }

    inline bool alreadyInstalled()
    {
        return readDwordValue (kBackupKey, L"Complete", 0) != 0
               && ! readStringValue (kBackupKey, L"EndpointGuid").empty();
    }
    inline bool incompleteBackup()
    {
        return ! alreadyInstalled()
               && ! readStringValue (kBackupKey, L"EndpointGuid").empty();
    }
    inline bool backupOne (const wchar_t* prefix, const RegValue& v)
    {
        std::wstring p = prefix;
        bool ok = writeDword (kBackupKey, (p + L"Exists").c_str(), v.exists ? 1 : 0)
                  && writeDword (kBackupKey, (p + L"Type").c_str(), v.type);
        if (ok && v.exists)
            ok = writeValue (kBackupKey, (p + L"Data").c_str(), REG_BINARY,
                             v.data.data(), (DWORD) v.data.size());
        return ok;
    }
    inline RegValue loadBackupOne (const wchar_t* prefix)
    {
        RegValue v;
        std::wstring p = prefix;
        v.exists = readDwordValue (kBackupKey, (p + L"Exists").c_str(), 0) != 0;
        v.type = readDwordValue (kBackupKey, (p + L"Type").c_str(), 0);
        RegValue data;
        readValue (kBackupKey, (p + L"Data").c_str(), data);
        v.data = data.data;
        return v;
    }


    // DisableProtectedAudioDG はマイクAPOと再生APOで共有の値(v0.64.10)。
    // 元の値は共有記録に1つだけ保持し、どちらか一方でも導入中は1を
    // 維持する。片方を外しただけで、もう片方のAPOが読めなくなる
    // (保護付きオーディオで弾かれる)事故を防ぐため。
    inline const wchar_t* kSharedProtectedKey =
        L"SOFTWARE\\TVVSM\\ProtectedAudioBackup";
    inline const wchar_t* kOtherBackupKey = L"SOFTWARE\\TVVSMRenderApo\\Backup";

    inline bool otherApoInstalled()
    {
        return readDwordValue (kOtherBackupKey, L"Complete", 0) != 0
               && ! readStringValue (kOtherBackupKey, L"EndpointGuid").empty();
    }
    inline RegValue loadBackupOneFrom (const wchar_t* key,
                                       const wchar_t* prefix)
    {
        RegValue v;
        std::wstring p = prefix;
        v.exists = readDwordValue (key, (p + L"Exists").c_str(), 0) != 0;
        v.type = readDwordValue (key, (p + L"Type").c_str(), 0);
        RegValue data;
        readValue (key, (p + L"Data").c_str(), data);
        v.data = data.data;
        return v;
    }
    // 導入前: 共有記録が無ければ元の値をそこへ控える。もう片方のAPOが
    // 導入中なら現在値は1に書き換わっているので、元の値はそちらの
    // バックアップから写す(旧版で導入済みのPCでも元の値を失わない)。
    inline bool ensureSharedProtectedBackup (const RegValue& current)
    {
        if (readDwordValue (kSharedProtectedKey, L"Complete", 0) != 0)
            return true;
        RegValue original = otherApoInstalled()
            ? loadBackupOneFrom (kOtherBackupKey, L"DisableProtected")
            : current;
        std::wstring p = L"DisableProtected";
        bool ok = writeDword (kSharedProtectedKey, (p + L"Exists").c_str(),
                              original.exists ? 1 : 0)
                  && writeDword (kSharedProtectedKey, (p + L"Type").c_str(),
                                 original.type);
        if (ok && original.exists)
            ok = writeValue (kSharedProtectedKey, (p + L"Data").c_str(),
                             REG_BINARY, original.data.data(),
                             (DWORD) original.data.size());
        return ok && writeDword (kSharedProtectedKey, L"Complete", 1);
    }
    // 導入が成立しなかった時: もう片方が導入中でなければ共有記録も
    // 消し、手動変更を古い記録で上書きしないようにする。
    inline void discardSharedProtectedBackupIfAlone()
    {
        if (! otherApoInstalled())
            RegDeleteTreeW (HKEY_LOCAL_MACHINE, kSharedProtectedKey);
    }
    // 元に戻す時: もう片方が導入中なら1を維持し共有記録も残す。
    // 両方外れる時だけ共有記録(無ければ自分のバックアップ)の
    // 元の値へ戻して共有記録を消す。
    inline bool restoreProtectedOnUninstall()
    {
        if (otherApoInstalled())
            return writeDword (kAudioKey, L"DisableProtectedAudioDG", 1);
        RegValue original =
            readDwordValue (kSharedProtectedKey, L"Complete", 0) != 0
                ? loadBackupOneFrom (kSharedProtectedKey, L"DisableProtected")
                : loadBackupOne (L"DisableProtected");
        bool ok = restoreValue (kAudioKey, L"DisableProtectedAudioDG",
                                original);
        if (ok)
            RegDeleteTreeW (HKEY_LOCAL_MACHINE, kSharedProtectedKey);
        return ok;
    }

    inline std::wstring programDataDir()
    {
        wchar_t buf[MAX_PATH];
        DWORD n = GetEnvironmentVariableW (L"ProgramData", buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return L"C:\\ProgramData\\LatencyProbeApoProbe";
        return std::wstring (buf) + L"\\LatencyProbeApoProbe";
    }
    inline std::wstring dllDir()
    {
        wchar_t buf[MAX_PATH];
        DWORD n = GetEnvironmentVariableW (L"ProgramFiles", buf, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return L"C:\\Program Files\\LatencyProbeApoProbe";
        return std::wstring (buf) + L"\\LatencyProbeApoProbe";
    }
    inline std::wstring installedDllPath() { return dllDir() + L"\\ApoProbe.dll"; }

    inline bool applyDacl (const std::wstring& path, const wchar_t* sddl)
    {
        PSECURITY_DESCRIPTOR sd = nullptr;
        if (! ConvertStringSecurityDescriptorToSecurityDescriptorW (
                sddl, SDDL_REVISION_1, &sd, nullptr))
            return false;
        BOOL present = FALSE, defaulted = FALSE;
        PACL dacl = nullptr;
        bool ok = GetSecurityDescriptorDacl (sd, &present, &dacl, &defaulted) != FALSE
                  && present != FALSE && dacl != nullptr;
        if (ok)
        {
            std::wstring mutablePath = path;
            ok = SetNamedSecurityInfoW (&mutablePath[0], SE_FILE_OBJECT,
                                        DACL_SECURITY_INFORMATION
                                            | PROTECTED_DACL_SECURITY_INFORMATION,
                                        nullptr, nullptr, dacl, nullptr) == ERROR_SUCCESS;
        }
        LocalFree (sd);
        return ok;
    }
    // audiodg(Local Service)がapo.logへ書けるよう、フォルダとログの
    // DACLをツールと同じ内容にそろえる。失敗は警告扱いで導入は止めない。
    inline bool ensureLogWritable()
    {
        std::wstring dir = programDataDir();
        std::wstring log = dir + L"\\apo.log";
        if (! CreateDirectoryW (dir.c_str(), nullptr)
            && GetLastError() != ERROR_ALREADY_EXISTS)
            return false;
        HANDLE h = CreateFileW (log.c_str(), FILE_APPEND_DATA,
                                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) CloseHandle (h);
        bool dirOk = applyDacl (dir,
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;FA;;;S-1-5-19)(A;OICI;GRGX;;;AU)");
        bool logOk = applyDacl (log,
            L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;S-1-5-19)(A;;GR;;;AU)");
        return dirOk && logOk && h != INVALID_HANDLE_VALUE;
    }
    // DLL置き場は管理者だけが書ける形(Equalizer APO方式)。audiodgは
    // 読み取り/実行のみで、DLLを差し替えられない。
    inline bool ensureDllDir()
    {
        std::wstring dir = dllDir();
        if (! CreateDirectoryW (dir.c_str(), nullptr)
            && GetLastError() != ERROR_ALREADY_EXISTS)
            return false;
        return applyDacl (dir,
            L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;GRGX;;;S-1-5-19)(A;OICI;GRGX;;;AU)");
    }
    inline void applyDllFileDacl (const std::wstring& dllPath)
    {
        applyDacl (dllPath,
            L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;GRGX;;;S-1-5-19)(A;;GRGX;;;AU)");
    }

    inline bool fileBytesEqual (const std::wstring& path, const BYTE* data, DWORD size)
    {
        HANDLE h = CreateFileW (path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER fileSize{};
        bool equal = GetFileSizeEx (h, &fileSize) != FALSE
                     && fileSize.QuadPart == (LONGLONG) size;
        if (equal)
        {
            std::vector<BYTE> buf (size);
            DWORD read = 0;
            equal = ReadFile (h, buf.data(), size, &read, nullptr) != FALSE
                    && read == size
                    && std::memcmp (buf.data(), data, size) == 0;
        }
        CloseHandle (h);
        return equal;
    }

    inline bool embeddedDllMatchesFile (const std::wstring& path)
    {
        HRSRC res = FindResourceW (nullptr, MAKEINTRESOURCEW (kDllResourceId),
                                   MAKEINTRESOURCEW (10));
        HGLOBAL mem = res != nullptr ? LoadResource (nullptr, res) : nullptr;
        DWORD size = res != nullptr ? SizeofResource (nullptr, res) : 0;
        const BYTE* data = mem != nullptr ? (const BYTE*) LockResource (mem) : nullptr;
        return data != nullptr && size >= 10240
               && fileBytesEqual (path, data, size);
    }
    inline std::uint64_t unixNowSeconds()
    {
        FILETIME ft{};
        GetSystemTimeAsFileTime (&ft);
        ULARGE_INTEGER v{};
        v.LowPart = ft.dwLowDateTime; v.HighPart = ft.dwHighDateTime;
        return v.QuadPart > 116444736000000000ull
             ? (v.QuadPart - 116444736000000000ull) / 10000000ull : 0;
    }
    inline void markDllUpdated()
    {
        // 再起動待ち判定用。失敗しても導入自体は成功扱いのままにする。
        writeString (kAppKey, L"DllUpdatedUnix",
                     std::to_wstring (unixNowSeconds()));
    }

    // exe埋め込みDLLをProgram Files側へ展開する。既存と同一バイトなら
    // 触らない(audiodgが掴んでいても再導入を邪魔しないため)。
    inline bool extractEmbeddedDll (std::wstring& error, bool& logWarning,
                                    bool* changed = nullptr)
    {
        logWarning = ! ensureLogWritable();
        if (! ensureDllDir())
        {
            error = L"DLL用フォルダを作れませんでした: " + dllDir()
                    + L"（管理者として実行できているか確認してください）";
            return false;
        }
        // RT_RCDATAはUNICODE未定義のこのターゲットではLPSTR型に展開され
        // FindResourceW(LPCWSTR)と合わない(v0.62.1ビルド失敗)。種類も
        // 明示的にW版で作る(10 = RT_RCDATA)。
        HRSRC res = FindResourceW (nullptr, MAKEINTRESOURCEW (kDllResourceId),
                                   MAKEINTRESOURCEW (10));
        HGLOBAL mem = res != nullptr ? LoadResource (nullptr, res) : nullptr;
        DWORD size = res != nullptr ? SizeofResource (nullptr, res) : 0;
        const BYTE* data = mem != nullptr ? (const BYTE*) LockResource (mem) : nullptr;
        if (data == nullptr || size < 10240 || data[0] != 'M' || data[1] != 'Z')
        {
            error = L"APOのDLLがexeに埋め込まれていません（ビルド不備の可能性）。"
                    L"設定は変更していません。";
            return false;
        }
        std::wstring dst = installedDllPath();
        if (fileBytesEqual (dst, data, size))
        {
            if (changed != nullptr) *changed = false;
            applyDllFileDacl (dst);
            return true;
        }
        if (changed != nullptr) *changed = true;
        std::wstring tmp = dst + L".tmp-" + std::to_wstring (GetCurrentProcessId());
        HANDLE h = CreateFileW (tmp.c_str(), GENERIC_WRITE, 0, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        bool ok = h != INVALID_HANDLE_VALUE;
        DWORD writtenTotal = 0;
        while (ok && writtenTotal < size)
        {
            DWORD written = 0;
            ok = WriteFile (h, data + writtenTotal, size - writtenTotal,
                            &written, nullptr) != FALSE && written > 0;
            writtenTotal += written;
        }
        if (ok) ok = FlushFileBuffers (h) != FALSE;
        if (h != INVALID_HANDLE_VALUE) CloseHandle (h);
        std::wstring oldDll;
        if (ok && GetFileAttributesW (dst.c_str()) != INVALID_FILE_ATTRIBUTES)
        {
            // ロード中DLLでもリネーム退避は可能。更新成功率を上げる。
            oldDll = dst + L".old-" + std::to_wstring (GetTickCount64());
            if (! MoveFileExW (dst.c_str(), oldDll.c_str(),
                               MOVEFILE_WRITE_THROUGH))
                oldDll.clear(); // 退避できなければ通常置換に賭ける
        }
        if (ok)
            ok = MoveFileExW (tmp.c_str(), dst.c_str(),
                              MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        if (ok && ! oldDll.empty())
            MoveFileExW (oldDll.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
        if (! ok && ! oldDll.empty()
            && GetFileAttributesW (dst.c_str()) == INVALID_FILE_ATTRIBUTES)
            MoveFileExW (oldDll.c_str(), dst.c_str(), MOVEFILE_WRITE_THROUGH);
        if (! ok)
        {
            DWORD err = GetLastError();
            DeleteFileW (tmp.c_str());
            error = L"DLLを配置できませんでした（エラー" + std::to_wstring (err)
                    + L"）: " + dst
                    + L"\nDLLが使用中の場合はPC再起動直後に「APOを導入／更新」を押し直すか、「元に戻す」→PC再起動→「APOを導入／更新」の順で"
                      L"やり直してください。設定は変更していません。";
            return false;
        }
        applyDllFileDacl (dst);
        return true;
    }

    // COM + AudioEngine登録。ApoProbeTool.cpp / ApoProbe.cpp の
    // DllRegisterServer と同内容(Major=2 Minor=0、Flags=15)。
    inline bool writeRegistration (const std::wstring& dstDll)
    {
        std::wstring clsidKey = std::wstring (L"SOFTWARE\\Classes\\CLSID\\") + kClsidText;
        std::wstring apoKey =
            std::wstring (L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\")
            + kClsidText;
        return writeString (clsidKey, nullptr, L"TVVSM APO (gain/shared)")
               && writeString (clsidKey + L"\\InprocServer32", nullptr, dstDll)
               && writeString (clsidKey + L"\\InprocServer32", L"ThreadingModel", L"Both")
               && writeString (apoKey, L"FriendlyName", L"TVVSM APO (gain/shared)")
               && writeString (apoKey, L"Copyright", L"tami (prototype)")
               && writeDword (apoKey, L"MajorVersion", 2)
               && writeDword (apoKey, L"MinorVersion", 0)
               && writeDword (apoKey, L"Flags", 15)
               && writeDword (apoKey, L"MinInputConnections", 1)
               && writeDword (apoKey, L"MaxInputConnections", 1)
               && writeDword (apoKey, L"MinOutputConnections", 1)
               && writeDword (apoKey, L"MaxOutputConnections", 1)
               && writeDword (apoKey, L"MaxInstances", 0xFFFFFFFFu)
               && writeDword (apoKey, L"NumAPOInterfaces", 3)
               && writeString (apoKey, L"APOInterface0",
                               L"{FD7F2B29-24D0-4B5C-B177-592C39F9CA10}")
               && writeString (apoKey, L"APOInterface1",
                               L"{5FA00F27-ADD6-499A-8A9D-6B98521FA75B}")
               && writeString (apoKey, L"APOInterface2",
                               L"{BAFE99D2-7436-44CE-9E0E-4D89AFBFFF56}");
    }
    inline void deleteRegistration()
    {
        RegDeleteTreeW (HKEY_LOCAL_MACHINE,
            (std::wstring (L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\")
             + kClsidText).c_str());
        RegDeleteTreeW (HKEY_LOCAL_MACHINE,
            (std::wstring (L"SOFTWARE\\Classes\\CLSID\\") + kClsidText).c_str());
    }

    inline std::string toUtf8 (const std::wstring& text)
    {
        if (text.empty()) return {};
        int n = WideCharToMultiByte (CP_UTF8, 0, text.c_str(), (int) text.size(),
                                     nullptr, 0, nullptr, nullptr);
        if (n <= 0) return {};
        std::string out ((size_t) n, '\0');
        WideCharToMultiByte (CP_UTF8, 0, text.c_str(), (int) text.size(),
                             &out[0], n, nullptr, nullptr);
        return out;
    }
    inline std::wstring fromUtf8 (const std::string& text)
    {
        if (text.empty()) return {};
        int n = MultiByteToWideChar (CP_UTF8, 0, text.c_str(), (int) text.size(),
                                     nullptr, 0);
        if (n <= 0) return {};
        std::wstring out ((size_t) n, L'\0');
        MultiByteToWideChar (CP_UTF8, 0, text.c_str(), (int) text.size(),
                             &out[0], n);
        return out;
    }
    inline bool writeTextFileUtf8 (const std::wstring& path, const std::wstring& text)
    {
        std::string utf8 = toUtf8 (text);
        HANDLE h = CreateFileW (path.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        DWORD written = 0;
        bool ok = utf8.empty()
                  || (WriteFile (h, utf8.data(), (DWORD) utf8.size(),
                                 &written, nullptr) != FALSE
                      && written == utf8.size());
        CloseHandle (h);
        return ok;
    }
    inline bool readTextFileUtf8 (const std::wstring& path, std::wstring& text)
    {
        HANDLE h = CreateFileW (path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER size{};
        bool ok = GetFileSizeEx (h, &size) != FALSE && size.QuadPart >= 0
                  && size.QuadPart < 1024 * 1024;
        std::string buf;
        if (ok)
        {
            buf.resize ((size_t) size.QuadPart);
            DWORD read = 0;
            ok = buf.empty()
                 || (ReadFile (h, &buf[0], (DWORD) buf.size(), &read, nullptr) != FALSE
                     && read == buf.size());
        }
        CloseHandle (h);
        if (ok) text = fromUtf8 (buf);
        return ok;
    }

    // 導入/復元の同時実行を防ぐ(二重起動で片方が書いたCLSIDをもう片方が
    // バックアップしてしまうと、元の値を失う)。管理者プロセス同士なので
    // Global名前空間で足りる。作れない環境ではLocalで代用し、それも
    // 駄目なら従来通り進める(同時実行しなければ問題ないため)。
    struct InstallLock
    {
        HANDLE handle = nullptr;
        bool locked = false;
        bool busy = false;
        InstallLock()
        {
            handle = CreateMutexW (nullptr, FALSE,
                                   L"Global\\LatencyProbeApoInstallMutex");
            if (handle == nullptr)
                handle = CreateMutexW (nullptr, FALSE,
                                       L"Local\\LatencyProbeApoInstallMutex");
            if (handle != nullptr)
            {
                DWORD wait = WaitForSingleObject (handle, 30000);
                locked = wait == WAIT_OBJECT_0 || wait == WAIT_ABANDONED;
                busy = ! locked;
            }
        }
        ~InstallLock()
        {
            if (locked) ReleaseMutex (handle);
            if (handle != nullptr) CloseHandle (handle);
        }
        InstallLock (const InstallLock&) = delete;
        InstallLock& operator= (const InstallLock&) = delete;
    };

    inline ResultW doInstall (const std::wstring& guid, bool force)
    {
        if (! isAdmin())
            return { codeError, L"管理者権限で実行できていません。変更していません。" };
        InstallLock lock;
        if (lock.busy)
            return { codeError,
                     L"別の導入／元に戻すが進行中です。終わってから"
                     L"「状態を再確認」してください。変更していません。" };
        if (! isGuidText (guid))
            return { codeError, L"対象マイクの指定が不正です。変更していません。" };
        if (alreadyInstalled())
        {
            // v0.64.21: 同じマイクへの再実行はDLL更新として扱う。
            // バックアップ/スロット/ゲインは一切触らず、埋め込みDLLと
            // COM登録だけを更新する。audiodgが旧DLLを掴んでいる間は
            // 置換に失敗することがあり、その場合は再起動を挟む旧手順。
            std::wstring name = readStringValue (kBackupKey, L"EndpointName");
            std::wstring installedGuid =
                readStringValue (kBackupKey, L"EndpointGuid");
            if (_wcsicmp (installedGuid.c_str(), guid.c_str()) != 0)
                return { codeError,
                         L"すでに別のマイク（" + name + L"）へ導入済みです。"
                         L"対象を変える場合は「元に戻す」→PC再起動→"
                         L"「APOを導入／更新」の順です。変更していません。" };
            // 更新しても効かない状態(スロット書き換わり等)を成功扱いにしない
            RegValue slotValue, protectedValue;
            const std::wstring fxKey = endpointFxKey (installedGuid);
            const bool slotOk =
                readValue (fxKey, fxValueName (kLfxPid).c_str(), slotValue)
                && isOurClsid (parseClsidValue (slotValue));
            const bool protectedOk =
                readValue (kAudioKey, L"DisableProtectedAudioDG", protectedValue)
                && protectedValue.exists && protectedValue.data.size() >= 4
                && protectedValue.data[0] == 1;
            if (! slotOk || ! protectedOk)
                return { codeError,
                         L"APOの登録状態がずれているため、DLL更新だけでは効きません。"
                         L"「元に戻す」→PC再起動→「APOを導入／更新」の順で入れ直してください。"
                         L"変更していません。" };
            std::wstring extractError;
            bool logWarning = false;
            bool dllChanged = false;
            if (! extractEmbeddedDll (extractError, logWarning, &dllChanged))
                return { codeError, extractError };
            if (! writeRegistration (installedDllPath()))
                return { codeError,
                         L"APO DLLは配置しましたがCOM登録を更新できませんでした。"
                         L"PC再起動後に「状態を再確認」してください。" };
            if (dllChanged) markDllUpdated();
            std::wstring message =
                L"APO DLLを更新しました: " + name + L"（LFX、設定・バックアップはそのまま）\n"
                L"新しいDLLの反映にはPCを再起動してください"
                L"（再起動するまでは旧DLLのままです）。\n"
                L"再起動後、Discord等のマイク使用を開始し、"
                L"TVVSM「出力分け」のAPO診断で実レート／モードを確認してください。";
            if (logWarning)
                message += L"\n※ログ用フォルダの権限を設定できませんでした"
                           L"（APO自体は動きますが、診断ログが残らない可能性があります）。";
            return { codeOk, message };
        }
        if (incompleteBackup())
            return { codeError,
                     L"前回の導入記録が途中で切れています（不完全なバックアップ）。"
                     L"元の値を失わないため自動では進めません。記録は消していません。" };

        Endpoint target;
        bool found = false;
        for (const auto& ep : listEndpoints())
        {
            if (_wcsicmp (ep.guid.c_str(), guid.c_str()) == 0)
            {
                target = ep;
                found = true;
            }
            else if (ep.ourSlotPresent)
            {
                return { codeError,
                         L"別のマイク（" + ep.nameWide + L"）に記録なしでAPOが入っています。"
                         L"二重導入を避けるため中止しました。" };
            }
        }
        if (! found)
            return { codeError,
                     L"対象マイクが見つかりません（取り外し／ドライバ変更の可能性）。"
                     L"「状態を再確認」で一覧を取り直してください。" };
        if (target.readError)
            return { codeError,
                     L"このマイクの設定を正しく読めなかったため中止しました"
                     L"（既存APOを上書きしないため）。" };
        if (target.ourSlotPresent)
            return { codeError,
                     L"このマイクには記録なしでAPOが入っています。"
                     L"自動では上書きしません。" };
        if (! target.lfxClsid.empty())
            return { codeError,
                     L"このマイクのLFXスロットは既存APO（" + target.lfxClsid
                     + L"）で埋まっているため導入できません"
                       L"（既存のドライバAPOを上書きしない方針のため）。" };
        if (! force && (target.otherSlotOccupied || target.compositePresent))
        {
            std::wstring why;
            if (target.otherSlotOccupied)
                why += L"このマイクの他のスロット（SFX/MFX/EFX/GFX）に既存APOがあります。"
                       L"LFXへ書くとそちらが無視され、ドライバのノイズ抑制等が"
                       L"効かなくなる可能性があります。\n";
            if (target.compositePresent)
                why += L"このマイクはCompositeFX方式のため、LFXスロットでは"
                       L"効かない可能性があります。\n";
            return { codeNeedsForce, why + L"それでも導入しますか？" };
        }

        std::wstring extractError;
        bool logWarning = false;
        if (! extractEmbeddedDll (extractError, logWarning))
            return { codeError, extractError };

        std::wstring fxKey = endpointFxKey (target.guid);
        RegValue oldFx, oldModes, oldDisableSysFx, oldDisableProtected, oldGain;
        bool readOk =
            readValue (fxKey, fxValueName (kLfxPid).c_str(), oldFx)
            && readValue (fxKey, modesValueName (kLfxPid).c_str(), oldModes)
            && readValue (fxKey, kDisableSysFxName, oldDisableSysFx)
            && readValue (kAudioKey, L"DisableProtectedAudioDG", oldDisableProtected)
            && readValue (kAppKey, L"GainMilli", oldGain);
        if (! readOk)
            return { codeError,
                     L"現在の設定を読めなかったため中止しました"
                     L"（レジストリは何も変更していません）。" };

        RegValue absent;
        bool backupOk =
            writeString (kBackupKey, L"EndpointGuid", target.guid)
            && writeString (kBackupKey, L"EndpointName", target.nameWide)
            && writeString (kBackupKey, L"SlotName", L"LFX")
            && writeDword (kBackupKey, L"SlotPid", (DWORD) kLfxPid)
            && writeDword (kBackupKey, L"SlotPid2", 0)
            && backupOne (L"Fx", oldFx)
            && backupOne (L"Modes", oldModes)
            && backupOne (L"Fx2", absent)
            && backupOne (L"Modes2", absent)
            && backupOne (L"DisableSysFx", oldDisableSysFx)
            && backupOne (L"DisableProtected", oldDisableProtected)
            && ensureSharedProtectedBackup (oldDisableProtected)
            && backupOne (L"Gain", oldGain)
            && writeDword (kBackupKey, L"Complete", 1);
        if (! backupOk)
        {
            // ここまでは対象マイク側を何も変えていないので、途中記録は
            // 消してよい(残すと「不完全なバックアップ」で二度と進めなく
            // なる)。消せなかった時だけ記録を残して報告してもらう。
            discardSharedProtectedBackupIfAlone();
            LSTATUS del = RegDeleteTreeW (HKEY_LOCAL_MACHINE, kBackupKey);
            if (del == ERROR_SUCCESS || del == ERROR_FILE_NOT_FOUND)
                return { codeError,
                         L"バックアップを書けなかったため中止しました。"
                         L"設定は変更していません。もう一度試してください。" };
            return { codeError,
                     L"バックアップを書けず、途中記録も消せませんでした。"
                     L"記録は残してあります。この表示を報告してください。" };
        }

        // レジストリ外にも控えを残す(ツールはexe横だったが、ここは
        // 書き込み可否が安定するProgramData側)。失敗しても導入は続ける。
        {
            auto hex = [] (const RegValue& v)
            {
                std::wstring s;
                wchar_t b[4];
                for (BYTE byte : v.data)
                {
                    swprintf_s (b, L"%02x", byte);
                    s += b;
                }
                return s;
            };
            std::wstring text =
                L"endpoint=" + target.guid + L"\nname=" + target.nameWide
                + L"\nslot=LFX pid=1 pid2=0\n"
                + L"oldFx exists=" + std::to_wstring (oldFx.exists ? 1 : 0)
                + L" type=" + std::to_wstring (oldFx.type) + L" hex=" + hex (oldFx) + L"\n"
                + L"oldModes exists=" + std::to_wstring (oldModes.exists ? 1 : 0)
                + L" type=" + std::to_wstring (oldModes.type) + L" hex=" + hex (oldModes) + L"\n"
                + L"oldDisableSysFx exists=" + std::to_wstring (oldDisableSysFx.exists ? 1 : 0)
                + L" type=" + std::to_wstring (oldDisableSysFx.type)
                + L" hex=" + hex (oldDisableSysFx) + L"\n"
                + L"oldDisableProtected exists="
                + std::to_wstring (oldDisableProtected.exists ? 1 : 0)
                + L" type=" + std::to_wstring (oldDisableProtected.type)
                + L" hex=" + hex (oldDisableProtected) + L"\n"
                + L"oldGain exists=" + std::to_wstring (oldGain.exists ? 1 : 0)
                + L" type=" + std::to_wstring (oldGain.type) + L" hex=" + hex (oldGain) + L"\n";
            writeTextFileUtf8 (programDataDir() + L"\\ApoProbe-backup.txt", text);
        }

        bool ok = writeRegistration (installedDllPath())
                  && writeDword (kAudioKey, L"DisableProtectedAudioDG", 1)
                  && writeString (fxKey, fxValueName (kLfxPid).c_str(), kClsidText)
                  && writeDword (fxKey, kDisableSysFxName, 0)
                  && writeDword (kAppKey, L"GainMilli", 1000);
        if (! ok)
        {
            // 途中失敗はその場で元の値へ戻す。戻し切れたら記録も消す。
            // 1つ失敗しても残りは全部試す(左辺が先に評価される書き方)。
            bool rolledBack =
                restoreValue (fxKey, fxValueName (kLfxPid).c_str(), oldFx);
            rolledBack = restoreValue (fxKey, modesValueName (kLfxPid).c_str(),
                                       oldModes) && rolledBack;
            rolledBack = restoreValue (fxKey, kDisableSysFxName,
                                       oldDisableSysFx) && rolledBack;
            rolledBack = restoreValue (kAudioKey, L"DisableProtectedAudioDG",
                                       oldDisableProtected) && rolledBack;
            rolledBack = restoreValue (kAppKey, L"GainMilli", oldGain)
                         && rolledBack;
            deleteRegistration();
            if (rolledBack)
            {
                discardSharedProtectedBackupIfAlone();
                RegDeleteTreeW (HKEY_LOCAL_MACHINE, kBackupKey);
                return { codeError,
                         L"登録中に失敗したため、元の設定へ戻しました。"
                         L"PCを再起動してからもう一度試してください。" };
            }
            return { codeError,
                     L"登録中に失敗し、完全には戻せませんでした。"
                     L"バックアップ記録は残してあります。"
                     L"PC再起動後に「元に戻す」を試してください。" };
        }

        markDllUpdated();
        std::wstring message =
            L"APOを導入しました: " + target.nameWide + L"（LFX、ゲイン1.000）\n"
            L"反映にはPCを再起動してください（再起動するまでは効きません）。\n"
            L"再起動後、Discord等のマイクにこのマイクを選び、"
            L"「VCバスをAPOへ送る」の✅がONなら自動で送り始めます（✅はプロファイルに保存されます）。";
        if (target.state != 1)
            message += L"\n※選んだマイクは現在「有効」ではありません。"
                       L"Windowsのサウンド設定で有効化を確認してください。";
        if (logWarning)
            message += L"\n※ログ用フォルダの権限を設定できませんでした"
                       L"（APO自体は動きますが、診断ログが残らない可能性があります）。";
        return { codeOk, message };
    }

    inline ResultW doUninstall (bool force)
    {
        if (! isAdmin())
            return { codeError, L"管理者権限で実行できていません。変更していません。" };
        InstallLock lock;
        if (lock.busy)
            return { codeError,
                     L"別の導入／元に戻すが進行中です。終わってから"
                     L"「状態を再確認」してください。変更していません。" };
        if (incompleteBackup())
            return { codeError,
                     L"バックアップが不完全なため自動では戻しません。"
                     L"記録は消していません。" };
        if (! alreadyInstalled())
            return { codeError, L"導入記録がありません（未導入です）。" };

        std::wstring guid = readStringValue (kBackupKey, L"EndpointGuid");
        std::wstring name = readStringValue (kBackupKey, L"EndpointName");
        DWORD pids[2] = { readDwordValue (kBackupKey, L"SlotPid", 5),
                          readDwordValue (kBackupKey, L"SlotPid2", 0) };
        if (! isGuidText (guid) || pids[0] == 0)
            return { codeError,
                     L"導入記録が壊れているため自動では戻しません。記録は残しています。" };
        std::wstring fxKey = endpointFxKey (guid);
        for (int i = 0; i < 2; ++i)
        {
            if (pids[i] == 0) continue;
            RegValue curFx;
            if (! readValue (fxKey, fxValueName ((int) pids[i]).c_str(), curFx))
                return { codeError,
                         L"現在のスロットを読めないため中止しました（記録は残しています）。" };
            std::wstring cur = parseClsidValue (curFx);
            // 空き=途中失敗の残り。戻すのは安全。他CLSIDだけが障害になる。
            if (curFx.exists && ! cur.empty() && ! isOurClsid (cur) && ! force)
                return { codeNeedsForce,
                         L"スロットの現在の値がApoProbeではありません（" + cur + L"）。"
                         L"ドライバ更新等で書き換わった可能性があります。\n"
                         L"バックアップ値で強制的に戻しますか？" };
        }
        // 1つ失敗しても残りは全部試す(左辺が先に評価される書き方)。
        bool ok = restoreValue (fxKey, fxValueName ((int) pids[0]).c_str(),
                                loadBackupOne (L"Fx"));
        ok = restoreValue (fxKey, modesValueName ((int) pids[0]).c_str(),
                           loadBackupOne (L"Modes")) && ok;
        if (pids[1] != 0)
        {
            ok = restoreValue (fxKey, fxValueName ((int) pids[1]).c_str(),
                               loadBackupOne (L"Fx2")) && ok;
            ok = restoreValue (fxKey, modesValueName ((int) pids[1]).c_str(),
                               loadBackupOne (L"Modes2")) && ok;
        }
        ok = restoreValue (fxKey, kDisableSysFxName,
                           loadBackupOne (L"DisableSysFx")) && ok;
        ok = restoreProtectedOnUninstall() && ok;
        ok = restoreValue (kAppKey, L"GainMilli", loadBackupOne (L"Gain"))
             && ok;
        if (! ok)
            return { codeError,
                     L"一部戻せませんでした。バックアップ記録は残してあるので、"
                     L"PC再起動後に再度「元に戻す」を試してください。" };
        deleteRegistration();
        RegDeleteTreeW (HKEY_LOCAL_MACHINE, kBackupKey);
        return { codeOk,
                 L"元に戻しました: " + name + L"\n"
                 L"反映にはPCを再起動してください（再起動するまではAPOが残ります）。\n"
                 L"DLLとログは残っています（削除は再起動後が安全です）。" };
    }

    inline std::wstring exePath()
    {
        wchar_t path[4096] = {};
        DWORD n = GetModuleFileNameW (nullptr, path, 4096);
        // n==バッファ長は切り捨ての可能性。切れたパスで起動しない。
        return n > 0 && n < 4096 ? std::wstring (path, n) : std::wstring();
    }

    // 非管理者時に昇格子へ任せる。結果は一時ファイル経由で受け取る。
    inline ResultW runElevated (bool install, const std::wstring& guid, bool force)
    {
        wchar_t tempDir[MAX_PATH] = {};
        DWORD n = GetTempPathW (MAX_PATH, tempDir);
        if (n == 0 || n >= MAX_PATH)
            return { codeError, L"一時フォルダを特定できませんでした。変更していません。" };
        std::wstring resultPath = std::wstring (tempDir)
            + L"LatencyProbeApoResult-" + std::to_wstring (GetCurrentProcessId())
            + L"-" + std::to_wstring (GetTickCount64()) + L".txt";
        DeleteFileW (resultPath.c_str());

        std::wstring params = install ? L"--apo-install \"" + guid + L"\""
                                      : L"--apo-uninstall";
        params += L" --apo-result \"" + resultPath + L"\"";
        if (force) params += L" --apo-force";

        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof (sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
        sei.lpVerb = L"runas";
        std::wstring exe = exePath();
        if (exe.empty())
            return { codeError,
                     L"exeの場所を特定できませんでした。変更していません。" };
        sei.lpFile = exe.c_str();
        sei.lpParameters = params.c_str();
        sei.nShow = SW_HIDE;
        if (! ShellExecuteExW (&sei))
        {
            DWORD err = GetLastError();
            if (err == ERROR_CANCELLED)
                return { codeCancelled,
                         L"管理者確認がキャンセルされました。変更していません。" };
            return { codeError,
                     L"管理者として起動できませんでした（エラー"
                     + std::to_wstring (err) + L"）。変更していません。" };
        }
        // UAC確認の時間はShellExecuteEx側で終わっている。ここは子の
        // 実行だけだが、短いと「処理中」のまま親が先に諦めて次の操作と
        // 競合しうるので長めに待つ(通常は1秒未満で終わる)。
        DWORD wait = WaitForSingleObject (sei.hProcess, 600000);
        if (wait != WAIT_OBJECT_0)
        {
            CloseHandle (sei.hProcess);
            return { codeError,
                     L"処理に時間がかかっています。少し待ってから"
                     L"「状態を再確認」で結果を確認してください。" };
        }
        DWORD exitCode = 1;
        GetExitCodeProcess (sei.hProcess, &exitCode);
        CloseHandle (sei.hProcess);

        std::wstring text;
        bool haveText = readTextFileUtf8 (resultPath, text);
        DeleteFileW (resultPath.c_str());
        if (haveText)
        {
            size_t nl = text.find (L'\n');
            if (nl != std::wstring::npos)
            {
                int code = _wtoi (text.substr (0, nl).c_str());
                return { code, text.substr (nl + 1) };
            }
        }
        // 終了コードが0でも、結果文が無い以上「成功」とは言わない。
        return { codeError,
                 L"結果を受け取れませんでした（終了コード"
                 + std::to_wstring (exitCode) + L"）。「状態を再確認」で"
                   L"現在の状態を確認してください。" };
    }
} // namespace detail

inline bool isAdmin()
{
    BOOL admin = FALSE;
    PSID group = nullptr;
    SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
    if (AllocateAndInitializeSid (&authority, 2, SECURITY_BUILTIN_DOMAIN_RID,
                                  DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &group))
    {
        CheckTokenMembership (nullptr, group, &admin);
        FreeSid (group);
    }
    return admin != FALSE;
}

inline State queryState()
{
    using namespace detail;
    State st;
    st.supported = true;
    st.installed = alreadyInstalled();
    st.incomplete = incompleteBackup();
    st.endpointGuid = readStringValue (kBackupKey, L"EndpointGuid");
    st.endpointName = toUtf8 (readStringValue (kBackupKey, L"EndpointName"));
    st.slotName = toUtf8 (readStringValue (kBackupKey, L"SlotName"));
    st.slotPid = readDwordValue (kBackupKey, L"SlotPid", 0);
    st.slotPid2 = readDwordValue (kBackupKey, L"SlotPid2", 0);
    st.endpoints = listEndpoints();
    if (st.installed && isGuidText (st.endpointGuid))
    {
        std::wstring fxKey = endpointFxKey (st.endpointGuid);
        bool allOurs = true;
        for (std::uint32_t pid : { st.slotPid, st.slotPid2 })
        {
            if (pid == 0) continue;
            detail::RegValue v;
            if (! readValue (fxKey, fxValueName ((int) pid).c_str(), v))
            {
                allOurs = false;
                continue;
            }
            std::wstring cur = parseClsidValue (v);
            if (! isOurClsid (cur)) allOurs = false;
            if (! cur.empty() && ! isOurClsid (cur)) st.slotRewritten = true;
        }
        st.slotMatches = allOurs && st.slotPid != 0;
    }
    if (! st.installed && ! st.incomplete)
    {
        for (const auto& ep : st.endpoints)
            if (ep.ourSlotPresent)
                st.orphan = true;
    }
    std::wstring clsidKey = std::wstring (L"SOFTWARE\\Classes\\CLSID\\") + kClsidText;
    std::wstring registeredDllWide =
        readStringValue (clsidKey + L"\\InprocServer32", nullptr);
    st.registeredDll = toUtf8 (registeredDllWide);
    std::wstring dll = registeredDllWide.empty() ? installedDllPath()
                                                 : registeredDllWide;
    st.dllExists = GetFileAttributesW (dll.c_str()) != INVALID_FILE_ATTRIBUTES;
    st.registeredDllMatches = ! registeredDllWide.empty()
        && _wcsicmp (registeredDllWide.c_str(), installedDllPath().c_str()) == 0;
    for (const auto& ep : st.endpoints)
        if (_wcsicmp (ep.guid.c_str(), st.endpointGuid.c_str()) == 0)
            st.endpointActive = ep.state == 1;
    st.dllMatchesEmbedded = st.dllExists && embeddedDllMatchesFile (dll);
    {
        const std::wstring updatedText =
            readStringValue (kAppKey, L"DllUpdatedUnix");
        std::uint64_t updated = 0;
        for (wchar_t ch : updatedText)
        {
            if (ch < L'0' || ch > L'9') { updated = 0; break; }
            updated = updated * 10 + (std::uint64_t) (ch - L'0');
        }
        const std::uint64_t now = unixNowSeconds();
        const std::uint64_t boot = now > GetTickCount64() / 1000
                                 ? now - GetTickCount64() / 1000 : 0;
        st.restartPending = st.dllMatchesEmbedded && updated > boot + 5;
    }
    return st;
}

inline Result runInstall (const std::wstring& endpointGuid, bool force)
{
    detail::ResultW r = isAdmin() ? detail::doInstall (endpointGuid, force)
                                  : detail::runElevated (true, endpointGuid, force);
    return { r.code, detail::toUtf8 (r.message) };
}
inline Result runUninstall (bool force)
{
    detail::ResultW r = isAdmin() ? detail::doUninstall (force)
                                  : detail::runElevated (false, L"", force);
    return { r.code, detail::toUtf8 (r.message) };
}

inline bool handleHelperCommandLine (int& exitCode)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW (GetCommandLineW(), &argc);
    if (argv == nullptr) return false;
    bool install = false, uninstall = false, force = false;
    std::wstring guid, resultPath;
    for (int i = 1; i < argc; ++i)
    {
        std::wstring arg = argv[i];
        if (arg == L"--apo-install")
        {
            // 値が無くても昇格子の依頼として扱い、GUIは開かない
            // (guid空はdoInstall側で不正として弾かれる)。
            install = true;
            if (i + 1 < argc) guid = argv[++i];
        }
        else if (arg == L"--apo-uninstall")
            uninstall = true;
        else if (arg == L"--apo-force")
            force = true;
        else if (arg == L"--apo-result" && i + 1 < argc)
            resultPath = argv[++i];
    }
    LocalFree (argv);
    if (! install && ! uninstall) return false;

    detail::ResultW result;
    if (resultPath.empty())
        result = { codeError, L"結果の受け渡し先が指定されていません。" };
    else if (install)
        result = detail::doInstall (guid, force);
    else
        result = detail::doUninstall (force);
    if (! resultPath.empty())
        detail::writeTextFileUtf8 (resultPath,
                                   std::to_wstring (result.code) + L"\n"
                                       + result.message);
    exitCode = result.code;
    return true;
}
} // namespace apoInstall

#else // !JUCE_WINDOWS

namespace apoInstall
{
inline bool isAdmin() { return false; }
inline State queryState() { return State{}; }
inline Result runInstall (const std::wstring&, bool)
{
    return { codeUnsupported, "APO導入はWindowsでのみ使えます。" };
}
inline Result runUninstall (bool)
{
    return { codeUnsupported, "APO導入はWindowsでのみ使えます。" };
}
inline bool handleHelperCommandLine (int&) { return false; }
} // namespace apoInstall

#endif // JUCE_WINDOWS
