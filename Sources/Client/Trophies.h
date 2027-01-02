#pragma once

#include <string>
#include <vector>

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

		// Medalhas-mestre: níveis III/IV/V = bronze/prata/ouro (só a mais alta vale).
		inline std::vector<std::string> MasterMedals(const Counters& c, int minLevel = 3) {
			static const char* const category[4] = {"objective", "kills", "streak", "builder"};
			static const char* const tier[3] = {"bronze", "silver", "gold"};
			std::vector<std::string> out;
			for (int i = 0; i < 4; i++) {
				const int level = TrophyLevel(trophies[i], c);
				if (level >= minLevel)
					out.push_back(std::string("Gfx/BSpades/Medals/") + category[i] + "_" +
					              tier[level - 3] + ".png");
			}
			return out;
		}
	} // namespace client
} // namespace spades
