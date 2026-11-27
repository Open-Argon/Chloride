# SPDX-FileCopyrightText: 2025, 2026 William Bell
#
# SPDX-License-Identifier: GPL-3.0-or-later

from conan import ConanFile
from conan.tools.cmake import CMake, CMakeToolchain, CMakeDeps, cmake_layout
from shutil import which
import os

class ArgonConan(ConanFile):
    name = "argon"
    version = "1.0"

    settings = "os", "compiler", "build_type", "arch"
    generators = "CMakeDeps"

    # Garbage collector backend (see src/gc/README.md):
    #   conan install . -o "&:gc=custom" ...   (default: boehm)
    options = {"gc": ["boehm", "custom"]}

    default_options = {
        "gc": "boehm",
        "gmp/*:shared": False,
        "mpfr/*:shared": False,
        "bdwgc/*:shared": False,
        "bdwgc/*:parallel_mark": False,
        "bdwgc/*:threads": True,
        "bdwgc/*:disable_debug": True,
    }

    # Remove tool_requires, no flex from Conan
    def requirements(self):
        self.requires("gmp/6.3.0")
        self.requires("mpfr/4.2.2")
        if self.options.gc == "boehm":
            self.requires("bdwgc/8.2.6")

    def layout(self):
        self.folders.source = "."
        self.folders.build = "build"
        self.folders.generators = "build"

    def generate(self):
        os.environ["CONAN_NON_INTERACTIVE"] = "1"
        tc = CMakeToolchain(self)

        flex_path = which("flex")
        if not flex_path:
            raise Exception("Flex not found in system PATH. Please install flex on Linux/macOS.")

        tc.variables["FLEX_EXECUTABLE"] = flex_path.replace("\\", "\\\\")
        tc.variables["ARGON_GC"] = str(self.options.gc)
        tc.generate()

    def build(self):
        cmake = CMake(self)
        cmake.configure(build_script_folder=".")
        cmake.build()