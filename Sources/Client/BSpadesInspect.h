// BSpades: animação de inspeção da arma (primeira pessoa, jogador parado).
// Funciona por cima de qualquer skin: gira a arma inteira (EyeMatrix) e move
// as peças "Magazine*" e "Pump" pelo renderizador das skins.
#pragma once

#include <algorithm>

#include <Core/Math.h>

namespace spades {
	namespace client {
		enum class InspectWeapon { Rifle, SMG, Shotgun };

		struct InspectPose {
			float time;
			float pitch, yaw, roll; // radianos, no espaço da câmera
			float x, y, z;          // x+ esquerda da tela, y+ frente, z+ baixo
			float slide;            // quanto o carregador desceu do encaixe
			float show;             // 0 = na arma, 1 = na frente da câmera
			float pump;             // recuo do pump
		};

		namespace inspect {
			// clang-format off
			const InspectPose kSMG[] = {
			//  t      pitch   yaw    roll    x      y      z    slide show pump
				{0.0F,  0,      0,     0,     0,     0,     0,     0,    0, 0},
				{0.7F, -0.15F, -1.00F, -0.35F, 0.09F, 0.02F,-0.05F, 0,   0, 0},
				{1.8F, -0.22F, -1.10F, -0.55F, 0.10F, 0.02F,-0.06F, 0,   0, 0},
				{2.6F, -0.10F,  0.70F,  0.55F, 0.12F, 0.03F,-0.04F, 0,   0, 0},
				{3.5F, -0.18F,  0.80F,  0.75F, 0.13F, 0.03F,-0.05F, 0,   0, 0},
				{4.2F, -0.20F, -0.30F,  0.50F,-0.01F, 0.04F, 0.01F, 0,   0, 0},
				{4.5F, -0.24F, -0.30F,  0.55F,-0.01F, 0.04F, 0.01F, 0.11F,0, 0},
				{5.1F, -0.20F, -0.30F,  0.50F,-0.04F, 0.04F, 0.03F, 0.11F,1, 0},
				{6.3F, -0.20F, -0.30F,  0.50F,-0.04F, 0.04F, 0.03F, 0.11F,1, 0},
				{6.9F, -0.24F, -0.30F,  0.55F,-0.01F, 0.04F, 0.01F, 0.11F,0, 0},
				{7.15F,-0.30F, -0.30F,  0.50F,-0.01F, 0.04F,-0.01F, 0,   0, 0},
				{8.0F,  0,      0,     0,     0,     0,     0,     0,    0, 0},
			};
			// o rifle é mais comprido: fica mais longe e gira um pouco menos
			const InspectPose kRifle[] = {
				{0.0F,  0,      0,     0,     0,     0,     0,     0,    0, 0},
				{0.8F, -0.12F, -0.90F, -0.30F, 0.11F, 0.12F,-0.05F, 0,   0, 0},
				{2.1F, -0.20F, -1.00F, -0.55F, 0.12F, 0.12F,-0.06F, 0,   0, 0},
				{3.0F, -0.08F,  0.55F,  0.55F, 0.10F, 0.14F,-0.04F, 0,   0, 0},
				{4.0F, -0.15F,  0.65F,  0.80F, 0.11F, 0.14F,-0.05F, 0,   0, 0},
				{4.8F, -0.20F, -0.30F,  0.45F,-0.02F, 0.08F, 0.01F, 0,   0, 0},
				{5.1F, -0.24F, -0.30F,  0.50F,-0.02F, 0.08F, 0.01F, 0.11F,0, 0},
				{5.7F, -0.20F, -0.30F,  0.45F,-0.05F, 0.08F, 0.03F, 0.11F,1, 0},
				{7.0F, -0.20F, -0.30F,  0.45F,-0.05F, 0.08F, 0.03F, 0.11F,1, 0},
				{7.6F, -0.24F, -0.30F,  0.50F,-0.02F, 0.08F, 0.01F, 0.11F,0, 0},
				{7.85F,-0.30F, -0.30F,  0.45F,-0.02F, 0.08F,-0.01F, 0,   0, 0},
				{8.8F,  0,      0,     0,     0,     0,     0,     0,    0, 0},
			};
			// sem carregador: mostra os dois lados, o topo, e recua o pump
			const InspectPose kShotgun[] = {
				{0.0F,  0,      0,     0,     0,     0,     0,     0, 0, 0},
				{0.8F, -0.15F, -0.95F, -0.35F, 0.10F, 0.08F,-0.05F, 0, 0, 0},
				{2.0F, -0.22F, -1.05F, -0.60F, 0.11F, 0.08F,-0.06F, 0, 0, 0},
				{2.9F, -0.10F,  0.65F,  0.60F, 0.11F, 0.09F,-0.04F, 0, 0, 0},
				{3.8F, -0.18F,  0.75F,  0.80F, 0.12F, 0.09F,-0.05F, 0, 0, 0},
				{4.6F,  0.05F, -0.45F, -1.00F, 0.08F, 0.08F, 0.00F, 0, 0, 0},
				{5.0F,  0.05F, -0.45F, -1.05F, 0.08F, 0.08F, 0.00F, 0, 0, 0.07F},
				{5.8F,  0.05F, -0.45F, -1.05F, 0.08F, 0.08F, 0.00F, 0, 0, 0.07F},
				{6.1F,  0.05F, -0.45F, -1.00F, 0.08F, 0.08F, 0.00F, 0, 0, 0},
				{7.0F,  0,      0,     0,     0,     0,     0,     0, 0, 0},
			};
			// clang-format on

			template <size_t N>
			InspectPose Sample(const InspectPose (&k)[N], float t) {
				if (t <= 0.0F || t >= k[N - 1].time)
					return k[0];
				size_t i = 1;
				while (t > k[i].time)
					i++;
				const InspectPose &a = k[i - 1], &b = k[i];
				float s = (t - a.time) / (b.time - a.time);
				s = s * s * (3.0F - 2.0F * s);
				auto mix = [s](float u, float v) { return u + (v - u) * s; };
				return {t,
				        mix(a.pitch, b.pitch), mix(a.yaw, b.yaw), mix(a.roll, b.roll),
				        mix(a.x, b.x), mix(a.y, b.y), mix(a.z, b.z),
				        mix(a.slide, b.slide), mix(a.show, b.show), mix(a.pump, b.pump)};
			}
		} // namespace inspect

		inline float InspectDuration(InspectWeapon w) {
			switch (w) {
				case InspectWeapon::SMG: return 8.0F;
				case InspectWeapon::Shotgun: return 7.0F;
				default: return 8.8F;
			}
		}

		/** Pose no instante `t`; `blend` < 1 é a volta suave quando interrompida. */
		inline InspectPose GetInspectPose(InspectWeapon w, float t, float blend) {
			InspectPose p = w == InspectWeapon::SMG       ? inspect::Sample(inspect::kSMG, t)
			                : w == InspectWeapon::Shotgun ? inspect::Sample(inspect::kShotgun, t)
			                                              : inspect::Sample(inspect::kRifle, t);
			for (float* v : {&p.pitch, &p.yaw, &p.roll, &p.x, &p.y, &p.z, &p.slide, &p.show,
			                 &p.pump})
				*v *= blend;
			return p;
		}

		inline Matrix4 InspectRotation(const InspectPose& p) {
			return Matrix4::Rotate(MakeVector3(0, 0, 1), p.yaw) *
			       Matrix4::Rotate(MakeVector3(0, 1, 0), p.roll) *
			       Matrix4::Rotate(MakeVector3(1, 0, 0), p.pitch);
		}

		/** Movimento da arma inteira, no espaço da câmera (mão direita). */
		inline Matrix4 InspectWeaponMatrix(const InspectPose& p) {
			const Vector3 pivot = MakeVector3(-0.13F, 0.5F, 0.2F);
			return Matrix4::Translate(pivot + MakeVector3(p.x, p.y, p.z)) * InspectRotation(p) *
			       Matrix4::Translate(-pivot);
		}

		/** Onde o carregador vai parar, dado o centro dele na arma já girada. */
		inline Matrix4 InspectMagazineMatrix(const InspectPose& p, const Vector3& center) {
			const Vector3 down = (InspectRotation(p) * MakeVector3(0, 0, 1)).GetXYZ();
			const Vector3 slid = center + down * p.slide;
			const Vector3 front = MakeVector3(0.02F, 0.40F, 0.07F); // diante da câmera
			const Vector3 pos = slid + (front - slid) * p.show;

			// desfaz o giro da arma e inclina o topo (as balas) para a câmera
			const Matrix4 undo = Matrix4::Rotate(MakeVector3(1, 0, 0), -p.pitch * p.show) *
			                     Matrix4::Rotate(MakeVector3(0, 1, 0), -p.roll * p.show) *
			                     Matrix4::Rotate(MakeVector3(0, 0, 1), -p.yaw * p.show);
			const Matrix4 tilt = Matrix4::Rotate(MakeVector3(1, 0, 0), -0.95F * p.show) *
			                     Matrix4::Rotate(MakeVector3(0, 0, 1), 0.35F * p.show);
			return Matrix4::Translate(pos) * tilt * undo * Matrix4::Translate(-center);
		}
	} // namespace client
} // namespace spades
