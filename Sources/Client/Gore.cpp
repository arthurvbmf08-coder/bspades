/*
 This file is part of OpenSpades.
 OpenSpades is free software: you can redistribute it and/or modify it under the terms of
 the GNU General Public License as published by the Free Software Foundation, either
 version 3 of the License, or (at your option) any later version.
 */
#include <algorithm>
#include <cmath>
#include <map>

#include <Core/FileManager.h>
#include <Core/IStream.h>
#include <Core/Settings.h>
#include <Core/VoxelModel.h>

#include "BSpadesGore.h"
#include "Gore.h"
#include "GoreCarve.h"
#include "IRenderer.h"

SPADES_SETTING(cg_bsGoreLevel);

namespace spades {
	namespace client {
		namespace gore {
			namespace {
				Handle<IModel> cube;
				std::map<std::string, Handle<IModel>> bloodyModels;
				std::map<std::string, Handle<IModel>> woundedModels;
				std::map<std::string, Handle<VoxelModel>> cleanModels;

				Handle<VoxelModel> LoadModel(const std::string& path) {
					auto stream = FileManager::OpenForReading(path.c_str());
					return VoxelModel::LoadKV6(*stream);
				}

				/** Finds the voxel the mark belongs to; returns its index in the model. */
				int PlaceWound(Wound& w, VoxelModel& m, const Matrix4& matrix, const AABB3& bounds) {
					const Vector3 size = MakeVector3(static_cast<float>(m.GetWidth()),
						static_cast<float>(m.GetHeight()), static_cast<float>(m.GetDepth()));

					// the shot, in voxel coordinates
					Vector3 origin, dir;
					if (!w.placed) {
						const Matrix4 inv = matrix.Inversed();
						origin = (inv * (w.hitPos - w.dir * 2.0F)).GetXYZ() - bounds.min;
						dir = ((inv * w.hitPos).GetXYZ() - bounds.min - origin).Normalize();
					}

					int best = -1;
					float bestScore = 1.0E9F;
					Vector3 bestPos = MakeVector3(0.0F, 0.0F, 0.0F);
					for (int x = 0; x < m.GetWidth(); x++)
					for (int y = 0; y < m.GetHeight(); y++)
					for (int z = 0; z < m.GetDepth(); z++) {
						if (!m.IsSolid(x, y, z))
							continue;
						const Vector3 p = MakeVector3(x + 0.5F, y + 0.5F, z + 0.5F);
						float score;
						if (w.placed) {
							score = (p - w.frac * size).GetSquaredLength();
						} else {
							// the first voxel on the line of fire, or else the closest to it
							const float along = Vector3::Dot(p - origin, dir);
							const float off = (p - origin - dir * along).GetLength();
							score = off < 0.8F ? along : 1.0E5F + off;
						}
						if (score < bestScore) {
							bestScore = score;
							best = (x + y * m.GetWidth()) * m.GetDepth() + z;
							bestPos = p;
						}
					}

					if (best >= 0 && !w.placed) {
						for (int i = 0; i < 3; i++)
							w.frac[i] = bestPos[i] / size[i];
						w.localDir = dir;
						w.placed = true;
					}
					return best;
				}

				/** Draws a box of the given size centered at `pos`, in the space of `m`. */
				void Box(IRenderer& r, const Matrix4& m, const Vector3& pos, const Vector3& size,
				         const Vector3& color) {
					if (!cube)
						return;
					const AABB3 b = cube->GetBoundingBox();
					const Vector3 c = (b.min + b.max) * 0.5F;
					const Vector3 ext = b.max - b.min;

					ModelRenderParam param;
					param.customColor = color;
					param.drawOutline = false;
					param.matrix = m * Matrix4::Translate(pos)
						* Matrix4::Scale(size.x / ext.x, size.y / ext.y, size.z / ext.z)
						* Matrix4::Translate(-c);
					r.RenderModel(*cube, param);
				}

				unsigned int Hash(int x, int y, int z) {
					unsigned int h = x * 73856093U ^ y * 19349663U ^ z * 83492791U;
					h ^= h >> 13;
					h *= 0x5bd1e995U;
					return h ^ (h >> 15);
				}
			} // namespace

			void Init(IRenderer& r) {
				auto model = Handle<VoxelModel>::New(1, 1, 1);
				model->SetSolid(0, 0, 0, 0); // black voxels take the custom color
				model->SetOrigin(MakeVector3(-0.5F, -0.5F, -0.5F));
				cube = r.CreateModel(*model);
				bloodyModels.clear();
				woundedModels.clear();
				cleanModels.clear();
			}

			void Shutdown() {
				cube = {};
				bloodyModels.clear();
				woundedModels.clear();
				cleanModels.clear();
			}

			void RenderWounded(IRenderer& r, IModel& model, const ModelRenderParam& param,
			                   const std::string& path, std::vector<Wound>* wounds, int partMask) {
				IModel* drawn = &model;

				if ((int)cg_bsGoreLevel >= 1 && wounds) {
					try {
						const bool holes = bsgore::HasHoles(cg_bsGoreLevel);
						std::vector<Carving> carvings;
						for (Wound& w : *wounds) {
							if (!(partMask & (1 << w.part)) || w.friendly)
								continue;
							Handle<VoxelModel>& clean = cleanModels[path];
							if (!clean)
								clean = LoadModel(path);
							const int index = PlaceWound(w, *clean, param.matrix, model.GetBoundingBox());
							if (index < 0)
								continue;

							Carving c;
							c.hole = holes ? w.hole : Wound::Mark;
							c.part = w.part;
							c.z = index % clean->GetDepth();
							const int xy = index / clean->GetDepth();
							c.x = xy % clean->GetWidth();
							c.y = xy / clean->GetWidth();
							c.through = holes && w.through;
							// the shot, snapped to the closest axis of the model
							const Vector3 d = w.localDir;
							c.axis = fabsf(d.x) > fabsf(d.y) ? (fabsf(d.x) > fabsf(d.z) ? 0 : 2)
							                                 : (fabsf(d.y) > fabsf(d.z) ? 1 : 2);
							c.sign = d[c.axis] < 0.0F ? -1 : 1;
							carvings.push_back(c);
						}

						if (!carvings.empty()) {
							// marks first, then small to big holes, so the big ones win
							std::stable_sort(carvings.begin(), carvings.end(),
								[](const Carving& a, const Carving& b) { return a.hole < b.hole; });

							std::string key = path;
							for (const Carving& c : carvings) {
								key += ":" + std::to_string(c.x) + "," + std::to_string(c.y) + ","
									+ std::to_string(c.z) + "," + std::to_string(c.hole);
								if (c.hole != Wound::Mark)
									key += "," + std::to_string(c.axis * c.sign) + (c.through ? "t" : "");
							}

							if (woundedModels.size() > 512)
								woundedModels.clear();
							Handle<IModel>& painted = woundedModels[key];
							if (!painted) {
								Handle<VoxelModel> m = LoadModel(path);
								Carve(*m, carvings);
								painted = r.CreateModel(*m);
							}
							drawn = painted.GetPointerOrNull();
						}
					} catch (const std::exception&) {
						// draw the clean model
					}
				}

				r.RenderModel(*drawn, param);
			}

			void PlaceWounds(IModel& model, const Matrix4& matrix, const std::string& path,
			                 std::vector<Wound>& wounds, int partMask) {
				try {
					for (Wound& w : wounds) {
						if (w.placed || w.friendly || !(partMask & (1 << w.part)))
							continue;
						Handle<VoxelModel>& clean = cleanModels[path];
						if (!clean)
							clean = LoadModel(path);
						PlaceWound(w, *clean, matrix, model.GetBoundingBox());
					}
				} catch (const std::exception&) {
					// sem o modelo, a marca é posicionada depois
				}
			}

			void DrawStump(IRenderer& r, const Vector3& pos, const Vector3& dir) {
				if ((int)cg_bsGoreLevel < 2)
					return;

				const Vector3 up = fabsf(dir.z) > 0.9F ? MakeVector3(1, 0, 0) : MakeVector3(0, 0, 1);
				const Vector3 a = Vector3::Cross(dir, up).Normalize();
				const Vector3 b = Vector3::Cross(dir, a);
				const Matrix4 m = Matrix4::FromAxis(a, b, dir, pos);

				const Vector3 flesh = MakeVector3(0.45F, 0.02F, 0.02F);
				const Vector3 meat = MakeVector3(0.65F, 0.12F, 0.12F);
				const Vector3 bone = MakeVector3(0.9F, 0.86F, 0.72F);

				// raw flesh covering the cut, with ragged pieces around it
				Box(r, m, MakeVector3(0, 0, 0.0F), MakeVector3(0.26F, 0.26F, 0.1F), flesh);
				Box(r, m, MakeVector3(0.1F, 0.05F, 0.08F), MakeVector3(0.09F, 0.09F, 0.13F), meat);
				Box(r, m, MakeVector3(-0.08F, 0.08F, 0.06F), MakeVector3(0.08F, 0.08F, 0.1F), flesh);
				Box(r, m, MakeVector3(-0.04F, -0.1F, 0.09F), MakeVector3(0.07F, 0.07F, 0.15F), meat);
				// the bone, with a splintered tip
				Box(r, m, MakeVector3(0, 0, 0.16F), MakeVector3(0.09F, 0.09F, 0.3F), bone);
				Box(r, m, MakeVector3(0.025F, 0.02F, 0.34F), MakeVector3(0.04F, 0.04F, 0.08F), bone);
			}

			Handle<IModel> GetBloodyModel(IRenderer& r, const std::string& path) {
				const auto cached = bloodyModels.find(path);
				if (cached != bloodyModels.end())
					return cached->second;

				Handle<IModel> result;
				try {
					Handle<VoxelModel> m = LoadModel(path);
					const Vector3 origin = m->GetOrigin();
					const bool spade = path.find("/Spade/") != std::string::npos;

					// distance from the grip to the farthest voxel
					float reach = 0.0F;
					for (int x = 0; x < m->GetWidth(); x++)
					for (int y = 0; y < m->GetHeight(); y++)
					for (int z = 0; z < m->GetDepth(); z++) {
						if (m->IsSolid(x, y, z))
							reach = std::max(reach, (MakeVector3(x, y, z) + origin).GetLength());
					}

					for (int x = 0; x < m->GetWidth(); x++)
					for (int y = 0; y < m->GetHeight(); y++)
					for (int z = 0; z < m->GetDepth(); z++) {
						if (!m->IsSolid(x, y, z))
							continue;
						// the blade gets soaked, a gun only gets splashes
						unsigned int chance = 28;
						if (spade) {
							const float d = (MakeVector3(x, y, z) + origin).GetLength();
							chance = d > reach * 0.55F ? 75 : 6;
						}
						if (Hash(x / 2, y / 2, z / 2) % 100 >= chance)
							continue;
						const uint32_t red = 75 + Hash(x, y, z) % 60;
						uint32_t& color = m->GetColor(x, y, z);
						color = (color & 0xff000000U) | red;
					}
					result = r.CreateModel(*m);
				} catch (const std::exception&) {
					// keep the clean model
				}
				bloodyModels[path] = result;
				return result;
			}
		} // namespace gore
	} // namespace client
} // namespace spades
