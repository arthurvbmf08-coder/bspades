/*
 Copyright (c) 2026 Fran6nd, ZeroSpades developers.

 This file is part of BSpades, a fork of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.

 */

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "MainMenu.h"
#include "MainScreenUI.h"
#include <Client/Account.h>
#include <Client/Fonts.h>
#include <Client/IImage.h>
#include <Client/PlayerStats.h>
#include <Client/IRenderer.h>
#include <Core/Settings.h>
#include <Core/ShellApi.h>
#include <Core/Strings.h>
#include <Gui/MainScreenHelper.h>
#include <Gui/ServerLists.h>
#include <Gui/UpdateChecker.h>
#include <Gui/UI/Components/UpdateNotice.h>
#include <Gui/UI/Framework/UIManager.h>
#include <Gui/UI/Settings/PreferenceView.h>
#include <Gui/UI/Widgets/DrawUtils.h>
#include <Gui/UI/Widgets/Label.h>
#include <Gui/UI/Widgets/MessageBox.h>
#include <Gui/UI/Widgets/TextPromptScreen.h>

DEFINE_SPADES_SETTING(cg_protocolVersion, "3");
DEFINE_SPADES_SETTING(cg_lastQuickConnectHost, "127.0.0.1");
DEFINE_SPADES_SETTING(cg_serverlistSort, "16385");

namespace spades {
	namespace gui {
		using ui::Button;
		using ui::Field;
		using ui::IconButton;
		using ui::Label;
		using ui::ListView;
		using ui::ListViewModel;
		using ui::SetColorNP;
		using ui::SimpleTabStrip;
		using ui::UIElement;
		using ui::UIManager;

		namespace {
			bool StringContainsCaseInsensitive(std::string text, std::string pattern) {
				for (char& c : text)
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				for (char& c : pattern)
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				return text.find(pattern) != std::string::npos;
			}
		} // namespace

		// -- RefreshButton --

		void RefreshButton::Render() {
			SimpleButton::Render();

			client::IRenderer& r = GetManager().GetRenderer();
			Vector2 pos = GetScreenPosition();
			Vector2 sz = size;
			Handle<client::IImage> img = r.RegisterImage("Gfx/UI/Refresh.png");
			r.DrawImage(img, pos + (sz - MakeVector2(16.0F, 16.0F)) * 0.5F);
		}

		// -- StatsPanel --

		StatsPanel::StatsPanel(UIManager* manager, float left, float top, float width)
		    : UIElement(manager) {
			const std::string names[4] = {
			  _Tr("MainScreen", "Kills"), _Tr("MainScreen", "Deaths"),
			  _Tr("MainScreen", "K/D Ratio"), _Tr("MainScreen", "Hours Played")};

			for (int i = 0; i < 4; i++) {
				const AABB2 row(left + 20.0F, top + 36.0F * i, width - 40.0F, 30.0F);

				Handle<Label> name = Handle<Label>::New(manager);
				name->text = names[i];
				name->alignment = MakeVector2(0.0F, 0.5F);
				name->SetBounds(row);
				AddChild(name.GetPointerOrNull());

				Handle<Label> value = Handle<Label>::New(manager);
				values[i] = value.GetPointerOrNull();
				values[i]->alignment = MakeVector2(1.0F, 0.5F);
				values[i]->SetBounds(row);
				AddChild(values[i]);
			}

			Handle<Button> button = Handle<Button>::New(manager);
			accountButton = button.GetPointerOrNull();
			accountButton->SetBounds(AABB2(left + 20.0F, top + 160.0F, width - 40.0F, 30.0F));
			AddChild(accountButton);

			Handle<Label> email = Handle<Label>::New(manager);
			accountLabel = email.GetPointerOrNull();
			accountLabel->alignment = MakeVector2(0.5F, 0.5F);
			accountLabel->SetBounds(AABB2(left + 20.0F, top + 194.0F, width - 40.0F, 24.0F));
			AddChild(accountLabel);
			Reload();
		}

		void StatsPanel::Reload() {
			const client::StatsData stats = client::PlayerStats::Load();
			char kd[32], hours[32];
			std::snprintf(kd, sizeof(kd), "%.2f", stats.KD());
			std::snprintf(hours, sizeof(hours), "%.1f", stats.Hours());
			values[0]->text = std::to_string(stats.kills);
			values[1]->text = std::to_string(stats.deaths);
			values[2]->text = kd;
			values[3]->text = hours;
		}

		void StatsPanel::Render() {
			// relê de tempos em tempos: a partida pode ter acabado de salvar
			if (++reloadTimer >= 60) {
				reloadTimer = 0;
				Reload();
			}
			UIElement::Render();
		}

		// -- MainScreenMainMenu --

		void MainScreenMainMenu::ShowMessage(const std::string& message) {
			Handle<AlertScreen> al = Handle<AlertScreen>::New(this, message, 200.0F, true);
			al->Run();
		}

		void MainScreenMainMenu::OnAccountPressed() {
			namespace account = client::account;
			if (!account::IsConfigured()) {
				ShowMessage(_Tr("MainScreen", "Accounts are not set up in this build."));
				return;
			}
			if (account::IsBusy())
				return;
			if (!account::Email().empty()) {
				silentTask = false;
				account::Logout();
				return;
			}

			TextPromptScreen::Options options;
			options.title = _Tr("MainScreen", "Your e-mail");
			options.confirmCaption = _Tr("MainScreen", "Next");
			options.validate = [](const std::string& text) -> std::string {
				const size_t at = text.find('@');
				if (at == std::string::npos || at == 0 || text.find('.', at) == std::string::npos ||
				    text.find(' ') != std::string::npos)
					return _Tr("MainScreen", "Enter a valid e-mail.");
				return "";
			};
			Handle<TextPromptScreen> prompt =
			  Handle<TextPromptScreen>::New(this, std::move(options));
			prompt->closed = [this](UIElement& s) {
				TextPromptScreen* p = dynamic_cast<TextPromptScreen*>(&s);
				if (p && p->GetResult()) {
					loginEmail = p->GetText();
					AskPassword();
				}
			};
			prompt->Run();
		}

		void MainScreenMainMenu::AskPassword() {
			TextPromptScreen::Options options;
			options.title = _Tr("MainScreen", "Password (new account: at least 6 characters)");
			options.confirmCaption = _Tr("MainScreen", "Log in / Register");
			options.masked = true;
			options.validate = [](const std::string& text) -> std::string {
				if (text.size() < 6)
					return _Tr("MainScreen", "At least 6 characters.");
				return "";
			};
			Handle<TextPromptScreen> prompt =
			  Handle<TextPromptScreen>::New(this, std::move(options));
			prompt->closed = [this](UIElement& s) {
				TextPromptScreen* p = dynamic_cast<TextPromptScreen*>(&s);
				if (p && p->GetResult()) {
					silentTask = false;
					client::account::LoginOrRegister(loginEmail, p->GetText());
				}
			};
			prompt->Run();
		}

		void MainScreenMainMenu::UpdateAccount() {
			namespace account = client::account;
			account::Result result;
			if (IsEnabled() && account::Poll(result) && !silentTask) {
				switch (result.status) {
					case account::Status::LoggedIn:
						ShowMessage(_Tr("MainScreen", "Logged in as {0}", result.message));
						break;
					case account::Status::Registered:
						ShowMessage(_Tr("MainScreen", "New account created for {0}", result.message));
						break;
					case account::Status::WrongPassword: {
						Handle<ConfirmScreen> confirm = Handle<ConfirmScreen>::New(
						  this, _Tr("MainScreen", "Wrong password. Send a reset e-mail?"), 160.0F,
						  true);
						confirm->closed = [this](UIElement& s) {
							ConfirmScreen* c = dynamic_cast<ConfirmScreen*>(&s);
							if (c && c->GetResult()) {
								silentTask = false;
								client::account::SendPasswordReset(loginEmail);
							}
						};
						confirm->Run();
					} break;
					case account::Status::ResetSent:
						ShowMessage(_Tr("MainScreen", "Check your e-mail to reset the password."));
						break;
					case account::Status::Error:
						ShowMessage(_Tr("MainScreen", "Account error: {0}", result.message));
						break;
					default: break;
				}
			}

			const std::string email = account::Email();
			const bool busy = account::IsBusy();
			statsPanel->accountButton->enable = !busy;
			statsPanel->accountButton->caption =
			  busy ? "..."
			       : email.empty()
			           ? _Tr("MainScreen", "log in or register and never lose your data!")
			           : _Tr("MainScreen", "log out");
			statsPanel->accountLabel->text = email;

			// envia o que ainda não está na nuvem, no máximo a cada 30 s
			const auto now = std::chrono::steady_clock::now();
			if (account::IsConfigured() && !email.empty() && !busy && IsEnabled() &&
			    now - lastSync >= std::chrono::seconds(30)) {
				lastSync = now;
				if (statsPanel->visible || client::PlayerStats::Load().HasUnsynced()) {
					silentTask = true;
					account::Sync();
				}
			}
		}

		MainScreenMainMenu::MainScreenMainMenu(MainScreenUI* ui)
		    : UIElement(&ui->GetUIManager()), ui(ui), helper(&ui->GetHelper()) {
			SetFont(&ui->GetFontManager().GetGuiFont());

			UIManager* manager = &GetManager();

			demoDateColWidth = 130.0F;
			demoModeColWidth = 125.0F;
			demoMapColWidth = 185.0F;
			demoSizeColWidth = 70.0F;


			float sw = manager->screenWidth;
			float sh = manager->screenHeight;

			float contentsWidth = sw - 16.0F;
			float maxContentsWidth = 750.0F;
			if (contentsWidth > maxContentsWidth)
				contentsWidth = maxContentsWidth;
			demoContentsWidth = contentsWidth;

			float contentsLeft = (sw - contentsWidth) * 0.5F;
			float footerPos = sh - 50.0F;
			float tabStripPos = 232.0F;
			float headerPos = 260.0F;
			float headerHeight = 24.0F;
			float listPos = headerPos + headerHeight;

			// adjust based on screen width
			float scaleF = std::min(sw / maxContentsWidth, 1.0F);
			float slotsOffsetX = 300.0F * scaleF;
			float mapNameOffsetX = 370.0F * scaleF;
			float gameModeOffsetX = 520.0F * scaleF;
			float protocolOffsetX = 640.0F * scaleF;
			float pingOffsetX = 680.0F * scaleF;

			// --- Tab strip (always visible) ---
			{
				Handle<TabPanel> serverPanelH = Handle<TabPanel>::New(manager);
				serverPanel = serverPanelH.GetPointerOrNull();
				serverPanel->SetBounds(AABB2(0.0F, 0.0F, sw, sh));

				Handle<TabPanel> demoPanelH = Handle<TabPanel>::New(manager);
				demoPanel = demoPanelH.GetPointerOrNull();
				demoPanel->SetBounds(AABB2(0.0F, 0.0F, sw, sh));
				demoPanel->visible = false;


				Handle<StatsPanel> statsPanelH =
				  Handle<StatsPanel>::New(manager, contentsLeft, headerPos, contentsWidth);
				statsPanel = statsPanelH.GetPointerOrNull();
				statsPanel->SetBounds(AABB2(0.0F, 0.0F, sw, sh));
				statsPanel->visible = false;
				statsPanel->accountButton->activated = [this](UIElement&) { OnAccountPressed(); };

				// --- Server panel contents ---
				{
					Handle<Button> button = Handle<Button>::New(manager);
					button->caption = _Tr("MainScreen", "Connect");
					button->hotKeyText = _Tr("Client", "[Enter]");
					button->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 160.0F, 200.0F, 160.0F, 30.0F));
					button->activated = [this](UIElement&) { Connect(); };
					serverPanel->AddChild(button.GetPointerOrNull());
				}
				{
					Handle<Field> field = Handle<Field>::New(manager);
					addressField = field.GetPointerOrNull();
					addressField->SetBounds(
					    AABB2(contentsLeft, 200.0F, contentsWidth - 280.0F, 30.0F));
					addressField->placeholder = _Tr("MainScreen", "Quick Connect");
					addressField->SetText(cg_lastQuickConnectHost);
					addressField->changed = [this](UIElement& s) { OnAddressChanged(s); };
					serverPanel->AddChild(addressField);
				}
				{
					Handle<RefreshButton> button = Handle<RefreshButton>::New(manager);
					button->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 278.0F, 200.0F, 30.0F, 30.0F));
					button->activated = [this](UIElement&) { LoadServerList(); };
					serverPanel->AddChild(button.GetPointerOrNull());
				}
				{
					Handle<ProtocolButton> button = Handle<ProtocolButton>::New(manager);
					protocol3Button = button.GetPointerOrNull();
					protocol3Button->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 245.0F, 200.0F, 40.0F, 30.0F));
					protocol3Button->caption = _Tr("MainScreen", "0.75");
					protocol3Button->activated = [this](UIElement&) { SetProtocolVersion(3); };
					protocol3Button->toggle = true;
					protocol3Button->toggled = static_cast<int>(cg_protocolVersion) == 3;
					serverPanel->AddChild(protocol3Button);
				}
				{
					Handle<ProtocolButton> button = Handle<ProtocolButton>::New(manager);
					protocol4Button = button.GetPointerOrNull();
					protocol4Button->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 205.0F, 200.0F, 40.0F, 30.0F));
					protocol4Button->caption = _Tr("MainScreen", "0.76");
					protocol4Button->activated = [this](UIElement&) { SetProtocolVersion(4); };
					protocol4Button->toggle = true;
					protocol4Button->toggled = static_cast<int>(cg_protocolVersion) == 4;
					serverPanel->AddChild(protocol4Button);
				}
				{
					Handle<ListView> list = Handle<ListView>::New(manager);
					serverList = list.GetPointerOrNull();
					serverList->SetBounds(
					    AABB2(contentsLeft, listPos, contentsWidth, footerPos - listPos - 14.0F));
					serverPanel->AddChild(serverList);
				}
				{
					Handle<ServerListHeader> header = Handle<ServerListHeader>::New(manager);
					header->SetBounds(AABB2(contentsLeft, headerPos, slotsOffsetX, headerHeight));
					header->text = _Tr("MainScreen", "Server Name");
					header->activated = [this](UIElement&) { SortServerList(2); };
					serverPanel->AddChild(header.GetPointerOrNull());
				}
				{
					Handle<ServerListHeader> header = Handle<ServerListHeader>::New(manager);
					header->SetBounds(AABB2(contentsLeft + slotsOffsetX, headerPos,
					                        mapNameOffsetX - slotsOffsetX, headerHeight));
					header->text = _Tr("MainScreen", "Slots");
					header->alignment = MakeVector2(0.5F, 0.5F);
					header->activated = [this](UIElement&) { SortServerList(1); };
					serverPanel->AddChild(header.GetPointerOrNull());
				}
				{
					Handle<ServerListHeader> header = Handle<ServerListHeader>::New(manager);
					header->SetBounds(AABB2(contentsLeft + mapNameOffsetX, headerPos,
					                        gameModeOffsetX - mapNameOffsetX, headerHeight));
					header->text = _Tr("MainScreen", "Map Name");
					header->activated = [this](UIElement&) { SortServerList(3); };
					serverPanel->AddChild(header.GetPointerOrNull());
				}
				{
					Handle<ServerListHeader> header = Handle<ServerListHeader>::New(manager);
					header->SetBounds(AABB2(contentsLeft + gameModeOffsetX, headerPos,
					                        protocolOffsetX - gameModeOffsetX, headerHeight));
					header->text = _Tr("MainScreen", "Game Mode");
					header->alignment = MakeVector2(0.5F, 0.5F);
					header->activated = [this](UIElement&) { SortServerList(4); };
					serverPanel->AddChild(header.GetPointerOrNull());
				}
				{
					Handle<ServerListHeader> header = Handle<ServerListHeader>::New(manager);
					header->SetBounds(AABB2(contentsLeft + protocolOffsetX, headerPos,
					                        pingOffsetX - protocolOffsetX, headerHeight));
					header->text = _Tr("MainScreen", "Ver.");
					header->alignment = MakeVector2(0.5F, 0.5F);
					header->activated = [this](UIElement&) { SortServerList(5); };
					serverPanel->AddChild(header.GetPointerOrNull());
				}
				{
					Handle<ServerListHeader> header = Handle<ServerListHeader>::New(manager);
					header->SetBounds(AABB2(contentsLeft + pingOffsetX, headerPos,
					                        contentsWidth - pingOffsetX, headerHeight));
					header->text = _Tr("MainScreen", "Ping");
					header->alignment = MakeVector2(0.5F, 0.5F);
					header->activated = [this](UIElement&) { SortServerList(0); };
					serverPanel->AddChild(header.GetPointerOrNull());
				}
				{
					Handle<MainScreenServerListLoadingView> view =
					    Handle<MainScreenServerListLoadingView>::New(manager);
					loadingView = view.GetPointerOrNull();
					loadingView->SetBounds(AABB2(contentsLeft, listPos, contentsWidth, 100.0F));
					loadingView->visible = false;
					serverPanel->AddChild(loadingView);
				}
				{
					Handle<MainScreenServerListErrorView> view =
					    Handle<MainScreenServerListErrorView>::New(manager);
					errorView = view.GetPointerOrNull();
					errorView->SetBounds(AABB2(contentsLeft, listPos, contentsWidth, 100.0F));
					errorView->visible = false;
					serverPanel->AddChild(errorView);
				}

				// Server filter footer elements
				{
					Handle<Label> label = Handle<Label>::New(manager);
					label->text = _Tr("MainScreen", "Filter");
					label->SetBounds(AABB2(contentsLeft, footerPos, 50.0F, 30.0F));
					label->alignment = MakeVector2(0.0F, 0.5F);
					serverPanel->AddChild(label.GetPointerOrNull());
				}
				{
					Handle<ProtocolButton> button = Handle<ProtocolButton>::New(manager);
					filterProtocol3Button = button.GetPointerOrNull();
					filterProtocol3Button->SetBounds(
					    AABB2(contentsLeft + 50.0F, footerPos, 40.0F, 30.0F));
					filterProtocol3Button->caption = _Tr("MainScreen", "0.75");
					filterProtocol3Button->activated = [this](UIElement&) {
						filterProtocol4Button->toggled = false;
						UpdateServerList();
					};
					filterProtocol3Button->toggle = true;
					serverPanel->AddChild(filterProtocol3Button);
				}
				{
					Handle<ProtocolButton> button = Handle<ProtocolButton>::New(manager);
					filterProtocol4Button = button.GetPointerOrNull();
					filterProtocol4Button->SetBounds(
					    AABB2(contentsLeft + 90.0F, footerPos, 40.0F, 30.0F));
					filterProtocol4Button->caption = _Tr("MainScreen", "0.76");
					filterProtocol4Button->activated = [this](UIElement&) {
						filterProtocol3Button->toggled = false;
						UpdateServerList();
					};
					filterProtocol4Button->toggle = true;
					serverPanel->AddChild(filterProtocol4Button);
				}

				{
					Handle<ProtocolButton> button = Handle<ProtocolButton>::New(manager);
					filterFullButton = button.GetPointerOrNull();
					filterFullButton->SetBounds(
					    AABB2(contentsLeft + 135.0F, footerPos, 70.0F, 30.0F));
					filterFullButton->caption = _Tr("MainScreen", "Not Full");
					filterFullButton->activated = [this](UIElement&) { UpdateServerList(); };
					filterFullButton->toggle = true;
					serverPanel->AddChild(filterFullButton);
				}

				{
					Handle<Field> field = Handle<Field>::New(manager);
					filterField = field.GetPointerOrNull();
					filterField->SetBounds(AABB2(contentsLeft + 210.0F, footerPos, 100.0F, 30.0F));
					filterField->placeholder = _Tr("MainScreen", "Filter");
					filterField->changed = [this](UIElement&) { UpdateServerList(); };
					serverPanel->AddChild(filterField);
				}

				// --- Demo panel contents ---
				{
					// Selected demo name display (mirrors the server address field)
					Handle<Field> field = Handle<Field>::New(manager);
					demoNameField = field.GetPointerOrNull();
					demoNameField->SetBounds(
					    AABB2(contentsLeft, 200.0F, contentsWidth - 320.0F, 30.0F));
					demoNameField->placeholder = _Tr("MainScreen", "Select a demo");
					demoNameField->acceptsFocus = false;
					demoNameField->isMouseInteractive = false;
					demoPanel->AddChild(demoNameField);
				}
				{
					Handle<Button> button = Handle<Button>::New(manager);
					demoDeleteButton = button.GetPointerOrNull();
					demoDeleteButton->caption = _Tr("MainScreen", "Delete");
					demoDeleteButton->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 320.0F, 200.0F, 80.0F, 30.0F));
					demoDeleteButton->activated = [this](UIElement& s) { OnDeleteDemoPressed(s); };
					demoPanel->AddChild(demoDeleteButton);
				}
				{
					Handle<Button> button = Handle<Button>::New(manager);
					demoRenameButton = button.GetPointerOrNull();
					demoRenameButton->caption = _Tr("MainScreen", "Rename");
					demoRenameButton->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 240.0F, 200.0F, 90.0F, 30.0F));
					demoRenameButton->activated = [this](UIElement& s) { OnRenameDemoPressed(s); };
					demoPanel->AddChild(demoRenameButton);
				}
				{
					Handle<Button> button = Handle<Button>::New(manager);
					demoPlayButton = button.GetPointerOrNull();
					demoPlayButton->caption = _Tr("MainScreen", "Play");
					demoPlayButton->hotKeyText = _Tr("Client", "[Enter]");
					demoPlayButton->SetBounds(
					    AABB2(contentsLeft + contentsWidth - 150.0F, 200.0F, 150.0F, 30.0F));
					demoPlayButton->activated = [this](UIElement& s) { OnPlayDemoPressed(s); };
					demoPanel->AddChild(demoPlayButton);
				}
				{
					// Column order: Server | Map | Mode | Timestamp | Size
					// Server is variable-width; the four rightmost columns are fixed.
					float fixedRight =
					    demoMapColWidth + demoModeColWidth + demoDateColWidth + demoSizeColWidth;
					float serverColWidth = contentsWidth - fixedRight;
					float x = contentsLeft;
					{
						Handle<DemoListHeader> header = Handle<DemoListHeader>::New(manager);
						header->SetBounds(AABB2(x, headerPos, serverColWidth, headerHeight));
						header->text = _Tr("MainScreen", "Server");
						demoPanel->AddChild(header.GetPointerOrNull());
						x += serverColWidth;
					}
					{
						Handle<DemoListHeader> header = Handle<DemoListHeader>::New(manager);
						header->SetBounds(AABB2(x, headerPos, demoMapColWidth, headerHeight));
						header->text = _Tr("MainScreen", "Map");
						demoPanel->AddChild(header.GetPointerOrNull());
						x += demoMapColWidth;
					}
					{
						Handle<DemoListHeader> header = Handle<DemoListHeader>::New(manager);
						header->SetBounds(AABB2(x, headerPos, demoModeColWidth, headerHeight));
						header->text = _Tr("MainScreen", "Game Mode");
						demoPanel->AddChild(header.GetPointerOrNull());
						x += demoModeColWidth;
					}
					{
						Handle<DemoListHeader> header = Handle<DemoListHeader>::New(manager);
						header->SetBounds(AABB2(x, headerPos, demoDateColWidth, headerHeight));
						header->text = _Tr("MainScreen", "Timestamp");
						demoPanel->AddChild(header.GetPointerOrNull());
						x += demoDateColWidth;
					}
					{
						Handle<DemoListHeader> header = Handle<DemoListHeader>::New(manager);
						header->SetBounds(AABB2(x, headerPos, demoSizeColWidth, headerHeight));
						header->text = _Tr("MainScreen", "Size");
						demoPanel->AddChild(header.GetPointerOrNull());
					}
				}
				{
					Handle<ListView> list = Handle<ListView>::New(manager);
					demoList = list.GetPointerOrNull();
					demoList->SetBounds(
					    AABB2(contentsLeft, listPos, contentsWidth, footerPos - listPos - 14.0F));
					demoPanel->AddChild(demoList);
				}

				{
					Handle<EditorBrowserPanel> panel = Handle<EditorBrowserPanel>::New(
					    manager, helper, this, contentsLeft, contentsWidth, headerPos,
					    headerHeight, listPos, footerPos);
					editorPanel = panel.GetPointerOrNull();
					editorPanel->visible = false;
					AddChild(editorPanel);
				}

				AddChild(serverPanel);
				AddChild(demoPanel);
				AddChild(statsPanel);

				// Tab strip
				{
					Handle<SimpleTabStrip> tabStrip = Handle<SimpleTabStrip>::New(manager);
					tabStrip->SetBounds(AABB2(contentsLeft, tabStripPos, contentsWidth, 24.0F));
					AddChild(tabStrip.GetPointerOrNull());
					tabStrip->AddItem(_Tr("MainScreen", "Servers"), serverPanel);
					tabStrip->AddItem(_Tr("MainScreen", "My Stats"), statsPanel);
					tabStrip->AddItem(_Tr("MainScreen", "Demos"), demoPanel);
					tabStrip->AddItem(_Tr("MainScreen", "Editor"), editorPanel);
					tabStrip->changed = [this](UIElement& s) { OnTabChanged(s); };
				}

			}

			// Footer buttons (always visible, outside panels)
			{
				Handle<Button> button = Handle<Button>::New(manager);
				button->caption = _Tr("MainScreen", "Quit");
				button->hotKeyText = _Tr("Client", "[Esc]");
				button->SetBounds(
				    AABB2(contentsLeft + contentsWidth - 100.0F, footerPos, 100.0F, 30.0F));
				button->activated = [this](UIElement& s) { OnQuitPressed(s); };
				AddChild(button.GetPointerOrNull());
			}
			{
				Handle<Button> button = Handle<Button>::New(manager);
				button->caption = _Tr("MainScreen", "Setup");
				button->SetBounds(
				    AABB2(contentsLeft + contentsWidth - 212.0F, footerPos, 110.0F, 30.0F));
				button->activated = [this](UIElement& s) { OnSetupPressed(s); };
				AddChild(button.GetPointerOrNull());
			}

			// Above the title logo: the release banner.
			{
				const AABB2 strip(contentsLeft, 20.0F, contentsWidth, 30.0F);
				Handle<UpdateNotice> notice = Handle<UpdateNotice>::New(
				  manager, [this] { this->ui->shouldExit = true; }, true);
				notice->SetBounds(strip);
				AddChild(notice.GetPointerOrNull());
			}

			{
				const float iconButtonSize = 24.0F;
				const float x = 12.0F;

				// Credits is not an external link: it opens a dialog.
				{
					Handle<IconButton> button = Handle<IconButton>::New(manager);
					button->iconPath = "Gfx/UI/IconInfo.png";
					button->caption = _Tr("MainScreen", "Credits");
					button->SetBounds(AABB2(x, 12.0F, iconButtonSize, iconButtonSize));
					button->activated = [this](UIElement& s) { OnCreditsPressed(s); };
					AddChild(button.GetPointerOrNull());
				}
			}

			LoadServerList();
			LoadDemoList();
		}

		void MainScreenMainMenu::LoadServerList() {
			loaded = false;
			loading = true;
			serverList->SetModel(Handle<ListViewModel>::New().GetPointerOrNull()); // empty
			errorView->visible = false;
			loadingView->visible = true;
			helper->StartQuery();
		}

		void MainScreenMainMenu::LoadDemoList() {
			std::vector<std::string> demos = helper->GetDemoList();
			// Reverse so newest demos appear first
			std::vector<std::string> reversed(demos.rbegin(), demos.rend());
			Handle<DemoListModel> model = Handle<DemoListModel>::New(
			    &GetManager(), helper, std::move(reversed), demoDateColWidth, demoModeColWidth,
			    demoMapColWidth, demoSizeColWidth, demoContentsWidth);
			demoList->SetModel(model.GetPointerOrNull());
			model->itemActivated = [this](const std::string& f) { DemoListItemActivated(f); };
			model->itemDoubleClicked = [this](const std::string& f) {
				DemoListItemDoubleClicked(f);
			};
			currentDemoListModel = model;
		}

		void MainScreenMainMenu::RefreshVisibleTab() {
			// The listings are snapshots: re-read whichever one is on screen, both
			// when its tab is selected and when a subview (game, demo, editor) hands
			// control back, since it may have added or removed files.
			if (demoPanel->visible)
				LoadDemoList();
			if (editorPanel->visible)
				editorPanel->Refresh();
		}

		void MainScreenMainMenu::OnTabChanged(UIElement&) { RefreshVisibleTab(); }

		MainScreenMainMenuState MainScreenMainMenu::GetState() {
			MainScreenMainMenuState state;
			if (demoPanel->visible)
				state.activeTabIndex = 1;
			else if (statsPanel->visible)
				state.activeTabIndex = 2;
			return state;
		}

		void MainScreenMainMenu::SetState(const MainScreenMainMenuState& state) {
			serverPanel->visible = state.activeTabIndex == 0;
			demoPanel->visible = state.activeTabIndex == 1;
			statsPanel->visible = state.activeTabIndex == 2;

			// A restored tab is populated by the same path a clicked one is: the
			// constructor only fills the server list.
			OnTabChanged(*this);
		}

		void MainScreenMainMenu::DemoListItemActivated(const std::string& filename) {
			selectedDemoPath = filename;
			demoNameField->SetText(StripDemoPath(filename));
		}

		void MainScreenMainMenu::DemoListItemDoubleClicked(const std::string& filename) {
			selectedDemoPath = filename;
			demoNameField->SetText(StripDemoPath(filename));
			PlaySelectedDemo();
		}

		void MainScreenMainMenu::PlaySelectedDemo() {
			if (selectedDemoPath.empty())
				return;
			std::string msg = helper->PlayDemo(selectedDemoPath);
			if (msg.size() > 0) {
				Handle<AlertScreen> al = Handle<AlertScreen>::New(this, msg, 200.0F, true);
				al->Run();
			}
		}

		void MainScreenMainMenu::OnPlayDemoPressed(UIElement&) { PlaySelectedDemo(); }

		void MainScreenMainMenu::OnDeleteDemoPressed(UIElement&) {
			if (selectedDemoPath.empty())
				return;
			std::string name = StripDemoPath(selectedDemoPath);
			Handle<ConfirmScreen> confirm = Handle<ConfirmScreen>::New(
			    this, _Tr("MainScreen",
			              "Are you sure you want to delete '{0}'?\nThis action cannot be undone.",
			              name), 200.0F, true);
			confirm->closed = [this](UIElement& s) { OnDeleteConfirmClosed(s); };
			confirm->Run();
		}

		void MainScreenMainMenu::OnDeleteConfirmClosed(UIElement& sender) {
			ConfirmScreen* confirm = dynamic_cast<ConfirmScreen*>(&sender);
			if (!confirm || !confirm->GetResult())
				return;
			if (!helper->DeleteDemo(selectedDemoPath))
				return;
			selectedDemoPath = "";
			demoNameField->SetText("");
			LoadDemoList();
		}

		void MainScreenMainMenu::OnRenameDemoPressed(UIElement&) {
			if (selectedDemoPath.empty())
				return;
			TextPromptScreen::Options options;
			options.title = _Tr("MainScreen", "Rename Demo");
			options.initialText = StripDemoPath(selectedDemoPath);
			options.confirmCaption = _Tr("MainScreen", "Rename");
			Handle<TextPromptScreen> rename = Handle<TextPromptScreen>::New(this, std::move(options));
			rename->closed = [this](UIElement& s) { OnRenameScreenClosed(s); };
			rename->Run();
		}

		void MainScreenMainMenu::OnRenameScreenClosed(UIElement& sender) {
			TextPromptScreen* rename = dynamic_cast<TextPromptScreen*>(&sender);
			if (!rename || !rename->GetResult())
				return;
			std::string newName = rename->GetText();
			if (newName.size() >= 4 && newName.substr(newName.size() - 4) == ".dem")
				newName = newName.substr(0, newName.size() - 4);
			if (newName.empty())
				return;
			std::string newPath = "Demos/" + newName + ".dem";
			if (!helper->RenameDemo(selectedDemoPath, newPath)) {
				Handle<AlertScreen> al =
				    Handle<AlertScreen>::New(this, _Tr("MainScreen", "Failed to rename demo."),
				                             200.0F, true);
				al->Run();
				return;
			}
			selectedDemoPath = newPath;
			demoNameField->SetText(StripDemoPath(newPath));
			LoadDemoList();
		}

		void MainScreenMainMenu::ServerListItemActivated(MainScreenServerItem& item) {
			addressField->SetText(item.GetAddress());
			cg_lastQuickConnectHost = addressField->GetText();
			selectedMapName = item.GetMapName();
			if (item.GetProtocol() == "0.75") {
				SetProtocolVersion(3);
			} else if (item.GetProtocol() == "0.76") {
				SetProtocolVersion(4);
			}
			addressField->SelectAll();
		}

		void MainScreenMainMenu::ServerListItemDoubleClicked(MainScreenServerItem& item) {
			ServerListItemActivated(item);

			// Double-click to connect
			Connect();
		}

		void MainScreenMainMenu::ServerListItemRightClicked(MainScreenServerItem& item) {
			helper->SetServerFavorite(item.GetAddress(), !item.IsFavorite());
			UpdateServerList();
		}

		void MainScreenMainMenu::SortServerList(int keyId) {
			int sort = cg_serverlistSort;
			if ((sort & 0xFFF) == keyId) {
				sort ^= 0x4000;
			} else {
				sort = keyId;
			}
			cg_serverlistSort = sort;
			UpdateServerList();
		}

		void MainScreenMainMenu::UpdateServerList(bool refresh) {
			std::string key = "";
			switch (static_cast<int>(cg_serverlistSort) & 0xFFF) {
				case 0: key = "Ping"; break;
				case 1: key = "NumPlayers"; break;
				case 2: key = "Name"; break;
				case 3: key = "MapName"; break;
				case 4: key = "GameMode"; break;
				case 5: key = "Protocol"; break;
				case 6: key = "Country"; break;
			}
			std::vector<Handle<MainScreenServerItem>> list =
			    helper->GetServerList(key, (static_cast<int>(cg_serverlistSort) & 0x4000) != 0);
			if (list.empty() || loading) {
				serverList->SetModel(Handle<ListViewModel>::New().GetPointerOrNull()); // empty
				return;
			}

			// filter the server list
			bool filterProtocol3 = filterProtocol3Button->toggled;
			bool filterProtocol4 = filterProtocol4Button->toggled;
			bool filterFull = filterFullButton->toggled;
			std::string filterText = filterField->GetText();
			std::vector<Handle<MainScreenServerItem>> list2;
			for (const Handle<MainScreenServerItem>& item : list) {
				if (filterProtocol3 && (item->GetProtocol() != "0.75"))
					continue;
				if (filterProtocol4 && (item->GetProtocol() != "0.76"))
					continue;
				if (filterFull && (item->GetNumPlayers() >= item->GetMaxPlayers()))
					continue;
				if (filterText.size() > 0) {
					if (!(StringContainsCaseInsensitive(item->GetName(), filterText) ||
					      StringContainsCaseInsensitive(item->GetMapName(), filterText) ||
					      StringContainsCaseInsensitive(item->GetGameMode(), filterText))) {
						continue;
					}
				}
				list2.push_back(item);
			}

			// If we are updating the list in real time, try not to replace the
			// model
			if (currentServerListModel && !refresh &&
			    currentServerListModel->list.size() == list2.size()) {
				currentServerListModel->ReplaceList(std::move(list2));
				return;
			}

			Handle<ServerListModel> model =
			    Handle<ServerListModel>::New(&GetManager(), helper, std::move(list2));
			serverList->SetModel(model.GetPointerOrNull());
			model->itemActivated = [this](MainScreenServerItem& i) { ServerListItemActivated(i); };
			model->itemDoubleClicked = [this](MainScreenServerItem& i) {
				ServerListItemDoubleClicked(i);
			};
			model->itemRightClicked = [this](MainScreenServerItem& i) {
				ServerListItemRightClicked(i);
			};

			currentServerListModel = model;

			if (refresh)
				serverList->ScrollToTop();
		}

		void MainScreenMainMenu::CheckServerList() {
			if (helper->PollServerListState()) {
				std::vector<Handle<MainScreenServerItem>> list = helper->GetServerList("", false);
				if (list.empty()) {
					// failed.
					// FIXME: show error message?
					loaded = false;
					loading = false;
					errorView->visible = true;
					loadingView->visible = false;
					serverList->SetModel(Handle<ListViewModel>::New().GetPointerOrNull()); // empty
					return;
				}
				// A list that answers after the first adds to what is shown:
				// the view stays where it was scrolled to.
				const bool first = !loaded;
				loading = false;
				loaded = true;
				errorView->visible = false;
				loadingView->visible = false;
				UpdateServerList(first);
			}

			// A server on this machine answered: show it, even if the master list failed to load
			if (!loading && helper->PollLanServers()) {
				loaded = true;
				errorView->visible = false;
				UpdateServerList();
			}

			if ((static_cast<int>(cg_serverlistSort) & 0xfff) == 0 && loaded) {
				// Ping (RTT) is updated in real-time
				if (serverListUpdateTimer == 0) {
					UpdateServerList(false);
					serverListUpdateTimer = 5;
				}
				--serverListUpdateTimer;
			}
		}

		void MainScreenMainMenu::OnAddressChanged(UIElement&) {
			cg_lastQuickConnectHost = addressField->GetText();
			selectedMapName = "";
		}

		void MainScreenMainMenu::SetProtocolVersion(int ver) {
			protocol3Button->toggled = (ver == 3);
			protocol4Button->toggled = (ver == 4);
			cg_protocolVersion = ver;
		}

		void MainScreenMainMenu::ConfirmQuit() {
			Handle<ConfirmScreen> confirm = Handle<ConfirmScreen>::New(
				this, _Tr("MainScreen", "Are you sure you want to quit?"), 120.0F, true);
			confirm->closed = [this](UIElement& s) {
				ConfirmScreen* cs = dynamic_cast<ConfirmScreen*>(&s);
				if (cs && cs->GetResult())
					ui->shouldExit = true;
			};
			confirm->Run();
		}

		void MainScreenMainMenu::OnQuitPressed(UIElement&) { ui->shouldExit = true; }

		void MainScreenMainMenu::OnCreditsPressed(UIElement&) {
			Handle<AlertScreen> al = Handle<AlertScreen>::New(
			    this, helper->GetCredits(), std::min(500.0F, GetManager().screenHeight - 100.0F),
			    true);
			al->Run();
		}

		void MainScreenMainMenu::OnSetupPressed(UIElement&) {
			PreferenceViewOptions opt;
			opt.showOverlay = true;
			Handle<PreferenceView> al =
			    Handle<PreferenceView>::New(this, opt, &ui->GetFontManager());
			// The servers shown are those of the lists there were when they were
			// downloaded: download them again if Setup added or removed one.
			const std::vector<std::string> lists = GetServerListUrls();
			al->closed = [this, lists](UIElement&) {
				if (GetServerListUrls() != lists)
					LoadServerList();
			};
			al->Run();
		}

		void MainScreenMainMenu::OpenLink(const std::string& url) {
			if (OpenURLInBrowser(url))
				return;

			std::string msg =
				_Tr("StartupScreen", "An unknown error has occurred while opening this url.");
			Handle<AlertScreen> al = Handle<AlertScreen>::New(this, msg, 100.0F, true);
			al->Run();
		}

		void MainScreenMainMenu::Connect() {
			// Pass selectedMapName if known (server clicked in list); otherwise pass empty
			// and let ConnectServer resolve it from the cached server list on the C++ side.
			std::string msg = helper->ConnectServer(addressField->GetText(),
			                                        static_cast<int>(cg_protocolVersion),
			                                        selectedMapName);
			if (msg.size() > 0) {
				Handle<AlertScreen> al = Handle<AlertScreen>::New(this, msg, 200.0F, true);
				al->Run();
			}
		}

		void MainScreenMainMenu::HotKey(const std::string& key) {
			if (IsEnabled() && key == "Enter") {
				if (demoPanel->visible) {
					PlaySelectedDemo();
				} else if (statsPanel->visible) {
					// nada para confirmar nesta aba
				} else if (editorPanel->visible) {
					editorPanel->SubmitDefault();
				} else {
					Connect();
				}
			} else if (IsEnabled() && key == "Escape") {
				ConfirmQuit();
			} else {
				UIElement::HotKey(key);
			}
		}

		void MainScreenMainMenu::Render() {
			CheckServerList();
			UpdateAccount();
			UIElement::Render();

			// check for client error message.
			if (IsEnabled()) {
				std::string msg = helper->GetPendingErrorMessage();
				if (msg.size() > 0) {
					// try to make the "disconnected" message more friendly.
					std::string findStr = "Disconnected:";
					size_t ind1pos = msg.find(findStr);
					if (ind1pos != std::string::npos) {
						int ind1 = static_cast<int>(ind1pos);
						size_t ind2pos = msg.find('\n', ind1);
						int ind2 = (ind2pos == std::string::npos) ? static_cast<int>(msg.size())
						                                          : static_cast<int>(ind2pos);
						ind1 += static_cast<int>(findStr.size());
						msg = msg.substr(ind1, ind2 - ind1);
						msg = _Tr("MainScreen",
						          "You were disconnected from the server because of the following "
						          "reason:\n\n{0}",
						          msg);
					}

					// failed to connect.
					Handle<AlertScreen> al =
					    Handle<AlertScreen>::New(this, msg, 200.0F, true, true);
					al->Run();
				}
			}
		}
	} // namespace gui
} // namespace spades
