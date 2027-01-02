#pragma once

#include <string>
#include <vector>

#include <Core/Math.h>

namespace spades {
	namespace client {
		class IFont;
		class IRenderer;

		/**
		 * Rodinha social (tecla "."): abas Emotes e Taunts, e a tela que escolhe os
		 * 10 taunts do inventário. Tem um cursor próprio, movido pelo mouse do jogo,
		 * para o jogador continuar andando com ela aberta.
		 */
		class SocialWheel {
		public:
			SocialWheel(IRenderer&, IFont* font, IFont* bigFont);

			/** Sempre abre na aba de emotes. */
			void Open();
			void Close() { open = false; }
			bool IsOpen() const { return open; }

			void HandleMouseDelta(float dx, float dy);
			/** Clique esquerdo. Devolve o taunt (1 a 20), o emote (101 a 110) ou 0. */
			int Click();
			/** Tecla numérica (0 = décimo). Mesmo retorno de `Click`. */
			int Select(int slot);
			void SwitchTab();
			void Draw();

			/** O inventário salvo: até 10 ids, sem repetição. */
			static std::vector<int> Inventory();
			/** Põe ou tira um taunt do inventário; cheio, não põe. */
			static void Toggle(int id);

		private:
			IRenderer& renderer;
			IFont* font;
			IFont* bigFont;

			bool open = false;
			bool editing = false;
			int tab = 0; // 0 emotes, 1 taunts
			Vector2 cursor = {0.0F, 0.0F}; // relativo ao centro da tela

			// tudo relativo ao centro da tela
			AABB2 TabRect(int index) const;
			AABB2 EditRect() const;
			AABB2 GridRect(int index) const;
			int HoveredSlot() const;

			void Fill(const AABB2&, Vector4 color); // coordenadas de tela
			void Disc(Vector2 center, float radius, Vector4 color);
			void Text(IFont&, const std::string&, Vector2 center, float alpha);
		};
	} // namespace client
} // namespace spades
