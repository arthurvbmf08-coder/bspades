// Emotes: começar, cancelar, sincronizar com os outros e a câmera.
#include "Client.h"

#include <chrono>

#include "GameMap.h"
#include "IRenderer.h"
#include "Player.h"
#include "SmokeSpriteEntity.h"
#include "SocialWheel.h"
#include "Taunts.h"
#include "Weapon.h"
#include "World.h"
#include <Core/Settings.h>
#include <Core/Strings.h>

SPADES_SETTING(cg_bsTaunts);
DEFINE_SPADES_SETTING(cg_keyEmoteCamera, "x");

namespace spades {
	namespace client {
		namespace {
			const double emoteCameraLinger = 2.5; // segundos em 3ª pessoa depois do emote

			double EmoteNow() {
				return std::chrono::duration<double>(
				         std::chrono::steady_clock::now().time_since_epoch())
				  .count();
			}

			/** Parado, em pé e sem usar nada: só assim um emote começa ou continua. */
			bool IsIdle(Player& p) {
				const PlayerInput in = p.GetInput();
				const WeaponInput w = p.GetWeaponInput();
				return p.IsAlive() && !p.IsSpectator() && !in.moveForward && !in.moveBackward &&
				       !in.moveLeft && !in.moveRight && !in.jump && !in.crouch && !w.primary &&
				       !w.secondary && !(p.IsToolWeapon() && p.GetWeapon().IsReloading());
			}
		} // namespace

		const Client::ActiveEmote* Client::FindEmote(int playerId) const {
			const auto it = activeEmotes.find(playerId);
			return it == activeEmotes.end() ? nullptr : &it->second;
		}

		float Client::EmoteTime(const ActiveEmote& e) const {
			return static_cast<float>(EmoteNow() - e.start);
		}

		Vector3 Client::EmoteRoot(Player& p) const {
			// o chão fica 2,25 blocos abaixo dos olhos de quem está em pé
			return p.GetEye() + MakeVector3(0.0F, 0.0F, 2.25F);
		}

		emotes::Skeleton Client::EmoteSkeleton(Player& p, const ActiveEmote& e) const {
			const Vector3 look = p.GetFront();
			const Vector3 right = MakeVector3(-e.front.y, e.front.x, 0.0F);
			const float yaw = atan2f(Vector3::Dot(look, right), Vector3::Dot(look, e.front));
			const float pitch = asinf(Clamp(-look.z, -1.0F, 1.0F));
			return emotes::Solve(emotes::Blended(e.id, EmoteTime(e), yaw, pitch));
		}

		bool Client::StartEmote(int playerId, int id) {
			if (!(int)cg_bsTaunts || !world || id < 1 || id > emotes::count || playerId < 0 ||
			    playerId >= static_cast<int>(world->GetNumPlayerSlots()))
				return false;
			auto player = world->GetPlayer(playerId);
			if (!player || !player->IsAlive() || player->IsSpectator())
				return false;

			ActiveEmote e;
			e.id = id;
			e.start = EmoteNow();
			e.front = player->GetFront2D();
			e.position = player->GetEye();
			e.tool = player->GetTool();
			e.nextSmoke = 0.0F;
			e.nextResend = 10.0F;
			activeEmotes[playerId] = e;
			return true;
		}

		void Client::UseEmote(int id) {
			if (!world || IsDemoMode() || !(int)cg_bsTaunts)
				return;
			auto player = world->GetLocalPlayer();
			if (!player || !player->IsAlive() || player->IsSpectator())
				return;

			// larga a mira e o gatilho, senão o emote acabaria na hora
			weapInput = WeaponInput();
			aimingDownSight = false;
			player->SetWeaponInput(weapInput);

			if (!IsIdle(*player) || !player->IsOnGroundOrWade() || player->GetWade() ||
			    player->GetVelocity().GetSquaredLength() > 0.01F) {
				ShowAlert(_Tr("Client", "Fique parado e em pé para usar um emote."),
				          AlertType::Notice);
				return;
			}
			if (!StartEmote(player->GetId(), id))
				return;
			ReleaseEmoteCamera();
			tauntChannel->Send(player->GetId(), player->GetName(), taunts::emoteCode + id);
			if (social::Snapshot().uid.empty())
				ShowAlert(_Tr("Client", "Entre na sua conta para os outros verem."),
				          AlertType::Notice);
		}

		void Client::StopLocalEmote() {
			if (!world)
				return;
			auto player = world->GetLocalPlayer();
			if (!player || !activeEmotes.erase(player->GetId()))
				return;
			emoteThirdPerson = false;
			tauntChannel->Send(player->GetId(), player->GetName(), taunts::emoteCode);
		}

		void Client::StopAllEmotes() {
			activeEmotes.clear();
			ReleaseEmoteCamera();
		}

		void Client::ReleaseEmoteCamera() {
			emoteThirdPerson = false;
			emoteCameraEnd = 0.0;
		}

		void Client::UpdateEmotes() {
			if (!world || !(int)cg_bsTaunts) {
				StopLocalEmote();
				StopAllEmotes();
				return;
			}
			const auto localId = world->GetLocalPlayerIndex();

			// a espera da câmera acaba no tempo, ao morrer ou ao atirar/mirar
			if (IsEmoteCameraHeld()) {
				auto player = world->GetLocalPlayer();
				if (EmoteNow() >= emoteCameraEnd || !player || !player->IsAlive() ||
				    player->IsSpectator() || player->GetWeaponInput().primary ||
				    player->GetWeaponInput().secondary)
					ReleaseEmoteCamera();
			}

			for (auto it = activeEmotes.begin(); it != activeEmotes.end();) {
				const int id = it->first;
				ActiveEmote& e = it->second;
				const bool local = localId && static_cast<int>(*localId) == id;
				auto player = world->GetPlayer(id);
				const float t = EmoteTime(e);
				const float duration = emotes::Duration(e.id);

				// a posição dos outros ainda pode estar sendo corrigida pela rede
				if (!local && player && t < 0.5F)
					e.position = player->GetEye();

				const bool finished = duration > 0.0F && t >= duration;
				const bool broken = !player || !IsIdle(*player) || player->GetTool() != e.tool ||
				                    (player->GetEye() - e.position).GetLength() > 0.35F;
				if (finished || broken) {
					++it;
					if (local) {
						// quem foi até o fim não precisa avisar ninguém
						if (finished && !broken) {
							activeEmotes.erase(id);
							if (emoteThirdPerson)
								emoteCameraEnd = EmoteNow() + emoteCameraLinger;
						} else {
							StopLocalEmote();
						}
					} else {
						activeEmotes.erase(id);
					}
					continue;
				}

				// quem entrou depois também precisa saber de um emote sem fim
				if (local && duration <= 0.0F && t >= e.nextResend) {
					e.nextResend = t + 10.0F;
					tauntChannel->Send(id, player->GetName(), taunts::emoteCode + e.id);
				}

				// fumaça do cigarro: um fio da ponta e a baforada pela boca
				if (e.id == emotes::HellYeah && t >= e.nextSmoke && t > 7.0F && t < 12.8F) {
					const bool exhale = (t > 9.1F && t < 10.1F) || (t > 11.9F && t < 12.8F);
					e.nextSmoke = t + (exhale ? 0.12F : 0.4F);

					const emotes::Skeleton s = EmoteSkeleton(*player, e);
					const Vector3 right = MakeVector3(-e.front.y, e.front.x, 0.0F);
					const emotes::V at = exhale ? s.neck + s.head.front * 0.35F + s.head.up * 0.12F
					                            : s.handR + s.head.front * 0.3F + s.chest.up * 0.1F;
					const Vector3 pos = EmoteRoot(*player) + right * at.x + e.front * at.y +
					                    MakeVector3(0.0F, 0.0F, -at.z);
					Vector3 velocity = MakeVector3(0.0F, 0.0F, -0.3F);
					if (exhale)
						velocity += e.front * 0.5F;

					auto smoke = stmp::make_unique<SmokeSpriteEntity>(
					  *this, MakeVector4(0.75F, 0.75F, 0.75F, exhale ? 0.45F : 0.3F), 30.0F);
					smoke->SetTrajectory(pos, velocity, 0.8F, 0.0F);
					smoke->SetRadius(exhale ? 0.08F : 0.04F, exhale ? 0.25F : 0.1F);
					smoke->SetLifeTime(1.4F, 0.1F, 0.8F);
					AddLocalEntity(std::move(smoke));
				}
				++it;
			}
		}

		void Client::ApplyEmoteCamera(SceneDefinition& def) {
			if (!world)
				return;
			auto player = world->GetLocalPlayer();
			if (!player)
				return;
			const ActiveEmote* e = FindEmote(player->GetId());
			if (!e && !IsEmoteCameraHeld())
				return;

			GameMap* gameMap = map.GetPointerOrNull();
			if (!gameMap)
				return;

			if (emoteThirdPerson) {
				// atrás de para onde o jogador olha: virar o mouse dá a volta no boneco
				const Vector3 front = player->GetFront();
				const Vector3 center = player->GetEye() + MakeVector3(0.0F, 0.0F, 0.5F);
				float distance = 4.0F;
				GameMap::RayCastResult res = gameMap->CastRay2(center, -front, 16);
				if (res.hit && !res.startSolid)
					distance = std::min(distance, (res.hitPos - center).GetLength() - 0.3F);
				const Vector3 up = {0, 0, -1};
				def.viewOrigin = center - front * std::max(distance, 0.3F);
				def.viewAxis[0] = -Vector3::Cross(up, front).Normalize();
				def.viewAxis[1] = -Vector3::Cross(front, def.viewAxis[0]);
				def.viewAxis[2] = front;
				return;
			}

			// primeira pessoa: os olhos acompanham a cabeça do boneco
			const emotes::Skeleton s = EmoteSkeleton(*player, *e);
			const emotes::V rest = emotes::Eye(emotes::Solve(emotes::Neutral()));
			const emotes::V d = emotes::Eye(s) - rest;
			const Vector3 right = MakeVector3(-e->front.y, e->front.x, 0.0F);
			const Vector3 eye = def.viewOrigin + right * d.x + e->front * d.y +
			                    MakeVector3(0.0F, 0.0F, -d.z);
			const IntVector3 block = eye.Floor();
			if (!gameMap->IsSolidWrapped(block.x, block.y, block.z))
				def.viewOrigin = eye;

			if (e->id == emotes::Backflip) {
				const float a = emotes::Blended(e->id, EmoteTime(*e), 0.0F, 0.0F).flip;
				const Vector3 u = def.viewAxis[1], v = def.viewAxis[2];
				def.viewAxis[1] = u * cosf(a) - v * sinf(a);
				def.viewAxis[2] = v * cosf(a) + u * sinf(a);
			}
		}
	} // namespace client
} // namespace spades
