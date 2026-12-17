// SPDX-License-Identifier: GPL-2.0-or-later
#include "appsync_core.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <set>

namespace kfenetre::appsync
{
namespace
{
std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
    });
    return s;
}

/// Values in .desktop files: backslash, newline, tab and carriage return must be escaped.
std::string escapeValue(const std::string &v)
{
    std::string out;
    for (char c : v) {
        switch (c) {
        case '\\':
            out += "\\\\";
            break;
        case '\n':
            out += "\\n";
            break;
        case '\r':
            out += "\\r";
            break;
        case '\t':
            out += "\\t";
            break;
        default:
            out += c;
        }
    }
    return out;
}

std::string xmlEscape(const std::string &s)
{
    std::string out;
    for (char c : s) {
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        default:
            out += c;
        }
    }
    return out;
}
} // namespace

std::string slugify(const std::string &name)
{
    std::string slug;
    bool dash = false;
    for (unsigned char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
            slug += static_cast<char>(c);
            dash = false;
        } else if (c >= 'A' && c <= 'Z') {
            slug += static_cast<char>(c + 32);
            dash = false;
        } else if (!dash && !slug.empty()) {
            slug += '-'; // any other byte (space, punctuation, UTF-8 continuation) separates words
            dash = true;
        }
    }
    while (!slug.empty() && slug.back() == '-') {
        slug.pop_back();
    }
    if (slug.empty()) {
        std::uint32_t h = 2166136261u; // FNV-1a: stable across runs, unlike an index
        for (unsigned char c : name) {
            h = (h ^ c) * 16777619u;
        }
        char buf[16];
        std::snprintf(buf, sizeof(buf), "app-%08x", h);
        slug = buf;
    }
    return slug;
}

bool isUninstallerName(const std::string &name)
{
    const std::string l = lower(name);
    return l.find("uninstall") != std::string::npos || name.find("\xE5\x8D\xB8\xE8\xBD\xBD") != std::string::npos; // 卸载
}

std::string forwardSlashes(std::string path)
{
    std::replace(path.begin(), path.end(), '\\', '/');
    return path;
}

std::string quoteExecArg(const std::string &arg)
{
    std::string out = "\"";
    for (char c : arg) {
        if (c == '"' || c == '`' || c == '$' || c == '\\') {
            out += '\\';
        }
        out += c;
        if (c == '%') {
            out += '%';
        }
    }
    out += '"';
    return out;
}

std::string buildExec(const AppEntry &app, const std::string &appsyncExe)
{
    if (app.kind == AppEntry::Kind::Packaged) {
        return quoteExecArg(forwardSlashes(appsyncExe)) + " --launch " + quoteExecArg(app.appId);
    }
    std::string exec = quoteExecArg(forwardSlashes(app.target));
    if (!app.arguments.empty()) {
        // Shortcut arguments are already a command line: keep them verbatim, only protect '%'.
        exec += ' ';
        for (char c : app.arguments) {
            exec += c;
            if (c == '%') {
                exec += '%';
            }
        }
    }
    return exec;
}


namespace
{
bool isAsciiAlnum(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/// "WindowsCalculator" -> {"Windows", "Calculator"}; "XMLParser" -> {"XML", "Parser"}.
std::vector<std::string> camelWords(const std::string &token)
{
    std::vector<std::string> words;
    std::string cur;
    for (size_t i = 0; i < token.size(); ++i) {
        const char c = token[i];
        const bool upper = c >= 'A' && c <= 'Z';
        const bool prevLower = i > 0 && token[i - 1] >= 'a' && token[i - 1] <= 'z';
        const bool nextLower = i + 1 < token.size() && token[i + 1] >= 'a' && token[i + 1] <= 'z';
        const bool prevUpper = i > 0 && token[i - 1] >= 'A' && token[i - 1] <= 'Z';
        if (!cur.empty() && upper && (prevLower || (prevUpper && nextLower))) {
            words.push_back(cur);
            cur.clear();
        }
        cur += c;
    }
    if (!cur.empty()) {
        words.push_back(cur);
    }
    return words;
}
} // namespace

std::vector<std::string> keywordsFor(const AppEntry &app)
{
    // Where the Latin identifier comes from: the package name of a Store app, the program name of a classic one.
    std::string source;
    bool isProgramName = app.kind == AppEntry::Kind::Exe; // "foo.exe" -> "foo"; package names keep their dots as separators
    if (app.kind == AppEntry::Kind::Packaged) {
        source = app.appId;
        const size_t bang = source.find('!');
        isProgramName = bang == std::string::npos;
        if (bang != std::string::npos) {
            source = source.substr(0, bang);
            const size_t us = source.find('_');
            if (us != std::string::npos) {
                source = source.substr(0, us); // drop the publisher hash of "<name>_<hash>!<app>"
            }
        }
        const size_t slash = source.find_last_of("\\/");
        if (slash != std::string::npos) { // desktop app listed in AppsFolder: {GUID}\dir\app.exe
            source = source.substr(slash + 1);
        }
    } else {
        source = app.target;
        const size_t slash = source.find_last_of("\\/");
        if (slash != std::string::npos) {
            source = source.substr(slash + 1);
        }
    }
    const size_t dot = source.find_last_of('.');
    if (isProgramName && dot != std::string::npos) {
        source = source.substr(0, dot);
    }

    std::vector<std::string> out;
    std::set<std::string> seen;
    seen.insert(lower(app.name));
    auto add = [&](const std::string &k) {
        if (k.size() >= 2 && k != "App" && seen.insert(lower(k)).second) {
            out.push_back(k);
        }
    };
    std::string token;
    auto flush = [&]() {
        if (token.empty()) {
            return;
        }
        add(token);
        const std::vector<std::string> words = camelWords(token);
        if (words.size() > 1) {
            std::string joined;
            for (const std::string &w : words) {
                joined += (joined.empty() ? "" : " ") + w;
                if (w.size() >= 3) {
                    add(w);
                }
            }
            add(joined);
        }
        token.clear();
    };
    for (const char c : source) {
        if (isAsciiAlnum(c)) {
            token += c;
        } else {
            flush();
        }
    }
    flush();
    return out;
}

std::string buildDesktopEntry(const AppEntry &app, const std::string &appsyncExe)
{
    std::string s = "[Desktop Entry]\nType=Application\n";
    s += "Name=" + escapeValue(app.name) + "\n";
    if (!app.comment.empty()) {
        s += "Comment=" + escapeValue(app.comment) + "\n";
    }
    s += "Exec=" + escapeValue(buildExec(app, appsyncExe)) + "\n";
    if (!app.iconPath.empty()) {
        s += "Icon=" + escapeValue(forwardSlashes(app.iconPath)) + "\n";
    }
    const std::vector<std::string> keywords = keywordsFor(app);
    if (!keywords.empty()) {
        s += "Keywords=";
        for (const std::string &k : keywords) {
            s += escapeValue(k) + ";";
        }
        s += "\n";
    }
    s += "Categories=Application;\nTerminal=false\n";
    if (app.kind == AppEntry::Kind::Exe && !app.workingDir.empty()) {
        s += "Path=" + escapeValue(forwardSlashes(app.workingDir)) + "\n";
    }
    s += app.kind == AppEntry::Kind::Packaged ? "X-KFenetre-Source=appsfolder\n" : "X-KFenetre-Source=startmenu\n";
    return s;
}

std::vector<AppEntry> mergeUnique(const std::vector<AppEntry> &first, const std::vector<AppEntry> &second)
{
    std::vector<AppEntry> out;
    std::set<std::string> seen;
    for (const auto *list : {&first, &second}) {
        for (const AppEntry &a : *list) {
            if (a.name.empty() || isUninstallerName(a.name)) {
                continue;
            }
            if (seen.insert(lower(a.name)).second) {
                out.push_back(a);
            }
        }
    }
    return out;
}

std::string buildApplicationsMenu(const std::string &userAppsDir, const std::string &runtimeAppsDir)
{
    std::string s;
    s += "<!DOCTYPE Menu PUBLIC \"-//freedesktop//DTD Menu 1.0//EN\" \"http://www.freedesktop.org/standards/menu-spec/menu-1.0.dtd\">\n";
    s += "<Menu>\n  <Name>Applications</Name>\n  <Directory>kfenetre-applications.directory</Directory>\n";
    s += "  <AppDir>" + xmlEscape(forwardSlashes(userAppsDir)) + "</AppDir>\n";
    s += "  <AppDir>" + xmlEscape(forwardSlashes(runtimeAppsDir)) + "</AppDir>\n";
    s += "  <DefaultDirectoryDirs/>\n  <Include><All/></Include>\n</Menu>\n";
    return s;
}

} // namespace kfenetre::appsync
