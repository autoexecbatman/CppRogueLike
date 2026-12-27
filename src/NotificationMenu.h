#pragma once

// NotificationMenu - a pure info popup.
// Use for one-way messages that require no selection: racial traits,
// victory screen, help text, etc.
//
// Shows a title, a list of text lines and the key that closes it, which is
// any key for most notices.
// Optional onClose callback fires exactly once when the player dismisses.
//
//   menus.push_back(std::make_unique<NotificationMenu>(
//       "Victory!",
//       std::vector<std::string>{ "You escaped the dungeon." },
//       ANY_KEY_CONTINUES,
//       ctx));

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "BaseMenu.h"
#include "InputSystem.h"
#include "KeyHints.h"

namespace CppRL
{

	struct GameContext;

	// What closes a notice, and how the notice says so.
	struct NoticeKey
	{
		// The one key that closes it. With none named, every key does.
		std::optional<GameKey> key{};
		// The key and its word at the foot of the notice.
		KeyHint hint{};
	};

	// For a notice that is read and put away with whatever key comes next.
	inline constexpr NoticeKey ANY_KEY_CONTINUES{
		std::nullopt,
		KeyHint{ "Any key", "continue" },
	};

	// For a notice that ends the program when it closes. A key held down when
	// the notice opened would close it unread, and Enter does not repeat.
	inline constexpr NoticeKey ENTER_QUITS{
		GameKey::ENTER,
		KeyHint{ KeyName::ENTER, "quit" },
	};

	class NotificationMenu : public BaseMenu
	{
		std::string title{};
		std::vector<std::string> lines{};
		NoticeKey closingKey{};
		std::function<void(GameContext&)> onClose{};

		void draw();

	public:
		// Makes the panel as wide as its widest row and stands it in the
		// middle of the window. The caller breaks a long line into rows. The
		// opening block shows a call; one without a renderer in ctx stops at
		// an assertion.
		NotificationMenu(
			std::string title,
			std::vector<std::string> lines,
			NoticeKey noticeKey,
			GameContext& ctx);
		NotificationMenu(const NotificationMenu&) = delete;
		NotificationMenu& operator=(const NotificationMenu&) = delete;
		NotificationMenu(NotificationMenu&&) = delete;
		NotificationMenu& operator=(NotificationMenu&&) = delete;

		void set_on_close(std::function<void(GameContext&)> callback);
		void menu(GameContext& ctx) override;
	};

} // namespace CppRL
