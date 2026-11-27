/*
 *  Copyright (C) 2026 KEEGO contributors (unofficial fork of KeePassXC)
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 or (at your option)
 *  version 3 of the License.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

// KEEGO.exe launcher for the simple portable layout:
//
//   KEEGO.exe              <- this program (no dependency, statically linked runtime)
//   KEEGO-fichiers\        <- everything else, including the real application KEEGO-app.exe
//
// Windows looks for the DLLs of Qt next to the executable, so the real application must live in the folder
// with them. This launcher only starts it, forwards the command line unchanged and returns its exit code.
// It reads nothing, writes nothing, opens no network connection and loads no library of its own.

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>

#include <string>

namespace
{
    const wchar_t* const AppFolder = L"KEEGO-fichiers";
    const wchar_t* const AppName = L"KEEGO-app.exe";

    // Command line without the program name (handles a quoted or unquoted first token, like the C runtime).
    std::wstring argumentsOf(const wchar_t* commandLine)
    {
        const wchar_t* p = commandLine;
        if (*p == L'"') {
            ++p;
            while (*p && *p != L'"') {
                ++p;
            }
            if (*p == L'"') {
                ++p;
            }
        } else {
            while (*p && *p != L' ' && *p != L'\t') {
                ++p;
            }
        }
        while (*p == L' ' || *p == L'\t') {
            ++p;
        }
        return p;
    }

    void fail(const std::wstring& message)
    {
        MessageBoxW(nullptr, message.c_str(), L"KEEGO", MB_OK | MB_ICONERROR);
    }
} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    // Folder of this executable (long paths allowed)
    std::wstring self(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, &self[0], static_cast<DWORD>(self.size()));
    if (len == 0 || len >= self.size()) {
        fail(L"Impossible de determiner l'emplacement de KEEGO.exe.");
        return 2;
    }
    self.resize(len);
    const size_t slash = self.find_last_of(L"\\");
    const std::wstring dir = slash == std::wstring::npos ? std::wstring() : self.substr(0, slash);

    const std::wstring app = dir + L"\\" + AppFolder + L"\\" + AppName;
    if (GetFileAttributesW(app.c_str()) == INVALID_FILE_ATTRIBUTES) {
        fail(L"Fichier introuvable :\n" + app + L"\n\nLe dossier \"" + AppFolder
             + L"\" doit rester a cote de KEEGO.exe.");
        return 3;
    }

    const std::wstring args = argumentsOf(GetCommandLineW());
    std::wstring commandLine = L"\"" + app + L"\"";
    if (!args.empty()) {
        commandLine += L" " + args;
    }

    STARTUPINFOW si = {};
    si.cb = sizeof(si);
    GetStartupInfoW(&si); // keep the show-window state requested by the caller
    PROCESS_INFORMATION pi = {};
    // The working directory is inherited, so relative paths given on the command line mean what the user expects.
    if (!CreateProcessW(app.c_str(), &commandLine[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        fail(L"KEEGO n'a pas pu demarrer (erreur " + std::to_wstring(GetLastError()) + L").");
        return 4;
    }

    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(exitCode);
}
