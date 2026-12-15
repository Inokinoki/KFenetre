// SPDX-License-Identifier: GPL-2.0-or-later
#include "appsync_core.h"
#include "check.h"

using namespace kfenetre::appsync;

int main()
{
    CHECK(slugify("Visual Studio 2022") == "visual-studio-2022");
    CHECK(slugify("  --Foo__Bar!! ") == "foo-bar");
    CHECK(slugify("Notepad++") == "notepad");
    CHECK(slugify("Blend for Visual Studio (Insiders)") == "blend-for-visual-studio-insiders");
    // non-ASCII only: stable hash slug, identical on every call, different for different names
    const std::string a = slugify("\xE8\xAE\xA1\xE7\xAE\x97\xE5\x99\xA8"); // 计算器
    CHECK(a.rfind("app-", 0) == 0 && a.size() == 12);
    CHECK(a == slugify("\xE8\xAE\xA1\xE7\xAE\x97\xE5\x99\xA8"));
    CHECK(a != slugify("\xE8\xAE\xB0\xE4\xBA\x8B\xE6\x9C\xAC")); // 记事本

    CHECK(isUninstallerName("Uninstall Foo"));
    CHECK(isUninstallerName("Foo UNINSTALL"));
    CHECK(isUninstallerName("\xE5\x8D\xB8\xE8\xBD\xBD Foo")); // 卸载 Foo
    CHECK(!isUninstallerName("Foo"));

    CHECK(forwardSlashes("C:\\a\\b.exe") == "C:/a/b.exe");
    CHECK(quoteExecArg("C:/Program Files/x.exe") == "\"C:/Program Files/x.exe\"");
    CHECK(quoteExecArg("100%") == "\"100%%\"");
    CHECK(quoteExecArg("a\"b") == "\"a\\\"b\"");

    AppEntry exe;
    exe.name = "Foo";
    exe.target = "C:\\Program Files\\Foo\\foo.exe";
    exe.arguments = "--url %1 -x";
    exe.workingDir = "C:\\Program Files\\Foo";
    exe.iconPath = "C:\\Users\\me\\icons\\foo.png";
    CHECK(buildExec(exe, "") == "\"C:/Program Files/Foo/foo.exe\" --url %%1 -x");
    const std::string d = buildDesktopEntry(exe, "");
    CHECK(d.find("[Desktop Entry]\nType=Application\nName=Foo\n") == 0);
    // backslashes inside values are escaped by the Desktop Entry rules (our paths use '/', so only Exec's quotes remain plain)
    CHECK(d.find("Icon=C:/Users/me/icons/foo.png\n") != std::string::npos);
    CHECK(d.find("Path=C:/Program Files/Foo\n") != std::string::npos);
    CHECK(d.find("X-KFenetre-Source=startmenu\n") != std::string::npos);
    CHECK(d.back() == '\n');

    AppEntry uwp;
    uwp.kind = AppEntry::Kind::Packaged;
    uwp.name = "Calculator";
    uwp.appId = "Microsoft.WindowsCalculator_8wekyb3d8bbwe!App";
    CHECK(buildExec(uwp, "C:\\KF\\bin\\kfenetre-appsync.exe")
          == "\"C:/KF/bin/kfenetre-appsync.exe\" --launch \"Microsoft.WindowsCalculator_8wekyb3d8bbwe!App\"");
    CHECK(buildDesktopEntry(uwp, "C:/KF/kfenetre-appsync.exe").find("Path=") == std::string::npos);
    CHECK(buildDesktopEntry(uwp, "C:/KF/kfenetre-appsync.exe").find("X-KFenetre-Source=appsfolder\n") != std::string::npos);

    // escaping of control characters in values
    AppEntry odd;
    odd.name = "A\\B\nC";
    odd.target = "x.exe";
    CHECK(buildDesktopEntry(odd, "").find("Name=A\\\\B\\nC\n") != std::string::npos);

    // merge: first wins, case-insensitive, uninstallers and empty names dropped
    AppEntry n1, n2, n3, n4;
    n1.name = "Terminal";
    n1.target = "a.exe";
    n2.name = "terminal";
    n2.kind = AppEntry::Kind::Packaged;
    n3.name = "Uninstall Foo";
    n4.name = "";
    const auto merged = mergeUnique({n1, n3}, {n2, n4});
    CHECK(merged.size() == 1);
    CHECK(merged[0].kind == AppEntry::Kind::Exe);

    const std::string menu = buildApplicationsMenu("C:\\Users\\a&b\\applications", "C:\\KF\\runtime\\bin\\data\\applications");
    CHECK(menu.find("<AppDir>C:/Users/a&amp;b/applications</AppDir>") != std::string::npos);
    CHECK(menu.find("<AppDir>C:/KF/runtime/bin/data/applications</AppDir>") != std::string::npos);
    CHECK(menu.find("<Include><All/></Include>") != std::string::npos);
    return kfResult();
}
