#include <huxerui/huxerui.h>
#include <huxerui/icons.h>
#include <huxerui/icons/registry.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

using namespace huxerui;
namespace icons = huxerui::icons;

// The SDK renamed its default theme from Flat to Huxer.
namespace huxerui {
class FlatTheme;
class FlatDarkTheme;
class HuxerTheme;
class HuxerDarkTheme;
} // namespace huxerui

namespace {

template <class Current, class Legacy>
using DefaultTheme = std::conditional_t<requires { sizeof(Current); }, Current, Legacy>;

std::string ToLowerAscii(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (char ch : input) {
    if (ch >= 'A' && ch <= 'Z') {
      out.push_back(static_cast<char>(ch - 'A' + 'a'));
    } else if (ch == '_') {
      out.push_back('-');
    } else {
      out.push_back(ch);
    }
  }
  return out;
}

std::string ToCppIdent(std::string_view kebab) {
  std::string ident;
  ident.reserve(kebab.size() + 1);
  for (char ch : kebab) {
    ident.push_back(ch == '-' ? '_' : ch);
  }
  if (ident == "delete" || ident == "import") {
    ident.push_back('_');
  }
  return "huxerui::icons::" + ident;
}

std::string FormatFloat(float value, int precision = 2) {
  std::ostringstream oss;
  oss << std::fixed << std::setprecision(precision) << value;
  return oss.str();
}

[[huxerui::composable]] View BrowserContent(
    State<bool> dark_mode,
    State<std::size_t> theme_family,
    State<TextEditingValue> query,
    State<float> icon_size,
    State<float> stroke_width,
    State<bool> absolute_stroke,
    State<std::size_t> tone_index) {
  const auto& theme = UseTheme();
  const auto toast = UseToast();
  const auto clipboard = UseApplication().Clipboard();

  static constexpr icons::IconTone kTones[] = {
      icons::IconTone::Primary,
      icons::IconTone::Secondary,
      icons::IconTone::Accent,
      icons::IconTone::Error,
  };
  const icons::IconTone selected_tone = kTones[std::min<std::size_t>(tone_index, 3)];

  const std::string needle = ToLowerAscii(query->text);
  const auto all = icons::AllIcons();
  std::vector<const icons::IconData*> filtered;
  filtered.reserve(needle.empty() ? all.size() : 128);
  for (const icons::IconData* entry : all) {
    if (needle.empty() || entry->name.find(needle) != std::string_view::npos) {
      filtered.push_back(entry);
    }
  }

  const icons::IconStyle active_style{
      .tone = selected_tone,
      .size = icon_size,
      .stroke_width = stroke_width,
      .absolute_stroke_width = absolute_stroke,
  };

  TextField search_field = TextField(query)
      .Variant(TextFieldVariant::Outlined)
      .Placeholder("Search icons by name")
      .LeadingIcon(icons::search)
      .OnChanged([query](const TextEditingValue& value) { query = value; });
  if (!query->text.empty()) {
    search_field = std::move(search_field)
        .TrailingIcon(icons::x, "Clear search")
        .OnTrailingIconClick([query] { query = TextEditingValue{}; });
  }

  View header = Row {
      Row {
          icons::Icon(icons::sparkles).Tone(icons::IconTone::Accent).Size(icons::IconSize::Large),
          Column {
              Text("Icon library", TextRole::Title),
              Text("Lucide v" + std::string(icons::kLucideVersion) + "    /    " +
                   std::to_string(filtered.size()) + " icons    /    Click to copy the C++ name")
                  .Style({Font::System(12.0F), theme.colors.on_surface_variant}),
          }.With(Spacing(2.0F)),
      }.With(Spacing(10.0F), CrossAlign(CrossAxisAlignment::Center)),
      Spacer(),
      SegmentedButton({"Default", "Material"}, theme_family)
          .OnChanged([theme_family](std::size_t idx) { theme_family = idx; }),
      IconButton(dark_mode ? icons::sun : icons::moon, dark_mode ? "Switch to light mode" : "Switch to dark mode")
          .OnClick([dark_mode] { dark_mode = !static_cast<bool>(dark_mode); })
          .With(Tooltip(dark_mode ? "Light Mode" : "Dark Mode")),
  }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Center));

  View controls = Flow {
      Row {
          Text("Size: " + std::to_string(static_cast<int>(std::lround(static_cast<float>(icon_size)))) + "dp")
              .Style({Font::System(13.0F), theme.colors.on_surface_variant})
              .With(Frame{.min_width = 72.0F}),
          Slider(icon_size)
              .Range(14.0F, 48.0F)
              .Step(2.0F)
              .OnChanged([icon_size](float v) { icon_size = v; })
              .With(Frame{.width = 130.0F}),
      }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
      Row {
          Text("Stroke: " + FormatFloat(stroke_width))
              .Style({Font::System(13.0F), theme.colors.on_surface_variant})
              .With(Frame{.min_width = 86.0F}),
          Slider(stroke_width)
              .Range(1.0F, 3.0F)
              .Step(0.25F)
              .OnChanged([stroke_width](float v) { stroke_width = v; })
              .With(Frame{.width = 130.0F}),
      }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
      Switch("Fixed stroke", absolute_stroke)
          .OnChanged([absolute_stroke](bool v) { absolute_stroke = v; }),
      SegmentedButton({"Primary", "Secondary", "Accent", "Error"}, tone_index)
          .OnChanged([tone_index](std::size_t idx) { tone_index = idx; }),
  }.With(Spacing(16.0F), CrossAlign(CrossAxisAlignment::Center));

  View grid_area = filtered.empty()
      ? Column {
            icons::Icon(icons::search_x).Tone(icons::IconTone::Secondary).Size(40.0F),
            Text("No matching icons for \"" + query->text + "\"")
                .Style({Font::System(15.0F), theme.colors.on_surface_variant}),
        }
            .With(Grow(), Spacing(12.0F), MainAlign(MainAxisAlignment::Center),
                  CrossAlign(CrossAxisAlignment::Center))
      : ProvideEnvironment(
            active_style,
            VirtualGrid(
                std::move(filtered),
                [theme, toast, clipboard](const icons::IconData* entry) -> View {
                  const std::string name_str(entry->name);
                  const std::string cpp_id = ToCppIdent(entry->name);
                  return Column {
                      icons::Icon(*entry),
                      Text(name_str)
                          .Style({Font::System(11.0F), theme.colors.on_surface_variant})
                          .Align(TextAlign::Center)
                          .LineLimit(1)
                          .Overflow(TextOverflow::Ellipsis),
                  }
                      .With(Spacing(8.0F),
                            Padding(EdgeInsets::Symmetric(8.0F, 10.0F)),
                            MainAlign(MainAxisAlignment::Center),
                            CrossAlign(CrossAxisAlignment::Center),
                            Background(theme.colors.surface_container_low),
                            Border(Color{theme.colors.outline.red, theme.colors.outline.green,
                                         theme.colors.outline.blue, 0.22F},
                                   1.0F),
                            CornerRadius(theme.shapes.small),
                            Tooltip("Click to copy: " + cpp_id),
                            Semantics{.role = SemanticRole::Button, .label = "Copy " + cpp_id})
                      .OnClick([clipboard, toast, cpp_id] {
                        if (clipboard) {
                          clipboard->WriteText(cpp_id);
                        }
                        toast.Show("Copied " + cpp_id);
                      })
                      .Key(name_str);
                })
                .Columns(GridColumns::Adaptive(128.0F))
                .RowExtent(96.0F)
                .ColumnSpacing(10.0F)
                .RowSpacing(10.0F)
                .CacheExtent(160.0F)
                .With(Grow(), ScrollBar()));

  return Column {
      header,
      std::move(search_field).With(Frame{.min_width = 240.0F}),
      controls,
      Divider(),
      grid_area,
  }.With(Grow(),
         Spacing(12.0F),
         Padding(EdgeInsets::All(16.0F)),
         CrossAlign(CrossAxisAlignment::Stretch),
         Background(theme.colors.background));
}

[[huxerui::composable]] View BrowserApp() {
  auto dark_mode = UseState(false);
  auto theme_family = UseState<std::size_t>(0);
  auto query = UseState(TextEditingValue{});
  auto icon_size = UseState(28.0F);
  auto stroke_width = UseState(2.0F);
  auto absolute_stroke = UseState(false);
  auto tone_index = UseState<std::size_t>(2);

  View content = Scope([=] {
    return BrowserContent(dark_mode, theme_family, query, icon_size, stroke_width, absolute_stroke, tone_index);
  });
  if (theme_family == 1) {
    return dark_mode ? View(MaterialDarkTheme{content}) : View(MaterialTheme{content});
  }
  using Light = DefaultTheme<HuxerTheme, FlatTheme>;
  using Dark = DefaultTheme<HuxerDarkTheme, FlatDarkTheme>;
  return dark_mode ? View(Dark{content}) : View(Light{content});
}

View App() {
  return BrowserApp();
}

} // namespace

const Application application{
    App,
    {
        .window = {
            .title = "HuxerUI Icons Preview",
            .initial_size = {1040.0F, 720.0F},
            .minimum_size = Size{640.0F, 480.0F},
        },
        .show_debug_overlay = false,
    },
};
