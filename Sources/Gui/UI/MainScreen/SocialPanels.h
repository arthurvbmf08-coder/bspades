#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <Client/IImage.h>
#include <Client/Social.h>
#include <Gui/UI/Widgets/Button.h>
#include <Gui/UI/Widgets/Field.h>
#include <Gui/UI/Widgets/Label.h>
#include <Gui/UI/Widgets/ListView.h>

namespace spades {
	namespace gui {
		/** Uma linha das listas sociais: texto, valor à direita e botões. */
		struct SocialRow {
			struct Action {
				std::string caption;
				float width = 90.0F;
				Vector4 color = MakeVector4(1, 1, 1, 1);
				bool enabled = true;
				std::function<void()> run;
			};
			std::string key; // identifica a linha (ex.: o id do jogador)
			std::string text, value;
			Vector4 color = MakeVector4(1, 1, 1, 1);
			std::string avatar; // foto em base64
			bool hasAvatar = false;
			bool admin = false;
			std::vector<Action> actions;

			bool SameAs(const SocialRow& o) const;
		};

		/** Lista rolável que só se refaz quando o conteúdo muda. */
		class SocialList : public ui::UIElement {
			ui::ListView* list; // weak
			std::vector<SocialRow> rows;
			std::map<std::string, Handle<client::IImage>> images;
			std::function<void()> pending; // o clique só roda fora do evento do botão

		public:
			SocialList(ui::UIManager* manager, const AABB2& bounds);
			void SetRows(std::vector<SocialRow> newRows);
			void Defer(std::function<void()> action) { pending = std::move(action); }
			void RunPending();
			/** Desenha a foto; sem foto, um quadrado com a inicial. */
			void DrawAvatar(const std::string& avatar, const std::string& name, const AABB2& box);
		};

		/** Aba "Profile" (o próprio jogador) e "View Profile" (os outros). */
		class ProfilePanel : public ui::UIElement {
			ui::UIElement* screen; // weak; dono das caixas de diálogo
			bool own;
			std::string viewedUid;
			int section = 0;
			int refreshTimer = 0;
			unsigned seenRevision = 0;

			ui::Label* nameLabel;
			ui::Label* bioLabel;
			ui::Label* statusLabel;
			ui::Button* sectionButtons[4];
			ui::Button* photoButton = nullptr;
			ui::Button* bioButton = nullptr;
			ui::Button* banButton = nullptr;
			std::vector<std::string> medals;
			bool isAdmin = false;
			SocialList* list;
			std::string avatar, displayName;

			void Reload();
			void AskPhoto();
			void AskBio();

		public:
			// só na aba própria
			ui::Button* accountButton = nullptr;
			ui::Label* accountLabel = nullptr;

			ProfilePanel(ui::UIElement* screen, const AABB2& bounds, bool own);
			void Show(const std::string& uid);
			void Render() override;
		};

		/** Aba "Friends": pedidos, amigos e busca de jogadores. */
		class FriendsPanel : public ui::UIElement {
			enum class Mode { Friends, Results, Profile };

			ui::UIElement* screen; // weak
			Mode mode = Mode::Friends;
			bool notifications;
			int refreshTimer = 0;
			unsigned seenRevision = 0;

			ui::Field* searchField;
			ui::Button* searchButton;
			ui::Button* backButton;
			ui::Label* hintLabel;
			SocialList* list;
			ProfilePanel* profile;

			void SetMode(Mode m);
			void Reload();
			void ViewProfile(const std::string& uid);
			void ConfirmRemove(const std::string& uid, const std::string& name);

		public:
			std::function<void(const std::string& server, int protocol)> join;

			FriendsPanel(ui::UIElement* screen, const AABB2& bounds, bool notifications = false);
			void SubmitSearch();
			void Render() override;
		};
	} // namespace gui
} // namespace spades
