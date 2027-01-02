#pragma once

#include <cctype>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>

#include <Core/FileManager.h>
#include <Core/IStream.h>

// Chave da assinatura: fica em StatsKey.h, fora do repositório.
#if __has_include("StatsKey.h")
#include "StatsKey.h"
#else
#define BSPADES_STATS_KEY0 0x0123456789abcdefULL
#define BSPADES_STATS_KEY1 0xfedcba9876543210ULL
#endif

namespace spades {
	namespace client {
		using Counters = std::map<std::string, uint64_t>;

		inline uint64_t Counter(const Counters& c, const std::string& key) {
			const auto it = c.find(key);
			return it == c.end() ? 0 : it->second;
		}

		/** Contadores "max_*" guardam um recorde: juntam-se pelo maior, não pela soma. */
		inline bool IsMaxCounter(const std::string& key) { return key.compare(0, 4, "max_") == 0; }

		/** Deixa um texto qualquer seguro para chave do Firebase (e sem espaços). */
		inline std::string EncodeKey(const std::string& in) {
			static const char hex[] = "0123456789ABCDEF";
			std::string out;
			for (unsigned char c : in) {
				if (c >= 0x80 || std::isalnum(c) || c == '-') {
					out += static_cast<char>(c);
				} else {
					out += '~';
					out += hex[c >> 4];
					out += hex[c & 15];
				}
			}
			return out;
		}

		inline std::string DecodeKey(const std::string& in) {
			std::string out;
			for (size_t i = 0; i < in.size(); i++) {
				if (in[i] == '~' && i + 2 < in.size() && std::isxdigit((unsigned char)in[i + 1]) &&
				    std::isxdigit((unsigned char)in[i + 2])) {
					out += static_cast<char>(std::stoi(in.substr(i + 1, 2), nullptr, 16));
					i += 2;
				} else {
					out += in[i];
				}
			}
			return out;
		}

		enum class KillWeapon { Rifle, Smg, Shotgun, Spade, Grenade, Fall };
		enum class KillTarget { Player, Bot, Zombie };

		inline const char* CounterSuffix(KillWeapon w) {
			switch (w) {
				case KillWeapon::Rifle: return "rifle";
				case KillWeapon::Smg: return "smg";
				case KillWeapon::Shotgun: return "shotgun";
				case KillWeapon::Spade: return "spade";
				case KillWeapon::Grenade: return "grenade";
				case KillWeapon::Fall: return "fall";
			}
			return "";
		}
		inline const char* CounterSuffix(KillTarget t) {
			switch (t) {
				case KillTarget::Player: return "player";
				case KillTarget::Bot: return "bot";
				case KillTarget::Zombie: return "zombie";
			}
			return "";
		}

		/**
		 * O protocolo não diz quem é bot: vale o nome ("Bot", "Bot12", "[BOT] Zé",
		 * "Zé_bot"). Nomes como "Botafogo" não contam.
		 */
		inline bool LooksLikeBot(std::string name) {
			for (char& c : name)
				c = static_cast<char>(std::tolower((unsigned char)c));
			if (name.find("[bot]") != std::string::npos || name.find("(bot)") != std::string::npos)
				return true;
			if (name.compare(0, 3, "bot") == 0 &&
			    (name.size() == 3 || !std::isalpha((unsigned char)name[3])))
				return true;
			const size_t n = name.size();
			return n > 4 && name.compare(n - 3, 3, "bot") == 0 &&
			       !std::isalnum((unsigned char)name[n - 4]);
		}

		/** SipHash-2-4: código de autenticação curto com chave. */
		inline std::string SignStats(const std::string& m) {
			uint64_t v0 = BSPADES_STATS_KEY0 ^ 0x736f6d6570736575ULL;
			uint64_t v1 = BSPADES_STATS_KEY1 ^ 0x646f72616e646f6dULL;
			uint64_t v2 = BSPADES_STATS_KEY0 ^ 0x6c7967656e657261ULL;
			uint64_t v3 = BSPADES_STATS_KEY1 ^ 0x7465646279746573ULL;
			const auto rot = [](uint64_t x, int b) { return (x << b) | (x >> (64 - b)); };
			const auto round = [&] {
				v0 += v1; v1 = rot(v1, 13) ^ v0; v0 = rot(v0, 32);
				v2 += v3; v3 = rot(v3, 16) ^ v2;
				v0 += v3; v3 = rot(v3, 21) ^ v0;
				v2 += v1; v1 = rot(v1, 17) ^ v2; v2 = rot(v2, 32);
			};
			const auto block = [&](uint64_t w) { v3 ^= w; round(); round(); v0 ^= w; };
			uint64_t w = 0;
			for (size_t i = 0; i < m.size(); i++) {
				w |= uint64_t((unsigned char)m[i]) << (8 * (i % 8));
				if (i % 8 == 7) { block(w); w = 0; }
			}
			block(w | (uint64_t(m.size() & 255) << 56));
			v2 ^= 0xff;
			for (int i = 0; i < 4; i++) round();
			return std::to_string(v0 ^ v1 ^ v2 ^ v3);
		}

		// Salvo na pasta de dados do usuário (no Windows instalado, dentro de %APPDATA%).
		struct StatsData {
			Counters now;
			Counters base; // o que já está na nuvem (vazio sem conta)

			uint64_t Get(const std::string& key) const { return Counter(now, key); }
			double KD() const {
				const uint64_t d = Get("deaths");
				return d ? double(Get("kills")) / d : double(Get("kills"));
			}
			double Hours() const { return Get("seconds") / 3600.0; }
			bool HasUnsynced() const { return now != base; }
		};

		// O jogo e a sincronização (outra thread) usam o mesmo arquivo: toda
		// alteração é "ler, mudar, gravar" com o mutex travado.
		class PlayerStats {
			float unsaved = 0.0F;
			uint64_t streak = 0; // abates seguidos sem morrer nesta partida
			std::string serverKey;

			static StatsData Read() {
				StatsData d;
				if (!FileManager::FileExists("MyStats.txt"))
					return d;
				std::string text = FileManager::ReadAllBytes("MyStats.txt");
				// a última linha é "sig <código>" do restante; se não bate, foi editado
				const size_t at = text.rfind("sig ");
				if (at == std::string::npos)
					return d; // formato antigo, sem assinatura: não é suspeito
				if (text.substr(at + 4) != SignStats(text.substr(0, at)) + "\n") {
					// marca em disco: o envio pode só acontecer depois do login
					std::unique_ptr<IStream> mark(FileManager::OpenForWriting("MyStats.flag"));
					mark->Write("1");
					return d;
				}
				std::istringstream in(text.substr(0, at));
				std::string key;
				uint64_t value;
				while (in >> key >> value) {
					// "baseKills" é o formato da primeira versão
					if (key == "baseKills") d.base["kills"] = value;
					else if (key == "baseDeaths") d.base["deaths"] = value;
					else if (key == "baseSeconds") d.base["seconds"] = value;
					else if (key.compare(0, 5, "base:") == 0) d.base[key.substr(5)] = value;
					else d.now[key] = value;
				}
				// zeros antigos não contam como diferença entre local e nuvem
				for (Counters* c : {&d.now, &d.base})
					for (auto it = c->begin(); it != c->end();)
						it = it->second ? std::next(it) : c->erase(it);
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
					for (const auto& e : d.now)
						out << e.first << ' ' << e.second << '\n';
					for (const auto& e : d.base)
						out << "base:" << e.first << ' ' << e.second << '\n';
					std::unique_ptr<IStream> s(FileManager::OpenForWriting("MyStats.txt"));
					s->Write(out.str() + "sig " + SignStats(out.str()) + "\n");
				} catch (...) {
					// falha ao salvar não deve derrubar o jogo
				}
			}

			static void Add(const std::string& key, uint64_t amount = 1) {
				if (amount)
					Modify([&](StatsData& d) { d.now[key] += amount; });
			}

			void SetServer(const std::string& name) {
				serverKey = name.empty() ? "" : "srv:" + EncodeKey(name.substr(0, 48));
			}

			void AddKill(KillWeapon weapon, KillTarget target) {
				const uint64_t current = ++streak;
				Modify([&](StatsData& d) {
					d.now["kills"]++;
					d.now[std::string("k_") + CounterSuffix(weapon)]++;
					d.now[std::string("k_") + CounterSuffix(target)]++;
					if (current > d.now["max_streak"])
						d.now["max_streak"] = current;
				});
			}

			/** `killer` é nulo quando ninguém mais matou (queda, própria granada). */
			void AddDeath(KillWeapon weapon, const KillTarget* killer) {
				streak = 0;
				Modify([&](StatsData& d) {
					d.now["deaths"]++;
					d.now[std::string("d_") + CounterSuffix(weapon)]++;
					if (killer)
						d.now[std::string("d_") + CounterSuffix(*killer)]++;
				});
			}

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
				Modify([&](StatsData& d) {
					d.now["seconds"] += whole;
					if (!serverKey.empty())
						d.now[serverKey] += whole;
				});
			}
		};
	} // namespace client
} // namespace spades
