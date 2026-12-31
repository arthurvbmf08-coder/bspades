// BSpades: poça de sangue que escorre pelos blocos. Só lógica, sem depender do jogo.
#pragma once

#include <algorithm>
#include <cmath>
#include <queue>
#include <set>
#include <tuple>
#include <vector>

namespace spades {
	namespace client {
		namespace bsflow {
			constexpr int kSub = 4;              // células por bloco
			constexpr int kMaxFall = 12 * kSub;  // queda máxima de um fio de sangue

			/** Um quadrado de sangue encostado na face `face` de um bloco. */
			struct Tile {
				int x, y, z;  // célula (1/kSub de bloco), z cresce para baixo
				int face;     // 0:+x 1:-x 2:+y 3:-y 4:+z (chão)
				float order;  // 0..1, para a poça crescer
			};

			inline const int* FaceDir(int face) {
				static const int d[5][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}};
				return d[face];
			}

			inline int Block(int c) { return c >= 0 ? c / kSub : -((-c + kSub - 1) / kSub); }

			/**
			 * Espalha sangue a partir do chão em (`px`, `py`, `pz`). `radius` define a
			 * quantidade: a área é sempre a de um disco desse raio, no plano ou escorrendo.
			 * `solid(x, y, z)` diz se o bloco é sólido.
			 */
			template <class Solid>
			std::vector<Tile> Flow(float px, float py, float pz, float radius, Solid solid) {
				const auto full = [&solid](int x, int y, int z) {
					return solid(Block(x), Block(y), Block(z));
				};
				const int sx = static_cast<int>(std::floor(px * kSub));
				const int sy = static_cast<int>(std::floor(py * kSub));
				int sz = static_cast<int>(std::floor(pz * kSub)) - 1;

				std::vector<Tile> tiles;
				if (full(sx, sy, sz))
					return tiles;

				struct Node {
					float cost;
					int x, y, z, fall;
					bool operator<(const Node& o) const { return cost > o.cost; } // menor primeiro
				};
				std::priority_queue<Node> open;
				std::set<std::tuple<int, int, int>> seen;
				const auto push = [&](int x, int y, int z, float cost, int fall) {
					if (fall <= kMaxFall && !full(x, y, z))
						open.push(Node{cost, x, y, z, fall});
				};
				push(sx, sy, sz, 0.0F, 0);

				int budget = static_cast<int>(3.14159F * radius * radius * kSub * kSub + 0.5F);
				float last = 0.0F;
				while (budget > 0 && !open.empty()) {
					const Node n = open.top();
					open.pop();
					if (!seen.insert(std::make_tuple(n.x, n.y, n.z)).second)
						continue;

					const bool floor = full(n.x, n.y, n.z + 1);
					bool wet = false;
					for (int f = 0; f < 5; f++) {
						const int* d = FaceDir(f);
						// no chão não se pinta a parede do lado
						if ((floor && f != 4) || !full(n.x + d[0], n.y + d[1], n.z + d[2]))
							continue;
						tiles.push_back(Tile{n.x, n.y, n.z, f, n.cost});
						wet = true;
					}
					if (wet) {
						budget--;
						last = std::max(last, n.cost);
					}

					if (!floor) { // na parede ou no ar: só desce
						push(n.x, n.y, n.z + 1, n.cost + 0.6F, n.fall + 1);
						continue;
					}
					for (int f = 0; f < 4; f++) {
						const int* d = FaceDir(f);
						const int x = n.x + d[0], y = n.y + d[1];
						if (full(x, y, n.z))
							continue; // parede: o sangue não sobe
						const float dx = static_cast<float>(x - sx), dy = static_cast<float>(y - sy);
						const float cost = std::max(n.cost + 0.3F, std::sqrt(dx * dx + dy * dy));
						if (full(x, y, n.z + 1))
							push(x, y, n.z, cost, 0);
						else
							push(x, y, n.z + 1, cost, 1); // dobra a quina e escorre
					}
				}
				for (Tile& t : tiles)
					t.order = last > 0.0F ? std::min(t.order / last, 1.0F) : 0.0F;
				return tiles;
			}
		} // namespace bsflow
	} // namespace client
} // namespace spades
