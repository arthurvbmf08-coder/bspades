#pragma once

// Emotes: poses em função do tempo e o esqueleto (ombros, cotovelos, joelhos...)
// que sai delas. Só lógica, sem depender do jogo.
//
// Referencial do corpo: x = direita, y = frente, z = para cima, em blocos, com a
// origem no chão embaixo do jogador.

#include <algorithm>
#include <cmath>

namespace spades {
	namespace client {
		namespace emotes {
			enum Id {
				None = 0, Wave, Flirt, Relaxed, Sit, HellYeah,
				Backflip, ArmsCrossed, Dance1, Dance2, Dance3
			};
			const int count = 10;

			inline const char* Name(int id) {
				static const char* names[count] = {
				  "Wave", "Flirt", "Relaxed", "Sit", "Hell Yeah",
				  "Backflip", "Arms Crossed", "Dance 1", "Dance 2", "Dance 3"};
				return names[id - 1];
			}
			/** Segundos; 0 = só acaba quando o jogador se mexe. */
			inline float Duration(int id) {
				static const float table[count] = {4.0F, 3.2F, 8.0F, 0.0F, 13.0F,
				                                   1.9F, 8.0F, 10.5F, 12.0F, 10.3F};
				return table[id - 1];
			}

			struct V {
				float x, y, z;
			};
			inline V operator+(V a, V b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
			inline V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
			inline V operator*(V a, float s) { return {a.x * s, a.y * s, a.z * s}; }
			inline float Dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
			inline V Cross(V a, V b) {
				return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
			}
			inline float Length(V a) { return std::sqrt(Dot(a, a)); }
			inline V Unit(V a) {
				const float l = Length(a);
				return l > 1.0E-5F ? a * (1.0F / l) : V{0.0F, 0.0F, 1.0F};
			}

			const float pi = 3.14159265F;

			inline float Ease(float a, float b, float t) {
				const float x = std::min(std::max((t - a) / (b - a), 0.0F), 1.0F);
				return x * x * (3.0F - 2.0F * x);
			}
			/** Sobe em a..b, fica em 1 e desce em c..d. */
			inline float Window(float a, float b, float c, float d, float t) {
				return Ease(a, b, t) * (1.0F - Ease(c, d, t));
			}
			inline float Lerp(float a, float b, float k) { return a + (b - a) * k; }
			inline V Lerp(V a, V b, float k) { return a + (b - a) * k; }

			struct Pose {
				V hips;                          // centro do quadril
				float lean, roll, twist;         // tronco: frente, direita, giro
				float headYaw, headPitch, headRoll; // pitch positivo = olha para cima
				V handR, handL;                  // a partir do pescoço, no referencial do tronco
				float groundR, groundL;          // 0..1: usar a mão presa ao chão
				V plantR, plantL;                // mão no chão
				V elbowR, elbowL;                // para onde o cotovelo aponta
				V footR, footL;                  // no referencial do chão
				V kneeR, kneeL;
				V gunDir;                        // para onde o cano aponta (tronco)
				bool gunOnBack;
				float flip, spin;                // cambalhota para trás e giro do corpo, rad
			};

			/** Parado, segurando a arma: de onde todo emote sai e para onde volta. */
			inline Pose Neutral() {
				Pose p{};
				p.hips = {0.0F, 0.0F, 1.18F};
				p.handR = {0.28F, 0.72F, -0.45F};
				p.handL = {-0.05F, 0.92F, -0.38F};
				p.plantR = {0.4F, -0.5F, 0.05F};
				p.plantL = {-0.4F, -0.5F, 0.05F};
				p.elbowR = {0.6F, -0.3F, -1.0F};
				p.elbowL = {-0.8F, 0.0F, -1.0F};
				p.footR = {0.27F, 0.0F, 0.0F};
				p.footL = {-0.27F, 0.0F, 0.0F};
				p.kneeR = {0.1F, 1.0F, 0.0F};
				p.kneeL = {-0.1F, 1.0F, 0.0F};
				p.gunDir = {0.0F, 1.0F, 0.0F};
				return p;
			}

			/** `lookYaw`/`lookPitch`: para onde o jogador olha, em relação ao corpo. */
			inline Pose Evaluate(int id, float t, float lookYaw, float lookPitch) {
				Pose p = Neutral();
				const float breath = std::sin(t * 2.0F * pi * 0.28F);
				const float slow = std::sin(t * 2.0F * pi * 0.13F + 1.0F);

				const auto hang = [&p]() {
					p.handR = {0.52F, 0.08F, -1.24F};
					p.handL = {-0.52F, 0.08F, -1.24F};
					p.elbowR = {0.7F, -1.0F, 0.0F};
					p.elbowL = {-0.7F, -1.0F, 0.0F};
				};

				switch (id) {
					case Wave: {
						hang();
						p.gunDir = {0.05F, 0.45F, -0.9F};
						p.handR = {0.55F, 0.2F, -1.18F};
						// o antebraço balança; a mão faz um arco, não uma linha
						const float w = std::sin(t * 2.0F * pi * 2.1F) * Ease(0.3F, 0.7F, t);
						p.handL = {-0.82F + 0.24F * w, 0.38F, 0.42F - 0.07F * w * w};
						p.elbowL = {-0.5F, 0.0F, -1.0F};
						p.headRoll = -0.1F + 0.03F * w;
						p.headYaw = -0.08F;
						p.roll = -0.04F + 0.012F * w;
						p.hips.x = 0.04F;
						break;
					}
					case Flirt: {
						hang();
						p.gunOnBack = true;
						const float k = Window(0.35F, 0.8F, 2.3F, 2.8F, t);
						p.headRoll = 0.3F * k;
						p.headPitch = -0.08F * k;
						p.roll = -0.07F * k;
						p.twist = -0.18F * k;
						p.hips.x = 0.12F * k;
						p.hips.z -= 0.03F * k;
						p.handR = Lerp(p.handR, {0.42F, 0.02F, -0.86F}, k); // mão na cintura
						p.elbowR = {1.0F, -0.3F, 0.0F};
						p.handL = {-0.5F, 0.2F + 0.1F * k, -1.22F};
						p.footL = {-0.24F, 0.12F * k, 0.0F};
						break;
					}
					case Relaxed: {
						p.handR = {0.62F, 0.28F, -0.28F};
						p.elbowR = {0.5F, 0.1F, -1.0F};
						p.gunDir = {0.05F, -0.12F, 1.0F};
						p.handL = {-0.55F, 0.06F + 0.03F * breath, -1.23F};
						p.elbowL = {-0.8F, -1.0F, 0.0F};
						p.hips = {0.1F, 0.0F, 1.16F}; // peso numa perna só
						p.roll = -0.05F + 0.008F * slow;
						p.lean = -0.06F - 0.018F * breath;
						p.footL = {-0.36F, 0.16F, 0.0F};
						p.headRoll = 0.07F + 0.015F * slow;
						p.headYaw = 0.07F * slow;
						break;
					}
					case Sit: {
						p.gunOnBack = true;
						p.hips = {0.0F, 0.0F, 0.17F};
						p.lean = -0.42F - 0.02F * breath;
						p.groundR = p.groundL = 1.0F;
						p.plantR = {0.52F, -0.72F, 0.04F};
						p.plantL = {-0.52F, -0.72F, 0.04F};
						p.elbowR = {0.4F, -1.0F, 0.2F};
						p.elbowL = {-0.4F, -1.0F, 0.2F};
						p.footR = {0.3F, 1.05F, 0.06F};
						p.footL = {-0.26F, 0.86F, 0.06F};
						p.kneeR = {0.15F, 0.0F, 1.0F};
						p.kneeL = {-0.15F, 0.0F, 1.0F};
						p.headPitch = 0.08F + 0.02F * breath;
						break;
					}
					case HellYeah: {
						hang();
						p.gunOnBack = true;
						const V mouth{0.02F, 0.46F, 0.16F};
						p.hips.x = 0.07F * std::sin(t * 0.9F);
						p.roll = -0.03F * std::sin(t * 0.9F);

						// 0..2 abre, 2..5,6 bebe, 5,6..6,4 guarda
						const float hold = Window(0.0F, 0.5F, 5.6F, 6.4F, t);
						const float open = Window(0.3F, 0.9F, 1.7F, 2.2F, t);
						const float drink = Window(2.0F, 2.8F, 4.6F, 5.3F, t);
						p.handL = Lerp(p.handL, {-0.18F, 0.66F, -0.5F}, hold);
						p.handL = Lerp(p.handL, mouth + V{-0.1F, 0.12F, -0.1F}, drink);
						p.elbowL = {-0.9F, 0.1F, -1.0F};
						const float pry = Window(1.15F, 1.3F, 1.35F, 1.6F, t);
						p.handR = Lerp(p.handR, {0.08F, 0.72F, -0.17F + 0.14F * pry}, open);
						// cotovelo para baixo, como quem leva algo à frente do rosto
						p.elbowR = Lerp(p.elbowR, {0.35F, 0.1F, -1.0F}, open);
						p.headPitch = -0.2F * open + 0.5F * drink
						            + 0.03F * std::sin(t * 9.0F) * drink; // goles
						p.lean = -0.14F * drink;
						// o "ahh" depois do gole
						p.headRoll = 0.14F * Window(5.0F, 5.4F, 5.9F, 6.4F, t);

						// cigarro: tira do bolso, duas tragadas
						const float out = Window(6.4F, 7.1F, 12.4F, 12.9F, t);
						const float drag = std::max(Window(7.2F, 7.8F, 8.6F, 9.2F, t),
						                            Window(10.2F, 10.8F, 11.4F, 12.0F, t));
						p.handR = Lerp(p.handR, {0.52F, 0.5F, -0.72F}, out);
						p.handR = Lerp(p.handR, mouth + V{0.1F, 0.08F, -0.05F}, drag);
						p.elbowR = Lerp(p.elbowR, {0.35F, 0.1F, -1.0F}, out);
						const float exhale = std::max(Window(9.0F, 9.4F, 9.9F, 10.4F, t),
						                              Window(11.8F, 12.1F, 12.5F, 12.9F, t));
						p.headPitch += 0.3F * exhale;
						p.lean -= 0.07F * exhale;
						break;
					}
					case Backflip: {
						hang();
						p.gunOnBack = true;
						const float crouch = Window(0.0F, 0.38F, 0.38F, 0.55F, t);
						const float landing = Window(1.22F, 1.38F, 1.42F, 1.85F, t);
						const float u = std::min(std::max((t - 0.45F) / 0.9F, 0.0F), 1.0F);
						const float lift = 4.0F * u * (1.0F - u) * 1.55F;
						const float tuck = std::sin(u * pi);
						const float low = std::max(crouch, landing);

						p.hips.z = 1.18F - 0.5F * low + lift;
						p.lean = 0.55F * crouch + 0.4F * landing - 0.12F * tuck;
						p.flip = 2.0F * pi * Ease(0.5F, 1.3F, t);

						// braços: para trás no impulso, para cima na saída, grupados no ar
						const V back{0.6F, -0.65F, -1.0F}, up{0.55F, 0.25F, 0.85F};
						const V grab{0.3F, 0.65F, -0.75F}, front{0.6F, 0.85F, -0.5F};
						V r = Lerp(p.handR, back, crouch);
						r = Lerp(r, up, Window(0.4F, 0.55F, 0.6F, 0.75F, t));
						r = Lerp(r, grab, Window(0.65F, 0.85F, 1.05F, 1.25F, t));
						r = Lerp(r, front, landing);
						p.handR = r;
						p.handL = {-r.x, r.y, r.z};

						p.footR = {0.27F, 0.45F * tuck, lift + 0.6F * tuck};
						p.footL = {-0.27F, 0.45F * tuck, lift + 0.6F * tuck};
						break;
					}
					case ArmsCrossed: {
						p.gunOnBack = true;
						p.handR = {-0.36F, 0.42F + 0.015F * breath, -0.5F};
						p.handL = {0.36F, 0.53F + 0.015F * breath, -0.6F};
						p.elbowR = {1.0F, 0.1F, -0.7F};
						p.elbowL = {-1.0F, 0.1F, -0.7F};
						p.hips.x = 0.05F * slow;
						p.roll = -0.025F * slow;
						p.lean = -0.04F - 0.015F * breath;
						p.footR = {0.33F, 0.0F, 0.0F};
						p.footL = {-0.33F, 0.05F, 0.0F};
						p.headYaw = std::min(std::max(lookYaw, -1.35F), 1.35F);
						p.headPitch = std::min(std::max(lookPitch, -0.9F), 0.9F);
						break;
					}
					case Dance1: { // chute de dança russa, braços dobrados e depois abertos
						p.gunOnBack = true;
						const float beat = t * 2.0F * pi * 1.15F;
						const float s = std::sin(beat);
						const float kickR = std::pow(std::max(s, 0.0F), 0.7F);
						const float kickL = std::pow(std::max(-s, 0.0F), 0.7F);
						p.hips = {-0.08F * s, 0.0F, 0.82F + 0.14F * std::fabs(s)};
						p.lean = -0.02F - 0.08F * std::fabs(s);
						p.roll = -0.05F * s;
						p.footR = {0.25F, 0.78F * kickR, 0.42F * kickR};
						p.footL = {-0.25F, 0.78F * kickL, 0.42F * kickL};
						const float wide = Window(3.4F, 4.0F, 6.6F, 7.2F, t);
						const float flap = 0.14F * std::sin(beat * 2.0F - 0.6F);
						p.handR = Lerp({-0.25F, 0.58F, -0.3F}, {1.35F, 0.2F, 0.05F + flap}, wide);
						p.handL = Lerp({0.25F, 0.68F, -0.38F}, {-1.35F, 0.2F, 0.05F + flap}, wide);
						p.elbowR = {1.0F, 0.0F, -0.35F};
						p.elbowL = {-1.0F, 0.0F, -0.35F};
						p.headRoll = 0.08F * std::sin(beat - 0.5F);
						break;
					}
					case Dance2: { // gingado, braços à frente
						p.gunOnBack = true;
						const float beat = t * 2.0F * pi * 0.85F;
						const float s = std::sin(beat), c = std::cos(beat);
						const float bounce = std::fabs(c);
						p.hips = {0.2F * s, 0.04F * c, 1.04F + 0.1F * bounce};
						p.roll = -0.13F * std::sin(beat - 0.35F); // o peito vem atrasado
						p.twist = 0.32F * std::sin(beat - 0.7F);
						p.lean = 0.1F + 0.07F * std::cos(beat * 2.0F);
						const float a = std::sin(beat * 2.0F);
						p.handR = {0.42F + 0.12F * s, 0.82F, -0.52F + 0.24F * a};
						p.handL = {-0.42F + 0.12F * s, 0.82F, -0.52F - 0.24F * a};
						p.elbowR = {0.8F, -0.2F, -1.0F};
						p.elbowL = {-0.8F, -0.2F, -1.0F};
						p.footR = {0.3F, 0.0F, 0.16F * std::max(-s, 0.0F)};
						p.footL = {-0.3F, 0.0F, 0.16F * std::max(s, 0.0F)};
						p.headRoll = 0.14F * std::sin(beat - 1.0F);
						p.headPitch = 0.08F * std::cos(beat * 2.0F - 0.5F);
						break;
					}
					case Dance3: { // abaixa, soco no ar, corrida no lugar e um giro
						p.gunOnBack = true;
						const float beat = t * 2.0F * pi * 1.05F;
						const float s = std::sin(beat);
						const float step = std::fabs(s);
						p.hips = {0.07F * s, 0.0F, 1.0F + 0.12F * step};
						p.footR = {0.3F, 0.2F * std::max(s, 0.0F), 0.45F * std::max(s, 0.0F)};
						p.footL = {-0.3F, 0.2F * std::max(-s, 0.0F), 0.45F * std::max(-s, 0.0F)};
						p.roll = 0.08F * s;
						p.lean = 0.18F;
						p.twist = 0.2F * s;

						// corrida no lugar (base)
						p.handR = {0.42F, 0.45F + 0.3F * s, -0.55F + 0.12F * s};
						p.handL = {-0.42F, 0.45F - 0.3F * s, -0.55F - 0.12F * s};
						p.elbowR = {0.6F, -1.0F, -0.4F};
						p.elbowL = {-0.6F, -1.0F, -0.4F};

						const float fist = Window(1.1F, 1.6F, 4.0F, 4.6F, t);
						const float pump = std::sin(beat * 2.0F);
						p.handR = Lerp(p.handR, {0.8F, 0.2F, 0.58F + 0.24F * pump}, fist);
						p.handL = Lerp(p.handL, {-0.4F, 0.05F, -0.84F}, fist);
						p.elbowR = Lerp(p.elbowR, {1.0F, 0.0F, -0.5F}, fist);
						p.elbowL = Lerp(p.elbowL, {-1.0F, -0.3F, 0.0F}, fist);

						const float bow = 1.0F - Window(0.5F, 1.4F, 8.9F, 9.6F, t);
						p.lean += 0.55F * bow;
						p.hips.z -= 0.16F * bow;
						p.headPitch = -0.15F * bow + 0.08F * pump;
						p.spin = 2.0F * pi * Ease(5.6F, 7.9F, t);
						break;
					}
					default: break;
				}

				// todo boneco vivo respira
				p.hips.z += 0.008F * breath;
				p.handR.z += 0.012F * breath;
				p.handL.z += 0.012F * breath;
				p.headPitch += 0.012F * breath;
				return p;
			}

			/** Entra e sai da pose parada, sem estalar. */
			inline Pose Blended(int id, float t, float lookYaw, float lookPitch) {
				const Pose target = Evaluate(id, t, lookYaw, lookPitch);
				const float duration = Duration(id);
				float k = Ease(0.0F, id == Sit ? 0.8F : 0.4F, t);
				if (duration > 0.0F && id != Backflip)
					k *= 1.0F - Ease(duration - 0.45F, duration, t);
				if (id == Backflip)
					k = Ease(0.0F, 0.15F, t) * (1.0F - Ease(duration - 0.2F, duration, t));

				const Pose n = Neutral();
				Pose p = target;
				const auto mixV = [k](V a, V b) { return Lerp(a, b, k); };
				p.hips = mixV(n.hips, target.hips);
				p.lean = Lerp(n.lean, target.lean, k);
				p.roll = Lerp(n.roll, target.roll, k);
				p.twist = Lerp(n.twist, target.twist, k);
				p.headYaw = Lerp(n.headYaw, target.headYaw, k);
				p.headPitch = Lerp(n.headPitch, target.headPitch, k);
				p.headRoll = Lerp(n.headRoll, target.headRoll, k);
				p.handR = mixV(n.handR, target.handR);
				p.handL = mixV(n.handL, target.handL);
				p.groundR = target.groundR * k;
				p.groundL = target.groundL * k;
				p.elbowR = mixV(n.elbowR, target.elbowR);
				p.elbowL = mixV(n.elbowL, target.elbowL);
				p.footR = mixV(n.footR, target.footR);
				p.footL = mixV(n.footL, target.footL);
				p.kneeR = mixV(n.kneeR, target.kneeR);
				p.kneeL = mixV(n.kneeL, target.kneeL);
				p.gunDir = mixV(n.gunDir, target.gunDir);
				p.gunOnBack = target.gunOnBack && k > 0.5F;
				return p;
			}

			struct Basis {
				V right, front, up;
			};

			struct Skeleton {
				V neck, hips;
				Basis chest, head;
				V shoulderR, elbowR, handR, shoulderL, elbowL, handL;
				V hipR, kneeR, footR, hipL, kneeL, footL;
				V gunDir;
				bool gunOnBack;
			};

			const float torsoLength = 0.9F;
			const float boneLength = 0.6F; // braço, antebraço, coxa e canela

			/** Dois ossos iguais até `target`; `pole` diz para onde a junta dobra. */
			inline void Reach(V root, V target, V pole, V& joint, V& end) {
				const V d = target - root;
				const float length =
				  std::min(std::max(Length(d), 0.15F), boneLength * 2.0F - 0.002F);
				const V dir = Unit(d);
				V side = pole - dir * Dot(pole, dir);
				side = Unit(side);
				const float half = length * 0.5F;
				const float h = std::sqrt(std::max(boneLength * boneLength - half * half, 0.0F));
				joint = root + dir * half + side * h;
				end = root + dir * length;
			}

			/** Gira `v` em torno do eixo unitário `axis`. */
			inline V Rotate(V v, V axis, float a) {
				return v * std::cos(a) + Cross(axis, v) * std::sin(a)
				       + axis * (Dot(axis, v) * (1.0F - std::cos(a)));
			}

			inline Skeleton Solve(const Pose& p) {
				Skeleton s;
				s.hips = p.hips;

				Basis c;
				c.up = Unit({std::sin(p.roll), std::sin(p.lean) * std::cos(p.roll),
				             std::cos(p.lean) * std::cos(p.roll)});
				const V twisted{std::cos(p.twist), -std::sin(p.twist), 0.0F};
				c.right = Unit(twisted - c.up * Dot(twisted, c.up));
				c.front = Cross(c.up, c.right);
				s.chest = c;
				s.neck = p.hips + c.up * torsoLength;

				Basis h = c;
				// o pescoço compensa parte da inclinação do tronco: a cabeça não "cai" junto
				h.front = Rotate(h.front, h.right, p.lean * 0.6F);
				h.up = Rotate(h.up, h.right, p.lean * 0.6F);
				const V up0{0.0F, 0.0F, 1.0F};
				h.right = Rotate(h.right, up0, -p.headYaw);
				h.front = Rotate(h.front, up0, -p.headYaw);
				h.up = Rotate(h.up, up0, -p.headYaw);
				h.front = Rotate(h.front, h.right, p.headPitch);
				h.up = Rotate(h.up, h.right, p.headPitch);
				h.right = Rotate(h.right, h.front, p.headRoll);
				h.up = Rotate(h.up, h.front, p.headRoll);
				s.head = h;

				const auto local = [&](V v) {
					return s.neck + c.right * v.x + c.front * v.y + c.up * v.z;
				};
				const auto dir = [&](V v) { return c.right * v.x + c.front * v.y + c.up * v.z; };

				s.shoulderR = local({0.42F, 0.0F, -0.1F});
				s.shoulderL = local({-0.42F, 0.0F, -0.1F});
				Reach(s.shoulderR, Lerp(local(p.handR), p.plantR, p.groundR), dir(p.elbowR),
				      s.elbowR, s.handR);
				Reach(s.shoulderL, Lerp(local(p.handL), p.plantL, p.groundL), dir(p.elbowL),
				      s.elbowL, s.handL);

				s.hipR = p.hips + V{0.25F, 0.0F, 0.0F};
				s.hipL = p.hips + V{-0.25F, 0.0F, 0.0F};
				Reach(s.hipR, p.footR, p.kneeR, s.kneeR, s.footR);
				Reach(s.hipL, p.footL, p.kneeL, s.kneeL, s.footL);

				s.gunDir = Unit(dir(p.gunDir));
				s.gunOnBack = p.gunOnBack;

				// cambalhota em torno do meio do corpo, depois o giro no lugar
				const V pivot = p.hips + V{0.0F, 0.0F, 0.35F};
				const V right{1.0F, 0.0F, 0.0F}, up{0.0F, 0.0F, 1.0F};
				const auto turn = [&](V v) { return Rotate(Rotate(v, right, p.flip), up, p.spin); };
				const auto move = [&](V& v) {
					v = Rotate(Rotate(v - pivot, right, p.flip) + pivot, up, p.spin);
				};
				for (V* v : {&s.neck, &s.hips, &s.shoulderR, &s.elbowR, &s.handR, &s.shoulderL,
				             &s.elbowL, &s.handL, &s.hipR, &s.kneeR, &s.footR, &s.hipL,
				             &s.kneeL, &s.footL})
					move(*v);
				for (Basis* b : {&s.chest, &s.head}) {
					b->right = turn(b->right);
					b->front = turn(b->front);
					b->up = turn(b->up);
				}
				s.gunDir = turn(s.gunDir);
				return s;
			}

			/** Onde ficam os olhos, para a câmera em primeira pessoa. */
			inline V Eye(const Skeleton& s) { return s.neck + s.head.up * 0.2F; }
		} // namespace emotes
	} // namespace client
} // namespace spades
