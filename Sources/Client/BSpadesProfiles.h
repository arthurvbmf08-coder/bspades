#pragma once

#include <string>

#include <Core/Math.h>

#include "BSpadesConfig.h"

namespace spades {
	namespace client {
		// Armas na ordem das configs e das pastas.
		enum BSpadesWeapon { BSpadesRifle = 0, BSpadesSMG, BSpadesShotgun, kBSpadesWeapons };

		/** ID do perfil base do time (tema ou base personalizada). */
		int BSpadesSelectedBase(int teamId);

		/**
		 * ID do perfil (ver BSpadesProfileId) dos modelos de personagem de quem usa
		 * `weapon` no time `teamId`. -1 se o time ou a arma não tiverem perfil.
		 */
		int BSpadesCharacterProfile(int weapon, int teamId);

		/**
		 * ID do perfil da arma `weapon` para o time `teamId`. Um espaço sem modelo
		 * para essa arma cai no P1 do próprio time. -1 se não for um time.
		 */
		int BSpadesWeaponProfile(int weapon, int teamId);

		/** Pasta de um espaço: "Profiles/Team<A|B>/P<n>/". */
		std::string BSpadesSlotDir(int profile);

		/** Verdadeiro para os IDs de P2..P10 (os que têm pasta própria). */
		bool BSpadesIsSlot(int profile);

		/** Modelo da arma vista de fora (também usado na arma dropada). */
		std::string BSpadesWeaponModel(int weapon, int profile);

		/**
		 * Arquivo do padrão (P1): "Models/.../TeamA/x" vira
		 * "Profiles/TeamA/P1/Models/.../x" se existir; senão o próprio `file`.
		 */
		std::string BSpadesDefaultFile(const std::string& file);

		/** "Profiles/Team<A|B>/P<n>/<file>" se existir; senão o próprio `file`. */
		std::string BSpadesProfileFile(int profile, const std::string& file);

		/**
		 * Ajuste opcional de um modelo de um espaço, lido de adjust.txt:
		 * "Models/Weapons/SMG/Weapon.kv6 scale x y z". Falso se não houver.
		 */
		bool BSpadesModelTuning(const std::string& path, Matrix4& out);

		/** Texto do menu para o perfil `number` (1..10) do time `teamId`. */
		std::string BSpadesProfileLabel(int teamId, int number);

		/** Texto do menu para o tema `number`, que vale para os dois times. */
		std::string BSpadesThemeLabel(int number);
	} // namespace client
} // namespace spades
