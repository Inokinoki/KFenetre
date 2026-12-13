import info
from Blueprints.CraftPackageObject import CraftPackageObject
from CraftCore import CraftCore


class subinfo(info.infoclass):
    def registerOptions(self):
        self.parent.package.categoryInfo.platforms = (CraftCore.compiler.Platforms.Unix & ~CraftCore.compiler.Platforms.Android) | CraftCore.compiler.Platforms.Windows

    def setTargets(self):
        self.versionInfo.setDefaultValues()

        self.description = "KAuth"

    def setDependencies(self):
        self.buildDependencies["virtual/base"] = None
        self.buildDependencies["kde/frameworks/extra-cmake-modules"] = None
        self.runtimeDependencies["libs/qt/qtbase"] = None
        self.runtimeDependencies["kde/frameworks/tier1/kcoreaddons"] = None


class Package(CraftPackageObject.get("kde/frameworks").pattern):
    def __init__(self, **kwargs):
        super().__init__(**kwargs)
        # No polkit on Windows: use the fake backends (actions run unprivileged).
        if CraftCore.compiler.platform.isWindows:
            self.subinfo.options.configure.args += ["-DKAUTH_BACKEND_NAME=FAKE", "-DKAUTH_HELPER_BACKEND_NAME=FAKE", "-DBUILD_TESTING=OFF"]
