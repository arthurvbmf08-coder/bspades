// Taunts: tocar, seguir o jogador, atenuar pela distância e decidir quem ganha outline.
#include "Client.h"

#include <chrono>
#include <cmath>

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
DEFINE_SPADES_SETTING(cg_bsTaunts, "1");

namespace spades {
	namespace client {
		namespace {
			const int tauntTagBase = 0x54000000; // longe das tags de recarga

			double Now() {
				return std::chrono::duration<double>(
				         std::chrono::steady_clock::now().time_since_epoch())
				  .count();
			}

			// estático: sair e entrar de novo no servidor não zera a espera
			double nextTauntTime = 0.0;

			// cheio até 3 blocos, cai até 20% aos 12, mudo além disso
			float Loudness(float distance) {
				if (distance > taunts::radius)
					return 0.0F;
				const float falloff =
				  Clamp((distance - 3.0F) / (taunts::radius - 3.0F), 0.0F, 1.0F);
				return taunts::volume * (1.0F - 0.8F * falloff);
			}
		} // namespace

		int Client::CountHeardTaunts() const {
			int heard = 0;
			for (const auto& entry : activeTaunts)
				heard += entry.second.heard ? 1 : 0;
			return heard;
		}

		bool Client::StartTaunt(int playerId, int taunt) {
			auto player = world ? world->GetPlayer(playerId) : stmp::optional<Player&>();
			if (!(int)cg_bsTaunts || !player || !player->IsAlive() || player->IsSpectator() ||
			    activeTaunts.count(playerId))
				return false; // um taunt por vez por jogador

			char file[64];
			snprintf(file, sizeof(file), "Sounds/Taunts/taunt%02d.opus", taunt);
			Handle<IAudioChunk> chunk;
			try {
				chunk = audioDevice->RegisterSound(file);
			} catch (const std::exception& ex) {
				SPLog("Taunts: %s", ex.what());
				return false;
			}

			const float distance = (player->GetEye() - lastSceneDef.viewOrigin).GetLength();
			audioDevice->SetPlayTag(tauntTagBase + playerId);
			audioDevice->Play(chunk.GetPointerOrNull(), player->GetEye(), AudioParam());
			audioDevice->SetPlayTag(0);
			const bool heard =
			  distance <= taunts::radius && CountHeardTaunts() < taunts::maxHeard;
			audioDevice->UpdateTagged(tauntTagBase + playerId, player->GetEye(),
			                          heard ? Loudness(distance) : 0.0F);

			activeTaunts[playerId] = {Now() + taunts::Get(taunt).duration, heard};
			return true;
		}

		void Client::UseTaunt(int taunt) {
			if (!world || IsDemoMode() || taunt <= 0)
				return;
			auto player = world->GetLocalPlayer();
			if (!player || !player->IsAlive() || player->IsSpectator())
				return;

			const double now = Now();
			if (now < nextTauntTime) {
				// o número vai como argumento do _Tr: um {0} sem argumento lança exceção
				ShowAlert(_Tr("Client", "Espere {0} segundos antes de poder usar outro taunt.",
				              static_cast<int>(taunts::cooldown)),
				          AlertType::Notice);
				return;
			}
			if (activeTaunts.count(player->GetId()))
				return;
			if (CountHeardTaunts() >= taunts::maxHeard) {
				ShowAlert(_Tr("Client", "Muitos taunts tocando, espere um pouco."),
				          AlertType::Notice);
				return; // não gasta a espera
			}
			if (!StartTaunt(player->GetId(), taunt))
				return;
			nextTauntTime = now + taunts::cooldown;
			tauntChannel->Send(player->GetId(), player->GetName(), taunt);
			if (social::Snapshot().uid.empty())
				ShowAlert(_Tr("Client", "Entre na sua conta para os outros ouvirem."),
				          AlertType::Notice);
		}

		void Client::UpdateTaunts() {
			// fica conectado durante a troca de mapa; só cai ao sair do servidor
			const bool online = net && !IsDemoMode();
			tauntChannel->SetServer(online ? hostname.ToString(false) : "");

			// desligado no menu: corta o que está tocando e fecha a rodinha
			if (!(int)cg_bsTaunts) {
				socialWheel->Close();
				StopAllTaunts();
			}

			for (const taunts::Event& e : tauntChannel->Poll()) {
				if (!world || e.playerId < 0 ||
				    e.playerId >= static_cast<int>(world->GetNumPlayerSlots()))
					continue;
				auto player = world->GetPlayer(e.playerId);
				if (!player || player->GetName() != e.name ||
				    world->GetLocalPlayerIndex() == e.playerId)
					continue;

				if (e.taunt >= taunts::emoteCode) {
					if (e.taunt == taunts::emoteCode)
						activeEmotes.erase(e.playerId);
					else {
						// um reenvio não recomeça a animação de quem já está vendo
						const int id = e.taunt - taunts::emoteCode;
						const ActiveEmote* current = FindEmote(e.playerId);
						if (!current || current->id != id || emotes::Duration(id) > 0.0F)
							StartEmote(e.playerId, id);
					}
					continue;
				}

				// vale também para quem manda por um cliente alterado; a folga de
				// 2 s cobre o atraso variável da rede
				const double now = Now();
				const auto last = lastTaunts.find(e.name);
				if (last != lastTaunts.end() && now - last->second < taunts::cooldown - 2.0)
					continue;
				if (StartTaunt(e.playerId, e.taunt))
					lastTaunts[e.name] = now;
			}

			for (auto it = activeTaunts.begin(); it != activeTaunts.end();) {
				auto player = world ? world->GetPlayer(it->first) : stmp::optional<Player&>();
				const int tag = tauntTagBase + it->first;
				if (!player || !player->IsAlive() || player->IsSpectator() || Now() >= it->second.end) {
					audioDevice->StopTagged(tag);
					it = activeTaunts.erase(it);
					continue;
				}
				++it;
			}

			// primeiro quem saiu do alcance libera a vaga, depois quem está perto
			// ocupa as livres; quem já estava sendo ouvido não perde a sua
			auto distanceTo = [this](int id) {
				return (world->GetPlayer(id)->GetEye() - lastSceneDef.viewOrigin).GetLength();
			};
			for (auto& entry : activeTaunts) {
				if (distanceTo(entry.first) > taunts::radius)
					entry.second.heard = false;
			}
			int heard = CountHeardTaunts();
			for (auto& entry : activeTaunts) {
				const float distance = distanceTo(entry.first);
				if (!entry.second.heard && distance <= taunts::radius && heard < taunts::maxHeard) {
					entry.second.heard = true;
					heard++;
				}
				audioDevice->UpdateTagged(tauntTagBase + entry.first,
				                          world->GetPlayer(entry.first)->GetEye(),
				                          entry.second.heard ? Loudness(distance) : 0.0F);
			}
		}

		void Client::StopAllTaunts() {
			for (const auto& entry : activeTaunts)
				audioDevice->StopTagged(tauntTagBase + entry.first);
			activeTaunts.clear();
		}

		void Client::UseSocial(int choice) {
			if (choice > taunts::emoteCode)
				UseEmote(choice - taunts::emoteCode);
			else
				UseTaunt(choice);
		}

		bool Client::IsTauntHighlighted(Player& p) {
			const auto it = activeTaunts.find(p.GetId());
			if (!world || !p.IsAlive() || it == activeTaunts.end() || !it->second.heard)
				return false;
			auto local = world->GetLocalPlayer();
			return local && !local->IsSpectator() && &p != &local.value() &&
			       !local->IsTeammate(p) &&
			       (p.GetEye() - lastSceneDef.viewOrigin).GetLength() <= taunts::radius;
		}
	} // namespace client
} // namespace spades
