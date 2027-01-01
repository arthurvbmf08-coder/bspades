// BSpades: animação de limpar o sangue (primeira pessoa, jogador parado e sujo).
// Reaproveita a pose da inspeção para a arma; a mão esquerda passa um paninho.
#pragma once

#include <cmath>

#include "BSpadesInspect.h"

namespace spades {
	namespace client {
		constexpr float kCleanDelay = 15.0F;  // segundos parado
		constexpr float kCleanDuration = 6.8F;
		constexpr float kCleanDoneTime = 6.0F; // a partir daqui está limpo

		namespace clean {
			// clang-format off
			const InspectPose kWeapon[] = {
			//  t      pitch   yaw    roll    x      y      z    slide show pump
				{0.0F,  0,      0,     0,     0,     0,     0,     0, 0, 0},
				{0.7F, -0.15F, -0.80F, -0.30F, 0.09F, 0.05F,-0.04F, 0, 0, 0}, // de lado
				{3.0F, -0.18F, -0.85F, -0.45F, 0.09F, 0.05F,-0.04F, 0, 0, 0},
				{3.6F,  0.25F, -0.20F,  0.20F,-0.02F, 0.00F, 0.08F, 0, 0, 0}, // abaixa
				{6.0F,  0.25F, -0.20F,  0.20F,-0.02F, 0.00F, 0.08F, 0, 0, 0},
				{6.8F,  0,      0,     0,     0,     0,     0,     0, 0, 0},
			};
			// clang-format on

			/** Onde a mão fica (espaço da câmera, destro: x+ é a esquerda da tela). */
			struct Key {
				float time, x, y, z;
			};
			const Key kHand[] = {
				// vai e volta ao longo da arma
				{0.7F, -0.06F, 0.55F, 0.16F}, {1.1F, -0.08F, 0.82F, 0.14F},
				{1.5F, -0.06F, 0.50F, 0.17F}, {1.9F, -0.08F, 0.84F, 0.14F},
				{2.3F, -0.06F, 0.52F, 0.17F}, {2.9F, -0.08F, 0.80F, 0.14F},
				// braço direito e peito
				{3.5F, -0.20F, 0.36F, 0.24F}, {3.9F, -0.12F, 0.50F, 0.26F},
				{4.3F, -0.20F, 0.34F, 0.24F}, {4.7F,  0.04F, 0.30F, 0.30F},
				// passa no rosto
				{5.2F,  0.22F, 0.30F, -0.02F}, {5.9F, -0.22F, 0.30F, 0.04F},
			};
		} // namespace clean

		inline InspectPose GetCleanPose(float t, float blend) {
			InspectPose p = inspect::Sample(clean::kWeapon, t);
			for (float* v : {&p.pitch, &p.yaw, &p.roll, &p.x, &p.y, &p.z})
				*v *= blend;
			return p;
		}

		/** Posição da mão esquerda; `rest` é onde a skin a colocaria. */
		inline Vector3 CleanHandPosition(float t, float blend, const Vector3& rest, float side) {
			constexpr int n = static_cast<int>(sizeof(clean::kHand) / sizeof(clean::kHand[0]));
			const auto at = [side](const clean::Key& k) { return MakeVector3(k.x * side, k.y, k.z); };

			Vector3 from = rest, to = rest;
			float start = 0.0F, end = clean::kHand[0].time;
			if (t >= clean::kHand[n - 1].time) { // volta para a arma
				from = at(clean::kHand[n - 1]);
				start = clean::kHand[n - 1].time;
				end = kCleanDuration;
			} else {
				int i = 0;
				while (t > clean::kHand[i].time)
					i++;
				to = at(clean::kHand[i]);
				end = clean::kHand[i].time;
				if (i > 0) {
					from = at(clean::kHand[i - 1]);
					start = clean::kHand[i - 1].time;
				}
			}

			float s = std::fmin(std::fmax((t - start) / (end - start), 0.0F), 1.0F);
			s = s * s * (3.0F - 2.0F * s);
			const Vector3 pos = from + (to - from) * s;
			return rest + (pos - rest) * blend;
		}
	} // namespace client
} // namespace spades
