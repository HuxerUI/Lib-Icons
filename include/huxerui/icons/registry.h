#pragma once

/// @file
/// @brief Optional runtime icon name registry for dynamic lookup and enumeration.
///
/// The lookup table resides in a separate translation unit. Calling FindByName() or AllIcons()
/// links the full Lucide icon catalog (~191 KiB of compact bytecode); applications that only
/// reference static identifiers such as huxerui::icons::search never pull in this table.

#include <span>
#include <string_view>

#include <huxerui/icons/core.h>

namespace huxerui::icons {

/// @brief Looks up a built-in icon descriptor by canonical name at runtime.
///
/// Matching is ASCII case-insensitive and treats underscores identically to hyphens, so
/// "arrow-left", "arrow_left", and "Arrow-Left" all resolve to &huxerui::icons::arrow_left.
/// @param name Icon name to search for.
/// @return Pointer to the matching static IconData descriptor, or nullptr if no icon matches.
/// @code{.cpp}
/// if (const auto* icon = huxerui::icons::FindByName("arrow_left")) {
///   return huxerui::icons::Icon(*icon);
/// }
/// @endcode
const IconData* FindByName(std::string_view name) noexcept;

/// @brief Returns a sorted read-only view of pointers to every built-in icon descriptor.
///
/// Entries are sorted lexicographically by IconData::name.
/// @return Non-owning span valid for the lifetime of the process.
/// @code{.cpp}
/// for (const huxerui::icons::IconData* icon : huxerui::icons::AllIcons()) {
///   std::string_view canonical_name = icon->name;
/// }
/// @endcode
std::span<const IconData* const> AllIcons() noexcept;

} // namespace huxerui::icons
