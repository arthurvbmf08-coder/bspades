#pragma once

// Animações de morte ("ragdoll ativo"): quando tocam e as poses que o corpo
// tenta seguir antes de virar ragdoll. Só lógica, sem depender do jogo.

#include <algorithm>
#include <cmath>

#include "BSpadesGore.h"

namespace spades {
	namespace client {
		namespace bsanim {
			enum class Kind { None, ArmLost, Kneel, FallBack, HeadClutch, Crawl, Hop, HeadOff };

			/** Chance (0..1) de uma morte que se encaixa tocar a animação. */
			inline float Chance(int level) {
				static constexpr float chance[] = {0.15F, 0.25F, 0.35F, 0.40F, 0.45F};
				if (level < bsgore::Moderate || level > bsgore::Psychopath)
					return 0.0F;
				return chance[level - bsgore::Moderate];
			}

			/**
			 * Qual animação cabe numa morte. `lost` são os membros arrancados ou
			 * estourados; `headHit` e `torsoHit` dizem onde o tiro fatal acertou.
			 */
			inline Kind Classify(int lost, bsgore::Cause gun, bool headHit, bool torsoHit) {
				constexpr int armR = 2, armL = 4, legR = 8, legL = 16;
				if (lost & bsgore::kHead) // só a cabeça; com mais membros, ragdoll
					return lost == bsgore::kHead ? Kind::HeadOff : Kind::None;
				switch (lost) {
					case armR:
					case armL: return Kind::ArmLost;
					case legR:
					case legL: return Kind::Hop;
					case legR | legL: return Kind::Crawl;
					case 0: break;
					default: return Kind::None; // membros demais
				}
				if (headHit)
					return Kind::HeadClutch;
				if (torsoHit && gun == bsgore::Cause::Rifle)
					return Kind::Kneel;
				if (torsoHit && gun == bsgore::Cause::Smg)
					return Kind::FallBack;
				return Kind::None; // escopeta no torso: ragdoll direto
			}

			inline float Duration(Kind k) {
				switch (k) {
					case Kind::ArmLost: return 3.4F;
					case Kind::Kneel: return 3.0F;
					case Kind::FallBack: return 0.9F;
					case Kind::HeadClutch: return 2.4F;
					case Kind::Crawl: return 4.5F;
					case Kind::Hop: return 3.2F;
					case Kind::HeadOff: return 3.0F;
					default: return 0.0F;
				}
			}

			/** x = direita do corpo, y = frente, z = para cima. */
			struct V {
				float x, y, z;
			};
			inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
			inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
			inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
			inline float Length(V a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }
			inline V Unit(V a) {
				const float l = Length(a);
				return l > 1.0E-4F ? a * (1.0F / l) : V{0.0F, 0.0F, -1.0F};
			}

			struct Body {
				float torso, arm, leg; // comprimentos
				int lost;              // bits de `Corpse::BodyPart`
				float woundX;          // -1 (esquerda) a 1 (direita)
				float woundY;          // altura no torso: 0 (quadril) a 1 (ombros)
				float seed;            // 0..1, para as mortes não ficarem iguais
			};

			/** A pose desejada, em relação ao chão embaixo do quadril. */
			struct Pose {
				V hips, shoulders, head;
				V handR, handL, footR, footL;
				float speed;    // deslocamento para a frente, u/s
				float strength; // 0..1, força dos "músculos"
			};

			/** Suave de 0 a 1 enquanto `t` vai de `a` a `b`. */
			inline float Ease(float a, float b, float t) {
				const float x = std::min(std::max((t - a) / (b - a), 0.0F), 1.0F);
				return x * x * (3.0F - 2.0F * x);
			}
			inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }

			inline Pose Evaluate(Kind kind, float t, const Body& b) {
				const float duration = Duration(kind);
				const float phase = b.seed * 6.28F;
				const float shake = std::sin(t * 17.0F + phase); // tremor
				const float sway = std::sin(t * 4.3F + phase);

				const bool hasR = !(b.lost & 2), hasL = !(b.lost & 4);

				float height = b.leg; // do quadril ao chão
				float lean = 0.0F;    // rad, positivo para a frente
				float roll = 0.0F;    // positivo para a direita
				float headTilt = 0.0F, speed = 0.0F, lift = 0.0F;

				switch (kind) {
					case Kind::HeadOff:
					case Kind::Kneel:
					case Kind::ArmLost: {
						const float knees = Ease(0.6F, 1.9F, t);
						const float slump = Ease(duration - 1.0F, duration, t);
						height = Lerp(b.leg, 0.35F, knees);
						lean = 0.15F * Ease(0.0F, 0.4F, t) + 0.3F * knees + 0.8F * slump;
						roll = 0.08F * sway;
						if (kind == Kind::HeadOff) // espasmos
							roll += 0.05F * shake * (1.0F - slump);
						if (kind == Kind::ArmLost) { // desespero
							lean += 0.12F * sway * (1.0F - slump);
							roll += 0.12F * std::sin(t * 6.1F) * (1.0F - slump);
							headTilt = 0.35F * shake * (1.0F - slump);
							speed = -0.35F * (1.0F - knees);
						}
						break;
					}
					case Kind::HeadClutch: {
						const float fall = Ease(0.5F, duration, t);
						height = Lerp(b.leg, 0.25F, fall);
						lean = 0.25F * std::sin(t * 5.0F + phase) * (1.0F - fall)
						     - (b.seed < 0.5F ? 1.1F : -1.1F) * fall;
						roll = 0.25F * sway;
						headTilt = 0.45F * shake * (1.0F - fall);
						speed = -0.5F * (1.0F - fall);
						break;
					}
					case Kind::FallBack: {
						const float fall = Ease(0.0F, duration, t);
						height = Lerp(b.leg, 0.25F, fall);
						lean = -1.45F * fall;
						speed = -2.2F * (1.0F - fall);
						break;
					}
					case Kind::Crawl: {
						const float down = Ease(0.0F, 0.6F, t);
						const float tired = Ease(duration - 1.5F, duration, t);
						height = Lerp(b.leg, 0.22F, down);
						lean = 1.45F * down;
						roll = 0.12F * std::sin(t * 4.5F) * (1.0F - tired);
						// arrasta aos puxões, um braço de cada vez, cada vez mais fraco
						const float pull = std::max(0.0F, std::sin(t * 9.0F));
						speed = t > 0.8F ? 0.7F * pull * (1.0F - tired) : 0.0F;
						break;
					}
					case Kind::Hop: {
						const float fall = Ease(duration - 0.9F, duration, t);
						const float side = (b.lost & 8) ? 1.0F : -1.0F; // lado sem perna
						lift = 0.3F * std::fabs(std::sin(t * 6.5F)) * (1.0F - fall);
						height = Lerp(b.leg, 0.25F, fall);
						lean = 0.2F + 0.1F * sway + 0.5F * fall;
						roll = side * (0.12F + 0.9F * fall);
						speed = 0.8F * (1.0F - fall);
						break;
					}
					default: break;
				}

				Pose p;
				const V right{1.0F, 0.0F, 0.0F}, front{0.0F, 1.0F, 0.0F};
				const V up = Unit({roll, std::sin(lean), std::cos(lean)});
				const V chest = Unit({0.0F, std::cos(lean), -std::sin(lean)}); // frente do peito

				p.hips = {0.0F, 0.0F, height + lift};
				p.shoulders = p.hips + up * b.torso;
				p.head = p.shoulders + Unit(up + right * headTilt) * 0.6F;

				const V shoulderR = p.shoulders + right * 0.4F;
				const V shoulderL = p.shoulders - right * 0.4F;
				const auto reach = [&](V shoulder, V at) {
					return shoulder + Unit(at - shoulder) * b.arm;
				};
				const auto hang = [&](V shoulder, float side) {
					return reach(shoulder, shoulder + V{side * 0.3F + 0.15F * sway, 0.15F, -1.0F});
				};
				p.handR = hang(shoulderR, 1.0F);
				p.handL = hang(shoulderL, -1.0F);

				// põe a mão em `at`, com o braço `rightArm` se ele ainda existir
				const auto clutch = [&](bool rightArm, V at) {
					if (rightArm ? !hasR : !hasL)
						rightArm = !rightArm;
					(rightArm ? p.handR : p.handL) = reach(rightArm ? shoulderR : shoulderL, at);
				};

				const float wx = b.woundX;
				switch (kind) {
					case Kind::ArmLost: // a outra mão no coto
						clutch(!hasR, (hasR ? shoulderL : shoulderR) + chest * 0.3F);
						break;
					case Kind::Kneel: // o braço do lado oposto cruza o peito
						clutch(wx < 0.0F, p.hips + up * (b.torso * b.woundY)
						                    + right * (wx * 0.35F) + chest * 0.3F);
						break;
					case Kind::HeadClutch: {
						const bool rightArm = wx >= 0.0F;
						clutch(rightArm, p.head + right * (wx * 0.25F) + chest * 0.2F);
						// o outro braço se debate
						const float side = rightArm ? -1.0F : 1.0F;
						(rightArm ? p.handL : p.handR) =
						  reach(rightArm ? shoulderL : shoulderR,
						        p.shoulders + V{side * 0.9F, 0.6F + 0.3F * shake, 0.4F * sway});
						break;
					}
					case Kind::FallBack:
						p.handR = reach(shoulderR, shoulderR + V{0.5F, 0.8F, 0.3F + 0.2F * shake});
						p.handL = reach(shoulderL, shoulderL + V{-0.5F, 0.8F, 0.3F - 0.2F * shake});
						break;
					case Kind::Crawl: {
						const float s = std::sin(t * 4.5F);
						p.handR = reach(shoulderR, shoulderR + V{0.3F, 0.7F + 0.5F * s, -0.35F});
						p.handL = reach(shoulderL, shoulderL + V{-0.3F, 0.7F - 0.5F * s, -0.35F});
						break;
					}
					case Kind::Hop: {
						const bool rightSide = (b.lost & 8) != 0;
						clutch(rightSide, p.hips + right * (rightSide ? 0.25F : -0.25F)
						                    - V{0.0F, 0.0F, 0.15F});
						break;
					}
					default: break;
				}

				// Sem joelhos no modelo: a perna é uma vara. Com o quadril baixo o pé
				// fica no chão atrás do corpo, o que lê como ajoelhado.
				const auto foot = [&](float side) {
					const float drop = std::min(p.hips.z - lift, b.leg);
					const float back = std::sqrt(std::max(b.leg * b.leg - drop * drop, 0.0F));
					const float dir = lean < -0.6F ? 1.0F : -1.0F; // caindo de costas
					return p.hips + V{side, dir * back, -drop};
				};
				p.footR = foot((b.lost & 16) ? -0.15F : 0.0F);
				p.footL = foot((b.lost & 8) ? 0.15F : 0.0F);
				// a perna que não existe mais fica recolhida, para não enroscar no chão
				if (b.lost & 8)
					p.footR = p.hips - front * 0.2F;
				if (b.lost & 16)
					p.footL = p.hips - front * 0.2F;

				p.speed = speed;
				p.strength = Ease(0.0F, 0.15F, t) * 0.5F + 0.5F;
				p.strength *= 1.0F - Ease(duration - 0.5F, duration, t);
				return p;
			}
		} // namespace bsanim
	} // namespace client
} // namespace spades
