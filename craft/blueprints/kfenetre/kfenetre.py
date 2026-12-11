# SPDX-License-Identifier: BSD-2-Clause
# Craft blueprint stub for KFenetre (M0). Dependencies and patched
# plasma-workspace/libplasma/plasma-desktop blueprints arrive in M1.
#
# NOTE: confirm which Craft cache (MSVC vs. MinGW/gcc) actually ships the
# `plasma` packages before committing to the MSVC 2022 toolchain.
import info


class subinfo(info.infoclass):
    def setTargets(self):
        self.svnTargets["master"] = "https://github.com/Inokinoki/KFenetre.git"
        self.defaultTarget = "master"
        self.description = "Plasma shell on Windows: companion/replacement shell integration"

    def setDependencies(self):
        self.buildDependencies["dev-utils/ecm"] = None
        self.runtimeDependencies["libs/qt/qtbase"] = None
        # M1: self.runtimeDependencies["kde/plasma/plasma-workspace"] = None


from Package.CMakePackageBase import *


class Package(CMakePackageBase):
    def __init__(self):
        CMakePackageBase.__init__(self)
        self.subinfo.options.configure.args += "-DKFENETRE_BUILD_TESTS=ON "
