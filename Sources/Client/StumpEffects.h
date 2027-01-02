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

#pragma once

#include <list>
#include <map>
#include <memory>
#include <vector>

#include <Core/Math.h>

#include "BSpadesFootprints.h"
#include "BSpadesPoolFold.h"
#include "Corpse.h"
#include "IModel.h"
#include "MeatChunks.h"

namespace spades {
	namespace client {
		class Client;
		class GameMap;

		/** Blood squirting out of cut off body parts, and the pools it leaves behind. */
		class StumpEffects {
			struct Stump {
				unsigned int corpse; // `Corpse::GetSerial`
				int owner;           // jogador do corpo
				Corpse::BodyPart part;
				Vector3 pos;
				float age;
				float spurtTimer;

				bool hasPool;
				Vector3 poolPos;
				float poolAge;
				float poolRadius; // full size
				float angle;
				bsfold::Pool shape; // a poça dobrada sobre o terreno
				float shapeRadius, shapeTimer;
			};

			struct Footprint {
				bsfeet::Print print;
				float z, age;
			};
			Handle<IModel> tileModel;
			std::map<int, bsfeet::Walker> walkers;
			std::list<Footprint> footprints;
			void UpdateFootprints(float dt);
			void DrawFootprints();
			void UpdateShape(Stump&, GameMap&, float dt, float lifeTime);

			Client& client;
			Handle<IModel> poolModel;
			std::list<Stump> stumps;
			MeatChunks meat;

			void Spurt(const Stump&, const Vector3& bodyCenter, int drops = 3);
			void TryMakePool(Stump&, float maxDrop);

		public:
			StumpEffects(Client&);
			~StumpEffects();

			/** Poças, pedaços e manchas de um jogador. */
			void RemoveOwner(int playerId) {
				stumps.remove_if([playerId](const Stump& s) { return s.owner == playerId; });
				meat.RemoveOwner(playerId);
			}

			void Clear() {
				stumps.clear();
				meat.Clear();
				walkers.clear();
				footprints.clear();
			}

			MeatChunks& GetMeat() { return meat; }

			/** A body part blown apart at `pos`: a burst of blood and chunks of meat. */
			void Burst(const Vector3& pos, Corpse::BodyPart part, int owner);

			/** Start bleeding from the given `Corpse::BodyPart` bits. */
			void Add(const Corpse&, int parts);

			void Update(float dt, const std::list<std::unique_ptr<Corpse>>& corpses);
			void Draw();
		};
	} // namespace client
} // namespace spades
