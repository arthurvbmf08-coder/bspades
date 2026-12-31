// BSpades: carregar props. Pacote da extensão "BSpades Carry" (o servidor só repassa).
#pragma once

#include <cstdint>
#include <Core/Math.h>

namespace spades {
	namespace client {
		enum class CarryKind : std::uint8_t { Limb, Meat, Weapon };

		struct CarryMessage {
			std::uint8_t playerId = 0;
			bool drop = false;
			CarryKind kind = CarryKind::Limb;
			std::uint8_t detail = 0; // membro (`Corpse::BodyPart`) no caso de `Limb`
			Vector3 pos = MakeVector3(0, 0, 0);
			Vector3 vel = MakeVector3(0, 0, 0); // blocos/s, só ao soltar
		};
	} // namespace client
} // namespace spades
