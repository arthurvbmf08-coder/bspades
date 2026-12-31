// BSpades: pegadas de sangue (estilo GTA SA). Só lógica, sem depender do jogo.
#pragma once

#include <algorithm>
#include <cmath>
#include <set>

namespace spades {
	namespace client {
		namespace bsfeet {
			constexpr int kStepsPerPool = 4;
			constexpr float kStride = 0.9F;   // blocos por passo
			constexpr float kSpread = 0.22F;  // distância de cada pé ao centro

			struct Print {
				float x, y, yaw, strength; // strength: 1 no primeiro passo, menor no último
			};

			struct Walker {
				int charges = 0;
				std::set<unsigned int> used; // poças que já sujaram este jogador
				float lastX = 0.0F, lastY = 0.0F, travelled = 0.0F;
				bool started = false, leftFoot = false;

				void Soak(unsigned int pool) {
					if (used.insert(pool).second) {
						charges += kStepsPerPool;
						travelled = 0.0F;
					}
				}

				/** Chamar a cada quadro. Devolve true quando um pé deixa marca. */
				bool Move(float x, float y, bool onGround, bool inBlood, Print& out) {
					const float dx = x - lastX, dy = y - lastY;
					const float dist = std::sqrt(dx * dx + dy * dy);
					lastX = x;
					lastY = y;
					if (!started || dist > 2.0F) { // primeiro quadro ou teleporte
						started = true;
						travelled = 0.0F;
						return false;
					}
					// pulando ou parado na própria poça não gasta passo
					if (!onGround || inBlood || charges <= 0 || dist <= 0.0F)
						return false;
					travelled += dist;
					if (travelled < kStride)
						return false;
					travelled -= kStride;
					leftFoot = !leftFoot;
					const float side = leftFoot ? -kSpread : kSpread;
					out.x = x - dy / dist * side;
					out.y = y + dx / dist * side;
					out.yaw = std::atan2(dy, dx);
					out.strength = 0.55F + 0.45F * static_cast<float>(std::min(charges, 4)) / 4.0F;
					charges--;
					return true;
				}
			};
		} // namespace bsfeet
	} // namespace client
} // namespace spades
