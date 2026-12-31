/*
 This file is part of OpenSpades.

 OpenSpades is free software: you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation, either version 3 of the License, or
 (at your option) any later version.

 OpenSpades is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.

 You should have received a copy of the GNU General Public License
 along with OpenSpades.  If not, see <http://www.gnu.org/licenses/>.
 */

#include <algorithm>
#include <cmath>

#include <Core/Settings.h>
#include <Core/VoxelModel.h>

#include "BSpadesConfig.h"
#include "Client.h"
#include "GameMap.h"
#include "IRenderer.h"
#include "ParticleSpriteEntity.h"
#include "Player.h"
#include "StumpEffects.h"
#include "World.h"

SPADES_SETTING(cg_bsGoreLevel);
SPADES_SETTING(cg_particles);
DEFINE_SPADES_SETTING(cg_bsPoolLifetime, "120");
DEFINE_SPADES_SETTING(cg_bsGibLifetime, "120");
DEFINE_SPADES_SETTING(cg_bsPoolFlow, "1");
DEFINE_SPADES_SETTING(cg_bsFootprints, "1");

namespace spades {
	namespace client {
		namespace {
			constexpr float kSpurtTime = 4.0F;      // s
			constexpr float kSpurtInterval = 0.06F; // s
			constexpr float kPoolDelay = 0.6F;      // s, lets the body fall first
			constexpr float kPoolGrowTime = 6.0F;   // s
			constexpr float kPoolFadeTime = 3.0F;   // s, the pool shrinks away
			constexpr float kPoolMaxRadius = 1.2F;  // blocks
			constexpr int kPoolResolution = 32;     // voxels
			constexpr std::size_t kMaxStumps = 256;
			constexpr float kWaterLevel = 63.0F;
			constexpr float kCell = 1.0F / bsflow::kSub;
			constexpr std::size_t kMaxFlowPools = 64;
			constexpr std::size_t kMaxFootprints = 400;
			constexpr float kFootprintLife = 60.0F; // s

			/** Um cubo sólido, achatado na hora de desenhar. */
			Handle<VoxelModel> MakeTileModel() {
				auto model = Handle<VoxelModel>::New(4, 4, 4);
				for (int x = 0; x < 4; x++)
				for (int y = 0; y < 4; y++)
				for (int z = 0; z < 4; z++)
					model->SetSolid(x, y, z, 0);
				model->SetOrigin(MakeVector3(-2.0F, -2.0F, -2.0F));
				return model;
			}

			/** A flat blob with a wavy edge. */
			Handle<VoxelModel> MakePoolModel() {
				auto model = Handle<VoxelModel>::New(kPoolResolution, 1, kPoolResolution);
				const float half = kPoolResolution * 0.5F;
				for (int x = 0; x < kPoolResolution; x++)
				for (int y = 0; y < kPoolResolution; y++) {
					const float dx = x + 0.5F - half, dy = y + 0.5F - half;
					const float a = atan2f(dy, dx);
					const float edge = half * (0.82F + 0.11F * sinf(a * 3.0F) + 0.07F * sinf(a * 7.0F + 1.0F));
					if (dx * dx + dy * dy < edge * edge)
						model->SetSolid(x, 0, y, 0);
				}
				model->SetOrigin(MakeVector3(-half, 0.0F, -half));
				return model;
			}

			/** Is there ground with free space above at the whole rim of the pool? */
			bool IsSupported(GameMap& map, const Vector3& p, float radius) {
				const int z = static_cast<int>(floorf(p.z + 0.5F));
				for (int i = 0; i < 8; i++) {
					const float a = static_cast<float>(i) * kTwoPi / 8.0F;
					const int x = static_cast<int>(floorf(p.x + cosf(a) * radius));
					const int y = static_cast<int>(floorf(p.y + sinf(a) * radius));
					if (!map.IsSolidWrapped(x, y, z) || map.IsSolidWrapped(x, y, z - 1))
						return false;
				}
				return true;
			}
		} // namespace

		StumpEffects::StumpEffects(Client& client)
			: client{client},
			  poolModel{client.GetRenderer().CreateModel(*MakePoolModel())},
			  meat{client, poolModel, kPoolResolution} {
			tileModel = client.GetRenderer().CreateModel(*MakeTileModel());
			gore::Init(client.GetRenderer());
		}

		StumpEffects::~StumpEffects() { gore::Shutdown(); }

		void StumpEffects::Add(const Corpse& corpse, int parts) {
			if ((int)cg_bsGoreLevel < 1)
				return;

			for (int bit = Corpse::PartHead; bit <= Corpse::PartTorso; bit <<= 1) {
				if (!(parts & bit))
					continue;

				Stump s{};
				s.corpse = corpse.GetSerial();
				s.part = static_cast<Corpse::BodyPart>(bit);
				s.pos = corpse.GetStumpPosition(s.part);
				s.angle = SampleRandomFloat() * kTwoPi;
				stumps.push_back(s);
			}

			while (stumps.size() > kMaxStumps)
				stumps.pop_front();
		}

		void StumpEffects::Spurt(const Stump& s, const Vector3& bodyCenter) {
			if (!cg_particles || (int)cg_bsGoreLevel < 2)
				return;

			Vector3 out = s.pos - bodyCenter;
			if (out.GetSquaredLength() > 0.01F)
				out = out.Normalize();
			out.z -= 0.8F; // z grows downwards

			// pulses like a heartbeat and gets weaker
			const float strength = (1.0F - s.age / kSpurtTime) * (0.6F + 0.4F * sinf(s.age * 9.0F));

			Handle<IImage> img = client.GetRenderer().RegisterWhiteImage();
			for (int i = 0; i < 3; i++) {
				auto ent = stmp::make_unique<ParticleSpriteEntity>(
					client, img, MakeVector4(0.3F, 0.0F, 0.0F, 1.0F));
				ent->SetTrajectory(s.pos, (out + RandomVector() * 0.25F) * (2.0F + 6.0F * strength));
				ent->SetRadius(0.08F + 0.08F * SampleRandomFloat());
				ent->SetLifeTime(1.2F, 0.0F, 0.3F);
				ent->SetBlockHitAction(BlockHitAction::Delete);
				client.AddLocalEntity(std::move(ent));
			}
		}

		void StumpEffects::Burst(const Vector3& pos, Corpse::BodyPart part) {
			const bool leg = part == Corpse::PartLegRight || part == Corpse::PartLegLeft;
			meat.Spawn(pos, (leg ? 6 : 4) + SampleRandomInt(0, 2));

			if (!cg_particles)
				return;

			Handle<IImage> img = client.GetRenderer().RegisterWhiteImage();
			// drops thrown in every direction
			for (int i = 0; i < 48; i++) {
				auto ent = stmp::make_unique<ParticleSpriteEntity>(
					client, img, MakeVector4(0.35F, 0.0F, 0.0F, 1.0F));
				Vector3 vel = RandomVector() * (4.0F + 7.0F * SampleRandomFloat());
				vel.z -= 3.0F;
				ent->SetTrajectory(pos, vel);
				ent->SetRadius(0.06F + 0.14F * SampleRandomFloat());
				ent->SetLifeTime(1.5F, 0.0F, 0.3F);
				ent->SetBlockHitAction(BlockHitAction::Delete);
				client.AddLocalEntity(std::move(ent));
			}
			// a short red mist where the limb was
			for (int i = 0; i < 10; i++) {
				auto ent = stmp::make_unique<ParticleSpriteEntity>(
					client, img, MakeVector4(0.4F, 0.01F, 0.0F, 0.6F));
				ent->SetTrajectory(pos, RandomVector() * 2.5F, 3.0F, 0.15F);
				ent->SetRotation(SampleRandomFloat() * kTwoPi);
				ent->SetRadius(0.3F, 0.8F);
				ent->SetLifeTime(0.45F, 0.0F, 0.3F);
				client.AddLocalEntity(std::move(ent));
			}
		}

		void StumpEffects::TryMakePool(Stump& s, float maxDrop) {
			GameMap& map = *client.GetWorld()->GetMap();

			const int x = static_cast<int>(floorf(s.pos.x));
			const int y = static_cast<int>(floorf(s.pos.y));
			int z = static_cast<int>(floorf(s.pos.z));
			const int last = static_cast<int>(floorf(s.pos.z + maxDrop));
			while (z <= last && !map.IsSolidWrapped(x, y, z))
				z++;
			if (z > last || z >= static_cast<int>(kWaterLevel))
				return; // still in the air, or water

			s.hasPool = true;
			s.poolPos = MakeVector3(s.pos.x, s.pos.y, static_cast<float>(z));

			{
				s.tiles = bsflow::Flow(s.pos.x, s.pos.y, static_cast<float>(z), kPoolMaxRadius,
					[&map](int bx, int by, int bz) {
						return bz >= 0 && bz < static_cast<int>(kWaterLevel)
							&& map.IsSolidWrapped(bx, by, bz);
					});
				std::size_t pools = 0;
				for (auto it = stumps.rbegin(); it != stumps.rend(); ++it) {
					if (!it->tiles.empty() && ++pools > kMaxFlowPools)
						it->tiles.clear(); // as mais antigas viram clássicas
				}
			}

			// keep the pool from hanging over edges or going into walls
			s.poolRadius = kPoolMaxRadius;
			while (s.poolRadius > 0.3F && !IsSupported(map, s.poolPos, s.poolRadius))
				s.poolRadius -= 0.15F;
		}

		void StumpEffects::Update(float dt, const std::list<std::unique_ptr<Corpse>>& corpses) {
			if ((int)cg_bsGoreLevel < 1 || !client.GetWorld() || !client.GetWorld()->GetMap()) {
				Clear();
				return;
			}
			GameMap& map = *client.GetWorld()->GetMap();
			const float poolLifeTime = BSpadesLifetime((float)cg_bsPoolLifetime);
			meat.Update(dt, BSpadesLifetime((float)cg_bsGibLifetime));

			// membros decepados também arrastam sangue
			if ((int)cg_bsGoreLevel >= 2) {
				for (const auto& c : corpses) {
					c->ForEachSeveredLimb([this](const Vector3& cut, const Vector3&, Vector3& last,
					                             float& trail, float& blood) {
						meat.Drag(cut, last, trail, blood, 0.045F);
					});
				}
			}

			UpdateFootprints(dt);

			for (auto it = stumps.begin(); it != stumps.end();) {
				Stump& s = *it;
				s.age += dt;

				// the body is gone once the player respawns; the pool stays
				Corpse* corpse = nullptr;
				for (const auto& c : corpses) {
					if (c->GetSerial() == s.corpse)
						corpse = c.get();
				}

				if (corpse) {
					s.pos = corpse->GetStumpPosition(s.part);
					if (s.part != Corpse::PartTorso && s.age < kSpurtTime) {
						s.spurtTimer += dt;
						if (s.spurtTimer >= kSpurtInterval) {
							s.spurtTimer = 0.0F;
							Spurt(s, corpse->GetCenter());
						}
					}
				}

				if (!s.hasPool) {
					if (!corpse)
						TryMakePool(s, 6.0F);
					else if (s.age >= kPoolDelay)
						TryMakePool(s, 1.0F);
				} else {
					s.poolAge += dt;
				}

				// o bloco que segurava o sangue foi destruído
				const bool hadTiles = !s.tiles.empty();
				s.tiles.erase(std::remove_if(s.tiles.begin(), s.tiles.end(),
					[&map](const bsflow::Tile& t) {
						const int* d = bsflow::FaceDir(t.face);
						return !map.IsSolidWrapped(bsflow::Block(t.x + d[0]),
							bsflow::Block(t.y + d[1]), bsflow::Block(t.z + d[2]));
					}), s.tiles.end());

				const bool flowing = hadTiles && (int)cg_bsPoolFlow;
				const bool groundGone = flowing ? s.tiles.empty() : s.hasPool &&
					!map.IsSolidWrapped(static_cast<int>(floorf(s.poolPos.x)),
						static_cast<int>(floorf(s.poolPos.y)), static_cast<int>(s.poolPos.z));
				const bool done = s.hasPool ? s.poolAge >= poolLifeTime : !corpse;

				if (groundGone || done)
					it = stumps.erase(it);
				else
					++it;
			}
		}

		void StumpEffects::UpdateFootprints(float dt) {
			for (auto it = footprints.begin(); it != footprints.end();) {
				it->age += dt;
				const int x = static_cast<int>(floorf(it->print.x));
				const int y = static_cast<int>(floorf(it->print.y));
				if (it->age >= kFootprintLife || !client.GetWorld()->GetMap()->IsSolidWrapped(
						x, y, static_cast<int>(it->z)))
					it = footprints.erase(it);
				else
					++it;
			}
			if (!(int)cg_bsFootprints) {
				walkers.clear();
				footprints.clear();
				return;
			}

			World& world = *client.GetWorld();
			GameMap& map = *world.GetMap();
			for (std::size_t i = 0; i < world.GetNumPlayerSlots(); i++) {
				const int id = static_cast<int>(i);
				auto p = world.GetPlayer(static_cast<unsigned int>(i));
				if (!p || p->IsSpectator() || !p->IsAlive()) {
					walkers.erase(id); // renasce de pés limpos
					continue;
				}
				const Vector3 eye = p->GetEye();
				const float feet = eye.z + (p->GetInput().crouch ? 1.35F : 2.25F);
				const int floorZ = static_cast<int>(floorf(feet + 0.3F));
				const bool onGround = fabsf(feet - floorZ) < 0.35F && map.IsSolidWrapped(
					static_cast<int>(floorf(eye.x)), static_cast<int>(floorf(eye.y)), floorZ);

				// em cima de alguma poça? os dois pés e o centro
				bsfeet::Walker& walker = walkers[id];
				bool inBlood = false;
				if (onGround) {
					const int tz = floorZ * bsflow::kSub - 1;
					for (const Stump& s : stumps) {
						if (!s.hasPool || (s.poolPos - eye).GetSquaredLength2D() > 36.0F)
							continue;
						const float shown = 0.1F + 0.9F * sqrtf(Clamp(s.poolAge / kPoolGrowTime, 0.0F, 1.0F));
						bool hit = false;
						const bool flow = (int)cg_bsPoolFlow && !s.tiles.empty();
						for (const bsflow::Tile& t : s.tiles) {
							if (!flow)
								break;
							if (t.face == 4 && t.z == tz && t.order <= shown
								&& fabsf((t.x + 0.5F) * kCell - eye.x) < 0.3F
								&& fabsf((t.y + 0.5F) * kCell - eye.y) < 0.3F) {
								hit = true;
								break;
							}
						}
						if (!flow && s.poolPos.z == static_cast<float>(floorZ))
							hit = (s.poolPos - eye).GetSquaredLength2D() < s.poolRadius * s.poolRadius;
						if (hit) {
							inBlood = true;
							walker.Soak(s.corpse); // um corpo = uma poça
						}
					}
				}

				Footprint f{};
				if (walker.Move(eye.x, eye.y, onGround, inBlood, f.print)) {
					f.z = static_cast<float>(floorZ);
					// o pé pode estar além da borda do bloco
					if (map.IsSolidWrapped(static_cast<int>(floorf(f.print.x)),
							static_cast<int>(floorf(f.print.y)), floorZ)) {
						footprints.push_back(f);
						if (footprints.size() > kMaxFootprints)
							footprints.pop_front();
					}
				}
			}
		}

		void StumpEffects::DrawFootprints() {
			ModelRenderParam param;
			param.customColor = MakeVector3(0.42F, 0.02F, 0.01F);
			param.castShadow = false;
			param.drawOutline = false;

			for (const Footprint& f : footprints) {
				const float size = f.print.strength * Clamp((kFootprintLife - f.age) / 3.0F, 0.0F, 1.0F);
				param.matrix = Matrix4::Translate(f.print.x, f.print.y, f.z - 0.016F)
					* Matrix4::Rotate(MakeVector3(0, 0, 1), f.print.yaw)
					* Matrix4::Scale(0.34F * size / 4.0F, 0.24F * size / 4.0F, 0.02F / 4.0F);
				client.GetRenderer().RenderModel(*tileModel, param);
			}
		}

		void StumpEffects::Draw() {
			DrawFootprints();
			meat.Draw(BSpadesLifetime((float)cg_bsGibLifetime));

			ModelRenderParam param;
			param.customColor = MakeVector3(0.45F, 0.03F, 0.01F);
			param.castShadow = false;
			param.drawOutline = false;

			const float poolLifeTime = BSpadesLifetime((float)cg_bsPoolLifetime);
			for (const Stump& s : stumps) {
				if (!s.hasPool)
					continue;

				const float grow = Clamp(s.poolAge / kPoolGrowTime, 0.0F, 1.0F);
				const float fade = Clamp((poolLifeTime - s.poolAge) / kPoolFadeTime, 0.0F, 1.0F);
				if ((int)cg_bsPoolFlow && !s.tiles.empty()) {
					const float shown = 0.1F + 0.9F * sqrtf(grow);
					for (const bsflow::Tile& t : s.tiles) {
						if (t.order > shown)
							continue;
						const int* d = bsflow::FaceDir(t.face);
						const Vector3 n = MakeVector3((float)d[0], (float)d[1], (float)d[2]);
						const Vector3 center = MakeVector3(t.x + 0.5F, t.y + 0.5F, t.z + 0.5F) * kCell;
						Vector3 size = MakeVector3(kCell, kCell, kCell) * fade;
						(t.face < 2 ? size.x : t.face < 4 ? size.y : size.z) = 0.02F;
						const float lift = 0.012F + s.angle * 0.001F;
						param.matrix = Matrix4::Translate(center + n * (kCell * 0.5F - lift))
							* Matrix4::Scale(size.x / 4.0F, size.y / 4.0F, size.z / 4.0F);
						client.GetRenderer().RenderModel(*tileModel, param);
					}
					continue;
				}

				const float radius = s.poolRadius * (0.2F + 0.8F * sqrtf(grow)) * fade;
				const float scale = radius * 2.0F / kPoolResolution;

				// a small offset per pool, so overlapping pools do not flicker
				const float lift = 0.002F + s.angle * 0.001F;

				param.matrix = Matrix4::Translate(s.poolPos + MakeVector3(0.0F, 0.0F, -lift))
					* Matrix4::Rotate(MakeVector3(0, 0, 1), s.angle)
					* Matrix4::Scale(scale, scale, 1.0F / 64.0F)
					* Matrix4::Rotate(MakeVector3(1, 0, 0), -kHalfPi)
					* Matrix4::Translate(0.0F, -0.2F, 0.0F);
				client.GetRenderer().RenderModel(*poolModel, param);
			}
		}
	} // namespace client
} // namespace spades
