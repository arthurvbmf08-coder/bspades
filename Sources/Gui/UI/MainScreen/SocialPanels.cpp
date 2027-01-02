#include "SocialPanels.h"

#include <algorithm>
#include <cstdio>

#include <Client/Account.h>
#include <Client/IFont.h>
#include <Client/IRenderer.h>
#include <Client/Trophies.h>
#include <Core/Bitmap.h>
#include <Core/Strings.h>
#include <Gui/UI/Framework/UIManager.h>
#include <Gui/UI/Widgets/DrawUtils.h>
#include <Gui/UI/Widgets/MessageBox.h>
#include <Gui/UI/Widgets/TextPromptScreen.h>

namespace spades {
	namespace gui {
		using ui::Button;
		using ui::Field;
		using ui::Label;
		using ui::SetColorNP;
		using ui::UIElement;
		using ui::UIManager;
		namespace social = client::social;

		namespace {
			const Vector4 gold = MakeVector4(1.0F, 0.85F, 0.35F, 1.0F);
			const Vector4 dim = MakeVector4(1.0F, 1.0F, 1.0F, 0.55F);
			const Vector4 green = MakeVector4(0.5F, 1.0F, 0.5F, 1.0F);
			const Vector4 red = MakeVector4(1.0F, 0.3F, 0.3F, 1.0F);

			std::string Ago(long long at) {
				if (at <= 0)
					return "never";
				const long long s = std::max(0LL, (social::ServerNow() - at) / 1000);
				if (s < 90)
					return "just now";
				if (s < 3600)
					return std::to_string(s / 60) + " min ago";
				if (s < 86400)
					return std::to_string(s / 3600) + " h ago";
				return std::to_string(s / 86400) + " days ago";
			}

			std::string DisplayName(const social::Profile& p) {
				return p.tag.empty() ? p.name : p.name + " #" + p.tag;
			}

			Handle<Label> MakeLabel(UIManager& manager, const AABB2& bounds, float align = 0.0F) {
				Handle<Label> label = Handle<Label>::New(&manager);
				label->alignment = MakeVector2(align, 0.5F);
				label->SetBounds(bounds);
				return label;
			}

			Handle<Button> MakeButton(UIManager& manager, const std::string& caption,
			                          const AABB2& bounds) {
				Handle<Button> button = Handle<Button>::New(&manager);
				button->caption = caption;
				button->SetBounds(bounds);
				return button;
			}

			// -- linha da lista --

			class RowElement : public UIElement {
				SocialList* owner; // weak
				SocialRow row;
				float buttonsWidth = 0.0F;

			public:
				RowElement(SocialList* owner, const SocialRow& row)
				    : UIElement(&owner->GetManager()), owner(owner), row(row) {
					for (const auto& a : row.actions)
						buttonsWidth += a.width + 4.0F;
				}

				// os botões são criados quando a linha ganha largura
				void OnResized() override {
					UIElement::OnResized();
					if (!GetChildren().empty() || size.x <= 0.0F)
						return;
					float x = size.x - buttonsWidth;
					for (const auto& a : row.actions) {
						Handle<ui::SimpleButton> button =
						  Handle<ui::SimpleButton>::New(&GetManager());
						button->caption = a.caption;
						button->textColor = a.color;
						button->enable = a.enabled;
						button->SetBounds(AABB2(x, 2.0F, a.width, size.y - 4.0F));
						SocialList* list = owner;
						const auto run = a.run;
						button->activated = [list, run](UIElement&) { list->Defer(run); };
						AddChild(button.GetPointerOrNull());
						x += a.width + 4.0F;
					}
				}

				void Render() override {
					client::IRenderer& r = GetManager().GetRenderer();
					const Vector2 pos = GetScreenPosition();
					client::IFont* font = GetFont();
					float left = 8.0F;
					if (row.hasAvatar) {
						owner->DrawAvatar(row.avatar, row.text,
						                  AABB2(pos.x + 4.0F, pos.y + 2.0F, size.y - 4.0F, size.y - 4.0F));
						left = size.y + 8.0F;
					}
					if (font) {
						const float h = font->Measure("Ag").y;
						const float y = pos.y + (size.y - h) * 0.5F;
						font->Draw(row.text, MakeVector2(pos.x + left, y), 1.0F, row.color);
						if (row.admin) {
							Handle<client::IImage> img = r.RegisterImage("Gfx/BSpades/crown.png");
							const float x = pos.x + left + font->Measure(row.text).x + 6.0F;
							r.SetColorAlphaPremultiplied(MakeVector4(1, 1, 1, 1));
							r.DrawImage(img.GetPointerOrNull(), AABB2(x, y, 16.0F, 16.0F));
						}
						if (!row.value.empty()) {
							const float w = font->Measure(row.value).x;
							font->Draw(row.value,
							           MakeVector2(pos.x + size.x - buttonsWidth - w - 8.0F, y), 1.0F,
							           row.color);
						}
					}
					UIElement::Render();
				}
			};

			class RowModel : public ui::ListViewModel {
				SocialList* owner; // weak
				std::vector<SocialRow> rows;

			public:
				RowModel(SocialList* owner, const std::vector<SocialRow>& rows)
				    : owner(owner), rows(rows) {}
				int GetNumRows() override { return static_cast<int>(rows.size()); }
				Handle<UIElement> CreateElement(int row) override {
					return Handle<RowElement>::New(owner, rows[row]).Cast<UIElement>();
				}
			};

			std::vector<unsigned char> DecodeBase64(const std::string& in) {
				std::vector<unsigned char> out;
				uint32_t buffer = 0;
				int bits = 0;
				for (char c : in) {
					const int v = c >= 'A' && c <= 'Z'   ? c - 'A'
					              : c >= 'a' && c <= 'z' ? c - 'a' + 26
					              : c >= '0' && c <= '9' ? c - '0' + 52
					              : c == '+'             ? 62
					              : c == '/'             ? 63
					                                     : -1;
					if (v < 0)
						continue;
					buffer = (buffer << 6) | static_cast<uint32_t>(v);
					bits += 6;
					if (bits >= 8) {
						bits -= 8;
						out.push_back(static_cast<unsigned char>(buffer >> bits));
					}
				}
				return out;
			}
		} // namespace

		bool SocialRow::SameAs(const SocialRow& o) const {
			if (key != o.key || text != o.text || value != o.value || avatar != o.avatar ||
			    actions.size() != o.actions.size())
				return false;
			for (size_t i = 0; i < actions.size(); i++)
				if (actions[i].caption != o.actions[i].caption ||
				    actions[i].enabled != o.actions[i].enabled)
					return false;
			return true;
		}

		// -- SocialList --

		SocialList::SocialList(UIManager* manager, const AABB2& bounds) : UIElement(manager) {
			SetBounds(bounds);
			Handle<ui::ListView> view = Handle<ui::ListView>::New(manager);
			list = view.GetPointerOrNull();
			list->rowHeight = 28.0F;
			list->SetBounds(AABB2(0.0F, 0.0F, bounds.GetWidth(), bounds.GetHeight()));
			AddChild(list);
		}

		void SocialList::SetRows(std::vector<SocialRow> newRows) {
			if (list->GetModel() && newRows.size() == rows.size() &&
			    std::equal(newRows.begin(), newRows.end(), rows.begin(),
			               [](const SocialRow& a, const SocialRow& b) { return a.SameAs(b); }))
				return;
			const int top = list->GetModel() ? list->GetTopRowIndex() : 0;
			rows = std::move(newRows);
			Handle<RowModel> model = Handle<RowModel>::New(this, rows);
			list->SetModel(model.GetPointerOrNull());
			list->ScrollToRow(top);
		}

		void SocialList::RunPending() {
			if (!pending)
				return;
			const auto action = std::move(pending);
			pending = nullptr;
			action();
		}

		void SocialList::DrawAvatar(const std::string& avatar, const std::string& name,
		                            const AABB2& box) {
			client::IRenderer& r = GetManager().GetRenderer();
			const int n = social::avatarSize;
			if (!avatar.empty()) {
				Handle<client::IImage>& image = images[avatar];
				if (!image) {
					const std::vector<unsigned char> rgb = DecodeBase64(avatar);
					if (rgb.size() == static_cast<size_t>(n * n * 3)) {
						const Handle<Bitmap> bitmap = Handle<Bitmap>::New(n, n);
						for (int i = 0; i < n * n; i++)
							bitmap->GetPixels()[i] = 0xff000000U | rgb[i * 3] |
							                         (rgb[i * 3 + 1] << 8) |
							                         (static_cast<uint32_t>(rgb[i * 3 + 2]) << 16);
						image = r.CreateImage(*bitmap);
					}
				}
				if (image) {
					SetColorNP(r, MakeVector4(1, 1, 1, 1));
					r.DrawImage(image, box);
					return;
				}
			}
			SetColorNP(r, MakeVector4(0.25F, 0.35F, 0.5F, 1.0F));
			r.DrawImage(nullptr, box);
			client::IFont* font = GetFont();
			if (font && !name.empty()) {
				// primeira letra inteira, mesmo acentuada
				size_t length = 1;
				while (length < name.size() && (name[length] & 0xC0) == 0x80)
					length++;
				const std::string initial = name.substr(0, length);
				const Vector2 sz = font->Measure(initial);
				font->Draw(initial, box.min + (box.max - box.min - sz) * 0.5F, 1.0F,
				           MakeVector4(1, 1, 1, 1));
			}
		}

		// -- ProfilePanel --

		ProfilePanel::ProfilePanel(UIElement* screen, const AABB2& bounds, bool own)
		    : UIElement(&screen->GetManager()), screen(screen), own(own) {
			SetBounds(bounds);
			UIManager& manager = GetManager();
			const float width = bounds.GetWidth();
			const float textLeft = 80.0F;
			const float buttonsLeft = own ? width - 160.0F : width;

			{
				Handle<Label> l = MakeLabel(manager, AABB2(textLeft, 0.0F, buttonsLeft - textLeft, 24.0F));
				nameLabel = l.GetPointerOrNull();
				AddChild(nameLabel);
			}
			{
				Handle<Label> l = MakeLabel(manager, AABB2(textLeft, 40.0F, buttonsLeft - textLeft, 24.0F));
				bioLabel = l.GetPointerOrNull();
				AddChild(bioLabel);
			}
			{
				Handle<Label> l = MakeLabel(manager, AABB2(textLeft, 58.0F, buttonsLeft - textLeft, 24.0F));
				statusLabel = l.GetPointerOrNull();
				AddChild(statusLabel);
			}
			if (!own) {
				Handle<Button> ban =
				  MakeButton(manager, "", AABB2(width - 150.0F, 52.0F, 150.0F, 24.0F));
				banButton = ban.GetPointerOrNull();
				banButton->visible = false;
				banButton->activated = [this](UIElement&) {
					social::SetBanned(viewedUid, !social::Snapshot().viewedBanned);
				};
				AddChild(banButton);
			}
			if (own) {
				Handle<Button> photo = MakeButton(manager, _Tr("MainScreen", "Change photo"),
				                                  AABB2(width - 150.0F, 0.0F, 150.0F, 24.0F));
				photoButton = photo.GetPointerOrNull();
				photoButton->activated = [this](UIElement&) { AskPhoto(); };
				AddChild(photoButton);

				Handle<Button> bio = MakeButton(manager, _Tr("MainScreen", "Edit bio"),
				                                AABB2(width - 150.0F, 26.0F, 150.0F, 24.0F));
				bioButton = bio.GetPointerOrNull();
				bioButton->activated = [this](UIElement&) { AskBio(); };
				AddChild(bioButton);

				Handle<Button> account = MakeButton(manager, "",
				                                    AABB2(width - 150.0F, 52.0F, 150.0F, 24.0F));
				accountButton = account.GetPointerOrNull();
				AddChild(accountButton);

				// o e-mail fica ao lado dos botões das seções
				Handle<Label> email =
				  MakeLabel(manager, AABB2(width - 300.0F, 80.0F, 300.0F, 24.0F), 1.0F);
				accountLabel = email.GetPointerOrNull();
				AddChild(accountLabel);
			}

			const char* const names[4] = {"Overview", "Kills", "Deaths", "Trophies"};
			for (int i = 0; i < 4; i++) {
				Handle<Button> b = MakeButton(manager, _Tr("MainScreen", names[i]),
				                              AABB2(104.0F * i, 80.0F, 100.0F, 24.0F));
				sectionButtons[i] = b.GetPointerOrNull();
				sectionButtons[i]->toggle = true;
				sectionButtons[i]->toggled = i == 0;
				sectionButtons[i]->activated = [this, i](UIElement&) {
					section = i;
					for (int j = 0; j < 4; j++)
						sectionButtons[j]->toggled = j == i;
					Reload();
				};
				AddChild(sectionButtons[i]);
			}

			Handle<SocialList> l = Handle<SocialList>::New(
			  &manager, AABB2(0.0F, 108.0F, width, std::max(56.0F, bounds.GetHeight() - 108.0F)));
			list = l.GetPointerOrNull();
			AddChild(list);
		}

		void ProfilePanel::Show(const std::string& uid) {
			viewedUid = uid;
			social::View(uid);
			Reload();
		}

		void ProfilePanel::AskPhoto() {
			TextPromptScreen::Options options;
			options.title = _Tr("MainScreen", "Full path of a PNG, JPG or TGA image");
			options.confirmCaption = _Tr("MainScreen", "Use");
			options.placeholder = "C:\\Users\\...\\photo.png";
			options.validate = [](const std::string& text) -> std::string {
				// "Copiar como caminho" do Windows põe aspas
				std::string path = text;
				path.erase(std::remove(path.begin(), path.end(), '"'), path.end());
				try {
					social::SetAvatar(path);
				} catch (const std::exception&) {
					return _Tr("MainScreen", "Could not open this image.");
				}
				return "";
			};
			Handle<TextPromptScreen> prompt =
			  Handle<TextPromptScreen>::New(screen, std::move(options));
			prompt->Run();
		}

		void ProfilePanel::AskBio() {
			TextPromptScreen::Options options;
			options.title = _Tr("MainScreen", "Your bio (up to 120 characters)");
			options.initialText = social::Snapshot().me.bio;
			options.validate = [](const std::string& text) -> std::string {
				size_t length = 0;
				for (char c : text)
					length += (c & 0xC0) != 0x80;
				if (length > social::maxBioLength)
					return _Tr("MainScreen", "That is too long.");
				social::SetBio(text);
				return "";
			};
			Handle<TextPromptScreen> prompt =
			  Handle<TextPromptScreen>::New(screen, std::move(options));
			prompt->Run();
		}

		void ProfilePanel::Reload() {
			const social::State state = social::Snapshot();
			const bool logged = !state.uid.empty();

			social::Profile p;
			bool loading = false;
			if (own) {
				p = state.me;
				p.stats = client::PlayerStats::Load().now; // o local está sempre mais novo
				nameLabel->text = !logged ? _Tr("MainScreen", "My Stats")
				                  : p.tag.empty() ? _Tr("MainScreen", "Loading profile...")
				                                  : DisplayName(p);
				bioLabel->text = !logged
				  ? _Tr("MainScreen", "Log in to get a photo, a #tag and friends.")
				  : p.bio.empty() ? _Tr("MainScreen", "No bio yet.") : p.bio;
				statusLabel->text = "";
				photoButton->visible = bioButton->visible = logged;
				photoButton->enable = bioButton->enable = !p.tag.empty();
				// sem conta, o convite para entrar tem a frase inteira
				accountButton->SetBounds(logged ? AABB2(size.x - 150.0F, 52.0F, 150.0F, 24.0F)
				                                : AABB2(80.0F, 50.0F, 400.0F, 26.0F));
			} else {
				p = state.viewed;
				loading = p.uid != viewedUid;
				if (loading)
					p = social::Profile();
				nameLabel->text = loading ? _Tr("MainScreen", "Loading profile...") : DisplayName(p);
				bioLabel->text = loading ? "" : p.bio.empty() ? "No bio yet." : p.bio;
				statusLabel->text = loading ? ""
				  : state.viewedOnline ? "Online" : "Last online: " + Ago(p.lastSeen);
			}
			if (own && state.banned)
				statusLabel->text = "Conta banida da plataforma BSpades";
			if (!own) {
				banButton->visible = state.admin && !loading && viewedUid != state.uid;
				if (state.admin)
					for (const social::Profile& f : state.flagged)
						if (f.uid == viewedUid)
							statusLabel->text = "SUSPEITO: arquivo de estatísticas alterado";
				banButton->caption = state.viewedBanned ? "Desbanir" : "Banir da plataforma";
			}
			isAdmin = own ? logged && state.admin : !loading && p.admin;
			medals = client::MasterMedals(p.stats);
			avatar = p.avatar;
			displayName = p.name;

			const client::Counters& c = p.stats;
			std::vector<SocialRow> rows;
			const auto add = [&rows](const std::string& text, const std::string& value,
			                         const Vector4& color) {
				SocialRow row;
				row.key = text;
				row.text = text;
				row.value = value;
				row.color = color;
				rows.push_back(row);
			};
			const auto stat = [&](const char* text, const std::string& key) {
				add(_Tr("MainScreen", text), std::to_string(client::Counter(c, key)),
				    MakeVector4(1, 1, 1, 1));
			};

			if (loading) {
				// nada a mostrar ainda
			} else if (section == 0) {
				const Vector4 white = MakeVector4(1, 1, 1, 1);
				stat("Kills", "kills");
				stat("Deaths", "deaths");
				char buffer[32];
				const uint64_t deaths = client::Counter(c, "deaths");
				std::snprintf(buffer, sizeof(buffer), "%.2f",
				              double(client::Counter(c, "kills")) / std::max<uint64_t>(1, deaths));
				add("K/D Ratio", buffer, white);
				std::snprintf(buffer, sizeof(buffer), "%.1f", client::Counter(c, "seconds") / 3600.0);
				add("Hours Played", buffer, white);
				stat("Wins", "wins");
				stat("Losses", "losses");
				stat("Intels captured", "intels");
				stat("Blocks placed", "placed");
				stat("Blocks destroyed", "destroyed");
				stat("Best kill streak", "max_streak");
				std::string server = "-";
				uint64_t most = 0;
				for (const auto& e : c)
					if (e.first.compare(0, 4, "srv:") == 0 && e.second > most) {
						most = e.second;
						server = client::DecodeKey(e.first.substr(4));
					}
				add("Most played server", server, white);
				if (own && logged)
					add("Last online", "now", white);
				else if (!own)
					add("Last online", state.viewedOnline ? "now" : Ago(p.lastSeen), white);
			} else if (section == 1 || section == 2) {
				const std::string k = section == 1 ? "k_" : "d_";
				stat(section == 1 ? "All kills" : "All deaths", section == 1 ? "kills" : "deaths");
				stat("Players", k + "player");
				stat("Bots", k + "bot");
				stat("Zombies", k + "zombie");
				stat("Grenade", k + "grenade");
				stat("Spade", k + "spade");
				stat("Rifle", k + "rifle");
				stat("Shotgun", k + "shotgun");
				stat("SMG", k + "smg");
				if (section == 2)
					stat("Falls", "d_fall");
			} else {
				for (const client::Trophy& t : client::trophies) {
					const int level = client::TrophyLevel(t, c);
					for (int i = 0; i < 5; i++) {
						const std::string goal = Replace(t.goal, "{n}", std::to_string(t.levels[i]));
						const std::string name = std::string(t.name) + " " + client::trophyRoman[i] +
						                         " (" + client::trophyLevelNames[i] + ") - " + goal;
						const bool done = i < level;
						add(name,
						    done ? std::string("Unlocked")
						         : std::to_string(client::Counter(c, t.counter)) + " / " +
						             std::to_string(t.levels[i]),
						    done ? gold : dim);
					}
				}
			}
			list->SetRows(std::move(rows));
		}

		void ProfilePanel::Render() {
			// relê quando a rede responde e, de tempos em tempos, o arquivo local
			const unsigned revision = social::Revision();
			if (--refreshTimer <= 0 || revision != seenRevision) {
				refreshTimer = 60;
				seenRevision = revision;
				Reload();
			}
			list->RunPending();
			const Vector2 pos = GetScreenPosition();
			list->DrawAvatar(avatar, displayName,
			                 AABB2(pos.x, pos.y + 2.0F, 72.0F, 72.0F));
			client::IRenderer& r = GetManager().GetRenderer();
			if (isAdmin && GetFont()) {
				Handle<client::IImage> img = r.RegisterImage("Gfx/BSpades/crown.png");
				const float x = pos.x + 86.0F + GetFont()->Measure(nameLabel->text).x;
				r.SetColorAlphaPremultiplied(MakeVector4(1, 1, 1, 1));
				r.DrawImage(img.GetPointerOrNull(), AABB2(x, pos.y + 2.0F, 18.0F, 18.0F));
			}
			float mx = pos.x + 80.0F;
			for (const std::string& path : medals) {
				Handle<client::IImage> img = r.RegisterImage(path.c_str());
				r.SetColorAlphaPremultiplied(MakeVector4(1, 1, 1, 1));
				r.DrawImage(img.GetPointerOrNull(), AABB2(mx, pos.y + 22.0F, 18.0F, 18.0F));
				mx += 22.0F;
			}
			UIElement::Render();
		}

		// -- FriendsPanel --

		FriendsPanel::FriendsPanel(UIElement* screen, const AABB2& bounds, bool notifications)
		    : UIElement(&screen->GetManager()), screen(screen), notifications(notifications) {
			SetBounds(bounds);
			UIManager& manager = GetManager();
			const float width = bounds.GetWidth();

			{
				Handle<Field> field = Handle<Field>::New(&manager);
				searchField = field.GetPointerOrNull();
				searchField->SetBounds(AABB2(0.0F, 0.0F, width - 260.0F, 28.0F));
				searchField->placeholder = _Tr("MainScreen", "Search Players: name or #tag");
				searchField->maxLength = 32;
				AddChild(searchField);
			}
			{
				Handle<Button> b = MakeButton(manager, _Tr("MainScreen", "Search Players"),
				                              AABB2(width - 256.0F, 0.0F, 150.0F, 28.0F));
				searchButton = b.GetPointerOrNull();
				searchButton->activated = [this](UIElement&) { SubmitSearch(); };
				AddChild(searchButton);
			}
			{
				Handle<Button> b = MakeButton(manager, _Tr("MainScreen", "Back"),
				                              AABB2(width - 100.0F, 0.0F, 100.0F, 28.0F));
				backButton = b.GetPointerOrNull();
				backButton->activated = [this](UIElement&) { SetMode(Mode::Friends); };
				AddChild(backButton);
			}
			{
				Handle<Label> l = MakeLabel(manager, AABB2(0.0F, 30.0F, width, 24.0F));
				hintLabel = l.GetPointerOrNull();
				AddChild(hintLabel);
			}
			const float listHeight = std::max(56.0F, bounds.GetHeight() - 56.0F);
			{
				Handle<SocialList> l =
				  Handle<SocialList>::New(&manager, AABB2(0.0F, 56.0F, width, listHeight));
				list = l.GetPointerOrNull();
				AddChild(list);
			}
			{
				Handle<ProfilePanel> p = Handle<ProfilePanel>::New(
				  screen, AABB2(0.0F, 34.0F, width, bounds.GetHeight() - 34.0F), false);
				profile = p.GetPointerOrNull();
				AddChild(profile);
			}
			SetMode(Mode::Friends);
		}

		void FriendsPanel::SetMode(Mode m) {
			mode = m;
			list->visible = mode != Mode::Profile;
			hintLabel->visible = mode != Mode::Profile;
			profile->visible = mode == Mode::Profile;
			backButton->enable = mode != Mode::Friends;
			Reload();
		}

		void FriendsPanel::SubmitSearch() {
			if (searchField->GetText().empty() || social::Snapshot().uid.empty())
				return;
			social::Search(searchField->GetText());
			SetMode(Mode::Results);
		}

		void FriendsPanel::ViewProfile(const std::string& uid) {
			profile->Show(uid);
			SetMode(Mode::Profile);
		}

		void FriendsPanel::ConfirmRemove(const std::string& uid, const std::string& name) {
			Handle<ConfirmScreen> confirm = Handle<ConfirmScreen>::New(
			  screen, _Tr("MainScreen", "Remove {0} from your friends?", name), 160.0F, true);
			confirm->closed = [uid](UIElement& s) {
				ConfirmScreen* c = dynamic_cast<ConfirmScreen*>(&s);
				if (c && c->GetResult())
					social::RemoveFriend(uid);
			};
			confirm->Run();
		}

		void FriendsPanel::Reload() {
			const social::State state = social::Snapshot();
			const bool logged = !state.uid.empty();
			searchField->enable = searchButton->enable = logged;
			searchField->visible = searchButton->visible = !notifications;

			std::vector<SocialRow> rows;
			const auto person = [](const social::Profile& p) {
				SocialRow row;
				row.key = p.uid;
				row.text = DisplayName(p);
				row.avatar = p.avatar;
				row.admin = p.admin;
				row.hasAvatar = true;
				return row;
			};
			const auto action = [](SocialRow& row, const std::string& caption, float width,
			                       std::function<void()> run) -> SocialRow::Action& {
				SocialRow::Action a;
				a.caption = caption;
				a.width = width;
				a.run = std::move(run);
				row.actions.push_back(a);
				return row.actions.back();
			};

			if (!logged) {
				hintLabel->text =
				  _Tr("MainScreen", "Log in or register in the Profile tab to have friends.");
			} else if (mode == Mode::Results) {
				hintLabel->text = state.searching ? "Searching..."
				                  : !state.error.empty() ? "Search failed: " + state.error
				                  : state.results.empty() ? "No player found." : "Search results";
				for (const social::Profile& p : state.results) {
					SocialRow row = person(p);
					const std::string uid = p.uid;
					const bool isFriend = state.IsFriend(uid);
					const bool sent = state.sent.count(uid) != 0;
					action(row, isFriend ? "Friends" : sent ? "Requested" : "+ Add", 100.0F,
					       [uid] { social::AddFriend(uid); })
					  .enabled = !isFriend && !sent;
					action(row, "View Profile", 110.0F, [this, uid] { ViewProfile(uid); });
					rows.push_back(row);
				}
			} else if (notifications) {
				for (const social::Profile& p : state.requests) {
					SocialRow row = person(p);
					row.key = "request:" + p.uid;
					row.value = "quer ser seu amigo";
					row.color = gold;
					const std::string uid = p.uid;
					action(row, "Aceitar", 80.0F, [uid] { social::AddFriend(uid); }).color = green;
					action(row, "Recusar", 80.0F, [uid] { social::DeclineRequest(uid); });
					action(row, "Ver perfil", 110.0F, [this, uid] { ViewProfile(uid); });
					rows.push_back(row);
				}
				if (state.admin)
					for (const social::Profile& p : state.flagged) {
						SocialRow row = person(p);
						row.key = "flag:" + p.uid;
						row.value = "SUSPEITO: arquivo alterado";
						row.color = red;
						const std::string uid = p.uid;
						action(row, "Ver perfil", 110.0F, [this, uid] { ViewProfile(uid); });
						action(row, "Dispensar", 90.0F, [uid] { social::DismissFlag(uid); });
						rows.push_back(row);
					}
				hintLabel->text = rows.empty() ? "Nenhuma notificação." : "Notificações";
			} else {
				hintLabel->text = state.friends.empty() && state.requests.empty()
				  ? "No friends yet. Search players, or right-click the scoreboard in a server."
				  : std::to_string(state.friends.size()) + " friends";
				for (const social::Profile& p : state.requests) {
					SocialRow row = person(p);
					row.key = "request:" + p.uid;
					row.value = "wants to be your friend";
					row.color = gold;
					const std::string uid = p.uid;
					action(row, "Accept", 80.0F, [uid] { social::AddFriend(uid); }).color = green;
					action(row, "Decline", 80.0F, [uid] { social::DeclineRequest(uid); });
					action(row, "View Profile", 110.0F, [this, uid] { ViewProfile(uid); });
					rows.push_back(row);
				}
				for (const social::Friend& f : state.friends) {
					SocialRow row = person(f.profile);
					const std::string uid = f.profile.uid, name = DisplayName(f.profile);
					const std::string server = f.server;
					const int protocol = f.protocol;
					row.value = !f.online ? "offline, " + Ago(f.profile.lastSeen)
					            : f.server.empty() ? "online"
					                               : "on " + f.serverName.substr(0, 28);
					row.color = f.online ? MakeVector4(1, 1, 1, 1) : dim;
					action(row, "Join", 56.0F, [this, server, protocol] {
						if (join)
							join(server, protocol);
					}).enabled = f.online && !f.server.empty();
					action(row, "View Profile", 110.0F, [this, uid] { ViewProfile(uid); });
					action(row, "Remove Friend", 120.0F,
					       [this, uid, name] { ConfirmRemove(uid, name); })
					  .color = red;
					rows.push_back(row);
				}
			}
			list->SetRows(std::move(rows));
		}

		void FriendsPanel::Render() {
			const unsigned revision = social::Revision();
			if (--refreshTimer <= 0 || revision != seenRevision) {
				refreshTimer = 120;
				seenRevision = revision;
				Reload();
			}
			list->RunPending();
			UIElement::Render();
		}
	} // namespace gui
} // namespace spades
