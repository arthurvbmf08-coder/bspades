/*
 Copyright (c) 2013 yvt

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
 along with OpenSpades.	 If not, see <http://www.gnu.org/licenses/>.

 */

#pragma once

#include <string>
#include <vector>

#include <Core/Math.h>

#include "BSpadesCorpseDamage.h"
#include "BSpadesDeathAnim.h"
#include "Gore.h"

namespace spades {
	namespace client {
		class IRenderer;
		class GameMap;
		class Player;
		class IModel;

		class Corpse {
		public:
			/** Body parts that can be cut off, combined as a bit mask. */
			enum BodyPart {
				PartHead = 1 << 0,
				PartArmRight = 1 << 1,
				PartArmLeft = 1 << 2,
				PartLegRight = 1 << 3,
				PartLegLeft = 1 << 4,
				PartTorso = 1 << 5 // never hidden, only bleeds
			};

		private:
			enum NodeType {
				// torso in CW seen from front
				Torso1,
				Torso2,
				Torso3,
				Torso4,
				Arm1, // Torso1
				Arm2, // Torso2
				Leg1, // Torso3
				Leg2, // Torso4
				Head,
				NodeCount
			};

			struct Node {
				Vector3 pos;
				Vector3 prev;
				float radius;
				float invMass;
			};

			struct Constraint {
				NodeType a, b;
				float rest;
				float stiffness;
				// Only pushes the nodes apart when they are closer than `rest`.
				bool minOnly;
			};

			IRenderer& renderer;
			GameMap& map;
			int playerId;
			Vector3 color;
			std::string weaponName;
			bool isLocalPlayer;
			bool isZombiePlayer;
			int teamId;

			int bloodLevel = 0;

			/** `BodyPart` bits of the parts that are no longer drawn. */
			int missingParts;
			float age = 0.0F;
			bool frozen = false;
			std::vector<Wound> wounds;
			unsigned int serial;

			Node nodes[NodeCount];

			/** A severed part, simulated as a stick: `n[0]` is the cut end. */
			struct Gib {
				BodyPart part;
				Node n[2];
				float length;
				Vector3 side, front; // orientation at the moment of the cut
				// rastro de sangue (ver `MeatChunks::Drag`)
				Vector3 last;
				float trail, blood;
				// carregado por um jogador: a ponta cortada fica presa em `holdPos`
				bool held = false;
				Vector3 holdPos;
			};
			std::vector<Gib> gibs;

			/** Dano nos membros, na ordem dos bits de `BodyPart`. */
			bsgore::LimbDamage limbDamage[5];
			/** Último disparo que contou em cada `Wound::Part`. */
			unsigned int lastShot[6] = {};

			/** Animação de morte antes do ragdoll (ver `BSpadesDeathAnim.h`). */
			bsanim::Kind anim = bsanim::Kind::None;
			bsanim::Body animBody{};
			float animTime = 0.0F;
			Vector3 animRoot, animRight, animFront;
			Vector3 crawlLast;
			float crawlTrail = 0.0F, crawlBlood = 0.0F;

			/** Puxa os nós para a pose da animação. */
			void DriveAnimation();
			void StopAnimation();
			bool FindGround(const Vector3& from, float& z) const;

			/** Posiciona nos voxels as marcas novas, na pose atual. */
			void PlaceWounds() { AddToScene(true); }

			void Integrate(Node&, float worldTime, bool disableGravity);
			const Gib* FindGib(BodyPart) const;
			std::vector<Constraint> constraints;

			/** Time that has not been simulated yet. */
			float timeAccum;

			/**
			 * Extra rotation of the head around the neck (rotation vector, world
			 * space) and its angular velocity. It makes the head snap when hit.
			 */
			Vector3 headSpin;
			Vector3 headSpinVel;

			void SetNode(NodeType n, Vector3);
			void SetNode(NodeType n, Vector4);

			void AddBone(NodeType a, NodeType b);
			void AddLimit(NodeType a, NodeType b, float minDistance);
			void AddVelocity(NodeType n, const Vector3& v);

			void SolveDistance(const Constraint& c);
			void SolveNeck();
			void SolveConstraints();

			void CollideNode(Node& n);
			void CollideEdge(const Constraint& c);

			/** Advance one fixed step. `worldTime` is the shared clock at the start of the step. */
			void Step(float worldTime);

		public:
			/**
			 * Construct a "corpse" client object.
			 *
			 * @param renderer The renderer. Must outlive `Corpse`.
			 * @param map The game map, used for physics. Must outlive `Corpse`.
			 * @param p The player to create a corpse from. Can be destroyed
			 *			after `Corpse` is constructed.
			 */
			Corpse(IRenderer& renderer, GameMap& map, Player& p);
			~Corpse();

			/**
			 * Advance the simulation.
			 *
			 * @param dt The time to simulate.
			 * @param worldTime A clock shared by all corpses.
			 */
			void Update(float dt, float worldTime);

			int GetPlayerId() const { return playerId; }
			/** Congelado: continua desenhado, sem física nem interação. */
			void SetFrozen(bool f) { frozen = f; }
			bool IsFrozen() const { return frozen; }

			/**
			 * Começa uma animação de morte. Chamar depois dos impulsos e do
			 * desmembramento. `wound` é onde a mão deve ir (posição no mundo).
			 */
			void StartAnimation(bsanim::Kind, const Vector3& wound);
			bool IsAnimating() const { return anim != bsanim::Kind::None; }
			/** Ajoelhando sem cabeça: o pescoço esguicha. */
			bool IsHeadlessAnimating() const { return anim == bsanim::Kind::HeadOff; }
			/** Quem se arrasta sem as pernas deixa rastro. */
			template <class F> void ForCrawlTrail(F f) {
				if (anim != bsanim::Kind::Crawl)
					return;
				const Vector3 hips = (nodes[Torso3].pos + nodes[Torso4].pos) * 0.5F;
				f(hips + MakeVector3(0.0F, 0.0F, 0.1F), crawlLast, crawlTrail, crawlBlood);
			}

			/** Sangue que o jogador já tinha no corpo ao morrer. */
			void SetBloodLevel(int level) { bloodLevel = level; }

			/** Stop drawing the given `BodyPart` bits. */
			void Dismember(int parts);
			/** Like `Dismember`, but the parts are destroyed, even if already cut off. */
			void Destroy(int parts);

			/**
			 * O primeiro ponto do segmento `from`-`to` que acerta o corpo ou um membro
			 * decepado. `t` vai de 0 a 1 ao longo do segmento.
			 */
			bool Trace(const Vector3& from, const Vector3& to, float& t, BodyPart& part) const;
			/**
			 * Um tiro (ou bago) no cadáver. `shot` identifica o disparo: bagos do mesmo
			 * disparo contam uma vez só. `level` é o nível de gore.
			 * Em `Sever` o membro já sai aqui; em `Gib` quem
			 * chama deve estourá-lo com `Destroy`.
			 */
			bsgore::CorpseHit Shoot(BodyPart, bsgore::CorpseWeapon, unsigned int shot, Wound,
			                        bool holes, int level);
			/** Membros decepados que arrastam no chão deixam rastro. */
			template <class F> void ForEachSeveredLimb(F f) {
				for (Gib& g : gibs)
					f(g.n[0].pos, g.n[1].pos, g.last, g.trail, g.blood);
			}

			template <class F> void ForEachGib(F f) const {
				for (const Gib& g : gibs)
					f(g.part, (g.n[0].pos + g.n[1].pos) * 0.5F);
			}
			/** Prende ou solta um membro decepado. Falso se ele não existe mais. */
			bool HoldGib(BodyPart, const Vector3& pos, const Vector3& vel, bool held);

			/** The middle of the given limb or head. */
			Vector3 GetPartPosition(BodyPart) const;

			float GetAge() const { return age; }
			/**
			 * The wounds of the player. Holes of the rifle and the shotgun are left out of
			 * the parts in `lost` (`BodyPart` bits).
			 */
			void SetWounds(std::vector<Wound> w, int lost);

			/** Shoves the body out of the way of a living player standing at `eye`. */
			void PushByPlayer(const Vector3& eye, const Vector3& velocity, bool kickGibs);
			/** Keeps two bodies from going through each other. */
			void Collide(Corpse& other);

			/** Where the given `BodyPart` was attached to the body. */
			Vector3 GetStumpPosition(BodyPart) const;

			/** Unlike the address, this is never reused by another corpse. */
			unsigned int GetSerial() const { return serial; }

			/** Com `placeOnly`, só posiciona as marcas, sem desenhar. */
			void AddToScene(bool placeOnly = false);

			Vector3 GetCenter();
			bool IsVisibleFrom(Vector3 eye);

			/**
			 * Hit the head with the velocity `v`. The shoulders are dragged along.
			 * `spin` scales how hard the head snaps around the neck (0 for none,
			 * 1 for a headshot).
			 */
			void AddHeadImpulse(const Vector3&, float spin = 0.0F);
			void AddImpulse(const Vector3&);
		};
	} // namespace client
} // namespace spades