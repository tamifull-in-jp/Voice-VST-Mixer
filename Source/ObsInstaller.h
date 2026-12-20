// ObsInstaller.h (v0.63) - OBS直結プラグインの導入/取り外し。
//
// DLLはexeに埋め込んだリソース(RCDATA 102)から、OBSのユーザー
// プラグインフォルダへ展開する:
//   %APPDATA%\obs-studio\plugins\latencyprobe-obs\bin\64bit
//       \latencyprobe-obs.dll
// 管理者権限は不要。導入/取り外しの後はOBSの再起動で反映される。
// OBS起動中はDLLが掴まれて上書き/削除できないことがあるため、
// その場合はOBSを閉じてからやり直すよう案内する。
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
        bool installed = false;      // DLLファイルがある
        bool updateAvailable = false; // 中身が埋め込み版と違う
        std::string path;             // UTF-8(UI表示用)
    };
    struct Result
    {
        bool ok = false;
        std::string message; // UTF-8(UI表示用)
    };

    State queryState();
    Result install();
    Result remove();
}

#if defined(_WIN32)
namespace obsInstall
{
    namespace detail
    {
        inline std::wstring pluginDir()
        {
            wchar_t appData[MAX_PATH] = {};
            const DWORD len = GetEnvironmentVariableW (
                L"APPDATA", appData, MAX_PATH);
            if (len == 0 || len >= MAX_PATH) return {};
            return std::wstring (appData)
                   + L"\\obs-studio\\plugins\\latencyprobe-obs\\bin\\64bit";
        }
        inline std::wstring pluginPath()
        {
            const auto dir = pluginDir();
            return dir.empty() ? std::wstring()
                               : dir + L"\\latencyprobe-obs.dll";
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
        inline bool ensureDir (const std::wstring& dir)
        {
            // 親から順に作る(既にある分は成功扱い)
            std::wstring current;
            for (size_t i = 0; i <= dir.size(); ++i)
            {
                if (i == dir.size() || dir[i] == L'\\')
                {
                    if (current.size() > 2) // "C:" 等は作らない
                    {
                        if (! CreateDirectoryW (current.c_str(), nullptr)
                            && GetLastError() != ERROR_ALREADY_EXISTS)
                            return false;
                    }
                    if (i < dir.size()) current += dir[i];
                }
                else
                    current += dir[i];
            }
            return true;
        }
    }

    inline State queryState()
    {
        State state;
        state.supported = true;
        const auto path = detail::pluginPath();
        state.path = detail::toUtf8 (path);
        if (path.empty()) { state.supported = false; return state; }
        std::vector<std::uint8_t> current, embedded;
        state.installed = detail::readFile (path, current);
        if (state.installed && detail::embeddedDll (embedded))
            state.updateAvailable = current != embedded;
        return state;
    }

    inline Result install()
    {
        const auto dir = detail::pluginDir();
        const auto path = detail::pluginPath();
        if (path.empty())
            return { false, "APPDATAが取得できませんでした。" };
        std::vector<std::uint8_t> embedded;
        if (! detail::embeddedDll (embedded))
            return { false, "埋め込みDLLが見つかりません（ビルドを確認してください）。" };
        if (! detail::ensureDir (dir))
            return { false, "プラグインフォルダを作れませんでした: "
                            + detail::toUtf8 (dir) };
        // 一時ファイルへ書いてから置き換える(途中失敗で壊れたDLLを残さない)
        const std::wstring tempPath = path + L".tmp";
        HANDLE file = CreateFileW (tempPath.c_str(), GENERIC_WRITE, 0,
                                   nullptr, CREATE_ALWAYS,
                                   FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE)
            return { false, "書き込みできませんでした。OBSを閉じてからやり直してください。" };
        DWORD written = 0;
        const bool writeOk = WriteFile (file, embedded.data(),
                                        (DWORD) embedded.size(),
                                        &written, nullptr) != FALSE
                             && written == embedded.size();
        CloseHandle (file);
        if (! writeOk)
        {
            DeleteFileW (tempPath.c_str());
            return { false, "書き込みに失敗しました。OBSを閉じてからやり直してください。" };
        }
        if (! MoveFileExW (tempPath.c_str(), path.c_str(),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW (tempPath.c_str());
            return { false, "置き換えできませんでした。OBSが起動中なら閉じてからやり直してください。" };
        }
        return { true, "OBSプラグインを導入しました。OBSを再起動して、"
                       "ソース追加から「LatencyProbe 配信バス」を選んでください。"
                       "ソースが出ない場合はOBSのバージョンとポータブル構成を確認してください。" };
    }

    inline Result remove()
    {
        const auto path = detail::pluginPath();
        if (path.empty())
            return { false, "APPDATAが取得できませんでした。" };
        if (DeleteFileW (path.c_str()))
            return { true, "OBSプラグインを取り外しました。OBSを再起動すると反映されます。" };
        if (GetLastError() == ERROR_FILE_NOT_FOUND)
            return { true, "OBSプラグインは導入されていません。" };
        return { false, "削除できませんでした。OBSが起動中なら閉じてからやり直してください。" };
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
}
#endif
