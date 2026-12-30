#pragma once

#include "PlayerStats.h"

namespace spades {
	namespace client {
		struct Trophy {
			const char* name;
			const char* counter;
			const char* goal; // {n} é a meta
			uint64_t levels[5];
		};

		static const char* const trophyLevelNames[5] = {"Starter", "Apprentice", "Bronze",
		                                                "Silver", "Diamond"};
		static const char* const trophyRoman[5] = {"I", "II", "III", "IV", "V"};

		// Para mudar as metas, basta editar os números.
		static const Trophy trophies[4] = {
		  {"Capture", "intels", "capture {n} intels", {10, 25, 50, 100, 250}},
		  {"Killer", "kills", "kill {n} players", {10, 100, 500, 2000, 10000}},
		  {"Pwner", "max_streak", "kill {n} players without dying", {10, 15, 20, 30, 50}},
		  {"Builder", "placed", "place {n} blocks", {500, 2000, 5000, 15000, 50000}},
		};

		/** 0 = nenhum, 5 = Diamond. */
		inline int TrophyLevel(const Trophy& t, const Counters& c) {
			int level = 0;
			while (level < 5 && Counter(c, t.counter) >= t.levels[level])
				level++;
			return level;
		}
	} // namespace client
} // namespace spades
