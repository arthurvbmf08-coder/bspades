#pragma once

#include <map>
#include <set>
#include <string>
#include <vector>

#include "PlayerStats.h"

namespace spades {
	namespace client {
		/**
		 * Parte social (perfis, amigos, busca e quem está no mesmo servidor), guardada no
		 * Realtime Database. Nenhuma função bloqueia: a rede roda numa thread própria e a
		 * tela lê uma cópia do estado. Sem conta conectada, nada é enviado.
		 */
		namespace social {
			static const size_t maxBioLength = 120;
			static const int avatarSize = 48; // lado, em pixels (RGB)

			struct Profile {
				std::string uid, name, tag, bio;
				bool admin = false;
				std::string avatar; // avatarSize² pixels RGB em base64, ou vazio
				Counters stats;
				long long lastSeen = 0; // ms desde 1970, hora do servidor
			};

			struct Friend {
				Profile profile;
				bool online = false;
				std::string server, serverName; // vazios fora de um servidor
				int protocol = 3;
			};

			/** Outro usuário do BSpades, com conta, no mesmo servidor. */
			struct Peer {
				std::string uid, name, tag;
				Counters stats;
				bool admin = false;
			};

			struct State {
				std::string uid; // vazio sem conta
				Profile me;
				std::vector<Friend> friends;
				std::vector<Profile> requests; // pedidos de amizade recebidos
				std::set<std::string> sent;    // pedidos enviados nesta sessão
				std::map<int, Peer> peers;     // id do jogador no servidor atual

				std::vector<Profile> results;
				bool searching = false, searched = false;

				Profile viewed; // uid vazio: ainda carregando
				bool viewedOnline = false;

				std::string error;
				std::vector<Profile> flagged; // só para admins
				bool admin = false, banned = false, viewedBanned = false;
				unsigned revision = 0;

				bool IsFriend(const std::string& id) const {
					for (const Friend& f : friends)
						if (f.profile.uid == id)
							return true;
					return false;
				}
			};

			/** O que o jogo informa sobre a partida atual. */
			struct Presence {
				std::string server, serverName; // vazio: no menu
				std::string playerName;         // como aparece no servidor
				int playerId = -1;
				int protocol = 3;
			};

			/** Chamar a cada quadro (menu e jogo); os envios são espaçados aqui dentro. */
			void Tick(const std::string& nickname, const Presence& presence);
			unsigned Revision();
			State Snapshot();

			void SetBio(const std::string& bio);
			/** Lê a imagem do disco, reduz e envia. Lança exceção se não der para abrir. */
			void SetAvatar(const std::string& path);
			void AddFriend(const std::string& uid); // envia o pedido (ou aceita o dele)
			void DeclineRequest(const std::string& uid);
			void RemoveFriend(const std::string& uid);
			/** "#1234" acha um jogador; um apelido acha todos com esse nome. */
			void Search(const std::string& query);
			void View(const std::string& uid);
			/** Pede atualização da lista de amigos agora. */
			void Refresh();
			void DismissFlag(const std::string& uid);
			/** Só funciona para admins (as regras do banco conferem). */
			void SetBanned(const std::string& uid, bool banned);

			/** Hora atual do servidor (ms). */
			long long ServerNow();
		} // namespace social
	} // namespace client
} // namespace spades
