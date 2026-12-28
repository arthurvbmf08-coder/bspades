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

		// Cada time tem os seus perfis P1..P10. P1 é o padrão que vem com o client
		// (Default A / Default B); P2..P10 são os espaços do jogador.
		constexpr int kBSpadesProfiles = 10;

		// ID de um perfil: 0..9 = P1..P10 do time A, 10..19 = P1..P10 do time B.
		// É este número que as skins (scripts) recebem.
		inline int BSpadesProfileId(int teamId, int number) {
			return teamId * kBSpadesProfiles + (number - 1);
		}

		// Número (1..10) a usar. No modo tema vale o tema para tudo; no modo
		// personalizado, a escolha específica vence a base do time (0 = base).
		inline int BSpadesResolveProfile(bool custom, int theme, int base, int specific) {
			const int choice = custom ? (specific != 0 ? specific : base) : theme;
			return (choice >= 1 && choice <= kBSpadesProfiles) ? choice : 1;
		}
	} // namespace client
} // namespace spades
