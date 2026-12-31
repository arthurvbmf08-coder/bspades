// Manchas de sangue na água. Só lógica, sem depender do jogo nem do renderizador.
#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

#include "WaterStain.h"

namespace spades {
	namespace client {
		namespace bsgore {
			class WaterBlood {
				static constexpr float kSpreadSpeed = 1.0F; // blocos/s
				static constexpr float kRiseTime = 2.0F;    // s até a cor cheia
				static constexpr float kHoldTime = 6.0F;    // s sem sangue novo antes de sumir
				static constexpr float kFadeTime = 15.0F;   // s
				static constexpr float kMergeDist = 1.5F;   // blocos
				static constexpr std::size_t kMaxStains = 128;

				struct Source {
					WaterStain stain;
					float maxRadius;
					float idle;
				};
				std::vector<Source> sources;

			public:
				void Clear() { sources.clear(); }

				/** Há algo sangrando na água em (x, y); `radius` é até onde a mancha cresce. */
				void Feed(float x, float y, float radius) {
					for (Source& s : sources) {
						const float dx = s.stain.x - x, dy = s.stain.y - y;
						if (dx * dx + dy * dy < kMergeDist * kMergeDist) {
							s.maxRadius = std::max(s.maxRadius, radius);
							s.idle = 0.0F;
							return;
						}
					}
					if (sources.size() >= kMaxStains)
						sources.erase(sources.begin());
					sources.push_back({{x, y, 0.8F, 0.0F}, radius, 0.0F});
				}

				void Update(float dt) {
					for (Source& s : sources) {
						s.idle += dt;
						if (s.idle < kHoldTime) {
							s.stain.radius = std::min(s.stain.radius + kSpreadSpeed * dt, s.maxRadius);
							s.stain.strength = std::min(s.stain.strength + dt / kRiseTime, 1.0F);
						} else {
							s.stain.strength -= dt / kFadeTime;
						}
					}
					sources.erase(std::remove_if(sources.begin(), sources.end(),
					                             [](const Source& s) { return s.stain.strength <= 0.0F; }),
					              sources.end());
				}

				std::vector<WaterStain> GetStains() const {
					std::vector<WaterStain> out;
					out.reserve(sources.size());
					for (const Source& s : sources)
						out.push_back(s.stain);
					return out;
				}
			};
		} // namespace bsgore
	} // namespace client
} // namespace spades
