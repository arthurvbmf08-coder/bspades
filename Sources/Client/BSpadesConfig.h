#pragma once

#include <algorithm>

namespace spades {
	namespace client {
		// Limites (em segundos) dos tempos da aba "BSpades configs".
		constexpr float kBSpadesMinLifetime = 30.0F;
		constexpr float kBSpadesMaxLifetime = 300.0F;

		// O console aceita qualquer número, então o jogo também limita.
		inline float BSpadesLifetime(float seconds) {
			return std::min(std::max(seconds, kBSpadesMinLifetime), kBSpadesMaxLifetime);
		}

		// Perfil de arma salvo na config: 0 = automático (pelo time),
		// 1 = Default A, 2 = Default B. Devolve o ID que a skin recebe.
		inline int BSpadesSkinProfile(int setting, int teamId) {
			return (setting == 1 || setting == 2) ? setting - 1 : teamId;
		}
	} // namespace client
} // namespace spades
