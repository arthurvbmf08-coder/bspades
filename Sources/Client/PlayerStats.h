#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>

#include <Core/FileManager.h>
#include <Core/IStream.h>

namespace spades {
	namespace client {
		// Salvo na pasta de dados do usuário (no Windows instalado, dentro de %APPDATA%).
		struct StatsData {
			uint64_t kills = 0, deaths = 0, seconds = 0;
			// o que já está na nuvem (zero sem conta)
			uint64_t baseKills = 0, baseDeaths = 0, baseSeconds = 0;

			double KD() const { return deaths ? double(kills) / deaths : double(kills); }
			double Hours() const { return seconds / 3600.0; }
			bool HasUnsynced() const {
				return kills != baseKills || deaths != baseDeaths || seconds != baseSeconds;
			}
		};

		// O jogo e a sincronização (outra thread) usam o mesmo arquivo: toda
		// alteração é "ler, mudar, gravar" com o mutex travado.
		class PlayerStats {
			float unsaved = 0.0F;

			static StatsData Read() {
				StatsData d;
				if (!FileManager::FileExists("MyStats.txt"))
					return d;
				std::istringstream in(FileManager::ReadAllBytes("MyStats.txt"));
				std::string key;
				while (in >> key) {
					if (key == "kills") in >> d.kills;
					else if (key == "deaths") in >> d.deaths;
					else if (key == "seconds") in >> d.seconds;
					else if (key == "baseKills") in >> d.baseKills;
					else if (key == "baseDeaths") in >> d.baseDeaths;
					else if (key == "baseSeconds") in >> d.baseSeconds;
				}
				return d;
			}

			static std::mutex& Mutex() {
				static std::mutex m;
				return m;
			}

		public:
			static StatsData Load() {
				std::lock_guard<std::mutex> lock(Mutex());
				try {
					return Read();
				} catch (...) {
					return StatsData();
				}
			}

			template <class F> static void Modify(F change) {
				std::lock_guard<std::mutex> lock(Mutex());
				try {
					StatsData d = Read();
					change(d);
					std::ostringstream out;
					out << "kills " << d.kills << "\ndeaths " << d.deaths << "\nseconds "
					    << d.seconds << "\nbaseKills " << d.baseKills << "\nbaseDeaths "
					    << d.baseDeaths << "\nbaseSeconds " << d.baseSeconds << "\n";
					std::unique_ptr<IStream> s(FileManager::OpenForWriting("MyStats.txt"));
					s->Write(out.str());
				} catch (...) {
					// falha ao salvar não deve derrubar o jogo
				}
			}

			void AddKill() { Modify([](StatsData& d) { d.kills++; }); }
			void AddDeath() { Modify([](StatsData& d) { d.deaths++; }); }

			void AddTime(float dt) {
				unsaved += dt;
				if (unsaved >= 10.0F)
					Save();
			}

			void Save() {
				const uint64_t whole = static_cast<uint64_t>(unsaved);
				if (!whole)
					return;
				unsaved -= whole;
				Modify([whole](StatsData& d) { d.seconds += whole; });
			}
		};
	} // namespace client
} // namespace spades
