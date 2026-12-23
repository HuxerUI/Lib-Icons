#include <huxerui/icons.h>
#include <huxerui/icons/registry.h>

#include <atomic>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
#include <thread>
#endif

using namespace huxerui;
namespace icons = huxerui::icons;

namespace {

int g_failures = 0;

void Expect(bool condition, const char* expr, int line) {
  if (!condition) {
    std::cerr << "FAIL [line " << line << "]: " << expr << "\n";
    ++g_failures;
  }
}

#define EXPECT(...) Expect(static_cast<bool>(__VA_ARGS__), #__VA_ARGS__, __LINE__)

template <class Fn>
void ExpectThrowsInvalidArg(Fn&& fn, const char* expr, int line) {
  try {
    fn();
    std::cerr << "FAIL [line " << line << "]: expected std::invalid_argument for " << expr << "\n";
    ++g_failures;
  } catch (const std::invalid_argument&) {
  } catch (const std::exception& ex) {
    std::cerr << "FAIL [line " << line << "]: unexpected exception for " << expr << ": " << ex.what() << "\n";
    ++g_failures;
  }
}

#define EXPECT_INVALID_ARG(...) ExpectThrowsInvalidArg([&] { (void)(__VA_ARGS__); }, #__VA_ARGS__, __LINE__)

void TestAllIconsDecodeAndRegistrySorted() {
  const auto all = icons::AllIcons();
  EXPECT(all.size() == icons::kLucideIconCount);
  EXPECT(all.size() > 1500);

  for (std::size_t i = 0; i < all.size(); ++i) {
    const icons::IconData* entry = all[i];
    EXPECT(entry != nullptr);
    if (!entry) {
      continue;
    }
    EXPECT(!entry->IsEmpty());
    EXPECT(!entry->name.empty());
    EXPECT(entry->view_box_size == 24);
    if (i > 0) {
      EXPECT(all[i - 1]->name < entry->name);
    }

    try {
      const VectorAsset asset = entry->ToVectorAsset();
      EXPECT(asset.HasValue());
      EXPECT(asset.ViewBox() == Rect{0.0F, 0.0F, 24.0F, 24.0F});
      EXPECT(asset.IntrinsicSize() == Size{24.0F, 24.0F});
    } catch (const std::exception& ex) {
      std::cerr << "DECODE EXCEPTION on icon '" << entry->name << "': " << ex.what() << "\n";
      ++g_failures;
    }
  }
}

void TestRegistryLookup() {
  EXPECT(icons::FindByName("search") == &icons::search);
  EXPECT(icons::FindByName("arrow-left") == &icons::arrow_left);
  EXPECT(icons::FindByName("arrow_left") == &icons::arrow_left);
  EXPECT(icons::FindByName("Arrow-Left") == &icons::arrow_left);
  EXPECT(icons::FindByName("ARROW_LEFT") == &icons::arrow_left);
  EXPECT(icons::FindByName("delete") == &icons::delete_);
  EXPECT(icons::FindByName("import") == &icons::import_);
  EXPECT(icons::FindByName("") == nullptr);
  EXPECT(icons::FindByName("definitely-not-an-icon-xyz") == nullptr);
  EXPECT(icons::FindByName(std::string(256, 'a')) == nullptr);
}

void TestVectorConversionAndCaching() {
  icons::ClearAssetCache();

  const VectorAsset v1 = icons::house;
  const VectorAsset v2 = icons::ToVectorAsset(icons::house);
  EXPECT(v1.HasValue());
  EXPECT(v1 == v2);

  const ImageVariant variant = icons::search;
  EXPECT(std::holds_alternative<VectorAsset>(variant));
  EXPECT(std::get<VectorAsset>(variant).HasValue());

  const VectorAsset thin = icons::settings.WithStrokeWidth(1.5F);
  const VectorAsset thick = icons::settings.WithStrokeWidth(2.5F);
  const VectorAsset abs_stroke = icons::ToVectorAsset(
      icons::settings,
      icons::VectorOptions{
          .intrinsic_size = 16.0F,
          .stroke_width = 2.0F,
          .absolute_stroke_width = true,
          .stroke_cap = StrokeCap::Square,
          .stroke_join = StrokeJoin::Bevel,
          .base_color = Color::White(),
      });
  EXPECT(thin.HasValue());
  EXPECT(thick.HasValue());
  EXPECT(abs_stroke.HasValue());
  EXPECT(abs_stroke.IntrinsicSize() == Size{16.0F, 16.0F});
  EXPECT(!(thin == thick));

  // Verify icons containing filled circles and post-Close implicit subpaths.
  EXPECT(icons::dice_1.ToVectorAsset().HasValue());
  EXPECT(icons::calendar_fold.ToVectorAsset().HasValue());
  EXPECT(icons::mop.ToVectorAsset().HasValue());
  EXPECT(icons::scale.ToVectorAsset().HasValue());
  EXPECT(icons::screwdriver.ToVectorAsset().HasValue());

  const icons::IconData empty{};
  EXPECT(empty.IsEmpty());
  EXPECT_INVALID_ARG(empty.ToVectorAsset());
  EXPECT_INVALID_ARG(icons::house.ToVectorAsset({.intrinsic_size = 0.0F}));
  EXPECT_INVALID_ARG(icons::house.ToVectorAsset({.intrinsic_size = -12.0F}));
  EXPECT_INVALID_ARG(icons::house.ToVectorAsset({.intrinsic_size = std::numeric_limits<float>::quiet_NaN()}));
  EXPECT_INVALID_ARG(icons::house.ToVectorAsset({.stroke_width = -1.0F}));
  EXPECT_INVALID_ARG(icons::house.ToVectorAsset({.stroke_width = std::numeric_limits<float>::infinity()}));

  icons::ClearAssetCache();
}

void TestConcurrentDecodeSafety() {
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
  icons::ClearAssetCache();
  const icons::IconData* sample[] = {
      &icons::search,
      &icons::house,
      &icons::settings,
      &icons::arrow_left,
      &icons::sparkles,
      &icons::dice_1,
      &icons::calendar_fold,
      &icons::screwdriver,
  };
  std::atomic<int> thread_errors{0};
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t) {
    threads.emplace_back([&, t]() {
      try {
        for (int iter = 0; iter < 50; ++iter) {
          const icons::IconData* icon = sample[(static_cast<std::size_t>(iter + t)) % std::size(sample)];
          const VectorAsset asset = icon->ToVectorAsset({.stroke_width = 1.5F + 0.25F * static_cast<float>(t)});
          if (!asset.HasValue()) {
            thread_errors.fetch_add(1);
          }
        }
      } catch (...) {
        thread_errors.fetch_add(1);
      }
    });
  }
  for (auto& th : threads) {
    th.join();
  }
  EXPECT(thread_errors.load() == 0);
  icons::ClearAssetCache();
#endif
}

void TestThemeHelpersAndValidation() {
  static_assert(EnvironmentValue<icons::IconStyle>);

  EXPECT(icons::ResolveIconSize(icons::IconSize::ExtraSmall) == 14.0F);
  EXPECT(icons::ResolveIconSize(icons::IconSize::Small) == 16.0F);
  EXPECT(icons::ResolveIconSize(icons::IconSize::Medium) == 20.0F);
  EXPECT(icons::ResolveIconSize(icons::IconSize::Large) == 24.0F);
  EXPECT(icons::ResolveIconSize(icons::IconSize::ExtraLarge) == 32.0F);

  const ThemeSpec huxer = HuxerLightThemeSpec();
  const ThemeSpec dark = MaterialDarkThemeSpec();
  EXPECT(icons::ResolveIconTone(huxer, icons::IconTone::Primary) == huxer.colors.on_surface);
  EXPECT(icons::ResolveIconTone(huxer, icons::IconTone::Secondary) == huxer.colors.on_surface_variant);
  EXPECT(icons::ResolveIconTone(huxer, icons::IconTone::Accent) == huxer.colors.primary);
  EXPECT(icons::ResolveIconTone(huxer, icons::IconTone::OnAccent) == huxer.colors.on_primary);
  EXPECT(icons::ResolveIconTone(huxer, icons::IconTone::Error) == huxer.colors.error);
  EXPECT(icons::ResolveIconTone(dark, icons::IconTone::Inverse) == dark.colors.inverse_on_surface);

  const View btn = IconButton(icons::settings, "Settings");
  const View chip = Chip(icons::check, "Ready", true);
  (void)btn;
  (void)chip;

  EXPECT_INVALID_ARG(icons::Icon(icons::house).Size(0.0F));
  EXPECT_INVALID_ARG(icons::Icon(icons::house).Size(-4.0F));
  EXPECT_INVALID_ARG(icons::Icon(icons::house).Size(std::numeric_limits<float>::quiet_NaN()));
  EXPECT_INVALID_ARG(icons::Icon(icons::house).StrokeWidth(-0.5F));
}

} // namespace

int main() {
  try {
    TestAllIconsDecodeAndRegistrySorted();
    TestRegistryLookup();
    TestVectorConversionAndCaching();
    TestConcurrentDecodeSafety();
    TestThemeHelpersAndValidation();
  } catch (const std::exception& ex) {
    std::cerr << "UNHANDLED EXCEPTION: " << ex.what() << "\n";
    return 1;
  }

  if (g_failures > 0) {
    std::cerr << g_failures << " assertion(s) failed.\n";
    return 1;
  }
  std::cout << "All HuxerUI::Icons contract tests passed (" << icons::kLucideIconCount << " icons verified).\n";
  return 0;
}
