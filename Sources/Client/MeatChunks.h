/*
 This file is part of OpenSpades.
 OpenSpades is free software: you can redistribute it and/or modify it under the terms of
 the GNU General Public License as published by the Free Software Foundation, either
 version 3 of the License, or (at your option) any later version.
 */
#pragma once

#include <deque>
#include <vector>

#include <Core/Math.h>

#include "BSpadesConfig.h"
#include "IModel.h"

namespace spades {
	namespace client {
		class Client;
		class GameMap;

		/**
		 * Pedaços de carne de um membro estourado. Caem com sangue embaixo e, quando um
		 * jogador esbarra neles, deslizam arrastando um rastro.
		 */
		class MeatChunks {
			struct Chunk {
				Vector3 pos; // centro, z cresce para baixo
				Vector3 vel;
				int variant;
				float scale;
				float yaw;
				float tumble;     // rad, zero quando está no chão
				float age;
				float blood;      // quanto rastro ainda pode deixar, em blocos
				float trail;      // distância andada desde a última mancha
				float poolRadius; // 0 = sem poça
				Vector3 poolPos;
				float poolAge;
				bool resting;
				bool pooled; // já parou uma vez e formou a poça
				unsigned int id;
				bool held; // carregado por um jogador
				int owner; // de quem era o corpo
			};

			/** Uma mancha no chão, alongada na direção do arrasto. */
			struct Smear {
				Vector3 pos;
				float angle;
				float length, width;
				float age;
				int owner;
			};

			Client& client;
			Handle<IModel> poolModel;
			int poolResolution;
			std::vector<Handle<IModel>> models;
			std::deque<Chunk> chunks;
			unsigned int nextId = 1;
			std::deque<Smear> smears;

			void Kick(Chunk&);
			void Move(Chunk&, GameMap&, float dt);
			void Settle(Chunk&, GameMap&);
			void DrawBlood(const Vector3& pos, float angle, float length, float width, float opacity);

		public:
			/** `poolModel` é o disco de sangue das poças, com `poolResolution` voxels. */
			MeatChunks(Client&, Handle<IModel> poolModel, int poolResolution);

			void Clear() {
				chunks.clear();
				smears.clear();
			}

			void Spawn(const Vector3& pos, int count, int owner);
			void RemoveOwner(int owner);
			template <class F> void ForEachChunk(F f) const {
				for (const Chunk& c : chunks) {
					if (!BSpadesFrozen(c.age) || c.held)
						f(c.id, c.pos);
				}
			}
			bool Hold(unsigned int id, const Vector3& pos, const Vector3& vel, bool held);
			/**
			 * Rastro de algo solto que se arrasta em `pos`. `last`, `trail` e `blood`
			 * são o estado de quem arrasta; `scale` controla a largura.
			 */
			void Drag(const Vector3& pos, Vector3& last, float& trail, float& blood, float scale,
			          int owner);
			void Update(float dt, float lifeTime);
			void Draw(float lifeTime);
		};
	} // namespace client
} // namespace spades
