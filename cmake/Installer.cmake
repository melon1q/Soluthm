# The setup is the NSIS script src/installer/Soluthm.nsi (tools/Package.ps1 -Installer). It carries
# this helper, which also gets installed next to the game for settings and updates.
add_executable(SoluthmMaintenance WIN32 src/installer/Maintenance.cpp src/installer/installer.rc)
set_target_properties(SoluthmMaintenance PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/Tools")
target_link_libraries(SoluthmMaintenance PRIVATE bms_core soluthm_skin comctl32 shell32 ole32 advapi32)

add_executable(SoluthmInstallerTests tests/InstallerTests.cpp)
target_link_libraries(SoluthmInstallerTests PRIVATE bms_core soluthm_skin shell32 ole32)
add_test(NAME SoluthmInstallerTests COMMAND SoluthmInstallerTests "${CMAKE_BINARY_DIR}/Validation/Installer")
