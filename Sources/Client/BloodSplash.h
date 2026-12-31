#pragma once

#include <algorithm>
#include <random>
#include <vector>

#include "IRenderer.h"
#include <Core/Math.h>

namespace spades {
	namespace client {
		// Sangue em "pixels" que bate na tela e escorre. Não precisa de textura.
		class BloodSplash {
			struct Drop {
				float x, y;          // fração da tela (0..1)
				float size;          // fração da altura da tela
				float trail, speed;  // rastro e velocidade (frações da altura)
				float age, life;
			};

			static constexpr float kLife = 8.0F;         // segundos até sumir
			static constexpr float kResidueLife = 20.0F; // sujeirinhas do nível 5
			static constexpr std::size_t kMaxDrops = 3000;

			std::vector<Drop> drops;
			float veil = 0.0F;     // vermelhidão da tela toda (alpha)
			float veilFade = 0.0F; // alpha por segundo
			std::mt19937 rng{std::random_device{}()};

			float Rand(float a, float b) {
				return std::uniform_real_distribution<float>(a, b)(rng);
			}

		public:
			/** `level` vai de 1 (poucos respingos) a 5 (tela quase toda vermelha). */
			void Spawn(int level) {
				const int i = std::min(std::max(level, 1), 5) - 1;
				static const int kBlobs[] = {14, 24, 34, 60, 90};
				static const int kSpecks[] = {6, 8, 9, 12, 14};
				static const float kSize[] = {1.0F, 1.15F, 1.25F, 1.65F, 2.2F};
				// até onde as manchas avançam a partir das laterais (0,5 = o meio)
				static const float kSide[] = {0.35F, 0.37F, 0.40F, 0.50F, 0.50F};
				static const float kBottom[] = {0.6F, 0.65F, 0.7F, 0.9F, 1.0F};
				static const float kVeil[] = {0.0F, 0.0F, 0.0F, 0.2F, 0.75F};
				static const float kVeilTime[] = {1.0F, 1.0F, 1.0F, 4.0F, 7.0F};

				for (int n = 0; n < kBlobs[i]; n++) {
					float x = Rand(0.02F, kSide[i]);
					if (n % 2)
						x = 1.0F - x;
					float y = Rand(0.0F, kBottom[i]);
					float size = Rand(0.015F, 0.04F) * kSize[i];
					drops.push_back({x, y, size, 0.0F, Rand(0.02F, 0.09F), 0.0F, kLife});

					// respingos em volta, que não escorrem
					for (int j = 0; j < kSpecks[i]; j++)
						drops.push_back({x + Rand(-0.04F, 0.04F), y + Rand(-0.06F, 0.06F),
						                 Rand(0.003F, 0.01F), 0.0F, 0.0F, 0.0F, kLife});
				}
				// o que sobra na tela depois que o resto escorre
				if (i == 4) {
					for (int n = 0; n < 450; n++)
						drops.push_back({Rand(0.0F, 1.0F), Rand(0.0F, 1.0F), Rand(0.002F, 0.007F),
						                 0.0F, 0.0F, 0.0F, kResidueLife * Rand(0.6F, 1.0F)});
				}
				if (drops.size() > kMaxDrops)
					drops.erase(drops.begin(), drops.end() - kMaxDrops);

				if (kVeil[i] > veil) {
					veil = kVeil[i];
					veilFade = kVeil[i] / kVeilTime[i];
				}
			}

			void Clear() {
				drops.clear();
				veil = 0.0F;
			}

			void Update(float dt) {
				veil = std::max(0.0F, veil - veilFade * dt);
				for (auto& d : drops) {
					d.age += dt;
					if (d.age > 0.25F) { // fica parado um instante antes de escorrer
						d.y += d.speed * dt;
						d.trail += d.speed * dt;
						d.speed *= std::max(0.0F, 1.0F - 0.5F * dt);
					}
				}
				drops.erase(std::remove_if(drops.begin(), drops.end(),
				                           [](const Drop& d) { return d.age >= d.life; }),
				            drops.end());
			}

			void Draw(IRenderer& r) {
				float sw = r.ScreenWidth(), sh = r.ScreenHeight();
				if (veil > 0.0F) {
					r.SetColorAlphaPremultiplied(MakeVector4(0.4F * veil, 0, 0, veil));
					r.DrawImage(nullptr, AABB2(0.0F, 0.0F, sw, sh));
				}
				for (const auto& d : drops) {
					float a = std::min(1.0F, (d.life - d.age) / 2.0F) * 0.8F;
					float x = d.x * sw, y = d.y * sh, s = d.size * sh;
					// impacto: a mancha "estoura" do centro nos primeiros 0,12 s
					float grow = std::min(1.0F, 0.3F + d.age / 0.12F * 0.7F);
					x += s * (1.0F - grow) * 0.5F;
					y += s * (1.0F - grow) * 0.5F;
					s *= grow;

					// rastro
					if (d.trail > 0.0F) {
						r.SetColorAlphaPremultiplied(MakeVector4(0.35F * a, 0, 0, a) * 0.7F);
						r.DrawImage(nullptr, AABB2(x + s * 0.3F, y - d.trail * sh,
						                           s * 0.4F, d.trail * sh));
					}

					// gota (formato de cruz, para não parecer um quadrado)
					r.SetColorAlphaPremultiplied(MakeVector4(0.5F * a, 0, 0, a));
					r.DrawImage(nullptr, AABB2(x, y + s * 0.2F, s, s * 0.6F));
					r.DrawImage(nullptr, AABB2(x + s * 0.2F, y, s * 0.6F, s));
				}
			}
		};
	} // namespace client
} // namespace spades
