#pragma once

// Regras de desmembramento de cada nível de gore. Só lógica, sem depender do jogo.
namespace spades {
	namespace client {
		namespace bsgore {
			enum Level {
				Vanilla, FamilyFriendly, CanIPlayDaddy, BoomHeadshot, Gta3, Moderate,
				Brutal, Blesses50, Idkfa, Psychopath, Roblox
			};
			enum class Cause { Explosion, Rifle, Smg, Shotgun, Melee, Other };

			// mesmos bits de Corpse::BodyPart (o torso não é um membro)
			constexpr int kNumLimbs = 5;
			constexpr int kHead = 1, kArms = 2 | 4, kAll = 31;

			struct Hits {
				int rifle = 0;           // membro do último tiro de rifle (0 = torso)
				int shotgun = 0;         // membros que a escopeta acertou
				int smg[kNumLimbs] = {}; // tiros de SMG em cada membro
				int melee = 0;
			};

			/** Sorteia até `count` membros dentre os bits de `from`. `rnd` devolve [0, 1). */
			template <class R> int Pick(int from, int count, R& rnd) {
				int result = 0;
				while (count-- > 0 && from) {
					int bits[kNumLimbs], n = 0;
					for (int i = 0; i < kNumLimbs; i++) {
						if (from & (1 << i))
							bits[n++] = 1 << i;
					}
					int index = static_cast<int>(rnd() * n);
					const int bit = bits[index < n ? index : n - 1];
					result |= bit;
					from &= ~bit;
				}
				return result;
			}

			/** O membro principal mais sorteios entre `others`, até `count` no total. */
			template <class R> int PickWith(int primary, int others, int count, R& rnd) {
				const int first = Pick(primary, 1, rnd);
				return first | Pick(others & ~first, first ? count - 1 : count, rnd);
			}

			/**
			 * Os membros que a arma que matou acertou. `mostHit`, se pedido, recebe o
			 * membro que levou mais tiros de SMG.
			 */
			inline int HitParts(Cause cause, bool headshot, const Hits& hits, int* mostHit = nullptr) {
				int hit = 0, most = 0, mostCount = 0;
				switch (cause) {
					case Cause::Rifle: hit = hits.rifle; break;
					case Cause::Shotgun: hit = hits.shotgun; break;
					case Cause::Melee: hit = hits.melee; break;
					default:
						for (int i = 0; i < kNumLimbs; i++) {
							if (hits.smg[i] > 0)
								hit |= 1 << i;
							if (hits.smg[i] > mostCount) {
								mostCount = hits.smg[i];
								most = 1 << i;
							}
						}
				}
				// o headshot vem do servidor, vale mesmo sem o tiro ter sido visto aqui
				if (headshot) {
					hit |= kHead;
					if (cause == Cause::Rifle)
						hit = kHead;
				}
				if (mostHit)
					*mostHit = most;
				return hit;
			}

			/** Chance (0..1) de um membro estourar numa morte, por nível e arma. */
			inline float BurstChance(int level, Cause cause) {
				// do nível Moderate até o Psychopath
				static constexpr float shotgun[] = {0.60F, 0.70F, 0.77F, 0.84F, 0.92F};
				static constexpr float rifle[] = {0.30F, 0.40F, 0.50F, 0.60F, 0.70F};
				static constexpr float smg[] = {0.10F, 0.20F, 0.23F, 0.25F, 0.28F};

				// o Roblox é só o desmembramento clássico
				if (level < Moderate || level >= Roblox)
					return 0.0F;
				const int i = level - Moderate;
				switch (cause) {
					case Cause::Shotgun: return shotgun[i];
					case Cause::Rifle: return rifle[i];
					case Cause::Smg: return smg[i];
					default: return 0.0F;
				}
			}

			/**
			 * O membro que estoura em pedaços numa morte por tiro (um bit, ou 0).
			 * `severed` são os membros que `Dismember` cortou.
			 */
			template <class R>
			int Burst(int level, Cause cause, bool headshot, const Hits& hits, int severed, R rnd) {
				const float chance = BurstChance(level, cause);
				if (chance <= 0.0F || rnd() >= chance)
					return 0;

				int mostHit = 0;
				int from = HitParts(cause, headshot, hits, &mostHit);
				if (cause == Cause::Smg && mostHit)
					from = mostHit;
				// tiro só no torso: estoura um dos que a morte já arrancou, se houver
				return Pick(from ? from : severed, 1, rnd);
			}

			/** Quais membros saem numa morte. */
			template <class R>
			int Dismember(int level, Cause cause, bool headshot, const Hits& hits, R rnd) {
				if (level <= FamilyFriendly)
					return 0;
				if (level >= Roblox)
					return kAll;
				if (cause == Cause::Explosion) {
					if (level != Moderate)
						return kAll;
					return rnd() < 0.35F ? Pick(kAll, 1, rnd) : 0;
				}
				if (cause == Cause::Other)
					return 0;
				if (level == CanIPlayDaddy)
					return 0;
				if (level == BoomHeadshot)
					return headshot ? kHead : 0;

				int mostHit = 0;
				int hit = HitParts(cause, headshot, hits, &mostHit);
				const int mostCount = [&] {
					int count = 0;
					for (int i = 0; i < kNumLimbs; i++) {
						if (mostHit == (1 << i))
							count = hits.smg[i];
					}
					return count;
				}();

				switch (level) {
					case Gta3:
						hit = headshot ? kHead : hit & (kHead | kArms);
						return rnd() < 0.3F ? Pick(hit, 1, rnd) : 0;
					case Moderate:
						if (cause != Cause::Rifle && cause != Cause::Shotgun)
							return 0;
						return rnd() < 0.35F ? Pick(hit, 1, rnd) : 0;
					case Brutal:
					case Blesses50: {
						const bool brutal = level == Brutal;
						if (cause == Cause::Shotgun) {
							const int max = brutal ? 2 : 3;
							return Pick(hit, max - (rnd() < 0.4F ? 1 : 0), rnd);
						}
						if (cause == Cause::Rifle)
							return (!brutal || rnd() < 0.7F) ? hit : 0;
						if (cause == Cause::Smg)
							return mostCount >= (brutal ? 3 : 2) ? mostHit : 0;
						return hit; // pá: o membro mirado
					}
					case Idkfa:
						if (cause == Cause::Shotgun)
							return PickWith(hit, kAll, rnd() < 0.5F ? 3 : 4, rnd);
						return PickWith(hit, kAll, rnd() < 0.5F ? 1 : 2, rnd);
					default: // Psychopath
						if (cause == Cause::Shotgun)
							return kAll;
						return PickWith(hit, kAll, 1 + static_cast<int>(rnd() * 3.0F), rnd);
				}
			}

			/** Buracos no corpo existem do Moderate ao Psychopath. */
			inline bool HasHoles(int level) { return level >= Moderate && level < Roblox; }

			/** Chance de uma morte por SMG arrancar um membro (o resto são só buracos). */
			inline float SmgSeverChance(int level) {
				static constexpr float chance[] = {0.20F, 0.30F, 0.32F, 0.33F, 0.32F};
				return HasHoles(level) ? chance[level - Moderate] : 0.0F;
			}

			struct Outcome {
				int severed = 0; // membros cortados inteiros
				int burst = 0;   // membros que viram pedaços
			};

			/**
			 * O que acontece com os membros numa morte. `cause` é a do desmembramento
			 * (`Explosion` também vale para o corpo que "explode" no Psychopath); `gun` é a
			 * arma de um tiro fatal, ou `Other`.
			 */
			template <class R>
			Outcome Resolve(int level, Cause cause, Cause gun, bool grenade, bool headshot,
			                const Hits& hits, R rnd) {
				Outcome o;
				if (grenade && HasHoles(level)) {
					// granada sempre estoura pelo menos 2
					int count = level >= Psychopath ? 3 : 2;
					if ((level == Blesses50 || level == Idkfa) && rnd() < 0.5F)
						count++;
					o.burst = Pick(kAll, count, rnd);
					o.severed = Dismember(level, cause, headshot, hits, rnd) & ~o.burst;
					return o;
				}

				if (gun == Cause::Smg && cause == Cause::Smg && HasHoles(level)) {
					int mostHit = 0;
					const int hit = HitParts(gun, headshot, hits, &mostHit);
					const int main = mostHit ? mostHit : hit;
					const float gib = BurstChance(level, gun);
					const float roll = rnd();
					if (roll < gib) {
						o.burst = Pick(main, 1, rnd);
					} else if (roll < gib + SmgSeverChance(level)) {
						if (level >= Idkfa) // como antes: o mirado e talvez mais
							o.severed = Dismember(level, cause, headshot, hits, rnd);
						else
							o.severed = Pick(main, 1, rnd);
					}
					return o;
				}

				o.severed = Dismember(level, cause, headshot, hits, rnd);
				if (gun != Cause::Other)
					o.burst = Burst(level, gun, headshot, hits, o.severed, rnd);
				o.severed &= ~o.burst;
				return o;
			}
		} // namespace bsgore
	} // namespace client
} // namespace spades
