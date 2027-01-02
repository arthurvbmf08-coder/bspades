#pragma once

#include <memory>
#include <string>
#include <vector>

namespace spades {
	namespace client {
		namespace taunts {
			const int count = 20;
			const int inventorySize = 10;
			const float radius = 12.0F; // blocos
			const double cooldown = 40.0;  // segundos entre taunts do mesmo jogador
			const int emoteCode = 100;      // na rede, 100 = parar emote, 101.. = emotes
			const int maxHeard = 3;         // taunts audíveis ao mesmo tempo
			const float volume = 0.85F;     // 15% abaixo dos outros sons do jogo

			struct Info {
				const char* name;
				float duration; // segundos, sem o silêncio do fim
			};

			/** `id` vai de 1 a `count`. */
			inline const Info& Get(int id) {
				static const Info table[count] = {
				  {"little rat", 1.83F}, {"iiiihaaa", 2.50F}, {"FAJ", 1.95F},
				  {"pweeewoo", 3.36F},   {"fart", 0.35F},     {"whistle", 1.47F},
				  {"scary", 3.25F},      {"well-has-seen", 0.80F}, {"yay", 3.29F},
				  {"a", 1.95F},          {"nha", 1.01F},      {"bell", 4.01F},
				  {"aww", 1.82F},        {"xp", 2.87F},       {"fail", 3.76F},
				  {"bluetooth", 3.02F},  {"ui", 1.55F},       {"tripaloski", 8.30F},
				  {"cyka blyat", 1.63F}, {"ahh", 0.66F}};
				return table[id - 1];
			}

			struct Event {
				int playerId;
				int taunt;
				std::string name; // apelido de quem mandou, conferido com o do servidor
			};

			/**
			 * Avisa os outros BSpades do mesmo servidor, pelo Realtime Database
			 * (taunts/<servidor>/<uid>). A leitura usa o streaming do Firebase, numa
			 * thread própria; nenhuma chamada bloqueia o jogo. Sem conta, não faz nada.
			 */
			class Channel {
			public:
				Channel();
				~Channel();

				/** Chamar a cada quadro; `server` vazio desconecta. */
				void SetServer(const std::string& server);
				void Send(int playerId, const std::string& name, int taunt);
				/** Os taunts de outros que chegaram desde a última chamada. */
				std::vector<Event> Poll();

			private:
				struct Stream;
				std::unique_ptr<Stream> stream;
				std::string server;
			};
		} // namespace taunts
	} // namespace client
} // namespace spades
