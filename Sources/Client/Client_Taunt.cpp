// Taunts: tocar, seguir o jogador, atenuar pela distância e decidir quem ganha outline.
#include "Client.h"

#include <chrono>

#include "IAudioChunk.h"
#include "IAudioDevice.h"
#include "Player.h"
#include "SocialWheel.h"
#include "Taunts.h"
#include "World.h"
#include <Core/Debug.h>
#include <Core/Settings.h>
#include <Core/Strings.h>

SPADES_SETTING(cg_playerName);

namespace spades {
	namespace client {
		namespace {
			const int tauntTagBase = 0x54000000; // longe das tags de recarga

			double Now() {
				return std::chrono::duration<double>(
				         std::chrono::steady_clock::now().time_since_epoch())
				  .count();
			}

			// cheio até 3 blocos, cai até 20% aos 12, mudo além disso
			float Loudness(float distance) {
				if (distance > taunts::radius)
					return 0.0F;
				return 1.0F - 0.8F * Clamp((distance - 3.0F) / (taunts::radius - 3.0F), 0.0F, 1.0F);
			}
		} // namespace

		void Client::StartTaunt(int playerId, int taunt) {
			auto player = world ? world->GetPlayer(playerId) : stmp::optional<Player&>();
			if (!player || !player->IsAlive() || player->IsSpectator() ||
			    activeTaunts.count(playerId))
				return; // um taunt por vez por jogador

			char file[64];
			snprintf(file, sizeof(file), "Sounds/Taunts/taunt%02d.opus", taunt);
			Handle<IAudioChunk> chunk;
			try {
				chunk = audioDevice->RegisterSound(file);
			} catch (const std::exception& ex) {
				SPLog("Taunts: %s", ex.what());
				return;
			}

			const float distance = (player->GetEye() - lastSceneDef.viewOrigin).GetLength();
			audioDevice->SetPlayTag(tauntTagBase + playerId);
			audioDevice->Play(chunk.GetPointerOrNull(), player->GetEye(), AudioParam());
			audioDevice->SetPlayTag(0);
			audioDevice->UpdateTagged(tauntTagBase + playerId, player->GetEye(),
			                          Loudness(distance));

			activeTaunts[playerId] = Now() + taunts::Get(taunt).duration;
		}

		void Client::UseTaunt(int taunt) {
			if (!world || IsDemoMode() || taunt <= 0)
				return;
			auto player = world->GetLocalPlayer();
			if (!player || !player->IsAlive() || player->IsSpectator() ||
			    activeTaunts.count(player->GetId()))
				return;
			StartTaunt(player->GetId(), taunt);
			tauntChannel->Send(player->GetId(), player->GetName(), taunt);
			if (social::Snapshot().uid.empty())
				ShowAlert(_Tr("Client", "Entre na sua conta para os outros ouvirem."),
				          AlertType::Notice);
		}

		void Client::UpdateTaunts() {
			// fica conectado durante a troca de mapa; só cai ao sair do servidor
			const bool online = net && !IsDemoMode();
			tauntChannel->SetServer(online ? hostname.ToString(false) : "");

			for (const taunts::Event& e : tauntChannel->Poll()) {
				if (!world || e.playerId < 0 ||
				    e.playerId >= static_cast<int>(world->GetNumPlayerSlots()))
					continue;
				auto player = world->GetPlayer(e.playerId);
				if (!player || player->GetName() != e.name ||
				    world->GetLocalPlayerIndex() == e.playerId)
					continue;
				StartTaunt(e.playerId, e.taunt);
			}

			for (auto it = activeTaunts.begin(); it != activeTaunts.end();) {
				auto player = world ? world->GetPlayer(it->first) : stmp::optional<Player&>();
				const int tag = tauntTagBase + it->first;
				if (!player || !player->IsAlive() || player->IsSpectator() || Now() >= it->second) {
					audioDevice->StopTagged(tag);
					it = activeTaunts.erase(it);
					continue;
				}
				const float distance = (player->GetEye() - lastSceneDef.viewOrigin).GetLength();
				audioDevice->UpdateTagged(tag, player->GetEye(), Loudness(distance));
				++it;
			}
		}

		void Client::StopAllTaunts() {
			for (const auto& entry : activeTaunts)
				audioDevice->StopTagged(tauntTagBase + entry.first);
			activeTaunts.clear();
		}

		bool Client::IsTauntHighlighted(Player& p) {
			if (!world || !p.IsAlive() || !activeTaunts.count(p.GetId()))
				return false;
			auto local = world->GetLocalPlayer();
			return local && !local->IsSpectator() && &p != &local.value() &&
			       !local->IsTeammate(p) &&
			       (p.GetEye() - lastSceneDef.viewOrigin).GetLength() <= taunts::radius;
		}
	} // namespace client
} // namespace spades
