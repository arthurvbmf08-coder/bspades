// Quanto cada jogador está sujo de sangue. Só lógica, sem depender do jogo.
#pragma once

#include <algorithm>

namespace spades {
	namespace client {
		namespace bsgore {
			constexpr int kMaxBloodLevel = 5;

			/**
			 * Níveis 1 a 3 contam kills e mutilações de cadáver próximas; o 4 e o 5 só
			 * saem com 4 e 5 kills.
			 */
			inline int BloodLevel(int kills, int mutilations) {
				if (kills >= 4)
					return std::min(kills, kMaxBloodLevel);
				return std::min(kills + mutilations, 3);
			}

			/** Acumulado desde que o jogador nasceu. */
			struct Dirt {
				bool spade = false; // matou de picareta/pá
				int kills = 0;      // de arma, de perto
				int meleeKills = 0; // sujam só a tela e a pá
				int mutilations = 0;
				unsigned int lastShot = 0; // um disparo conta uma mutilação só

				/** Mãos, arma e corpo. */
				int BodyLevel() const { return BloodLevel(kills, mutilations); }
				int ScreenLevel() const { return BloodLevel(kills + meleeKills, mutilations); }
			};
		} // namespace bsgore
	} // namespace client
} // namespace spades
