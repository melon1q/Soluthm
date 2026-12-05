# SoluthmSetup: tools/Package.ps1 -Installer appends the package to this stub to make
# dist/SoluthmSetup-<version>.exe; the installed copy of the stub is SoluthmMaintenance.exe.
add_executable(SoluthmSetupStub WIN32 src/installer/Installer.cpp src/installer/installer.rc)
set_target_properties(SoluthmSetupStub PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Tools")
target_link_libraries(SoluthmSetupStub PRIVATE bms_core soluthm_skin comctl32 shell32 ole32 advapi32)

add_executable(SoluthmInstallerTests tests/InstallerTests.cpp)
target_link_libraries(SoluthmInstallerTests PRIVATE bms_core soluthm_skin shell32 ole32)
add_test(NAME SoluthmInstallerTests COMMAND SoluthmInstallerTests "${CMAKE_BINARY_DIR}/Validation/Installer")
