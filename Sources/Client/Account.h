#pragma once

#include <string>

namespace spades {
	namespace client {
		/** Conta por e-mail (Firebase). As chamadas de rede rodam fora da thread do jogo. */
		namespace account {
			enum class Status {
				LoggedIn,
				Registered,
				WrongPassword,
				LoggedOut,
				Synced,
				ResetSent,
				Error
			};

			struct Result {
				Status status;
				std::string message; // código de erro do Firebase ou do curl
			};

			bool IsConfigured();
			/** E-mail da conta conectada, ou vazio. */
			std::string Email();
			/** Id da conta conectada, ou vazio. */
			std::string Uid();
			bool IsBusy();

			// Cada uma inicia uma tarefa; é ignorada se outra estiver em andamento.
			void LoginOrRegister(const std::string& email, const std::string& password);
			void SendPasswordReset(const std::string& email);
			void Sync();
			void Logout();

			struct Token {
				std::string uid, idToken;
			};
			/** Token para o banco (renovado a cada 50 min). Usa a rede: fora da thread do jogo. */
			Token GetToken();

			/** Devolve true uma única vez quando a tarefa termina. */
			bool Poll(Result& out);
		} // namespace account
	} // namespace client
} // namespace spades
