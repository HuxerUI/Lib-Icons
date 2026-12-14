// Minimal executable referencing only 3 icons (no registry.h) to verify link-time dead-stripping.
#include <huxerui/icons.h>

#include <iostream>

int main() {
  const auto a = huxerui::icons::search.ToVectorAsset();
  const auto b = huxerui::icons::house.ToVectorAsset();
  const auto c = huxerui::icons::settings.ToVectorAsset();
  std::cout << (a.HasValue() && b.HasValue() && c.HasValue() ? "ok\n" : "fail\n");
  return 0;
}
