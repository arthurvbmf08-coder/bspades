#pragma once

#include <string>
#include <vector>

#include <Core/Math.h>
#include <Core/RefCountedObject.h>

#include "BSpadesProfiles.h"
#include "IModel.h"

class asIScriptObject;

namespace spades {
	namespace client {
		class IRenderer;
		class IAudioDevice;

		// Ferramentas, na ordem das pastas. As três primeiras são BSpadesWeapon.
		enum BSpadesTool { BSpadesSpade = kBSpadesWeapons, BSpadesBlock, BSpadesGrenade };
		const char* BSpadesToolName(int tool);

		/** Peça de uma arma, em blocos, no referencial da arma (x lado, y frente, z baixo). */
		struct BSpadesPart {
			Handle<IModel> model;
			Matrix4 matrix;
			Vector3 color; // cor das partes pretas
			std::string path;
		};

		/**
		 * As peças da arma como aparecem na primeira pessoa, já no tamanho da arma padrão
		 * e centradas na origem (unidades de mundo). Vazio se a skin não usa modelos.
		 */
		const std::vector<BSpadesPart>& BSpadesWeaponParts(IRenderer& renderer,
		                                                   IAudioDevice& audio, int profile,
		                                                   int weapon, Vector3 teamColor);

		/** Perfil "base" do time (usado por pá, bloco e granada). -1 se não for um time. */
		int BSpadesBaseProfile(int teamId);

		/** Verdadeiro se as partes pretas do perfil devem pegar a cor do time (não em P5..P8). */
		bool BSpadesTintsBlack(int profile);

		/**
		 * Acha `path` (ex.: "Gfx/ReflexSight.png") dentro da pasta do perfil, aceitando os
		 * layouts usados pelos pacotes de skin. Sem o arquivo, devolve o do jogo base.
		 * String vazia: não existe (ou não deve ser misturado com o perfil).
		 */
		std::string BSpadesResolveAsset(int profile, int tool, const std::string& path);

		/**
		 * Skin definida pelos scripts do perfil para a ferramenta, ou nullptr para usar a
		 * skin padrão do jogo. Quem chama fica com uma referência.
		 */
		asIScriptObject* BSpadesCreateSkin(int profile, int tool, bool view, IRenderer& renderer,
		                                   IAudioDevice& audio);

		/**
		 * Põe as peças capturadas da primeira pessoa no tamanho da arma padrão e
		 * centradas na origem.
		 */
		void BSpadesNormalizeParts(IRenderer& renderer, int weapon, std::vector<BSpadesPart>&, int profile);

		/** Caixa que envolve todas as peças. */
		AABB3 BSpadesPartsBounds(const std::vector<BSpadesPart>&);

		/** Centro (em blocos) da arma padrão vista em terceira pessoa. */
		Vector3 BSpadesVanillaCenter(IRenderer& renderer, int weapon);

		/** Chamado antes de criar uma skin "classic": mede os modelos do perfil. */
		void BSpadesPrepareClassic(IRenderer& renderer, int profile, int weapon);
	} // namespace client
} // namespace spades
