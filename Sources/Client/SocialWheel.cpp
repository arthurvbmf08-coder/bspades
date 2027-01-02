#include "SocialWheel.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "IFont.h"
#include "Emotes.h"
#include "IRenderer.h"
#include "Taunts.h"
#include <Core/Settings.h>

DEFINE_SPADES_SETTING(cg_bsTauntInventory, "");

namespace spades {
	namespace client {
		namespace {
			const float slotRing = 165.0F;   // distância dos slots ao centro
			const float slotRadius = 47.0F;
			const float deadZone = 70.0F;

			Vector2 SlotPos(int i) {
				const float a = kTwoPi * static_cast<float>(i) / taunts::inventorySize;
				return MakeVector2(sinf(a) * slotRing, -cosf(a) * slotRing);
			}
		} // namespace

		SocialWheel::SocialWheel(IRenderer& renderer, IFont* font, IFont* bigFont)
		    : renderer(renderer), font(font), bigFont(bigFont) {}

		std::vector<int> SocialWheel::Inventory() {
			const std::string text = cg_bsTauntInventory;
			std::vector<int> out;
			size_t start = 0;
			while (start < text.size() &&
			       out.size() < static_cast<size_t>(taunts::inventorySize)) {
				size_t end = text.find(',', start);
				if (end == std::string::npos)
					end = text.size();
				const int id = std::atoi(text.substr(start, end - start).c_str());
				if (id >= 1 && id <= taunts::count &&
				    std::find(out.begin(), out.end(), id) == out.end())
					out.push_back(id);
				start = end + 1;
			}
			return out;
		}

		void SocialWheel::Toggle(int id) {
			std::vector<int> items = Inventory();
			const auto it = std::find(items.begin(), items.end(), id);
			if (it != items.end())
				items.erase(it);
			else if (items.size() < static_cast<size_t>(taunts::inventorySize))
				items.push_back(id);
			std::string text;
			for (int item : items)
				text += (text.empty() ? "" : ",") + std::to_string(item);
			cg_bsTauntInventory = text;
		}

		void SocialWheel::Open() {
			open = true;
			editing = false;
			tab = 0;
			cursor = MakeVector2(0.0F, 0.0F);
		}

		void SocialWheel::SwitchTab() {
			tab = 1 - tab;
			editing = false;
		}

		void SocialWheel::HandleMouseDelta(float dx, float dy) {
			cursor.x = Clamp(cursor.x + dx, -340.0F, 340.0F);
			cursor.y = Clamp(cursor.y + dy, -260.0F, 260.0F);
		}

		AABB2 SocialWheel::TabRect(int i) const {
			return AABB2(i == 0 ? -132.0F : 4.0F, -258.0F, 128.0F, 30.0F);
		}
		AABB2 SocialWheel::EditRect() const { return AABB2(-80.0F, 226.0F, 160.0F, 30.0F); }
		AABB2 SocialWheel::GridRect(int i) const { // 4 colunas x 5 linhas
			return AABB2(-330.0F + 166.0F * static_cast<float>(i % 4),
			             -190.0F + 78.0F * static_cast<float>(i / 4), 160.0F, 70.0F);
		}

		int SocialWheel::HoveredSlot() const {
			const float len = cursor.GetLength();
			if (len < deadZone || len > slotRing + slotRadius + 20.0F ||
			    TabRect(0).Contains(cursor) || TabRect(1).Contains(cursor) ||
			    EditRect().Contains(cursor))
				return -1;
			float a = atan2f(cursor.x, -cursor.y);
			if (a < 0.0F)
				a += kTwoPi;
			const float span = kTwoPi / taunts::inventorySize;
			return static_cast<int>((a + span * 0.5F) / span) % taunts::inventorySize;
		}

		int SocialWheel::Select(int slot) {
			if (!open || editing)
				return 0;
			if (tab == 0) {
				if (slot < 0 || slot >= emotes::count)
					return 0;
				open = false;
				return taunts::emoteCode + slot + 1;
			}
			const std::vector<int> items = Inventory();
			if (slot < 0 || slot >= static_cast<int>(items.size()))
				return 0;
			open = false;
			return items[static_cast<size_t>(slot)];
		}

		int SocialWheel::Click() {
			if (!open)
				return 0;
			for (int i = 0; i < 2; i++) {
				if (TabRect(i).Contains(cursor)) {
					if (i != tab)
						SwitchTab();
					return 0;
				}
			}
			if (tab == 0)
				return Select(HoveredSlot());
			if (EditRect().Contains(cursor)) {
				editing = !editing;
				return 0;
			}
			if (editing) {
				for (int i = 0; i < taunts::count; i++)
					if (GridRect(i).Contains(cursor))
						Toggle(i + 1);
				return 0;
			}
			return Select(HoveredSlot());
		}

		void SocialWheel::Fill(const AABB2& rect, Vector4 color) {
			renderer.SetColorAlphaPremultiplied(
			  MakeVector4(color.x * color.w, color.y * color.w, color.z * color.w, color.w));
			renderer.DrawImage(nullptr, rect);
		}

		void SocialWheel::Disc(Vector2 center, float radius, Vector4 color) {
			for (float y = -radius; y < radius; y += 2.0F) {
				const float w = sqrtf(std::max(0.0F, radius * radius - (y + 1.0F) * (y + 1.0F)));
				Fill(AABB2(center.x - w, center.y + y, w * 2.0F, 2.0F), color);
			}
		}

		void SocialWheel::Text(IFont& f, const std::string& text, Vector2 center, float alpha) {
			const Vector2 size = f.Measure(text);
			f.DrawShadow(text, center - size * 0.5F, 1.0F, MakeVector4(1, 1, 1, alpha),
			             MakeVector4(0, 0, 0, 0.6F * alpha));
		}

		void SocialWheel::Draw() {
			if (!open)
				return;
			const Vector2 mid = MakeVector2(renderer.ScreenWidth(), renderer.ScreenHeight()) * 0.5F;
			const auto At = [&](const AABB2& r) {
				return AABB2(mid.x + r.min.x, mid.y + r.min.y, r.GetWidth(), r.GetHeight());
			};
			const auto Center = [&](const AABB2& r) { return mid + (r.min + r.max) * 0.5F; };
			const Vector4 idle = MakeVector4(0, 0, 0, 0.65F);
			const Vector4 active = MakeVector4(0.9F, 0.55F, 0.1F, 0.9F);

			for (int i = 0; i < 2; i++) {
				Fill(At(TabRect(i)),
				     i == tab ? active
				              : TabRect(i).Contains(cursor) ? MakeVector4(0.3F, 0.3F, 0.3F, 0.8F)
				                                            : idle);
				Text(*font, i == 0 ? "Emotes" : "Taunts", Center(TabRect(i)), 1.0F);
			}

			const std::vector<int> items = Inventory();
			if (editing) {
				for (int i = 0; i < taunts::count; i++) {
					const bool chosen = std::find(items.begin(), items.end(), i + 1) != items.end();
					Vector4 color = chosen ? active : idle;
					if (GridRect(i).Contains(cursor))
						color = color + MakeVector4(0.2F, 0.2F, 0.2F, 0.1F);
					Fill(At(GridRect(i)), color);
					Text(*font, taunts::Get(i + 1).name, Center(GridRect(i)), 1.0F);
				}
				Text(*font, std::to_string(items.size()) + "/10", mid + MakeVector2(0, -208), 1.0F);
			} else {
				const int hovered = HoveredSlot();
				Disc(mid, deadZone - 6.0F, idle);
				for (int i = 0; i < taunts::inventorySize; i++) {
					const bool used = tab == 1 && i < static_cast<int>(items.size());
					const Vector2 p = mid + SlotPos(i);
					Disc(p, slotRadius, (used || tab == 0) && i == hovered ? active : idle);
					if (tab == 0)
						Text(*font, emotes::Name(i + 1), p, 1.0F);
					if (used)
						Text(*font, taunts::Get(items[static_cast<size_t>(i)]).name, p, 1.0F);
					Text(*font, std::to_string((i + 1) % 10), p + MakeVector2(0, -29), 0.5F);
				}
				Text(*bigFont, tab == 0 ? "Emotes" : "Taunts", mid, 0.9F);
				if (tab == 1 && items.empty())
					Text(*font, "Inventário vazio", mid + MakeVector2(0, 24), 0.8F);
			}

			if (tab == 1) {
				Fill(At(EditRect()), EditRect().Contains(cursor) ? active : idle);
				Text(*font, editing ? "Pronto" : "Editar inventário", Center(EditRect()), 1.0F);
			}

			// cursor
			const Vector2 c = mid + cursor;
			Disc(c, 5.0F, MakeVector4(0, 0, 0, 0.9F));
			Disc(c, 3.0F, MakeVector4(1, 1, 1, 1));
		}
	} // namespace client
} // namespace spades
