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

				// o que a arma que matou acertou
				int hit = 0, mostHit = 0, mostCount = 0;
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
								mostHit = 1 << i;
							}
						}
				}
				// o headshot vem do servidor, vale mesmo sem o tiro ter sido visto aqui
				if (headshot) {
					hit |= kHead;
					if (cause == Cause::Rifle)
						hit = kHead;
				}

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
		} // namespace bsgore
	} // namespace client
} // namespace spades
