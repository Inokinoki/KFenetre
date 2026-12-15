// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <string>
#include <vector>

namespace kfenetre::appsync
{

/// One launchable Windows application, independent of where it was found.
struct AppEntry {
    enum class Kind {
        Exe, ///< classic program: Exec runs the target directly
        Packaged, ///< shell:AppsFolder item (Store/UWP...): Exec runs `kfenetre-appsync --launch <id>`
    };

    Kind kind = Kind::Exe;
    std::string name; ///< UTF-8 display name
    std::string comment;
    std::string target; ///< Exe: full path of the program
    std::string arguments; ///< Exe: raw command line arguments from the shortcut
    std::string workingDir;
    std::string appId; ///< Packaged: AppUserModelID / parsing name
    std::string iconPath; ///< PNG path, may be empty
};

/// Lower-case ASCII slug for file names ("Visual Studio 2022" -> "visual-studio-2022").
/// Names without any ASCII letter/digit get a stable "app-<hash>" slug instead.
std::string slugify(const std::string &name);

/// True for entries that should not appear in a launcher ("Uninstall X", "卸载 X").
bool isUninstallerName(const std::string &name);

/// Replaces backslashes with slashes (Qt/KIO accept them on Windows and the .desktop syntax likes them better).
std::string forwardSlashes(std::string path);

/// Quotes one Exec argument for the Desktop Entry spec ("..." with \" and %% escapes).
std::string quoteExecArg(const std::string &arg);

/// Exec= value. `appsyncExe` is only used for Packaged entries.
std::string buildExec(const AppEntry &app, const std::string &appsyncExe);

/// Latin search keywords derived from the package or program name (the display name may be non-Latin: a Store app
/// called "计算器" is still found by "calc"). Never contains the display name itself.
std::vector<std::string> keywordsFor(const AppEntry &app);

/// Complete .desktop file content (UTF-8, LF line endings, trailing newline).
std::string buildDesktopEntry(const AppEntry &app, const std::string &appsyncExe);

/// Merges two lists, dropping uninstallers and entries whose lower-cased name was seen before (first wins).
std::vector<AppEntry> mergeUnique(const std::vector<AppEntry> &first, const std::vector<AppEntry> &second);

/// applications.menu that lists every app in `userAppsDir` and `runtimeAppsDir` (Qt's ApplicationsLocation on
/// Windows is the Start Menu, so the directories are named explicitly).
std::string buildApplicationsMenu(const std::string &userAppsDir, const std::string &runtimeAppsDir);

} // namespace kfenetre::appsync
