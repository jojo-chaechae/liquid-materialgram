/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

namespace Ui {
class RpWindow;
} // namespace Ui

class QWidget;

namespace Window::Transparency {

inline constexpr auto kMinOpacity = 20;
inline constexpr auto kMaxOpacity = 100;
inline constexpr auto kOpacityStep = 5;

struct State {
	bool enabled = false;
	int opacity = 75;
	bool blur = true;

	friend inline bool operator==(const State &, const State &) = default;
};

[[nodiscard]] bool Supported();
[[nodiscard]] bool BlurSupported();

[[nodiscard]] State Current();
[[nodiscard]] rpl::producer<State> Value();
void Apply(State state, bool save = true);

void Attach(not_null<Ui::RpWindow*> window);

[[nodiscard]] float64 WallpaperOpacity();
[[nodiscard]] bool PaintsTranslucent(not_null<const QWidget*> widget);

} // namespace Window::Transparency
