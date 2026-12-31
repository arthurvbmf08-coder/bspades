// BSpades: a mesma poça clássica (disco de borda ondulada), mas "dobrada" sobre o
// terreno: o que passaria da quina desce pela parede. Só lógica, sem depender do jogo.
#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace spades {
	namespace client {
		namespace bsfold {
			constexpr int kRes = 32;          // mesma resolução do modelo clássico
			constexpr float kMaxDrop = 8.0F;  // blocos que o sangue desce

			/** Retângulo fino encostado em um bloco. `face`: 0:+x 1:-x 2:+y 3:-y 4:chão. */
			struct Quad {
				int face;
				float min[3], max[3]; // no eixo da face, min == max (a superfície)
			};

			struct Pool {
				std::vector<Quad> quads;
				bool flat = true; // coube inteira no chão: desenhe o disco clássico
			};

			/** O contorno de `MakePoolModel`, em unidades de raio. */
			inline bool InShape(float x, float y) {
				const float a = std::atan2(y, x);
				const float edge = 0.82F + 0.11F * std::sin(a * 3.0F) + 0.07F * std::sin(a * 7.0F + 1.0F);
				return x * x + y * y < edge * edge;
			}

			template <class Solid>
			Pool Fold(float cx, float cy, int z, float radius, float angle, Solid solid) {
				Pool pool;
				if (radius <= 0.0F)
					return pool;

				const float h = radius * 2.0F / kRes;
				const auto block = [](float v) { return static_cast<int>(std::floor(v)); };
				const auto ground = [&](float x, float y, int level) {
					return solid(block(x), block(y), level);
				};
				const auto floorAt = [&](float x, float y, int level) {
					return ground(x, y, level) && !ground(x, y, level - 1);
				};

				// (face, superfície) -> células (a, b) nos outros dois eixos, em múltiplos de h
				std::map<std::pair<int, int>, std::set<std::pair<int, int>>> cells;
				const auto key = [](float plane) { return static_cast<int>(std::lround(plane * 1024.0F)); };
				const auto index = [h](float v) { return static_cast<int>(std::floor(v / h)); };
				const auto paintFloor = [&](float x, float y, int level) {
					cells[{4, key(static_cast<float>(level))}].insert({index(x), index(y)});
				};

				const float ca = std::cos(angle), sa = std::sin(angle);
				for (int i = -kRes / 2; i < kRes / 2; i++)
				for (int j = -kRes / 2; j < kRes / 2; j++) {
					const float ox = (i + 0.5F) * h, oy = (j + 0.5F) * h;
					if (!InShape((ox * ca + oy * sa) / radius, (oy * ca - ox * sa) / radius))
						continue;

					const float tx = cx + ox, ty = cy + oy;
					const int steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(ox * ox + oy * oy) / h)));
					float x = cx, y = cy;
					bool done = false;
					for (int s = 1; s <= steps && !done; s++) {
						const float nx = cx + ox * s / steps, ny = cy + oy * s / steps;
						if (ground(nx, ny, z - 1)) { // parede acima do chão: o sangue para
							pool.flat = false;
							done = true;
						} else if (ground(nx, ny, z)) {
							x = nx;
							y = ny;
						} else { // passou da quina: o resto do caminho vira descida
							pool.flat = false;
							done = true;
							const int axis = block(nx) != block(x) ? 0 : 1;
							const float out = (axis ? oy : ox) > 0.0F ? 1.0F : -1.0F;
							const float from = axis ? y : x;
							const float edge = out > 0.0F ? std::floor(from) + 1.0F : std::floor(from);
							const float inside = edge - out * 0.001F, outside = edge + out * 0.001F;
							// mantém a posição lateral, para o contorno não se deformar
							float lat = axis ? tx : ty;
							const auto isLedge = [&](float l) {
								return axis ? floorAt(l, inside, z) && !ground(l, outside, z)
								            : floorAt(inside, l, z) && !ground(outside, l, z);
							};
							if (!isLedge(lat))
								lat = axis ? nx : ny;
							if (!isLedge(lat))
								break;

							const float over = std::fabs((axis ? ty : tx) - edge);
							const auto below = [&](int level) {
								return axis ? ground(lat, outside, level) : ground(outside, lat, level);
							};
							const auto behind = [&](int level) {
								return axis ? ground(lat, inside, level) : ground(inside, lat, level);
							};
							float depth = 0.0F;
							while (depth < std::min(over, kMaxDrop)) {
								const int level = block(z + depth + h * 0.5F);
								if (below(level) || !behind(level))
									break;
								depth += h;
							}
							const float drip = std::min(over, depth);
							if (drip > 0.0F) {
								const int face = axis * 2 + (out > 0.0F ? 1 : 0);
								const float mid = z + std::max(drip - h * 0.5F, h * 0.5F);
								cells[{face, key(edge)}].insert({index(lat), index(mid)});
							}
							// chegou ao chão de baixo e ainda sobrou: continua para fora
							const int landing = block(z + depth + h * 0.5F);
							if (over > depth && below(landing)) {
								const float away = edge + out * std::max(over - depth, h * 0.5F);
								const float fx = axis ? lat : away, fy = axis ? away : lat;
								if (floorAt(fx, fy, landing))
									paintFloor(fx, fy, landing);
							}
						}
					}
					if (!done)
						paintFloor(x, y, z);
				}

				// junta as células em retângulos, para desenhar poucas peças
				for (const auto& plane : cells) {
					const int face = plane.first.first;
					const float surface = plane.first.second / 1024.0F;
					std::set<std::pair<int, int>> left = plane.second;
					while (!left.empty()) {
						const int a = left.begin()->first, b = left.begin()->second;
						int b2 = b + 1, a2 = a + 1;
						while (left.count({a, b2}))
							b2++;
						for (;; a2++) {
							bool full = true;
							for (int k = b; k < b2 && full; k++)
								full = left.count({a2, k}) != 0;
							if (!full)
								break;
						}
						for (int m = a; m < a2; m++)
							for (int k = b; k < b2; k++)
								left.erase({m, k});

						const int u = face < 2 ? 1 : 0, v = face == 4 ? 1 : 2, w = face / 2;
						Quad q;
						q.face = face;
						q.min[u] = a * h;
						q.max[u] = a2 * h;
						q.min[v] = b * h;
						q.max[v] = b2 * h;
						q.min[w] = q.max[w] = surface;
						pool.quads.push_back(q);
					}
				}
				return pool;
			}
		} // namespace bsfold
	} // namespace client
} // namespace spades
