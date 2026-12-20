// ObsInstaller.h (v0.63、配置先修正v0.63.1) - OBS直結プラグインの導入/取り外し。
//
// DLLはexeに埋め込んだリソース(RCDATA 102)から展開する。
// Windows版OBSが実際に読む配置先は %ProgramData% 配下で、
// %APPDATA%\obs-studio\plugins は読まれない(v0.63.0の不具合:
// 導入済み表示なのにOBSのソース一覧に出なかった)。
//   OBS 33以降(新): %ProgramData%\obs-studio\plugins\latencyprobe-obs
//                       \latencyprobe-obs.dll
//   OBS 32以前(旧): 同 \bin\64bit\latencyprobe-obs.dll
// OBS 33は新旧両方を読むが、同じプラグインが両方にある場合は
// 新配置を優先して旧配置を読み飛ばす。両方へ入れておけば
// OBSの版を問わず読まれる。v0.63.0が置いた %APPDATA% 側の
// コピーは導入/取り外し時に掃除する。
// ProgramDataへ書けない環境では管理者確認(UAC)で自プロセスを
// 昇格して入れ直す(APO自動導入と同じ作法)。導入/取り外しの後は
// OBSの再起動で反映される。OBS起動中はDLLが掴まれて上書き/削除
// できないことがあるため、その場合はOBSを閉じてからやり直すよう案内する。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace obsInstall
{
    inline constexpr int kDllResourceId = 102;

    struct State
    {
        bool supported = false;
        bool installed = false;      // 新配置のDLLファイルがある
        bool updateAvailable = false; // 中身が埋め込み版と違う/旧配置が欠けている
        std::string path;             // UTF-8(UI表示用、新配置)
    };
    struct Result
    {
        bool ok = false;
        std::string message; // UTF-8(UI表示用)
    };

    State queryState();
    Result install();
    Result remove();
    // 昇格子(--obs-install/--obs-remove)なら処理してtrueを返す。
    // 通常起動ではfalse(GUIをそのまま開く)。
    bool handleHelperCommandLine (int& exitCode);
}

#if defined(_WIN32)
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <shellapi.h>

namespace obsInstall
{
    namespace detail
    {
        inline std::wstring envDir (const wchar_t* name)
        {
            wchar_t buf[MAX_PATH] = {};
            const DWORD len = GetEnvironmentVariableW (name, buf, MAX_PATH);
            if (len == 0 || len >= MAX_PATH) return {};
            return buf;
        }
        // %ProgramData%\obs-studio\plugins\latencyprobe-obs
        inline std::wstring pluginBaseDir()
        {
            std::wstring programData = envDir (L"PROGRAMDATA");
            if (programData.empty()) programData = L"C:\\ProgramData";
            return programData + L"\\obs-studio\\plugins\\latencyprobe-obs";
        }
        inline std::wstring newPath() // OBS 33以降
        {
            return pluginBaseDir() + L"\\latencyprobe-obs.dll";
        }
        inline std::wstring legacyPath() // OBS 32以前
        {
            return pluginBaseDir() + L"\\bin\\64bit\\latencyprobe-obs.dll";
        }
        // v0.63.0が置いた読まれない場所(掃除用)
        inline std::wstring oldAppDataPath()
        {
            const std::wstring appData = envDir (L"APPDATA");
            if (appData.empty()) return {};
            return appData
                   + L"\\obs-studio\\plugins\\latencyprobe-obs\\bin\\64bit"
                     L"\\latencyprobe-obs.dll";
        }
        inline std::string toUtf8 (const std::wstring& wide)
        {
            if (wide.empty()) return {};
            const int need = WideCharToMultiByte (
                CP_UTF8, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (need <= 1) return {};
            std::string out ((size_t) need - 1, '\0');
            WideCharToMultiByte (CP_UTF8, 0, wide.c_str(), -1,
                                 out.data(), need, nullptr, nullptr);
            return out;
        }
        inline bool embeddedDll (std::vector<std::uint8_t>& out)
        {
            HRSRC res = FindResourceW (
                nullptr, MAKEINTRESOURCEW (kDllResourceId),
                MAKEINTRESOURCEW (10) /*RT_RCDATA*/);
            if (res == nullptr) return false;
            HGLOBAL handle = LoadResource (nullptr, res);
            const DWORD size = SizeofResource (nullptr, res);
            const void* data = handle != nullptr
                                   ? LockResource (handle) : nullptr;
            if (data == nullptr || size == 0) return false;
            const auto* bytes = static_cast<const std::uint8_t*> (data);
            out.assign (bytes, bytes + size);
            return true;
        }
        inline bool readFile (const std::wstring& path,
                              std::vector<std::uint8_t>& out)
        {
            HANDLE file = CreateFileW (path.c_str(), GENERIC_READ,
                                       FILE_SHARE_READ, nullptr,
                                       OPEN_EXISTING,
                                       FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) return false;
            LARGE_INTEGER size {};
            bool ok = GetFileSizeEx (file, &size) != FALSE
                      && size.QuadPart > 0
                      && size.QuadPart < 64 * 1024 * 1024;
            if (ok)
            {
                out.resize ((size_t) size.QuadPart);
                DWORD read = 0;
                ok = ReadFile (file, out.data(), (DWORD) out.size(),
                               &read, nullptr) != FALSE
                     && read == out.size();
            }
            CloseHandle (file);
            return ok;
        }
        inline bool ensureDir (const std::wstring& dir, DWORD& err)
        {
            // 親から順に作る(既にある分は成功扱い)
            std::wstring current;
            for (size_t i = 0; i <= dir.size(); ++i)
            {
                if (i == dir.size() || dir[i] == L'\\')
                {
                    if (current.size() > 2) // "C:" 等は作らない
                    {
                        if (! CreateDirectoryW (current.c_str(), nullptr))
                        {
                            err = GetLastError();
                            if (err != ERROR_ALREADY_EXISTS)
                                return false;
                        }
                    }
                    if (i < dir.size()) current += dir[i];
                }
                else
                    current += dir[i];
            }
            err = ERROR_SUCCESS;
            return true;
        }
        inline std::wstring parentDir (const std::wstring& path)
        {
            const size_t pos = path.find_last_of (L'\\');
            return pos == std::wstring::npos ? std::wstring()
                                             : path.substr (0, pos);
        }
        // 一時ファイルへ書いてから置き換える(途中失敗で壊れたDLLを残さない)
        inline bool writeOne (const std::wstring& path,
                              const std::vector<std::uint8_t>& bytes,
                              DWORD& err)
        {
            if (! ensureDir (parentDir (path), err))
                return false;
            const std::wstring tempPath = path + L".tmp";
            HANDLE file = CreateFileW (tempPath.c_str(), GENERIC_WRITE, 0,
                                       nullptr, CREATE_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
            {
                err = GetLastError();
                return false;
            }
            DWORD written = 0;
            const bool writeOk = WriteFile (file, bytes.data(),
                                            (DWORD) bytes.size(),
                                            &written, nullptr) != FALSE
                                 && written == bytes.size();
            if (! writeOk) err = GetLastError();
            CloseHandle (file);
            if (! writeOk)
            {
                DeleteFileW (tempPath.c_str());
                return false;
            }
            if (! MoveFileExW (tempPath.c_str(), path.c_str(),
                               MOVEFILE_REPLACE_EXISTING
                                   | MOVEFILE_WRITE_THROUGH))
            {
                err = GetLastError();
                DeleteFileW (tempPath.c_str());
                return false;
            }
            err = ERROR_SUCCESS;
            return true;
        }
        inline bool isAdmin()
        {
            BOOL admin = FALSE;
            PSID group = nullptr;
            SID_IDENTIFIER_AUTHORITY authority = SECURITY_NT_AUTHORITY;
            if (AllocateAndInitializeSid (
                    &authority, 2, SECURITY_BUILTIN_DOMAIN_RID,
                    DOMAIN_ALIAS_RID_ADMINS, 0, 0, 0, 0, 0, 0, &group))
            {
                CheckTokenMembership (nullptr, group, &admin);
                FreeSid (group);
            }
            return admin != FALSE;
        }
        inline std::wstring exePath()
        {
            wchar_t path[4096] = {};
            const DWORD n = GetModuleFileNameW (nullptr, path, 4096);
            return n > 0 && n < 4096 ? std::wstring (path, n)
                                     : std::wstring();
        }
        // 昇格子を起動して終了を待つ。戻り値は子の終了コード
        // (起動自体に失敗したら-1、errに理由)。
        inline int runElevated (const wchar_t* arg, DWORD& err)
        {
            const std::wstring exe = exePath();
            if (exe.empty())
            {
                err = ERROR_FILE_NOT_FOUND;
                return -1;
            }
            SHELLEXECUTEINFOW sei {};
            sei.cbSize = sizeof (sei);
            sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
            sei.lpVerb = L"runas";
            sei.lpFile = exe.c_str();
            sei.lpParameters = arg;
            sei.nShow = SW_HIDE;
            if (! ShellExecuteExW (&sei))
            {
                err = GetLastError();
                return -1;
            }
            const DWORD wait = WaitForSingleObject (sei.hProcess, 600000);
            if (wait != WAIT_OBJECT_0)
            {
                CloseHandle (sei.hProcess);
                err = WAIT_TIMEOUT;
                return -1;
            }
            DWORD exitCode = 1;
            GetExitCodeProcess (sei.hProcess, &exitCode);
            CloseHandle (sei.hProcess);
            err = ERROR_SUCCESS;
            return (int) exitCode;
        }
        inline void removeOldAppDataCopy()
        {
            const std::wstring old = oldAppDataPath();
            if (! old.empty()) DeleteFileW (old.c_str()); // 失敗しても無害
        }

        struct DirectResult
        {
            bool ok = false;
            DWORD err = ERROR_SUCCESS;
            std::string message;
        };

        inline DirectResult installDirect()
        {
            std::vector<std::uint8_t> embedded;
            if (! embeddedDll (embedded))
                return { false, ERROR_RESOURCE_DATA_NOT_FOUND,
                         "埋め込みDLLが見つかりません（ビルドを確認してください）。" };
            DWORD err = ERROR_SUCCESS;
            // 新配置(OBS 33以降)と旧配置(OBS 32以前)の両方へ入れる。
            if (! writeOne (newPath(), embedded, err)
                || ! writeOne (legacyPath(), embedded, err))
            {
                return { false, err,
                         err == ERROR_ACCESS_DENIED
                             ? "書き込みが許可されませんでした。"
                             : "書き込みできませんでした。OBSが起動中なら"
                               "閉じてからやり直してください。" };
            }
            removeOldAppDataCopy();
            return { true, ERROR_SUCCESS,
                     "OBSプラグインを導入しました。OBSを再起動して、"
                     "ソース追加から「LatencyProbe 配信バス」を選んでください。" };
        }

        inline DirectResult removeDirect()
        {
            bool anyRemoved = false;
            DWORD err = ERROR_SUCCESS;
            for (const std::wstring& path : { newPath(), legacyPath() })
            {
                if (DeleteFileW (path.c_str()))
                    anyRemoved = true;
                else
                {
                    const DWORD e = GetLastError();
                    // ディレクトリごと無い場合も「無い」でよい。
                    // アクセス拒否は昇格判定のため最優先で残す。
                    if (e != ERROR_FILE_NOT_FOUND
                        && e != ERROR_PATH_NOT_FOUND
                        && (err == ERROR_SUCCESS
                            || e == ERROR_ACCESS_DENIED))
                        err = e;
                }
            }
            removeOldAppDataCopy();
            if (err != ERROR_SUCCESS)
                return { false, err,
                         err == ERROR_ACCESS_DENIED
                             ? "削除が許可されませんでした。"
                             : "削除できませんでした。OBSが起動中なら"
                               "閉じてからやり直してください。" };
            return { true, ERROR_SUCCESS,
                     anyRemoved
                         ? "OBSプラグインを取り外しました。OBSを再起動すると反映されます。"
                         : "OBSプラグインは導入されていません。" };
        }
    }

    inline State queryState()
    {
        State state;
        state.supported = true;
        state.path = detail::toUtf8 (detail::newPath());
        std::vector<std::uint8_t> current, legacy, embedded;
        const bool haveNew = detail::readFile (detail::newPath(), current);
        const bool haveLegacy =
            detail::readFile (detail::legacyPath(), legacy);
        // 存在判定は読み取り成否と分ける(片方だけ残った/読めない
        // 状態でも「取り外す」で掃除できるように)。
        state.installed =
            GetFileAttributesW (detail::newPath().c_str())
                != INVALID_FILE_ATTRIBUTES
            || GetFileAttributesW (detail::legacyPath().c_str())
                   != INVALID_FILE_ATTRIBUTES;
        if (detail::embeddedDll (embedded))
            state.updateAvailable = state.installed
                && (! haveNew || current != embedded || ! haveLegacy
                    || legacy != embedded);
        else
            state.updateAvailable = state.installed
                && (! haveNew || ! haveLegacy);
        return state;
    }

    inline Result install()
    {
        const auto direct = detail::installDirect();
        if (direct.ok) return { true, direct.message };
        if (direct.err != ERROR_ACCESS_DENIED || detail::isAdmin())
            return { false, direct.message };
        // ProgramDataへ書けない環境: 管理者確認で入れ直す。
        DWORD err = ERROR_SUCCESS;
        const int code = detail::runElevated (L"--obs-install", err);
        if (code < 0)
        {
            if (err == ERROR_CANCELLED)
                return { false,
                         "管理者確認がキャンセルされました。変更していません。" };
            return { false,
                     "管理者として起動できませんでした。変更していません。" };
        }
        const State st = queryState();
        if (code == 0 && st.installed && ! st.updateAvailable)
            return { true,
                     "OBSプラグインを導入しました。OBSを再起動して、"
                     "ソース追加から「LatencyProbe 配信バス」を選んでください。" };
        return { false,
                 "導入できませんでした。OBSが起動中なら閉じてから"
                 "やり直してください。" };
    }

    inline Result remove()
    {
        const auto direct = detail::removeDirect();
        if (direct.ok) return { true, direct.message };
        if (direct.err != ERROR_ACCESS_DENIED || detail::isAdmin())
            return { false, direct.message };
        DWORD err = ERROR_SUCCESS;
        const int code = detail::runElevated (L"--obs-remove", err);
        if (code < 0)
        {
            if (err == ERROR_CANCELLED)
                return { false,
                         "管理者確認がキャンセルされました。変更していません。" };
            return { false,
                     "管理者として起動できませんでした。変更していません。" };
        }
        if (code == 0)
            return { true,
                     "OBSプラグインを取り外しました。OBSを再起動すると反映されます。" };
        return { false,
                 "削除できませんでした。OBSが起動中なら閉じてから"
                 "やり直してください。" };
    }

    inline bool handleHelperCommandLine (int& exitCode)
    {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW (GetCommandLineW(), &argc);
        if (argv == nullptr) return false;
        bool install = false, remove = false;
        for (int i = 1; i < argc; ++i)
        {
            const std::wstring arg = argv[i];
            if (arg == L"--obs-install") install = true;
            else if (arg == L"--obs-remove") remove = true;
        }
        LocalFree (argv);
        if (! install && ! remove) return false;
        // 昇格子は直接処理だけする(再昇格はしない)。
        const auto result = install ? detail::installDirect()
                                    : detail::removeDirect();
        exitCode = result.ok ? 0 : 1;
        return true;
    }
}
#else
namespace obsInstall
{
    inline State queryState() { return {}; }
    inline Result install()
    { return { false, "OBSプラグイン導入はWindowsでのみ使えます。" }; }
    inline Result remove()
    { return { false, "OBSプラグイン導入はWindowsでのみ使えます。" }; }
    inline bool handleHelperCommandLine (int&) { return false; }
}
#endif
