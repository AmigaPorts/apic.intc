# CPM Package Lock
# This file should be committed to version control

# CPMLicenses.cmake
CPMDeclarePackage(CPMLicenses.cmake
  VERSION 0.0.4
  GITHUB_REPOSITORY TheLartians/CPMLicenses.cmake
)
# Common CMake additions for Amiga
CPMDeclarePackage(CMakeAmigaCommon
  VERSION 1.0.9
  GIT_TAG 643f6aed4d688a57c5aade09a4da745f76034b3a
  GITHUB_REPOSITORY AmigaPorts/cmake-amiga-common-library
)
# Emu68 devicetree.resource
CPMDeclarePackage(devicetree.resource
  GIT_TAG 84fe330ef7a975407008ab3652f08fd4e96e0786
  GITHUB_REPOSITORY AmigaPorts/devicetree.resource
  EXCLUDE_FROM_ALL YES
)
# PC Resident priority on top of rondoval's interrupt.library 2.1
CPMDeclarePackage(interrupt.library
  GIT_TAG 01f5dd6d43b49ecb69cca050bb4c5c57006b1389
  GITHUB_REPOSITORY AmigaPorts/interrupt.library
  DOWNLOAD_ONLY YES
)
# emu68-common 3.0 headers and ROM linker script, under the MPL-2.0 option
CPMDeclarePackage(emu68-common
  GIT_TAG 6370f1722dca6f959e3e53c92541b5d620e463f1
  GITHUB_REPOSITORY rondoval/emu68-common
  DOWNLOAD_ONLY YES
)
