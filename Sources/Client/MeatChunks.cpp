/*
 This file is part of OpenSpades.
 OpenSpades is free software: you can redistribute it and/or modify it under the terms of
 the GNU General Public License as published by the Free Software Foundation, either
 version 3 of the License, or (at your option) any later version.
 */
#include <algorithm>
#include <cmath>

#include <Core/Settings.h>
#include <Core/VoxelModel.h>

#include "Client.h"
#include "GameMap.h"
#include "IRenderer.h"
#include "MeatChunks.h"
#include "Player.h"
#include "World.h"

SPADES_SETTING(cg_bsPropCollision);

namespace spades {
	namespace client {
		namespace {
			constexpr float kGravity = 32.0F;
			constexpr float kStep = 1.0F / 60.0F;  // s
			constexpr float kWaterLevel = 63.0F;
			constexpr float kHalfHeight = 0.09F;   // blocos, do centro até o chão
			constexpr float kTouchRadius = 0.65F;  // distância horizontal de um esbarrão
			constexpr float kKickSpeed = 2.0F;     // u/s
			constexpr float kFriction = 5.0F;      // 1/s, ao deslizar
			constexpr float kSmearSpacing = 0.12F; // blocos entre manchas
			constexpr float kTrailLength = 7.0F;   // blocos de rastro que um pedaço consegue deixar
			constexpr float kPoolGrowTime = 2.5F;  // s
			constexpr float kFadeTime = 0.5F;      // s
			constexpr std::size_t kMaxChunks = 96;
			constexpr std::size_t kMaxSmears = 640;
			constexpr int kVariants = 4;

			constexpr uint32_t Color(uint32_t r, uint32_t g, uint32_t b) {
				return r | (g << 8) | (b << 16);
			}

			/** Um naco irregular: carne, gordura, sangue embaixo e às vezes um osso. */
			Handle<VoxelModel> MakeChunkModel(int variant) {
				constexpr int w = 8, h = 7, d = 5;
				auto model = Handle<VoxelModel>::New(w, h, d + 1);

				for (int x = 0; x < w; x++)
				for (int y = 0; y < h; y++)
				for (int z = 0; z < d; z++) {
					unsigned int n = (x * 73856093U) ^ (y * 19349663U) ^ (z * 83492791U)
						^ ((variant + 1) * 2654435761U);
					n ^= n >> 13;
					n *= 0x5bd1e995U;
					n ^= n >> 15;

					const float dx = (x + 0.5F - w * 0.5F) / (w * 0.5F);
					const float dy = (y + 0.5F - h * 0.5F) / (h * 0.5F);
					const float dz = (z + 0.5F - d * 0.5F) / (d * 0.5F);
					// elipsoide com a borda rasgada
					if (dx * dx + dy * dy + dz * dz > 0.75F + (n % 100) * 0.006F)
						continue;

					uint32_t color;
					if (z >= d - 2)
						color = Color(70 + n % 30, 0, 0); // ensanguentado por baixo
					else if ((x + variant * 2 + z) % 5 == 0 && n % 3 == 0)
						color = Color(205, 160, 110); // gordura
					else if (n % 4 == 0)
						color = Color(175, 45, 45); // carne viva
					else
						color = Color(115 + n % 35, 10, 12);
					model->SetSolid(x, y, z + 1, color);
				}

				if (variant % 2 == 0) { // um pedaço de osso saindo
					const uint32_t bone = Color(228, 218, 186);
					for (int x = 3; x < w; x++)
						model->SetSolid(x, 3, 2, bone);
					model->SetSolid(w - 1, 2, 2, bone);
					model->SetSolid(w - 1, 3, 1, bone);
				}

				model->SetOrigin(MakeVector3(-w * 0.5F, -h * 0.5F, -(d + 1) * 0.5F - 0.5F));
				return model;
			}

			bool Solid(GameMap& map, const Vector3& p) {
				const IntVector3 v = p.Floor();
				return map.ClipWorld(v.x, v.y, v.z);
			}

			/** Há chão com espaço livre em cima no ponto `p` (na face de cima do bloco)? */
			bool IsFloor(GameMap& map, float x, float y, float z) {
				const int ix = static_cast<int>(floorf(x)), iy = static_cast<int>(floorf(y));
				const int iz = static_cast<int>(floorf(z + 0.5F));
				return map.IsSolidWrapped(ix, iy, iz) && !map.IsSolidWrapped(ix, iy, iz - 1);
			}

			/** O maior raio até `radius` que não fica pendurado numa borda. */
			float FitRadius(GameMap& map, const Vector3& p, float radius) {
				for (; radius > 0.08F; radius -= 0.06F) {
					bool fits = true;
					for (int i = 0; i < 8 && fits; i++) {
						const float a = i * kTwoPi / 8.0F;
						fits = IsFloor(map, p.x + cosf(a) * radius, p.y + sinf(a) * radius, p.z);
					}
					if (fits)
						return radius;
				}
				return 0.0F;
			}
		} // namespace

		MeatChunks::MeatChunks(Client& client, Handle<IModel> poolModel, int poolResolution)
			: client{client}, poolModel{poolModel}, poolResolution{poolResolution} {
			for (int i = 0; i < kVariants; i++)
				models.push_back(client.GetRenderer().CreateModel(*MakeChunkModel(i)));
		}

		void MeatChunks::RemoveOwner(int owner) {
			chunks.erase(std::remove_if(chunks.begin(), chunks.end(),
			                            [owner](const Chunk& c) { return c.owner == owner; }),
			             chunks.end());
			smears.erase(std::remove_if(smears.begin(), smears.end(),
			                            [owner](const Smear& s) { return s.owner == owner; }),
			             smears.end());
		}

		void MeatChunks::Spawn(const Vector3& pos, int count, int owner) {
			GameMap& map = *client.GetWorld()->GetMap();

			for (int i = 0; i < count; i++) {
				Chunk c{};
				c.pos = pos + RandomVector() * 0.15F;
				if (Solid(map, c.pos))
					c.pos = pos;
				const float angle = SampleRandomFloat() * kTwoPi;
				const float speed = 1.5F + 3.5F * SampleRandomFloat();
				c.vel = MakeVector3(cosf(angle) * speed, sinf(angle) * speed,
				                    -3.0F - 5.0F * SampleRandomFloat());
				c.variant = SampleRandomInt(0, kVariants - 1);
				c.scale = 0.032F + 0.022F * SampleRandomFloat();
				c.yaw = SampleRandomFloat() * kTwoPi;
				c.blood = kTrailLength;
				c.id = nextId++;
				c.owner = owner;
				chunks.push_back(c);
			}

			while (BSpadesPropMode() != kBSpadesPropUnlimited && chunks.size() > kMaxChunks)
				chunks.pop_front();
		}

		void MeatChunks::Kick(Chunk& c) {
			if (!(int)cg_bsPropCollision)
				return;
			World& world = *client.GetWorld();
			for (std::size_t i = 0; i < world.GetNumPlayerSlots(); i++) {
				auto p = world.GetPlayer(static_cast<unsigned int>(i));
				if (!p || p->IsSpectator() || !p->IsAlive())
					continue;

				const Vector3 eye = p->GetEye();
				const float feet = eye.z + (p->GetInput().crouch ? 1.35F : 2.25F);
				if (c.pos.z < feet - 0.8F || c.pos.z > feet + 0.5F)
					continue;

				Vector3 away = MakeVector3(c.pos.x - eye.x, c.pos.y - eye.y, 0.0F);
				if (away.GetSquaredLength() >= kTouchRadius * kTouchRadius)
					continue;
				if (away.GetSquaredLength() < 0.0001F)
					away = MakeVector3(1.0F, 0.0F, 0.0F);
				away = away.Normalize();

				Vector3 playerVel = p->GetVelocity() * 32.0F;
				playerVel.z = 0.0F;
				// quem está parado em cima não fica chutando o pedaço para sempre
				if (playerVel.GetSquaredLength() < 0.25F)
					continue;
				const float speed = kKickSpeed + std::max(Vector3::Dot(playerVel, away), 0.0F);
				if (Vector3::Dot(c.vel, away) >= speed * 0.8F)
					continue;

				c.vel.x = away.x * speed;
				c.vel.y = away.y * speed;
				c.resting = false;
			}
		}

		bool MeatChunks::Hold(unsigned int id, const Vector3& pos, const Vector3& vel, bool held) {
			for (Chunk& c : chunks) {
				if (c.id != id)
					continue;
				if (!c.held && BSpadesFrozen(c.age))
					return false;
				c.pos = pos;
				c.vel = vel;
				c.held = held;
				c.resting = false;
				c.tumble = 0.0F;
				return true;
			}
			return false;
		}

		void MeatChunks::Settle(Chunk& c, GameMap& map) {
			c.vel = MakeVector3(0.0F, 0.0F, 0.0F);
			c.resting = true;
			if (c.pooled)
				return;

			// a poça fica onde o pedaço parou; o que sujou no voo não gasta o rastro
			c.pooled = true;
			c.blood = kTrailLength;
			c.poolPos = MakeVector3(c.pos.x, c.pos.y, floorf(c.pos.z + kHalfHeight + 0.5F));
			c.poolRadius = FitRadius(map, c.poolPos, c.scale * 9.0F);
			c.poolAge = 0.0F;
		}

		void MeatChunks::Move(Chunk& c, GameMap& map, float dt) {
			if (c.resting) {
				// o bloco embaixo foi destruído: volta a cair
				if (!Solid(map, c.pos + MakeVector3(0, 0, kHalfHeight + 0.05F)))
					c.resting = false;
				return;
			}

			c.vel.z += kGravity * dt;
			if (c.tumble != 0.0F || fabsf(c.vel.z) > 2.0F)
				c.tumble += 11.0F * dt;

			const Vector3 last = c.pos;

			for (int axis = 0; axis < 2; axis++) {
				Vector3 next = c.pos;
				next[axis] += c.vel[axis] * dt;
				if (Solid(map, next))
					c.vel[axis] *= -0.25F;
				else
					c.pos = next;
			}

			Vector3 next = c.pos;
			next.z += c.vel.z * dt;
			const Vector3 probe =
				next + MakeVector3(0, 0, c.vel.z > 0.0F ? kHalfHeight : -kHalfHeight);
			bool onGround = false;
			if (!Solid(map, probe)) {
				c.pos = next;
			} else if (c.vel.z < 0.0F) {
				c.vel.z = 0.0F; // teto
			} else {
				c.pos.z = floorf(probe.z) - kHalfHeight;
				onGround = true;
				if (c.vel.z > 3.0F) { // quica um pouco e perde velocidade
					c.vel.z *= -0.25F;
					c.vel.x *= 0.6F;
					c.vel.y *= 0.6F;
				} else {
					c.vel.z = 0.0F;
				}
				c.tumble = 0.0F;
			}

			if (!onGround)
				return;

			const float keep = expf(-kFriction * dt);
			c.vel.x *= keep;
			c.vel.y *= keep;

			// arrasta o sangue
			Vector3 from = last;
			Drag(c.pos, from, c.trail, c.blood, c.scale, c.owner);

			if (c.vel.GetSquaredLength() < 0.05F)
				Settle(c, map);
		}

		void MeatChunks::Drag(const Vector3& pos, Vector3& last, float& trail, float& blood,
		                      float scale, int owner) {
			GameMap& map = *client.GetWorld()->GetMap();
			const Vector3 moved = pos - last;
			last = pos;
			trail += moved.GetLength2D();
			if (trail < kSmearSpacing || blood <= 0.0F)
				return;

			// o chão logo abaixo; no ar não suja
			const int x = static_cast<int>(floorf(pos.x)), y = static_cast<int>(floorf(pos.y));
			int z = static_cast<int>(floorf(pos.z));
			const int lowest = static_cast<int>(floorf(pos.z + 0.3F));
			while (z <= lowest && !map.IsSolidWrapped(x, y, z))
				z++;
			if (z > lowest) {
				trail = 0.0F;
				return;
			}

			Smear s;
			s.pos = MakeVector3(pos.x, pos.y, static_cast<float>(z));
			s.angle = atan2f(moved.y, moved.x);
			s.length = trail * 1.6F + 0.08F; // sobrepostas, para o rastro ficar contínuo
			s.width = scale * (2.0F + 4.0F * blood / kTrailLength);
			s.age = 0.0F;
			s.owner = owner;
			if (FitRadius(map, s.pos, s.width * 0.5F) > 0.0F) {
				smears.push_back(s);
				if (BSpadesPropMode() != kBSpadesPropUnlimited && smears.size() > kMaxSmears)
					smears.pop_front();
			}
			blood -= trail;
			trail = 0.0F;
		}

		void MeatChunks::Update(float dt, float lifeTime) {
			GameMap& map = *client.GetWorld()->GetMap();

			for (auto it = chunks.begin(); it != chunks.end();) {
				Chunk& c = *it;
				if (!c.held && BSpadesFrozen(c.age)) {
					++it;
					continue;
				}
				c.age += dt;
				c.poolAge += dt;

				if (c.resting && !c.held)
					Kick(c);
				// passos curtos, para não atravessar blocos
				for (float left = c.held ? 0.0F : std::min(dt, 0.25F); left > 0.0F; left -= kStep)
					Move(c, map, std::min(left, kStep));

				if (c.poolRadius > 0.0F && !IsFloor(map, c.poolPos.x, c.poolPos.y, c.poolPos.z))
					c.poolRadius = 0.0F;

				const bool sank = c.pos.z >= kWaterLevel - kHalfHeight;
				if (sank)
					client.BleedIntoWater(c.pos, 2.0F);
				if (c.age >= lifeTime || sank)
					it = chunks.erase(it);
				else
					++it;
			}

			for (auto it = smears.begin(); it != smears.end();) {
				it->age += dt;
				if (BSpadesFrozen(it->age)) {
					++it;
					continue;
				}
				if (it->age >= lifeTime || !IsFloor(map, it->pos.x, it->pos.y, it->pos.z))
					it = smears.erase(it);
				else
					++it;
			}
		}

		void MeatChunks::DrawBlood(const Vector3& pos, float angle, float length, float width, float opacity) {
			ModelRenderParam param;
			param.customColor = MakeVector3(0.45F, 0.03F, 0.01F);
			param.castShadow = false;
			param.drawOutline = false;

			// um pequeno desnível por ângulo, para manchas sobrepostas não piscarem
			const float lift = 0.003F + fabsf(angle) * 0.001F;
			param.matrix = Matrix4::Translate(pos + MakeVector3(0.0F, 0.0F, -lift))
				* Matrix4::Rotate(MakeVector3(0, 0, 1), angle)
				* Matrix4::Scale(length / poolResolution, width / poolResolution, 1.0F / 64.0F)
				* Matrix4::Rotate(MakeVector3(1, 0, 0), -kHalfPi)
				* Matrix4::Translate(0.0F, -0.2F, 0.0F);
			if (opacity < 1.0F) {
				param.ghost = true;
				param.opacity = opacity;
			}
			client.GetRenderer().RenderModel(*poolModel, param);
		}

		void MeatChunks::Draw(float lifeTime) {
			const auto fade = [lifeTime](float age) {
				return Clamp((lifeTime - age) / kFadeTime, 0.0F, 1.0F);
			};
			const Vector3 eye = client.GetLastSceneDef().viewOrigin;
			const auto visible = [&eye](const Vector3& p) {
				return (p - eye).GetSquaredLength2D() <= FOG_DISTANCE_SQ;
			};

			for (const Smear& s : smears) {
				if (visible(s.pos))
					DrawBlood(s.pos, s.angle, s.length, s.width, fade(s.age));
			}

			for (const Chunk& c : chunks) {
				if (!visible(c.pos))
					continue;

				if (c.poolRadius > 0.0F) {
					const float grow = Clamp(c.poolAge / kPoolGrowTime, 0.0F, 1.0F);
					const float size = c.poolRadius * 2.0F * (0.35F + 0.65F * sqrtf(grow)) ;
					DrawBlood(c.poolPos, c.yaw, size, size, fade(c.age));
				}

				ModelRenderParam param;
				param.matrix = Matrix4::Translate(c.pos)
					* Matrix4::Rotate(MakeVector3(0, 0, 1), c.yaw)
					* Matrix4::Rotate(MakeVector3(1, 0, 0), c.tumble)
					* Matrix4::Scale(c.scale);
				if (fade(c.age) < 1.0F) {
					param.ghost = true;
					param.opacity = fade(c.age);
				}
				client.GetRenderer().RenderModel(*models[c.variant], param);
			}
		}
	} // namespace client
} // namespace spades
