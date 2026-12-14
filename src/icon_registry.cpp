#include <huxerui/icons/registry.h>

#include <huxerui/icons/lucide.h>

#include <algorithm>
#include <array>
#include <cstddef>

namespace huxerui::icons {
namespace {

constexpr const IconData* kAllIconsTable[] = {
#include "generated/lucide_registry_table.inc"
};

// Normalize ASCII uppercase -> lowercase and '_' -> '-' into a stack buffer for lookup.
std::string_view NormalizeName(std::string_view input, std::array<char, 128>& buffer) noexcept {
  if (input.empty() || input.size() > buffer.size()) {
    return {};
  }
  for (std::size_t i = 0; i < input.size(); ++i) {
    char ch = input[i];
    if (ch >= 'A' && ch <= 'Z') {
      ch = static_cast<char>(ch - 'A' + 'a');
    } else if (ch == '_') {
      ch = '-';
    }
    buffer[i] = ch;
  }
  return std::string_view(buffer.data(), input.size());
}

} // namespace

const IconData* FindByName(std::string_view name) noexcept {
  std::array<char, 128> normalized_buf{};
  const std::string_view key = NormalizeName(name, normalized_buf);
  if (key.empty()) {
    return nullptr;
  }

  const auto begin = std::begin(kAllIconsTable);
  const auto end = std::end(kAllIconsTable);
  const auto it = std::lower_bound(begin, end, key, [](const IconData* entry, std::string_view target) {
    return entry->name < target;
  });
  if (it != end && (*it)->name == key) {
    return *it;
  }
  return nullptr;
}

std::span<const IconData* const> AllIcons() noexcept {
  return kAllIconsTable;
}

} // namespace huxerui::icons
