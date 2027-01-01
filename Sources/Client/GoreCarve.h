/*
 This file is part of OpenSpades.
 OpenSpades is free software: you can redistribute it and/or modify it under the terms of
 the GNU General Public License as published by the Free Software Foundation, either
 version 3 of the License, or (at your option) any later version.
 */
#pragma once

// Fura os voxels de um modelo. Usa só o formato do modelo, então vale para qualquer skin.
#include <algorithm>
#include <cmath>
#include <vector>

#include <Core/VoxelModel.h>

#include "Gore.h"

namespace spades {
	namespace client {
		namespace gore {
			/** A wound already placed on a voxel of the model. */
			struct Carving {
				Wound::Hole hole;
				Wound::Part part;
				int x, y, z;
				int axis, sign; // direction of the shot
				bool through;
				bool living;
			};

			namespace carve {
				inline unsigned int Noise(int x, int y, int z) {
					unsigned int h = x * 73856093U ^ y * 19349663U ^ z * 83492791U;
					h ^= h >> 13;
					h *= 0x5bd1e995U;
					return h ^ (h >> 15);
				}

				// 0x00BBGGRR, como nos kv6 carregados
				inline uint32_t Rgb(uint32_t r, uint32_t g, uint32_t b) {
					return r | (g << 8) | (b << 16);
				}
				inline uint32_t Blood(unsigned int n) { return Rgb(60 + n % 40, 0, 0); }
				inline uint32_t Flesh(unsigned int n) {
					if (n % 5 == 0)
						return Rgb(175, 45, 45); // carne viva
					if (n % 11 == 0)
						return Rgb(200, 150, 105); // gordura
					return Rgb(100 + n % 45, 8, 10);
				}
				inline uint32_t Bone(unsigned int n) {
					return n % 4 == 0 ? Rgb(196, 176, 140) : Rgb(228, 218, 186);
				}

				inline uint32_t Socket() { return Rgb(8, 8, 8); } // fundo das órbitas e da boca

				// Crânio (do Head.kv6 do crânio): 0 fora, 1 osso, 2 preto, 3 interior.
				// Uma linha por (z, y), cada caractere é um x; a frente é o lado +y.
				enum SkullVoxel { SkullOutside, SkullBone, SkullCavity, SkullInside };

				inline SkullVoxel Skull(const int* p, const int* size) {
					constexpr int kSize[3] = {6, 5, 4};
					static const char* const rows[] = {
						"011110", "011110", "011110", "011110", "000000",
						"111111", "123321", "102201", "101101", "000000",
						"011110", "013310", "023320", "011110", "000000",
						"011110", "011110", "012210", "010010", "010010",
					};
					int s[3];
					for (int i = 0; i < 3; i++) {
						// uma camada de pele por fora, quando a cabeça é grande o bastante
						const int skin = size[i] > kSize[i] ? 1 : 0;
						const int inner = size[i] - 2 * skin, q = p[i] - skin;
						if (q < 0 || q >= inner)
							return SkullOutside;
						s[i] = (2 * q + 1) * kSize[i] / (2 * inner);
					}
					return static_cast<SkullVoxel>(rows[s[2] * kSize[1] + s[1]][s[0]] - '0');
				}

				inline void Paint(VoxelModel& m, int x, int y, int z, uint32_t rgb) {
					if (m.IsSolid(x, y, z))
						m.SetSolid(x, y, z, rgb);
				}

				/** Removes a voxel and turns what it uncovers into flesh. */
				inline void Remove(VoxelModel& m, int x, int y, int z, bool bloodOnly = false) {
					if (!m.IsSolid(x, y, z))
						return;
					m.SetAir(x, y, z);
					const int n[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
					                     {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
					for (const auto& o : n) {
						const int a = x + o[0], b = y + o[1], c = z + o[2];
						if (!m.IsSolid(a, b, c))
							continue;
						// ossos já expostos continuam ossos
						const uint32_t old = m.GetColor(a, b, c) & 0xffffffU;
						if (old == Rgb(228, 218, 186) || old == Rgb(196, 176, 140) || old == Socket())
							continue;
						const unsigned int h = Noise(a, b, c);
						Paint(m, a, b, c, bloodOnly ? Blood(h) : Flesh(h));
					}
				}

				/** The voxels a shot on a living player cannot break. */
				using Bones = std::vector<char>;

				inline std::size_t Index(const VoxelModel& m, const int* p) {
					return (static_cast<std::size_t>(p[0]) * m.GetHeight() + p[1]) * m.GetDepth() + p[2];
				}
				inline bool IsBone(const VoxelModel& m, const Bones* bones, const int* p) {
					return bones && (*bones)[Index(m, p)];
				}

				/** Skull in the head, ribs and spine in the torso, one bone along each limb. */
				inline Bones FindBones(const VoxelModel& m, Wound::Part part) {
					const int size[3] = {m.GetWidth(), m.GetHeight(), m.GetDepth()};
					Bones bones(static_cast<std::size_t>(size[0]) * size[1] * size[2], 0);
					int p[3];

					if (part == Wound::Head || part == Wound::Torso) {
						for (p[0] = 0; p[0] < size[0]; p[0]++)
						for (p[1] = 0; p[1] < size[1]; p[1]++)
						for (p[2] = 0; p[2] < size[2]; p[2]++) {
							if (part == Wound::Head) {
								bones[Index(m, p)] = Skull(p, size) == SkullBone;
								continue;
							}
							// costelas logo abaixo da pele, na frente e atrás; a espinha atrás
							const bool rib = (p[1] == 1 || p[1] == size[1] - 2) && p[2] % 2 == 0
								&& p[2] < size[2] * 2 / 3 && p[0] > 0 && p[0] < size[0] - 1;
							const bool spine = p[0] == size[0] / 2 && p[1] == 1;
							bones[Index(m, p)] = rib || spine;
						}
						return bones;
					}

					// o modelo com os dois braços juntos é largo e aponta para a frente (+y)
					const bool pair = (part == Wound::ArmRight || part == Wound::ArmLeft) && size[0] >= 8;
					int axis = 2;
					for (int i = 0; i < 2; i++) {
						if (size[i] > size[axis])
							axis = i;
					}
					if (pair)
						axis = 1;
					const int u = (axis + 1) % 3, v = (axis + 2) % 3;

					// em cada fatia, o osso é o voxel mais perto do centro
					for (int slice = 0; slice < size[axis]; slice++)
					for (int half = 0; half < (pair ? 2 : 1); half++) {
						const auto visit = [&](auto f) {
							p[axis] = slice;
							for (p[u] = 0; p[u] < size[u]; p[u]++)
							for (p[v] = 0; p[v] < size[v]; p[v]++) {
								if (pair && (p[0] >= size[0] / 2) != (half == 1))
									continue;
								if (m.IsSolid(p[0], p[1], p[2]))
									f();
							}
						};
						float sumU = 0.0F, sumV = 0.0F;
						int count = 0;
						visit([&] {
							sumU += p[u];
							sumV += p[v];
							count++;
						});
						if (count < 3)
							continue; // fino demais para ter osso
						float best = 1.0E9F;
						std::size_t bone = 0;
						visit([&] {
							const float du = p[u] - sumU / count, dv = p[v] - sumV / count;
							if (du * du + dv * dv < best) {
								best = du * du + dv * dv;
								bone = Index(m, p);
							}
						});
						bones[bone] = 1;
					}
					return bones;
				}

				/** Where the surface is, going into the model along `axis` from outside. */
				inline int Surface(const VoxelModel& m, const int* at, int axis, int sign, int size) {
					int p[3] = {at[0], at[1], at[2]};
					for (int i = sign > 0 ? 0 : size - 1; i >= 0 && i < size; i += sign) {
						p[axis] = i;
						if (m.IsSolid(p[0], p[1], p[2]))
							return i;
					}
					return -1;
				}

				/** Digs `depth` voxels from the surface, always leaving the last one. */
				inline void Dig(VoxelModel& m, const int* at, int axis, int sign, int size, int depth,
				                bool bloodOnly, const Bones* bones) {
					const int dims[3] = {m.GetWidth(), m.GetHeight(), m.GetDepth()};
					for (int i = 0; i < 3; i++) {
						if (i != axis && (at[i] < 0 || at[i] >= dims[i]))
							return;
					}
					int p[3] = {at[0], at[1], at[2]};
					const int first = Surface(m, p, axis, sign, size);
					if (first < 0)
						return;
					int thick = 0;
					for (p[axis] = first; p[axis] >= 0 && p[axis] < size && m.IsSolid(p[0], p[1], p[2]);
					     p[axis] += sign)
						thick++;
					depth = std::min(depth, thick - 1);
					depth = std::max(depth, 0);
					int done = 0;
					for (; done < depth; done++) {
						p[axis] = first + sign * done;
						if (IsBone(m, bones, p))
							break;
						Remove(m, p[0], p[1], p[2], bloodOnly);
					}
					p[axis] = first + sign * done;
					// o fundo do furo: o osso à mostra ou sangue
					Paint(m, p[0], p[1], p[2],
					      IsBone(m, bones, p) ? Bone(Noise(p[0], p[1], p[2])) : Blood(0));
				}

				/** Removes the whole run of solid voxels that starts at `at` or just after it. */
				inline void Pierce(VoxelModel& m, const int* at, int axis, int sign, int size,
				                   bool bloodOnly, const Bones* bones) {
					int p[3] = {at[0], at[1], at[2]};
					bool inside = false;
					for (; p[axis] >= 0 && p[axis] < size; p[axis] += sign) {
						if (m.IsSolid(p[0], p[1], p[2])) {
							inside = true;
							if (IsBone(m, bones, p)) {
								Paint(m, p[0], p[1], p[2], Bone(Noise(p[0], p[1], p[2])));
								break;
							}
							Remove(m, p[0], p[1], p[2], bloodOnly);
						} else if (inside) {
							break;
						}
					}
				}

				/** Small hole: only the voxel that was hit, or a tunnel through the part. */
				inline void Smg(VoxelModel& m, const Carving& c, const Bones* bones) {
					const int size[3] = {m.GetWidth(), m.GetHeight(), m.GetDepth()};
					int p[3] = {c.x, c.y, c.z};
					if (!c.through) {
						Remove(m, p[0], p[1], p[2], true);
						// o fundo do furo
						p[c.axis] += c.sign;
						Paint(m, p[0], p[1], p[2], Blood(0));
						return;
					}
					// de fora a fora, a partir de onde o tiro entrou
					Pierce(m, p, c.axis, c.sign, size[c.axis], true, bones);
				}

				/** Up to 4 or 5 voxels deep, never coming out on the other side. */
				inline void ShotgunCross(VoxelModel& m, const Carving& c, const Bones* bones) {
					const int size[3] = {m.GetWidth(), m.GetHeight(), m.GetDepth()};
					const int u = (c.axis + 1) % 3, v = (c.axis + 2) % 3;
					const int arms[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
					for (const auto& arm : arms) {
						int p[3] = {c.x, c.y, c.z};
						p[u] += arm[0];
						p[v] += arm[1];
						const int depth = 4 + static_cast<int>(Noise(p[0], p[1], p[2]) % 2);
						Dig(m, p, c.axis, c.sign, size[c.axis], depth, true, bones);
					}
				}

				/**
				 * Four voxels wide, sinking towards the middle; only the voxel that was
				 * hit goes all the way through.
				 */
				inline void RifleEntry(VoxelModel& m, const Carving& c, const Bones* bones) {
					const int size[3] = {m.GetWidth(), m.GetHeight(), m.GetDepth()};
					const int u = (c.axis + 1) % 3, v = (c.axis + 2) % 3;
					for (int i = -1; i <= 2; i++)
					for (int j = -1; j <= 2; j++) {
						const bool sideI = i == -1 || i == 2, sideJ = j == -1 || j == 2;
						if ((sideI && sideJ) || (i == 0 && j == 0))
							continue; // cantos fora; o centro fica por último
						int p[3] = {c.x, c.y, c.z};
						p[u] += i;
						p[v] += j;
						Dig(m, p, c.axis, c.sign, size[c.axis], sideI || sideJ ? 1 : 3, false, bones);
					}
					int p[3] = {c.x, c.y, c.z};
					Pierce(m, p, c.axis, c.sign, size[c.axis], false, bones);
				}

				/** Ribs across a cavity, one voxel above its floor. */
				inline bool IsRib(int x, int z, float centerX) {
					return z % 2 == 0 && fabsf(x + 0.5F - centerX) > 0.6F;
				}

				/** The whole chest torn open: ribs, flesh and blood. */
				inline void Chest(VoxelModel& m, const Carving& c) {
					const int w = m.GetWidth(), h = m.GetHeight(), d = m.GetDepth();
					// entra pelo lado de onde veio o tiro (de frente, se veio de lado)
					// (a frente do modelo é o lado +y)
					const int dy = (c.axis == 1 && c.sign > 0) ? 1 : -1;
					const float cx = w * 0.5F;
					const int x0 = w > 4 ? 1 : 0, x1 = w - x0;
					const int z0 = d > 4 ? 1 : 0, z1 = d - std::max(1, d / 5);

					struct Voxel { int x, y, z; };
					std::vector<Voxel> ribs;
					for (int x = x0; x < x1; x++)
					for (int z = z0; z < z1; z++) {
						// bordas rasgadas
						const bool edge = x == x0 || x == x1 - 1 || z == z0 || z == z1 - 1;
						if (edge && Noise(x, 7, z) % 3 == 0)
							continue;

						int y = dy > 0 ? 0 : h - 1;
						while (y >= 0 && y < h && !m.IsSolid(x, y, z))
							y += dy;
						if (y < 0 || y >= h)
							continue;

						int thick = 0;
						while (m.IsSolid(x, y + dy * thick, z))
							thick++;
						const int depth = std::min(std::max(1, thick / 2), thick - 1);
						if (depth < 1) { // fino demais para abrir: só pinta
							Paint(m, x, y, z, IsRib(x, z, cx) ? Bone(Noise(x, y, z)) : Flesh(Noise(x, y, z)));
							continue;
						}
						for (int i = 0; i < depth; i++)
							Remove(m, x, y + dy * i, z);
						if (IsRib(x, z, cx))
							ribs.push_back({x, y + dy * (depth - 1), z});
					}
					for (const Voxel& v : ribs)
						m.SetSolid(v.x, v.y, v.z, Bone(Noise(v.x, v.y, v.z)));
				}

				/** A deep wound around the voxel: medium (rifle) or big (shotgun). */
				inline void Cavity(VoxelModel& m, const Carving& c) {
					const int size[3] = {m.GetWidth(), m.GetHeight(), m.GetDepth()};
					const bool big = c.hole == Wound::ShotgunHole;
					const bool torso = c.part == Wound::Torso;
					const bool head = c.part == Wound::Head;
					const bool limb = !torso && !head;

					int longAxis = 2;
					for (int i = 0; i < 2; i++) {
						if (size[i] > size[longAxis])
							longAxis = i;
					}

					float semi[3];
					for (int i = 0; i < 3; i++) {
						if (big) // a maior parte do membro
							semi[i] = head ? size[i] * 0.5F
								: (i == longAxis ? size[i] * 0.3F : size[i] * 0.75F);
						else
							semi[i] = head ? size[longAxis] * 0.3F
								: torso ? size[0] * 0.23F : size[longAxis] * 0.14F;
						semi[i] = std::max(semi[i], 1.2F);
					}

					float center[3] = {c.x + 0.5F, c.y + 0.5F, c.z + 0.5F};
					center[c.axis] += c.sign * 0.4F;

					// no torso só há osso quando o tiro pega no meio, onde estão as costelas
					const bool ribs = torso && fabsf(c.x + 0.5F - size[0] * 0.5F) <= size[0] * 0.2F;

					const auto isCore = [&](const int* p) {
						for (int i = 0; i < 3; i++) {
							if (i != longAxis && p[i] != size[i] / 2 && !(size[i] <= 2))
								return false;
						}
						return true;
					};
					const auto distance = [&](const int* p) {
						float sum = 0.0F;
						for (int i = 0; i < 3; i++) {
							const float v = (p[i] + 0.5F - center[i]) / semi[i];
							sum += v * v;
						}
						return sum;
					};

					struct Voxel { int x, y, z; };
					std::vector<Voxel> bones, sockets, brain;
					int p[3];
					for (p[0] = 0; p[0] < size[0]; p[0]++)
					for (p[1] = 0; p[1] < size[1]; p[1]++)
					for (p[2] = 0; p[2] < size[2]; p[2]++) {
						if (!m.IsSolid(p[0], p[1], p[2]))
							continue;
						const unsigned int h = Noise(p[0], p[1], p[2]);
						const float d = distance(p);
						const SkullVoxel skull = head ? Skull(p, size) : SkullOutside;
						if (skull == SkullCavity && d <= 2.0F) {
							// o fundo das órbitas e da boca fica preto, para dar profundidade
							sockets.push_back({p[0], p[1], p[2]});
						} else if (d <= 0.85F + (h % 100) * 0.004F) {
							if (limb && isCore(p))
								bones.push_back({p[0], p[1], p[2]}); // o osso do membro fica
							else if (skull == SkullBone) // a carne sai, o crânio fica
								bones.push_back({p[0], p[1], p[2]});
							else if (skull == SkullInside)
								brain.push_back({p[0], p[1], p[2]});
							else
								Remove(m, p[0], p[1], p[2]);
						} else if (d <= 2.2F && h % 3 != 0) {
							Paint(m, p[0], p[1], p[2], Blood(h)); // um pouco de dano em volta
						}
					}

					// o fundo da ferida no tórax: costelas
					if (ribs) {
						for (p[0] = 0; p[0] < size[0]; p[0]++)
						for (p[1] = 0; p[1] < size[1]; p[1]++)
						for (p[2] = 0; p[2] < size[2]; p[2]++) {
							if (!m.IsSolid(p[0], p[1], p[2]) || distance(p) > 2.0F)
								continue;
							int front[3] = {p[0], p[1], p[2]};
							front[c.axis] -= c.sign;
							if (m.IsSolid(front[0], front[1], front[2]))
								continue; // não está à mostra
							if (p[2] % 2 == 0)
								bones.push_back({p[0], p[1], p[2]});
						}
					}
					// pintados depois de todos os cortes, para a carne não cobrir
					for (const Voxel& v : brain)
						Paint(m, v.x, v.y, v.z, Blood(Noise(v.x, v.y, v.z)));
					for (const Voxel& v : sockets)
						Paint(m, v.x, v.y, v.z, Socket());
					for (const Voxel& v : bones) {
						if (m.IsSolid(v.x, v.y, v.z))
							m.SetSolid(v.x, v.y, v.z, Bone(Noise(v.x, v.y, v.z)));
					}
				}
			} // namespace carve

			/**
			 * Põe as pálpebras numa cabeça já ferida: copia para `out` os voxels em que
			 * `blink` difere de `open`, só onde o gore não mexeu. `open` é a cabeça
			 * antes dos ferimentos (com o mesmo sangue de `out`).
			 */
			inline void CloseEyes(VoxelModel& out, const VoxelModel& open, const VoxelModel& blink) {
				const Vector3 offset = open.GetOrigin() - blink.GetOrigin();
				const int dx = static_cast<int>(floorf(offset.x + 0.5F));
				const int dy = static_cast<int>(floorf(offset.y + 0.5F));
				const int dz = static_cast<int>(floorf(offset.z + 0.5F));

				const auto untouched = [&](int x, int y, int z) {
					if (out.IsSolid(x, y, z) != open.IsSolid(x, y, z))
						return false;
					return !open.IsSolid(x, y, z) || out.GetColor(x, y, z) == open.GetColor(x, y, z);
				};

				struct Change { int x, y, z; bool solid; uint32_t color; };
				std::vector<Change> changes; // aplicadas no fim, para não afetar o teste
				for (int x = 0; x < open.GetWidth(); x++)
				for (int y = 0; y < open.GetHeight(); y++)
				for (int z = 0; z < open.GetDepth(); z++) {
					const bool was = open.IsSolid(x, y, z);
					const bool is = blink.IsSolid(x + dx, y + dy, z + dz);
					if ((!was && !is) || !untouched(x, y, z))
						continue;
					const uint32_t color = is ? blink.GetColor(x + dx, y + dy, z + dz) : 0;
					if (was && is && color == open.GetColor(x, y, z))
						continue;
					// pálpebra saliente não pode sobrar flutuando sobre um ferimento
					if (!was && !(untouched(x - 1, y, z) && untouched(x + 1, y, z) &&
					              untouched(x, y - 1, z) && untouched(x, y + 1, z) &&
					              untouched(x, y, z - 1) && untouched(x, y, z + 1)))
						continue;
					changes.push_back({x, y, z, is, color});
				}
				for (const Change& c : changes) {
					if (c.solid)
						out.SetSolid(c.x, c.y, c.z, c.color);
					else
						out.SetAir(c.x, c.y, c.z);
				}
			}

			/** Applies the wounds to the model, which gets modified. */
			inline void Carve(VoxelModel& m, const std::vector<Carving>& list) {
				// os ossos saem do modelo ainda inteiro
				carve::Bones found;
				for (const Carving& c : list) {
					if (c.living) {
						found = carve::FindBones(m, c.part);
						break;
					}
				}
				for (const Carving& c : list) {
					const carve::Bones* bones = c.living ? &found : nullptr;
					switch (c.hole) {
						case Wound::Mark: // dried dark red
							carve::Paint(m, c.x, c.y, c.z, carve::Rgb(0x48, 0x04, 0));
							break;
						case Wound::SmgHole: carve::Smg(m, c, bones); break;
						case Wound::ShotgunCross: carve::ShotgunCross(m, c, bones); break;
						case Wound::RifleEntry: carve::RifleEntry(m, c, bones); break;
						case Wound::RifleHole: carve::Cavity(m, c); break;
						case Wound::ShotgunHole:
							if (c.part == Wound::Torso)
								carve::Chest(m, c);
							else
								carve::Cavity(m, c);
							break;
					}
				}
			}
		} // namespace gore
	} // namespace client
} // namespace spades
