/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "window/window_transparency.h"

#include "base/platform/base_platform_info.h"
#include "core/application.h"
#include "core/core_settings.h"
#include "ui/platform/ui_platform_utility.h"
#include "ui/style/style_core_palette.h"
#include "ui/widgets/rp_window.h"
#include "ui/ui_utility.h"
#include "ui/window_palette.h"
#include "window/themes/window_theme.h"
#include "styles/palette.h"

#include <cmath>

namespace Window::Transparency {
namespace {

constexpr auto kEnabledPref = std::string_view("liquid_window_transparent");
constexpr auto kOpacityPref = std::string_view("liquid_window_opacity");
constexpr auto kBlurPref = std::string_view("liquid_window_blur");

using ColorGetter = const style::color &(style::palette_data::*)() const;

struct Surface {
	const char *name = nullptr;
	ColorGetter getter = nullptr;
	// WHY: these bars show the chat wallpaper directly, like the chat area.
	bool wallpaper = false;
	bool chatBase = false;
};

const auto kSurfaces = std::array{
	Surface{ "windowBg", &style::palette_data::windowBg },
	Surface{ "windowBgOver", &style::palette_data::windowBgOver },
	Surface{ "windowBgRipple", &style::palette_data::windowBgRipple },
	Surface{ "titleBg", &style::palette_data::titleBg },
	Surface{ "titleBgActive", &style::palette_data::titleBgActive },
	Surface{ "titleButtonBg", &style::palette_data::titleButtonBg },
	Surface{
		"titleButtonBgActive",
		&style::palette_data::titleButtonBgActive,
	},
	Surface{
		"titleButtonCloseBg",
		&style::palette_data::titleButtonCloseBg,
	},
	Surface{
		"titleButtonCloseBgActive",
		&style::palette_data::titleButtonCloseBgActive,
	},
	Surface{ "dialogsBg", &style::palette_data::dialogsBg },
	Surface{ "dialogsBgOver", &style::palette_data::dialogsBgOver },
	Surface{ "topBarBg", &style::palette_data::topBarBg },
	Surface{ "introBg", &style::palette_data::introBg },
	Surface{
		"historyComposeAreaBg",
		&style::palette_data::historyComposeAreaBg,
		true,
	},
	Surface{
		"historyPinnedBg",
		&style::palette_data::historyPinnedBg,
		true,
	},
	Surface{ "historyReplyBg", &style::palette_data::historyReplyBg },
	Surface{
		"historyComposeButtonBg",
		&style::palette_data::historyComposeButtonBg,
	},
	Surface{ "mainMenuBg", &style::palette_data::mainMenuBg },
	Surface{ "mediaPlayerBg", &style::palette_data::mediaPlayerBg },
	Surface{ "searchedBarBg", &style::palette_data::searchedBarBg },
	Surface{ "sideBarBg", &style::palette_data::sideBarBg, false, true },
	Surface{ "lightButtonBg", &style::palette_data::lightButtonBg },
	Surface{ "contactsBg", &style::palette_data::contactsBg },
	Surface{ "contactsBgOver", &style::palette_data::contactsBgOver },
};

struct Data {
	rpl::variable<State> state;
	std::unique_ptr<style::palette> palette;
	int paletteVersion = -1;
	int paletteOpacity = -1;
	std::optional<QColor> paletteBase;
	uint64 identity = 0;
};

[[nodiscard]] int ClampOpacity(int opacity) {
	return std::clamp(opacity, kMinOpacity, kMaxOpacity);
}

[[nodiscard]] State Load() {
	auto &settings = Core::App().settings();
	return {
		.enabled = settings.readPref<bool>(kEnabledPref, false),
		.opacity = ClampOpacity(
			settings.readPref<int>(kOpacityPref, State().opacity)),
		.blur = settings.readPref<bool>(kBlurPref, true),
	};
}

void Save(const State &state) {
	auto &settings = Core::App().settings();
	settings.writePref<bool>(kEnabledPref, state.enabled);
	settings.writePref<int>(kOpacityPref, state.opacity);
	settings.writePref<bool>(kBlurPref, state.blur);
	Core::App().saveSettingsDelayed();
}

[[nodiscard]] Data &Instance() {
	static auto result = Data{ .state = Load() };
	return result;
}

// The chat wallpaper's mono color, tinting the sidebar in transparent mode.
[[nodiscard]] std::optional<QColor> ChatBaseColor() {
	const auto background = Theme::Background();
	return background ? background->colorForFill() : std::nullopt;
}

[[nodiscard]] const style::palette *ResolvePalette() {
	auto &data = Instance();
	const auto &state = data.state.current();
	if (!state.enabled) {
		return nullptr;
	}
	const auto version = style::PaletteVersion();
	const auto base = ChatBaseColor();
	const auto fresh = data.palette
		&& (data.paletteVersion == version)
		&& (data.paletteOpacity == state.opacity)
		&& (data.paletteBase == base);
	if (fresh
		|| (data.palette && style::main_palette::CurrentOverrideIdentity())) {
		return data.palette.get();
	}
	if (!data.palette) {
		data.palette = std::make_unique<style::palette>();
		data.palette->finalize();
	}
	auto &palette = *data.palette;
	palette = *style::main_palette::get();
	const auto fill = base.value_or(palette.windowBg()->c);
	for (const auto &surface : kSurfaces) {
		auto color = (palette.*surface.getter)()->c;
		if (surface.chatBase) {
			color.setRgb(fill.red(), fill.green(), fill.blue(), color.alpha());
		}
		const auto alpha = surface.wallpaper
			? 0
			: (color.alpha() * state.opacity / 100);
		palette.setColor(
			QLatin1String(surface.name),
			uchar(color.red()),
			uchar(color.green()),
			uchar(color.blue()),
			uchar(alpha));
	}
	data.paletteVersion = version;
	data.paletteOpacity = state.opacity;
	data.paletteBase = base;
	{
		const auto scope = style::main_palette::Override(&palette);
		data.identity = style::main_palette::CurrentOverrideIdentity();
	}
	return &palette;
}

[[nodiscard]] QRegion RoundedRegion(QRect rect, int radius) {
	radius = std::min({ radius, rect.width() / 2, rect.height() / 2 });
	if (radius <= 0) {
		return QRegion(rect);
	}
	auto result = QRegion(rect.marginsRemoved({ 0, radius, 0, radius }));
	for (auto y = 0; y != radius; ++y) {
		const auto dy = radius - y - 0.5;
		const auto dx = std::sqrt(std::max(radius * radius - dy * dy, 0.));
		const auto inset = radius - int(std::round(dx));
		const auto width = rect.width() - 2 * inset;
		result += QRect(rect.x() + inset, rect.y() + y, width, 1);
		result += QRect(
			rect.x() + inset,
			rect.y() + rect.height() - 1 - y,
			width,
			1);
	}
	return result;
}

[[nodiscard]] QRegion ContentRegion(not_null<Ui::RpWindow*> window) {
	const auto body = window->body()->geometry();
	const auto top = std::max(body.y() - window->frameMargins().top(), 0);
	return RoundedRegion(
		QRect(body.x(), top, body.width(), body.y() + body.height() - top),
		window->manualRoundingRadius());
}

} // namespace

bool Supported() {
	static const auto result = ::Platform::IsLinux()
		&& Ui::Platform::WindowMarginsSupported()
		&& Ui::Platform::TranslucentWindowsSupported();
	return result;
}

bool BlurSupported() {
	static const auto result = Supported()
		&& Ui::Platform::WindowBlurBehindSupported();
	return result;
}

State Current() {
	return Instance().state.current();
}

rpl::producer<State> Value() {
	return Instance().state.value();
}

void Apply(State state, bool save) {
	state.opacity = ClampOpacity(state.opacity);
	Instance().state = state;
	if (save) {
		Save(state);
	}
}

void Attach(not_null<Ui::RpWindow*> window) {
	if (!Supported()) {
		return;
	}
	Ui::SetWindowPalette(window, [](bool child) {
		return child ? nullptr : ResolvePalette();
	});

	Value() | rpl::skip(1) | rpl::to_empty | rpl::on_next([=] {
		Ui::ForceFullRepaint(window);
	}, window->lifetime());

	if (const auto background = Theme::Background()) {
		background->updates() | rpl::to_empty | rpl::on_next([=] {
			Ui::ForceFullRepaint(window);
		}, window->lifetime());
	}

	const auto blurred = window->lifetime().make_state<bool>(false);
	const auto refreshBlur = [=] {
		const auto state = Current();
		const auto enabled = window->isVisible()
			&& state.enabled
			&& state.blur
			&& BlurSupported();
		if (!enabled && !*blurred) {
			return;
		}
		*blurred = enabled;
		Ui::Platform::SetWindowBlurBehind(
			window,
			enabled,
			enabled ? ContentRegion(window) : QRegion());
	};
	rpl::combine(
		Value(),
		window->body()->geometryValue()
	) | rpl::to_empty | rpl::on_next(refreshBlur, window->lifetime());

	window->shownValue() | rpl::on_next([=](bool shown) {
		if (shown) {
			crl::on_main(window, refreshBlur);
		} else {
			refreshBlur();
		}
	}, window->lifetime());
}

bool PaintsTranslucent(not_null<const QWidget*> widget) {
	const auto palette = Ui::WindowPaletteFor(widget);
	return palette && (palette == Instance().palette.get());
}

float64 WallpaperOpacity() {
	const auto &data = Instance();
	const auto identity = style::main_palette::CurrentOverrideIdentity();
	return (identity && identity == data.identity)
		? (data.state.current().opacity / 100.)
		: 1.;
}

} // namespace Window::Transparency
