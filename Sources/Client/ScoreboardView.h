/*
 Copyright (c) 2013 yvt

 This file is part of OpenSpades.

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

#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include <Core/Math.h>

#include "Social.h"

namespace spades {
	namespace client {
		class Client;
		class IRenderer;
		class IImage;
		class World;
		class CTFGameMode;
		class TCGameMode;
		class IFont;
		class ScoreboardView {
			Client* client;
			IRenderer& renderer;

			World* world;
			CTFGameMode* ctf;
			TCGameMode* tc;
			Handle<IFont> spectatorFont;
			Handle<IImage> intelIcon;

			// parte social: botões "+" desenhados no último quadro
			social::State socialState;
			std::vector<std::pair<AABB2, std::string>> addButtons;

			int GetCaptureLimit() const;
			int GetTeamScore(int) const;
			Vector4 GetTeamColor(int);
			void DrawPlayers(int team, float left, float top, float width, float height);
			void DrawSpectators(float centerX, float top, float maxWidth) const;

		public:
			ScoreboardView(Client*);
			~ScoreboardView();

			void Draw();
			/** Há alguém no servidor que ainda dá para adicionar? */
			bool CanAddSomeone() const;
			/** Envia o pedido se `position` estiver sobre um "+". */
			bool Click(Vector2 position);
		};
	} // namespace client
} // namespace spades