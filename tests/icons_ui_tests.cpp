#include <huxerui/huxerui.h>
#include <huxerui/icons.h>
#include <huxerui/icons/registry.h>
#include <huxerui/testing/ui_test.h>

#include <cmath>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace huxerui;
using huxerui::testing::UiSelector;
using huxerui::testing::UiSemanticSelector;
using huxerui::testing::UiTest;
using huxerui::testing::UiTestOptions;
namespace icons = huxerui::icons;

namespace {

void Check(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

bool ApproxEqual(float a, float b) {
  return std::fabs(a - b) < 0.01F;
}

UiTestOptions DefaultViewport() {
  return {.viewport = {640.0F, 480.0F}};
}

[[huxerui::composable]] View ReferenceIconImage(const icons::IconData& icon, Color tint, float size) {
  return Image(icon.ToVectorAsset({.intrinsic_size = size}))
      .Fit(ImageFit::Contain)
      .Tint(tint)
      .With(Frame{.width = size, .height = size});
}

void TestSnapshotEquivalenceAcrossThemes() {
  const auto actual_light = []() -> View {
    return HuxerTheme{
        Column{
            icons::Icon(icons::search).Key("icon"),
        }.With(CrossAlign(CrossAxisAlignment::Start)),
    };
  };
  const auto reference_light = []() -> View {
    return HuxerTheme{
        Column{
            ReferenceIconImage(icons::search, HuxerLightThemeSpec().colors.on_surface, 20.0F).Key("icon"),
        }.With(CrossAlign(CrossAxisAlignment::Start)),
    };
  };

  const Application app_actual(actual_light, {.show_debug_overlay = false});
  const Application app_ref(reference_light, {.show_debug_overlay = false});
  UiTest ui_actual(app_actual, DefaultViewport());
  UiTest ui_ref(app_ref, DefaultViewport());

  const auto snap_actual = ui_actual.CaptureSnapshot();
  const auto snap_ref = ui_ref.CaptureSnapshot();
  if (snap_actual != snap_ref) {
    throw std::runtime_error("HuxerTheme Icon snapshot mismatch:\n" + snap_actual.Diff(snap_ref));
  }

  const auto actual_dark = []() -> View {
    return HuxerDarkTheme{
        Column{
            icons::Icon(icons::search).Key("icon"),
        }.With(CrossAlign(CrossAxisAlignment::Start)),
    };
  };
  const auto reference_dark = []() -> View {
    return HuxerDarkTheme{
        Column{
            ReferenceIconImage(icons::search, HuxerDarkThemeSpec().colors.on_surface, 20.0F).Key("icon"),
        }.With(CrossAlign(CrossAxisAlignment::Start)),
    };
  };
  const Application app_dark(actual_dark, {.show_debug_overlay = false});
  const Application app_dark_ref(reference_dark, {.show_debug_overlay = false});
  UiTest ui_dark(app_dark, DefaultViewport());
  UiTest ui_dark_ref(app_dark_ref, DefaultViewport());
  const auto snap_dark = ui_dark.CaptureSnapshot();
  const auto snap_dark_ref = ui_dark_ref.CaptureSnapshot();
  if (snap_dark != snap_dark_ref) {
    throw std::runtime_error("HuxerDarkTheme Icon snapshot mismatch:\n" + snap_dark.Diff(snap_dark_ref));
  }
  Check(snap_actual != snap_dark, "Light and dark theme snapshots should differ");
}

void TestIconSizePresetsAndLayoutBounds() {
  const auto root = []() -> View {
    return MaterialTheme{
        Row{
            icons::Icon(icons::house).Size(icons::IconSize::ExtraSmall).Key("xs"),
            icons::Icon(icons::house).Size(icons::IconSize::Small).Key("sm"),
            icons::Icon(icons::house).Size(icons::IconSize::Medium).Key("md"),
            icons::Icon(icons::house).Size(icons::IconSize::Large).Key("lg"),
            icons::Icon(icons::house).Size(icons::IconSize::ExtraLarge).Key("xl"),
            icons::Icon(icons::house).Size(36.0F).Key("custom"),
        }.With(Spacing(4.0F), CrossAlign(CrossAxisAlignment::Start)),
    };
  };

  const Application app(root, {.show_debug_overlay = false});
  UiTest ui(app, DefaultViewport());

  const auto check_size = [&](const char* key, float expected) {
    const auto info = ui.Find(UiSelector::Key(key)).One();
    Check(ApproxEqual(info.size.width, expected) && ApproxEqual(info.size.height, expected),
          "Icon laid-out bounds did not match requested size");
  };
  check_size("xs", 14.0F);
  check_size("sm", 16.0F);
  check_size("md", 20.0F);
  check_size("lg", 24.0F);
  check_size("xl", 32.0F);
  check_size("custom", 36.0F);
}

void TestIconStyleEnvironmentAndOverrides() {
  const auto root = []() -> View {
    ThemeDefinition theme = MaterialThemeDefinition();
    theme.Set(icons::IconStyle{
        .tone = icons::IconTone::Accent,
        .size = 28.0F,
        .stroke_width = 1.5F,
        .absolute_stroke_width = true,
    });
    return Theme{
        theme,
        Row{
            icons::Icon(icons::settings).Key("inherited"),
            icons::Icon(icons::settings).Size(16.0F).Color(Color::Rgb(220, 38, 38)).Key("overridden"),
            ProvideEnvironment(
                icons::IconStyle{.size = 22.0F, .stroke_width = 2.5F},
                icons::Icon(icons::sparkles).Key("subtree")),
        }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Start)),
    };
  };

  const Application app(root, {.show_debug_overlay = false});
  UiTest ui(app, DefaultViewport());

  const auto inherited = ui.Find(UiSelector::Key("inherited")).One();
  const auto overridden = ui.Find(UiSelector::Key("overridden")).One();
  const auto subtree = ui.Find(UiSelector::Key("subtree")).One();
  Check(ApproxEqual(inherited.size.width, 28.0F) && ApproxEqual(inherited.size.height, 28.0F),
        "Inherited ThemeDefinition IconStyle size mismatch");
  Check(ApproxEqual(overridden.size.width, 16.0F) && ApproxEqual(overridden.size.height, 16.0F),
        "Explicit fluent Icon::Size override mismatch");
  Check(ApproxEqual(subtree.size.width, 22.0F) && ApproxEqual(subtree.size.height, 22.0F),
        "Subtree ProvideEnvironment IconStyle size mismatch");
}

[[huxerui::composable]] View ControlsTestPage() {
  auto dark = UseState(false);
  auto clicks = UseState(0);
  auto query = UseState(TextEditingValue{});
  auto tab_index = UseState<std::size_t>(0);
  auto seg_index = UseState<std::size_t>(0);

  View body = Column{
      Row{
          icons::Icon(icons::circle_x).Tone(icons::IconTone::Error).SemanticLabel("Warning indicator"),
          icons::Icon(icons::sparkles).Tone(icons::IconTone::Accent),
          icons::Icon(ImageVariant(icons::star.ToVectorAsset())).Size(18.0F).Color(Color::Rgb(234, 179, 8)),
      }.With(Spacing(8.0F)),
      Row{
          IconButton(dark ? icons::sun : icons::moon, "Toggle theme")
              .OnClick([dark, clicks] {
                dark = !static_cast<bool>(dark);
                clicks = static_cast<int>(clicks) + 1;
              })
              .Key("theme-toggle"),
          Chip(icons::check, "Ready", true).Key("ready-chip"),
          Text("Clicks: " + std::to_string(static_cast<int>(clicks))).Key("click-count"),
      }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
      TextField(query)
          .Placeholder("Search icons")
          .LeadingIcon(icons::search)
          .TrailingIcon(icons::x, "Clear")
          .OnChanged([query](const TextEditingValue& v) { query = v; })
          .Key("search-input"),
      Tabs({TabItem(icons::house, "Home"), TabItem(icons::settings, "Settings")}, tab_index)
          .OnChanged([tab_index](std::size_t idx) { tab_index = idx; }),
      SegmentedButton(
          {SegmentedButtonItem(icons::sun, "Light"), SegmentedButtonItem(icons::moon, "Dark")},
          seg_index)
          .OnChanged([seg_index](std::size_t idx) { seg_index = idx; }),
  }.With(Spacing(10.0F), Padding(EdgeInsets::All(12.0F)), CrossAlign(CrossAxisAlignment::Stretch));

  return dark ? View(MaterialDarkTheme{body}) : View(MaterialTheme{body});
}

void TestSemanticsAndBuiltInControlsIntegration() {
  const Application app(ControlsTestPage, {.show_debug_overlay = false});
  UiTest ui(app, DefaultViewport());

  Check(ui.FindSemantics(UiSemanticSelector::AllOf(
                             UiSemanticSelector::Role(SemanticRole::Image),
                             UiSemanticSelector::Label("Warning indicator")))
            .Exists(),
        "Expected Icon semantic label to be published as SemanticRole::Image");

  const auto before_toggle = ui.CaptureSnapshot();
  Check(ui.Find(UiSelector::Text("Clicks: 0")).Exists(), "Expected initial click count 0");

  ui.Find(UiSelector::Key("theme-toggle")).Tap();
  ui.Pump();

  Check(ui.Find(UiSelector::Text("Clicks: 1")).Exists(), "Expected click count 1 after tapping IconButton");
  const auto after_toggle = ui.CaptureSnapshot();
  Check(before_toggle != after_toggle, "Expected theme toggle via IconButton to update UI snapshot");
}

void TestVirtualGridMaterializesOnlyVisibleIcons() {
  const auto root = []() -> View {
    const auto all = icons::AllIcons();
    std::vector<const icons::IconData*> items(all.begin(), all.end());
    const icons::IconStyle style{.size = 24.0F, .stroke_width = 2.0F};
    return HuxerTheme{
        ProvideEnvironment(
            style,
            Column{
                Text("Header"),
                VirtualGrid(
                    std::move(items),
                    [](const icons::IconData* entry) -> View {
                      return Column{
                          icons::Icon(*entry),
                          Text(std::string(entry->name)),
                      }.Key(std::string(entry->name));
                    })
                    .Columns(GridColumns::Adaptive(128.0F))
                    .RowExtent(96.0F)
                    .ColumnSpacing(10.0F)
                    .RowSpacing(10.0F)
                    .CacheExtent(200.0F)
                    .With(Grow(), ScrollBar()),
            }.With(Grow(), Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch))),
    };
  };

  const Application app(root, {.show_debug_overlay = false});
  UiTest ui(app, {.viewport = {1040.0F, 720.0F}});
  const auto mounted_images = ui.Find(UiSelector::Type<Image>()).All().size();
  Check(mounted_images > 0 && mounted_images < 200, "VirtualGrid should only mount visible + cache-extent items");
}

} // namespace

int main() {
  try {
    TestSnapshotEquivalenceAcrossThemes();
    TestIconSizePresetsAndLayoutBounds();
    TestIconStyleEnvironmentAndOverrides();
    TestSemanticsAndBuiltInControlsIntegration();
    TestVirtualGridMaterializesOnlyVisibleIcons();
  } catch (const std::exception& ex) {
    std::cerr << "UI TEST FAILURE: " << ex.what() << "\n";
    return 1;
  }
  std::cout << "All HuxerUI::Icons UI tests passed.\n";
  return 0;
}
