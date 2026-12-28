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

			static constexpr float kLife = 8.0F; // segundos até sumir

			std::vector<Drop> drops;
			std::mt19937 rng{std::random_device{}()};

			float Rand(float a, float b) {
				return std::uniform_real_distribution<float>(a, b)(rng);
			}

		public:
			void Spawn() {
				// manchas principais, nas laterais para não tampar a mira
				for (int i = 0; i < 14; i++) {
					float x = Rand(0.02F, 0.35F);
					if (i % 2)
						x = 1.0F - x;
					float y = Rand(0.0F, 0.6F);
					float size = Rand(0.015F, 0.04F);
					drops.push_back({x, y, size, 0.0F, Rand(0.02F, 0.09F), 0.0F, kLife});

					// respingos em volta, que não escorrem
					for (int j = 0; j < 6; j++)
						drops.push_back({x + Rand(-0.04F, 0.04F), y + Rand(-0.06F, 0.06F),
						                 Rand(0.003F, 0.01F), 0.0F, 0.0F, 0.0F, kLife});
				}
				if (drops.size() > 300)
					drops.erase(drops.begin(), drops.end() - 300);
			}

			void Clear() { drops.clear(); }

			void Update(float dt) {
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
				for (const auto& d : drops) {
					float a = std::min(1.0F, (d.life - d.age) / 2.0F) * 0.8F;
					float x = d.x * sw, y = d.y * sh, s = d.size * sh;
					// impacto: a mancha "estoura" do centro nos primeiros 0,12 s
					float grow = std::min(1.0F, 0.3F + d.age / 0.12F * 0.7F);
					x += s * (1.0F - grow) * 0.5F;
					y += s * (1.0F - grow) * 0.5F;
					s *= grow;

					// rastro
					r.SetColorAlphaPremultiplied(MakeVector4(0.35F * a, 0, 0, a) * 0.7F);
					r.DrawImage(nullptr, AABB2(x + s * 0.3F, y - d.trail * sh,
					                           s * 0.4F, d.trail * sh));

					// gota (formato de cruz, para não parecer um quadrado)
					r.SetColorAlphaPremultiplied(MakeVector4(0.5F * a, 0, 0, a));
					r.DrawImage(nullptr, AABB2(x, y + s * 0.2F, s, s * 0.6F));
					r.DrawImage(nullptr, AABB2(x + s * 0.2F, y, s * 0.6F, s));
				}
			}
		};
	} // namespace client
} // namespace spades
