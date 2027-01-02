// Tamanho e posição das armas em 3ª pessoa, por perfil de skin.
// Gerado pelo editor_armas_3p.html: pode substituir este arquivo inteiro.
#pragma once

namespace spades {
	namespace client {
		struct WeaponTune {
			float scale;   // 1 = tamanho original
			float right;   // blocos, positivo = direita do boneco
			float forward; // blocos, positivo = para a frente
			float up;      // blocos, positivo = para cima
		};

		// [perfil: 0-9 = time A P1-P10, 10-19 = time B][rifle, SMG, shotgun]
		const WeaponTune kWeaponTune[20][3] = {
			// Time A, P1: rifle, SMG, shotgun
			{{1.08F, 0.00F, 0.33F, 0.00F}, {1.10F, 0.08F, 0.39F, 0.04F}, {1.04F, 0.00F, 0.32F, 0.00F}},
			// Time A, P2: rifle, SMG, shotgun
			{{1.11F, 0.00F, 0.41F, 0.00F}, {1.00F, 0.00F, 0.37F, 0.00F}, {1.00F, 0.00F, 0.35F, 0.00F}},
			// Time A, P3: rifle, SMG, shotgun
			{{1.00F, 0.00F, 0.39F, 0.00F}, {1.24F, -0.06F, 0.37F, 0.00F}, {1.25F, 0.00F, 0.53F, 0.00F}},
			// Time A, P4: rifle, SMG, shotgun
			{{1.29F, 0.00F, 0.35F, 0.00F}, {1.41F, 0.00F, 0.66F, 0.00F}, {1.21F, 0.00F, 0.54F, 0.00F}},
			// Time A, P5: rifle, SMG, shotgun
			{{1.21F, 0.00F, 0.53F, 0.00F}, {1.22F, -0.34F, 0.53F, 0.12F}, {1.35F, 0.00F, 0.45F, 0.00F}},
			// Time A, P6: rifle, SMG, shotgun
			{{1.21F, 0.00F, 0.35F, -0.08F}, {1.42F, 0.00F, 0.49F, 0.00F}, {1.39F, 0.00F, 0.54F, -0.07F}},
			// Time A, P7: rifle, SMG, shotgun
			{{1.21F, 0.00F, 0.49F, 0.00F}, {1.70F, 0.00F, 0.58F, 0.08F}, {1.31F, 0.00F, 0.32F, 0.00F}},
			// Time A, P8: rifle, SMG, shotgun
			{{1.35F, 0.00F, 0.32F, -0.07F}, {1.00F, 0.00F, 0.58F, 0.00F}, {1.51F, 0.03F, 0.51F, -0.04F}},
			// Time A, P9: rifle, SMG, shotgun
			{{1.00F, -0.03F, 0.43F, 0.00F}, {1.41F, -0.15F, 0.72F, 0.17F}, {1.00F, 0.07F, 0.33F, 0.00F}},
			// Time A, P10: rifle, SMG, shotgun
			{{1.00F, 0.00F, 0.00F, 0.00F}, {1.00F, 0.00F, 0.00F, 0.00F}, {1.00F, 0.00F, 0.00F, 0.00F}},
			// Time B, P1: rifle, SMG, shotgun
			{{1.07F, 0.00F, 0.39F, 0.00F}, {1.15F, 0.00F, 0.39F, 0.00F}, {1.36F, 0.00F, 0.53F, 0.00F}},
			// Time B, P2: rifle, SMG, shotgun
			{{1.00F, 0.00F, 0.32F, 0.00F}, {1.00F, 0.00F, 0.37F, 0.00F}, {1.00F, 0.00F, 0.43F, 0.00F}},
			// Time B, P3: rifle, SMG, shotgun
			{{1.18F, 0.00F, 0.32F, 0.00F}, {1.00F, 0.00F, 0.35F, 0.00F}, {1.28F, 0.00F, 0.53F, 0.00F}},
			// Time B, P4: rifle, SMG, shotgun
			{{1.22F, 0.00F, 0.47F, 0.00F}, {1.35F, 0.00F, 0.45F, 0.06F}, {1.11F, 0.00F, 0.45F, 0.00F}},
			// Time B, P5: rifle, SMG, shotgun
			{{1.13F, 0.00F, 0.54F, 0.00F}, {1.41F, -0.34F, 0.56F, 0.15F}, {1.20F, 0.00F, 0.43F, 0.00F}},
			// Time B, P6: rifle, SMG, shotgun
			{{1.00F, 0.00F, 0.26F, 0.00F}, {1.00F, 0.00F, 0.62F, 0.00F}, {1.31F, 0.00F, 0.49F, -0.03F}},
			// Time B, P7: rifle, SMG, shotgun
			{{1.11F, 0.00F, 0.41F, 0.00F}, {1.59F, 0.00F, 0.54F, 0.08F}, {1.11F, 0.00F, 0.37F, 0.00F}},
			// Time B, P8: rifle, SMG, shotgun
			{{1.29F, 0.00F, 0.33F, 0.00F}, {1.29F, 0.00F, 0.41F, 0.00F}, {1.20F, 0.00F, 0.47F, 0.00F}},
			// Time B, P9: rifle, SMG, shotgun
			{{1.94F, 0.01F, 0.96F, -0.04F}, {2.11F, 0.00F, 0.74F, 0.03F}, {1.00F, 0.00F, 0.00F, 0.00F}},
			// Time B, P10: rifle, SMG, shotgun
			{{1.00F, 0.00F, 0.00F, 0.00F}, {1.00F, 0.00F, 0.00F, 0.00F}, {1.00F, 0.00F, 0.00F, 0.00F}},
		};
	} // namespace client
} // namespace spades
