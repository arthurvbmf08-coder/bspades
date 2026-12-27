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

#include "Gore.h"
#include "IRenderer.h"

SPADES_SETTING(cg_blood);

namespace spades {
	namespace client {
		namespace gore {
			namespace {
				Handle<IModel> cube;
				std::map<std::string, Handle<IModel>> bloodyModels;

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
			}

			void Shutdown() {
				cube = {};
				bloodyModels.clear();
			}

			void DrawWounds(IRenderer& r, std::vector<Wound>& wounds, Wound::Part part,
			                const Matrix4& matrix, IModel& model) {
				if (!cg_blood)
					return;

				const AABB3 bounds = model.GetBoundingBox();
				const Vector3 size = bounds.max - bounds.min;

				for (Wound& w : wounds) {
					if (w.part != part)
						continue;

					if (!w.placed) {
						// follow the shot from outside until it enters the bounds of the model
						const Matrix4 inv = matrix.Inversed();
						const Vector3 o = (inv * (w.hitPos - w.dir * 2.0F)).GetXYZ();
						const Vector3 d = (inv * w.hitPos).GetXYZ()
							- (inv * (w.hitPos - w.dir)).GetXYZ();
						float enter = -1.0E9F;
						int face = 0;
						for (int i = 0; i < 3; i++) {
							if (fabsf(d[i]) < 1.0E-5F)
								continue;
							const float plane = d[i] > 0.0F ? bounds.min[i] : bounds.max[i];
							const float t = (plane - o[i]) / d[i];
							if (t > enter) {
								enter = t;
								face = i;
							}
						}
						const Vector3 p = o + d * std::max(enter, 0.0F);
						for (int i = 0; i < 3; i++)
							w.frac[i] = Clamp((p[i] - bounds.min[i]) / size[i], 0.05F, 0.95F);
						w.frac[face] = d[face] > 0.0F ? 0.0F : 1.0F;
						w.normal = MakeVector3(0.0F, 0.0F, 0.0F);
						w.normal[face] = d[face] > 0.0F ? -1.0F : 1.0F;
						w.placed = true;
					}

					Vector3 p;
					for (int i = 0; i < 3; i++)
						p[i] = bounds.min[i] + size[i] * w.frac[i];

					Box(r, matrix, p, MakeVector3(1.6F, 1.6F, 1.6F), MakeVector3(0.4F, 0.01F, 0.01F));
					Box(r, matrix, p + w.normal * 0.6F, MakeVector3(0.7F, 0.7F, 0.7F),
					    MakeVector3(0.06F, 0.0F, 0.0F));
				}
			}

			void DrawStump(IRenderer& r, const Vector3& pos, const Vector3& dir) {
				if (!cg_blood)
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
					auto stream = FileManager::OpenForReading(path.c_str());
					Handle<VoxelModel> m = VoxelModel::LoadKV6(*stream);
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
