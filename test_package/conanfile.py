"""Verify the packaged generator from a separate consumer project."""

import os

from conan import ConanFile
from conan.tools.build import can_run
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout


class ConsumerTest(ConanFile):
    """Generate, compile, and run a minimal model using the package."""

    test_type = 'explicit'
    settings = 'os', 'compiler', 'build_type', 'arch'

    def requirements(self):
        """Use the package currently under test."""
        self.requires(self.tested_reference_str)

    def layout(self):
        """Use the standard CMake layout."""
        cmake_layout(self)

    def generate(self):
        """Generate the consumer toolchain and dependency files."""
        CMakeDeps(self).generate()
        toolchain = CMakeToolchain(self)
        toolchain.user_presets_path = None
        toolchain.generate()

    def build(self):
        """Generate the model and compile the consumer."""
        cmake = CMake(self)
        cmake.configure()
        cmake.build()

    def test(self):
        """Run the consumer when the host platform permits it."""
        if can_run(self):
            self.run(os.path.join(self.cpp.build.bindirs[0], 'consumer'), env='conanrun')
