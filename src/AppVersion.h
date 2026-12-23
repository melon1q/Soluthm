#pragma once
// Single source of the product version. Used by app.rc (VERSIONINFO), the window titles,
// the crash report, the session log and tools/Package.ps1 (which reads SOLUTHM_VERSION_TEXT).
// Keep this file preprocessor-only so the resource compiler can include it.

#define SOLUTHM_VERSION_MAJOR 0
#define SOLUTHM_VERSION_MINOR 5
#define SOLUTHM_VERSION_PATCH 10
#define SOLUTHM_VERSION_BUILD 1
#define SOLUTHM_VERSION_TEXT "0.5.10.1-beta"

#define SOLUTHM_WIDEN2(text) L##text
#define SOLUTHM_WIDEN(text) SOLUTHM_WIDEN2(text)
#define SOLUTHM_VERSION_WTEXT SOLUTHM_WIDEN(SOLUTHM_VERSION_TEXT)
