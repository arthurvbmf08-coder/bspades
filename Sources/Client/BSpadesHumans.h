#pragma once

#include "Player.h"
#include "PlayerStats.h"
#include "World.h"

namespace spades {
	namespace client {
		/** Menos de 2 pessoas jogando (você incluso): o resto são bots. */
		inline bool IsSoloMatch(World& world) {
			int humans = 0;
			for (size_t i = 0; i < world.GetNumPlayerSlots(); i++) {
				auto p = world.GetPlayer(static_cast<unsigned int>(i));
				if (p && !p->IsSpectator() && !LooksLikeBot(p->GetName()))
					humans++;
			}
			return humans < 2;
		}
	} // namespace client
} // namespace spades
