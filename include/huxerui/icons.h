#pragma once

/// @file
/// @brief Primary umbrella header for HuxerUI::Icons (core API and all Lucide icon identifiers).
///
/// Including this header declares all Lucide icons as independent `extern const IconData` symbols
/// with no global registration table, so link-time dead-stripping removes every unreferenced icon.
/// Include <huxerui/icons/core.h> in public headers that only need type signatures, and include
/// <huxerui/icons/registry.h> only when runtime name lookup via FindByName() or AllIcons() is needed.

#include <huxerui/icons/core.h>
#include <huxerui/icons/lucide.h>
