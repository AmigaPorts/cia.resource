# CPM Package Lock
# This file should be committed to version control

# CPMLicenses.cmake
CPMDeclarePackage(CPMLicenses.cmake
  VERSION 0.0.4
  GITHUB_REPOSITORY TheLartians/CPMLicenses.cmake
)
# Common CMake additions for Amiga
CPMDeclarePackage(CMakeAmigaCommon
  GIT_TAG 1.0.9
  GITHUB_REPOSITORY AmigaPorts/cmake-amiga-common-library
)
# Emu68 apic.intc
CPMDeclarePackage(apic.intc
  GIT_TAG 08f4f47488b6cf89b56a8a2d2ba8dd1209b47039
  GITHUB_REPOSITORY AmigaPorts/apic.intc
  EXCLUDE_FROM_ALL YES
)
