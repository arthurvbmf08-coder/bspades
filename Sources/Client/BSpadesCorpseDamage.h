#pragma once

#include <algorithm>
#include <cmath>

#include <Core/Math.h>

// Dano em cadáveres e em membros decepados. Só lógica, sem depender do jogo.
namespace spades {
	namespace client {
		namespace bsgore {
			enum class CorpseWeapon { Rifle, Smg, Shotgun };
			enum class CorpseHit { Mark, Sever, Gib, Ignored };

			// 60 é múltiplo de todas as contagens, então armas misturadas somam sem arredondar
			constexpr int kBreakPoints = 60;

			inline int SeverPoints(CorpseWeapon w) { // 4, 15 e 1 tiros
				return w == CorpseWeapon::Rifle ? 15 : w == CorpseWeapon::Smg ? 4 : 60;
			}
			inline int GibPoints(CorpseWeapon w) { // 3, 20 e 2 tiros
				return w == CorpseWeapon::Rifle ? 20 : w == CorpseWeapon::Smg ? 3 : 30;
			}

			/** Estado de um membro (cabeça, braço ou perna). */
			struct LimbDamage {
				bool severed = false;
				bool gibbed = false;
				int points = 0;

				/** Também serve para o membro que já saiu na morte. */
				void MarkSevered() {
					if (!severed) {
						severed = true;
						points = 0; // o dano no membro decepado conta do zero
					}
				}

				/** Chame uma vez por tiro (na escopeta, uma vez por disparo, não por bago). */
				CorpseHit Shoot(CorpseWeapon w) {
					if (gibbed)
						return CorpseHit::Ignored;
					points += severed ? GibPoints(w) : SeverPoints(w);
					if (points < kBreakPoints)
						return CorpseHit::Mark;
					if (severed) {
						gibbed = true;
						return CorpseHit::Gib;
					}
					MarkSevered();
					return CorpseHit::Sever;
				}
			};

			/**
			 * Segmento `p`-`q` contra a cápsula `a`-`b` de raio `radius`. `t` (0..1) é
			 * aproximadamente onde o segmento entra nela.
			 */
			inline bool RayCapsule(const Vector3& p, const Vector3& q, const Vector3& a,
			                       const Vector3& b, float radius, float& t) {
				const Vector3 d1 = q - p, d2 = b - a, r = p - a;
				const float l1 = Vector3::Dot(d1, d1), l2 = Vector3::Dot(d2, d2);
				if (l1 < 1.0E-6F || l2 < 1.0E-6F)
					return false;
				const float c = Vector3::Dot(d1, r), f = Vector3::Dot(d2, r);
				const float m = Vector3::Dot(d1, d2);
				const float denom = l1 * l2 - m * m;
				const auto clamp = [](float v) { return std::min(std::max(v, 0.0F), 1.0F); };

				// pontos mais próximos entre os dois segmentos
				float s = denom > 1.0E-6F ? clamp((m * f - c * l2) / denom) : 0.0F;
				float u = (m * s + f) / l2;
				if (u < 0.0F) {
					u = 0.0F;
					s = clamp(-c / l1);
				} else if (u > 1.0F) {
					u = 1.0F;
					s = clamp((m - c) / l1);
				}
				const Vector3 diff = (p + d1 * s) - (a + d2 * u);
				const float distSq = Vector3::Dot(diff, diff);
				if (distSq > radius * radius)
					return false;
				t = clamp(s - std::sqrt((radius * radius - distSq) / l1));
				return true;
			}
		} // namespace bsgore
	} // namespace client
} // namespace spades
