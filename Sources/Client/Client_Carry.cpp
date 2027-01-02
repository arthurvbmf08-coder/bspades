// BSpades: pegar, carregar e soltar props. Cada cliente simula os próprios props,
// então a rede leva só "quem pegou o quê, onde" e cada um acha o prop mais próximo.
#include <algorithm>

#include <Core/Settings.h>

#include "Client.h"
#include "Corpse.h"
#include "GameMap.h"
#include "GunDebris.h"
#include "NetClient.h"
#include "Player.h"
#include "StumpEffects.h"
#include "World.h"

DEFINE_SPADES_SETTING(cg_bsKeyGrab, "e");
DEFINE_SPADES_SETTING(cg_bsCarry, "1");         // carregar props
DEFINE_SPADES_SETTING(cg_bsPropCollision, "1"); // jogadores chutam props

namespace spades {
	namespace client {
		namespace {
			constexpr float kGrabReach = 3.5F;  // blocos
			constexpr float kAimWidth = 0.6F;   // distância da mira até o prop
			constexpr float kNetReach = 8.0F;   // tolerância entre simulações de clientes

			/** Na frente e um pouco abaixo dos olhos, sem entrar em parede. */
			Vector3 HoldPoint(GameMap& map, Player& p) {
				const Vector3 eye = p.GetEye();
				const Vector3 target = eye + p.GetFront() * 1.4F + MakeVector3(0.0F, 0.0F, 0.45F);
				Vector3 best = eye;
				for (int i = 1; i <= 10; i++) {
					const Vector3 q = eye + (target - eye) * (i * 0.1F);
					const IntVector3 v = q.Floor();
					if (map.ClipWorld(v.x, v.y, v.z))
						break;
					best = q;
				}
				return best;
			}
		} // namespace

		void Client::ForEachProp(const std::function<void(const PropRef&, const Vector3&)>& f) {
			for (const auto& c : corpses) {
				if (c->IsFrozen())
					continue;
				const unsigned int serial = c->GetSerial();
				c->ForEachGib([&](Corpse::BodyPart part, const Vector3& pos) {
					f(PropRef{CarryKind::Limb, serial, static_cast<std::uint8_t>(part)}, pos);
				});
			}
			stumpEffects->GetMeat().ForEachChunk([&](unsigned int id, const Vector3& pos) {
				f(PropRef{CarryKind::Meat, id, 0}, pos);
			});
			for (const auto& e : localEntities) {
				auto* d = dynamic_cast<GunDebris*>(e.get());
				if (d && d->IsProp())
					f(PropRef{CarryKind::Weapon, d->GetId(), 0}, d->GetPosition());
			}
		}

		bool Client::HoldProp(const PropRef& ref, const Vector3& pos, const Vector3& vel, bool held) {
			switch (ref.kind) {
				case CarryKind::Limb:
					for (const auto& c : corpses) {
						if (c->GetSerial() == ref.id)
							return c->HoldGib(static_cast<Corpse::BodyPart>(ref.detail), pos, vel, held);
					}
					return false;
				case CarryKind::Meat: return stumpEffects->GetMeat().Hold(ref.id, pos, vel, held);
				case CarryKind::Weapon:
					for (const auto& e : localEntities) {
						auto* d = dynamic_cast<GunDebris*>(e.get());
						if (d && d->GetId() == ref.id) {
							d->Hold(pos, vel, held);
							return true;
						}
					}
					return false;
			}
			return false;
		}

		bool Client::IsCarried(const PropRef& ref) const {
			for (const auto& c : carried) {
				const PropRef& r = c.second;
				if (r.kind == ref.kind && r.id == ref.id && r.detail == ref.detail)
					return true;
			}
			return false;
		}

		/** Devolve false quando não há nada para pegar, para a tecla seguir sua função normal. */
		bool Client::ToggleCarry() {
			if (!(int)cg_bsCarry || !world || !world->GetLocalPlayer())
				return false;
			Player& p = world->GetLocalPlayer().value();
			if (p.IsSpectator() || !p.IsAlive())
				return false;

			const int id = p.GetId();
			CarryMessage msg;
			msg.playerId = static_cast<std::uint8_t>(id);
			const auto current = carried.find(id);
			if (current != carried.end()) {
				msg.drop = true;
				msg.kind = current->second.kind;
				msg.detail = current->second.detail;
				msg.pos = HoldPoint(*world->GetMap(), p);
				msg.vel = p.GetVelocity() * 32.0F + p.GetFront() * 3.0F;
				HoldProp(current->second, msg.pos, msg.vel, false);
				carried.erase(current);
				net->SendCarry(msg);
				return true;
			}

			const Vector3 eye = p.GetEye(), front = p.GetFront();
			float best = kGrabReach;
			PropRef found{};
			Vector3 foundPos;
			ForEachProp([&](const PropRef& ref, const Vector3& pos) {
				const Vector3 d = pos - eye;
				const float along = Vector3::Dot(d, front);
				if (along <= 0.0F || along >= best || IsCarried(ref)
					|| (d - front * along).GetLength() > kAimWidth)
					return;
				// nada de pegar através de parede
				for (float t = 0.1F; t < 0.85F; t += 0.1F) {
					const IntVector3 v = (eye + d * t).Floor();
					if (world->GetMap()->ClipWorld(v.x, v.y, v.z))
						return;
				}
				best = along;
				found = ref;
				foundPos = pos;
			});
			if (best >= kGrabReach)
				return false;

			carried[id] = found;
			msg.kind = found.kind;
			msg.detail = found.detail;
			msg.pos = foundPos;
			net->SendCarry(msg);
			return true;
		}

		void Client::CarryReceived(const CarryMessage& msg) {
			if (!(int)cg_bsCarry || !world || !stumpEffects || msg.pos.IsNaN() || msg.vel.IsNaN())
				return;
			auto local = world->GetLocalPlayer();
			if (local && local->GetId() == msg.playerId)
				return; // já aplicado aqui

			const auto current = carried.find(msg.playerId);
			if (current != carried.end()) {
				HoldProp(current->second, msg.pos, msg.vel, false);
				carried.erase(current);
			}
			if (msg.drop)
				return;

			float best = kNetReach * kNetReach;
			PropRef found{};
			ForEachProp([&](const PropRef& ref, const Vector3& pos) {
				const float d = (pos - msg.pos).GetSquaredLength();
				if (ref.kind == msg.kind && ref.detail == msg.detail && d < best && !IsCarried(ref)) {
					best = d;
					found = ref;
				}
			});
			if (best < kNetReach * kNetReach)
				carried[msg.playerId] = found;
		}

		void Client::UpdateCarried() {
			if (!(int)cg_bsCarry) { // desligado com coisas na mão: solta tudo
				auto local = world->GetLocalPlayer();
				for (const auto& c : carried) {
					ForEachProp([&](const PropRef& ref, const Vector3& pos) {
						const PropRef& r = c.second;
						if (ref.kind != r.kind || ref.id != r.id || ref.detail != r.detail)
							return;
						HoldProp(r, pos, MakeVector3(0, 0, 0), false);
						if (local && local->GetId() == c.first) { // avisa os outros
							CarryMessage msg;
							msg.playerId = static_cast<std::uint8_t>(c.first);
							msg.drop = true;
							msg.kind = r.kind;
							msg.detail = r.detail;
							msg.pos = pos;
							net->SendCarry(msg);
						}
					});
				}
				carried.clear();
				return;
			}

			for (auto it = carried.begin(); it != carried.end();) {
				auto p = world->GetPlayer(static_cast<unsigned int>(it->first));
				bool keep = p && p->IsAlive() && !p->IsSpectator();
				if (keep)
					keep = HoldProp(it->second, HoldPoint(*world->GetMap(), *p),
					                MakeVector3(0, 0, 0), true);
				else // morreu ou saiu: o prop cai onde está
					ForEachProp([&](const PropRef& ref, const Vector3& pos) {
						const PropRef& r = it->second;
						if (ref.kind == r.kind && ref.id == r.id && ref.detail == r.detail)
							HoldProp(r, pos, MakeVector3(0, 0, 0), false);
					});
				it = keep ? std::next(it) : carried.erase(it);
			}
		}
	} // namespace client
} // namespace spades
